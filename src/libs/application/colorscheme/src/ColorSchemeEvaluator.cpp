// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeEvaluator_p.h"

#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>

#include <SVSCraftGui/ColorBlender.h>
#include <SVSCraftGui/ColorChange.h>
#include <SVSCraftGui/ColorUtils.h>

#include <colorscheme/private/ColorSchemeDsl_p.h>
#include <colorscheme/private/ColorSchemeSnapshot_p.h>

namespace ColorScheme {

    namespace {

        using EvaluatedValue = std::variant<QColor, SVS::ColorChange>;

        enum class VisitState {
            Unvisited,
            Visiting,
            Visited,
        };

        std::optional<SVS::ColorBlender::BlendMode> blendModeFromIdent(QStringView name) {
            using Mode = SVS::ColorBlender::BlendMode;
            if (name == u"normal") {
                return Mode::Normal;
            }
            if (name == u"multiply") {
                return Mode::Multiply;
            }
            if (name == u"screen") {
                return Mode::Screen;
            }
            if (name == u"overlay") {
                return Mode::Overlay;
            }
            if (name == u"darken") {
                return Mode::Darken;
            }
            if (name == u"lighten") {
                return Mode::Lighten;
            }
            if (name == u"colorDodge") {
                return Mode::ColorDodge;
            }
            if (name == u"colorBurn") {
                return Mode::ColorBurn;
            }
            if (name == u"hardLight") {
                return Mode::HardLight;
            }
            if (name == u"softLight") {
                return Mode::SoftLight;
            }
            if (name == u"difference") {
                return Mode::Difference;
            }
            if (name == u"exclusion") {
                return Mode::Exclusion;
            }
            return std::nullopt;
        }

        class EvaluationSession {
        public:
            EvaluationSession(
                Appearance appearance,
                const QHash<QString, QString> &variables,
                const QHash<QString, QString> &values,
                const QHash<QString, ColorSchemeEntry> &entryById,
                QList<ColorSchemeDiagnostic> *diagnostics)
                : m_appearance(appearance),
                  m_variables(variables),
                  m_values(values),
                  m_entryById(entryById),
                  m_diagnostics(diagnostics) {
            }

            std::optional<EvaluatedValue> evaluateRegisteredEntry(const ColorSchemeEntry &entry) {
                return evalEntry(entry.id(), -1, entry.id());
            }

        private:
            void recordError(const QString &key, int column, const QString &message) {
                m_diagnostics->append(ColorSchemeDiagnostic(DiagnosticSeverity::Error, key, column, message));
            }

            void recordWarning(const QString &key, int column, const QString &message) {
                m_diagnostics->append(ColorSchemeDiagnostic(DiagnosticSeverity::Warning, key, column, message));
            }

            std::optional<EvaluatedValue> evalVariable(const QString &name, int refColumn, const QString &callerKey) {
                const VisitState state = m_varStates.value(name, VisitState::Unvisited);
                if (state == VisitState::Visited) {
                    const auto it = m_varValues.constFind(name);
                    return it != m_varValues.constEnd() ? std::optional<EvaluatedValue>(*it) : std::nullopt;
                }
                if (state == VisitState::Visiting) {
                    recordError(callerKey, refColumn, QStringLiteral("Cyclic reference to variable '$%1'").arg(name));
                    return std::nullopt;
                }

                const auto rawIt = m_variables.constFind(name);
                if (rawIt == m_variables.constEnd()) {
                    recordError(callerKey, refColumn, QStringLiteral("Unknown variable '$%1'").arg(name));
                    m_varStates.insert(name, VisitState::Visited);
                    return std::nullopt;
                }

                m_varStates.insert(name, VisitState::Visiting);
                const QString varKey = QStringLiteral("$") + name;
                const auto parsed = parseDsl(*rawIt);
                if (!parsed.ok()) {
                    recordError(varKey, parsed.errorColumn, parsed.errorMessage);
                    m_varStates.insert(name, VisitState::Visited);
                    return std::nullopt;
                }
                const auto evaluated = evalNode(*parsed.root, varKey);
                m_varStates.insert(name, VisitState::Visited);
                if (evaluated.has_value()) {
                    m_varValues.insert(name, *evaluated);
                }
                return evaluated;
            }

            std::optional<EvaluatedValue> evalEntry(const QString &id, int refColumn, const QString &callerKey) {
                const VisitState state = m_entryStates.value(id, VisitState::Unvisited);
                if (state == VisitState::Visited) {
                    const auto it = m_entryValues.constFind(id);
                    return it != m_entryValues.constEnd() ? std::optional<EvaluatedValue>(*it) : std::nullopt;
                }
                if (state == VisitState::Visiting) {
                    recordError(callerKey, refColumn, QStringLiteral("Cyclic reference to entry '@%1'").arg(id));
                    return std::nullopt;
                }

                m_entryStates.insert(id, VisitState::Visiting);

                const auto entryIt = m_entryById.constFind(id);
                const auto rawIt = m_values.constFind(id);

                if (entryIt != m_entryById.constEnd()) {
                    const ColorSchemeEntry &entry = *entryIt;
                    std::optional<EvaluatedValue> resolved;

                    auto tryEvaluate = [&](const QString &expr, bool recordDiagnostics) -> std::optional<EvaluatedValue> {
                        if (expr.isEmpty()) {
                            return std::nullopt;
                        }
                        const auto parsed = parseDsl(expr);
                        if (!parsed.ok()) {
                            if (recordDiagnostics) {
                                recordError(id, parsed.errorColumn, parsed.errorMessage);
                            }
                            return std::nullopt;
                        }
                        const auto val = evalNode(*parsed.root, id);
                        if (!val.has_value()) {
                            return std::nullopt;
                        }
                        const bool isColor = std::holds_alternative<QColor>(*val);
                        const bool expectColor = entry.type() == ValueType::Color;
                        if (isColor != expectColor) {
                            if (recordDiagnostics) {
                                recordError(
                                    id,
                                    parsed.root->column,
                                    QStringLiteral("Type mismatch: expected %1, got %2")
                                        .arg(valueTypeToString(entry.type()),
                                             valueTypeToString(isColor ? ValueType::Color : ValueType::ColorChange)));
                            }
                            return std::nullopt;
                        }
                        return val;
                    };

                    if (rawIt != m_values.constEnd()) {
                        resolved = tryEvaluate(*rawIt, true);
                        if (!resolved.has_value()) {
                            const QString defaultExpr = entry.defaultExpression(m_appearance);
                            if (defaultExpr != *rawIt) {
                                resolved = tryEvaluate(defaultExpr, false);
                            }
                        }
                    } else {
                        resolved = tryEvaluate(entry.defaultExpression(m_appearance), true);
                    }

                    if (!resolved.has_value()) {
                        if (entry.type() == ValueType::Color) {
                            resolved = entry.fallbackColor();
                        } else {
                            resolved = entry.fallbackColorChange();
                        }
                    }

                    m_entryStates.insert(id, VisitState::Visited);
                    m_entryValues.insert(id, *resolved);
                    return resolved;
                }

                if (rawIt != m_values.constEnd()) {
                    const auto parsed = parseDsl(*rawIt);
                    if (!parsed.ok()) {
                        recordError(id, parsed.errorColumn, parsed.errorMessage);
                        m_entryStates.insert(id, VisitState::Visited);
                        return std::nullopt;
                    }
                    const auto val = evalNode(*parsed.root, id);
                    m_entryStates.insert(id, VisitState::Visited);
                    if (val.has_value()) {
                        m_entryValues.insert(id, *val);
                    }
                    return val;
                }

                recordWarning(callerKey, refColumn, QStringLiteral("Unknown entry '@%1'").arg(id));
                m_entryStates.insert(id, VisitState::Visited);
                return std::nullopt;
            }

            std::optional<double> evalNumberArg(const DslNode &node, const QString &currentKey, const QString &funcName, int argIndex) {
                if (const auto *num = std::get_if<NumberNode>(&node.value)) {
                    return num->value;
                }
                recordError(
                    currentKey,
                    node.column,
                    QStringLiteral("Argument %1 of '%2' must be a number").arg(argIndex + 1).arg(funcName));
                return std::nullopt;
            }

            std::optional<QColor> evalColorArg(const DslNode &node, const QString &currentKey, const QString &funcName, int argIndex) {
                const auto val = evalNode(node, currentKey);
                if (!val.has_value()) {
                    return std::nullopt;
                }
                if (const auto *color = std::get_if<QColor>(&*val)) {
                    return *color;
                }
                recordError(
                    currentKey,
                    node.column,
                    QStringLiteral("Argument %1 of '%2' must evaluate to Color").arg(argIndex + 1).arg(funcName));
                return std::nullopt;
            }

            std::optional<SVS::ColorBlender::BlendMode> evalBlendModeArg(const DslNode &node, const QString &currentKey, const QString &funcName, int argIndex) {
                if (const auto *ident = std::get_if<IdentNode>(&node.value)) {
                    if (const auto mode = blendModeFromIdent(ident->name)) {
                        return mode;
                    }
                    recordError(
                        currentKey,
                        node.column,
                        QStringLiteral("Unknown blend mode '%1' in '%2'").arg(ident->name, funcName));
                    return std::nullopt;
                }
                recordError(
                    currentKey,
                    node.column,
                    QStringLiteral("Argument %1 of '%2' must be a blend mode identifier").arg(argIndex + 1).arg(funcName));
                return std::nullopt;
            }

            bool checkArgCount(const CallNode &call, int column, const QString &currentKey, int minArgs, int maxArgs) {
                const int count = static_cast<int>(call.arguments.size());
                if (count < minArgs || (maxArgs >= 0 && count > maxArgs)) {
                    if (minArgs == maxArgs) {
                        recordError(
                            currentKey,
                            column,
                            QStringLiteral("Function '%1' expects %2 argument(s), got %3")
                                .arg(call.name)
                                .arg(minArgs)
                                .arg(count));
                    } else if (maxArgs < 0) {
                        recordError(
                            currentKey,
                            column,
                            QStringLiteral("Function '%1' expects at least %2 argument(s), got %3")
                                .arg(call.name)
                                .arg(minArgs)
                                .arg(count));
                    } else {
                        recordError(
                            currentKey,
                            column,
                            QStringLiteral("Function '%1' expects %2 to %3 arguments, got %4")
                                .arg(call.name)
                                .arg(minArgs)
                                .arg(maxArgs)
                                .arg(count));
                    }
                    return false;
                }
                return true;
            }

            std::optional<EvaluatedValue> evalCall(const CallNode &call, int column, const QString &currentKey) {
                const QString &name = call.name;
                if (name == u"rgb") {
                    if (!checkArgCount(call, column, currentKey, 3, 3)) {
                        return std::nullopt;
                    }
                    const auto r = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    const auto g = evalNumberArg(*call.arguments[1], currentKey, name, 1);
                    const auto b = evalNumberArg(*call.arguments[2], currentKey, name, 2);
                    if (!r || !g || !b) {
                        return std::nullopt;
                    }
                    return QColor(
                        std::clamp(qRound(*r), 0, 255),
                        std::clamp(qRound(*g), 0, 255),
                        std::clamp(qRound(*b), 0, 255),
                        255);
                }
                if (name == u"rgba") {
                    if (!checkArgCount(call, column, currentKey, 4, 4)) {
                        return std::nullopt;
                    }
                    const auto r = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    const auto g = evalNumberArg(*call.arguments[1], currentKey, name, 1);
                    const auto b = evalNumberArg(*call.arguments[2], currentKey, name, 2);
                    const auto a = evalNumberArg(*call.arguments[3], currentKey, name, 3);
                    if (!r || !g || !b || !a) {
                        return std::nullopt;
                    }
                    return QColor(
                        std::clamp(qRound(*r), 0, 255),
                        std::clamp(qRound(*g), 0, 255),
                        std::clamp(qRound(*b), 0, 255),
                        std::clamp(qRound(std::clamp(*a, 0.0, 1.0) * 255.0), 0, 255));
                }
                if (name == u"highestContrast") {
                    if (!checkArgCount(call, column, currentKey, 2, -1)) {
                        return std::nullopt;
                    }
                    const auto base = evalColorArg(*call.arguments[0], currentKey, name, 0);
                    if (!base) {
                        return std::nullopt;
                    }
                    QList<QColor> candidates;
                    candidates.reserve(call.arguments.size() - 1);
                    for (qsizetype i = 1; i < call.arguments.size(); ++i) {
                        const auto candidate = evalColorArg(*call.arguments[i], currentKey, name, static_cast<int>(i));
                        if (!candidate) {
                            return std::nullopt;
                        }
                        candidates.append(*candidate);
                    }
                    return SVS::ColorUtils::selectHighestContrastColor(*base, candidates);
                }
                if (name == u"alpha") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::AlphaColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"setAlpha") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto alpha = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return alpha ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::SetAlphaColorFilter{*alpha}}) : std::nullopt;
                }
                if (name == u"saturation") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::SaturationColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"value") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::ValueColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"hslSaturation") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::HslSaturationColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"lightness") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::LightnessColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"lighter") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::LighterColorFilter{qRound(*factor)}}) : std::nullopt;
                }
                if (name == u"oklabLighter") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto factor = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return factor ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::OkLabLighterColorFilter{*factor}}) : std::nullopt;
                }
                if (name == u"oklabLightnessOffset") {
                    if (!checkArgCount(call, column, currentKey, 1, 1)) {
                        return std::nullopt;
                    }
                    const auto delta = evalNumberArg(*call.arguments[0], currentKey, name, 0);
                    return delta ? std::optional<EvaluatedValue>(SVS::ColorChange{SVS::OkLabLightnessOffsetColorFilter{*delta}}) : std::nullopt;
                }
                if (name == u"topBlend") {
                    if (!checkArgCount(call, column, currentKey, 1, 2)) {
                        return std::nullopt;
                    }
                    const auto color = evalColorArg(*call.arguments[0], currentKey, name, 0);
                    if (!color) {
                        return std::nullopt;
                    }
                    SVS::ColorBlender::BlendMode mode = SVS::ColorBlender::BlendMode::Normal;
                    if (call.arguments.size() == 2) {
                        const auto parsedMode = evalBlendModeArg(*call.arguments[1], currentKey, name, 1);
                        if (!parsedMode) {
                            return std::nullopt;
                        }
                        mode = *parsedMode;
                    }
                    return SVS::ColorChange{SVS::TopBlendColorFilter{*color, mode}};
                }
                if (name == u"bottomBlend") {
                    if (!checkArgCount(call, column, currentKey, 1, 2)) {
                        return std::nullopt;
                    }
                    const auto color = evalColorArg(*call.arguments[0], currentKey, name, 0);
                    if (!color) {
                        return std::nullopt;
                    }
                    SVS::ColorBlender::BlendMode mode = SVS::ColorBlender::BlendMode::Normal;
                    if (call.arguments.size() == 2) {
                        const auto parsedMode = evalBlendModeArg(*call.arguments[1], currentKey, name, 1);
                        if (!parsedMode) {
                            return std::nullopt;
                        }
                        mode = *parsedMode;
                    }
                    return SVS::ColorChange{SVS::BottomBlendColorFilter{*color, mode}};
                }
                if (name == u"mix") {
                    if (!checkArgCount(call, column, currentKey, 2, 2)) {
                        return std::nullopt;
                    }
                    const auto color = evalColorArg(*call.arguments[0], currentKey, name, 0);
                    const auto ratio = evalNumberArg(*call.arguments[1], currentKey, name, 1);
                    if (!color || !ratio) {
                        return std::nullopt;
                    }
                    return SVS::ColorChange{SVS::MixColorFilter{*color, *ratio}};
                }
                if (name == u"oklabMix") {
                    if (!checkArgCount(call, column, currentKey, 2, 2)) {
                        return std::nullopt;
                    }
                    const auto color = evalColorArg(*call.arguments[0], currentKey, name, 0);
                    const auto ratio = evalNumberArg(*call.arguments[1], currentKey, name, 1);
                    if (!color || !ratio) {
                        return std::nullopt;
                    }
                    return SVS::ColorChange{SVS::OkLabMixColorFilter{*color, *ratio}};
                }

                recordError(currentKey, column, QStringLiteral("Unknown function '%1'").arg(name));
                return std::nullopt;
            }

            std::optional<EvaluatedValue> evalNode(const DslNode &node, const QString &currentKey) {
                return std::visit([this, &node, &currentKey](const auto &n) -> std::optional<EvaluatedValue> {
                    using T = std::decay_t<decltype(n)>;
                    if constexpr (std::is_same_v<T, HexColorNode>) {
                        return n.color;
                    } else if constexpr (std::is_same_v<T, NumberNode>) {
                        recordError(currentKey, node.column, QStringLiteral("Numeric literal '%1' is only valid as a function argument").arg(n.rawText));
                        return std::nullopt;
                    } else if constexpr (std::is_same_v<T, IdentNode>) {
                        if (n.name == u"transparent") {
                            return QColor(0, 0, 0, 0);
                        }
                        if (n.name == u"identity") {
                            return SVS::ColorChange{};
                        }
                        recordError(currentKey, node.column, QStringLiteral("Unknown identifier '%1'").arg(n.name));
                        return std::nullopt;
                    } else if constexpr (std::is_same_v<T, VarRefNode>) {
                        return evalVariable(n.name, node.column, currentKey);
                    } else if constexpr (std::is_same_v<T, TokenRefNode>) {
                        return evalEntry(n.name, node.column, currentKey);
                    } else if constexpr (std::is_same_v<T, CallNode>) {
                        return evalCall(n, node.column, currentKey);
                    } else if constexpr (std::is_same_v<T, PipeNode>) {
                        if (n.terms.isEmpty()) {
                            return std::nullopt;
                        }
                        auto acc = evalNode(*n.terms.first(), currentKey);
                        if (!acc.has_value()) {
                            return std::nullopt;
                        }
                        for (qsizetype i = 1; i < n.terms.size(); ++i) {
                            const auto &termNode = *n.terms.at(i);
                            const auto rhs = evalNode(termNode, currentKey);
                            if (!rhs.has_value()) {
                                return std::nullopt;
                            }
                            const auto *rhsChange = std::get_if<SVS::ColorChange>(&*rhs);
                            if (!rhsChange) {
                                recordError(currentKey, termNode.column, QStringLiteral("Right-hand side of '|' must evaluate to ColorChange"));
                                return std::nullopt;
                            }
                            if (auto *accColor = std::get_if<QColor>(&*acc)) {
                                *accColor = rhsChange->apply(*accColor);
                            } else if (auto *accChange = std::get_if<SVS::ColorChange>(&*acc)) {
                                accChange->append(*rhsChange);
                            }
                        }
                        return acc;
                    }
                }, node.value);
            }

            Appearance m_appearance;
            const QHash<QString, QString> &m_variables;
            const QHash<QString, QString> &m_values;
            const QHash<QString, ColorSchemeEntry> &m_entryById;
            QList<ColorSchemeDiagnostic> *m_diagnostics;
            QHash<QString, VisitState> m_varStates;
            QHash<QString, EvaluatedValue> m_varValues;
            QHash<QString, VisitState> m_entryStates;
            QHash<QString, EvaluatedValue> m_entryValues;
        };

    }

    bool ColorSchemeEvaluator::parseSchemeDocumentFromJson(
        const QByteArray &jsonData,
        const QString &sourceName,
        RawSchemeDocument *outDoc,
        QList<ColorSchemeDiagnostic> *diagnostics,
        bool requireMetadata) {
        QJsonParseError parseError{};
        const QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonData, &parseError);
        if (!jsonDoc.isObject()) {
            if (diagnostics) {
                const auto message = parseError.error == QJsonParseError::NoError
                    ? QStringLiteral("Color scheme root must be a JSON object")
                    : QStringLiteral("JSON parse error: %1").arg(parseError.errorString());
                diagnostics->append(ColorSchemeDiagnostic(DiagnosticSeverity::Error, sourceName, -1, message));
            }
            return false;
        }
        return parseSchemeDocumentFromJson(jsonDoc.object(), sourceName, outDoc, diagnostics, requireMetadata);
    }

    bool ColorSchemeEvaluator::parseSchemeDocumentFromJson(
        const QJsonObject &root,
        const QString &sourceName,
        RawSchemeDocument *outDoc,
        QList<ColorSchemeDiagnostic> *diagnostics,
        bool requireMetadata) {
        auto addDiag = [diagnostics, &sourceName](DiagnosticSeverity severity, const QString &key, const QString &msg) {
            if (diagnostics) {
                diagnostics->append(ColorSchemeDiagnostic(severity, key.isEmpty() ? sourceName : key, -1, msg));
            }
        };
        RawSchemeDocument doc;

        if (const auto v = root.value(QStringLiteral("id")); v.isString()) {
            doc.id = v.toString().trimmed();
        } else if (!v.isUndefined()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("id"), QStringLiteral("Field 'id' must be a string"));
            return false;
        }

        if (const auto v = root.value(QStringLiteral("name")); v.isString()) {
            doc.name = v.toString().trimmed();
        } else if (!v.isUndefined()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("name"), QStringLiteral("Field 'name' must be a string"));
            return false;
        }

        if (const auto v = root.value(QStringLiteral("appearance")); v.isString()) {
            const auto parsed = appearanceFromString(v.toString());
            if (!parsed.has_value()) {
                addDiag(DiagnosticSeverity::Error, QStringLiteral("appearance"), QStringLiteral("Invalid appearance '%1'").arg(v.toString()));
                return false;
            }
            doc.appearance = *parsed;
        } else if (!v.isUndefined()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("appearance"), QStringLiteral("Field 'appearance' must be a string"));
            return false;
        }

        if (const auto v = root.value(QStringLiteral("extends")); v.isString()) {
            doc.extends = v.toString().trimmed();
        } else if (!v.isUndefined() && !v.isNull()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("extends"), QStringLiteral("Field 'extends' must be a string"));
            return false;
        }

        if (const auto v = root.value(QStringLiteral("variables")); v.isObject()) {
            const QJsonObject obj = v.toObject();
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                if (!it.value().isString()) {
                    addDiag(DiagnosticSeverity::Error, QStringLiteral("$") + it.key(), QStringLiteral("Variable expression must be a string"));
                    continue;
                }
                doc.variables.insert(it.key(), it.value().toString());
            }
        } else if (!v.isUndefined()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("variables"), QStringLiteral("Field 'variables' must be a JSON object"));
            return false;
        }

        if (const auto v = root.value(QStringLiteral("values")); v.isObject()) {
            const QJsonObject obj = v.toObject();
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                if (!it.value().isString()) {
                    addDiag(DiagnosticSeverity::Error, it.key(), QStringLiteral("Entry expression must be a string"));
                    continue;
                }
                doc.values.insert(it.key(), it.value().toString());
            }
        } else if (!v.isUndefined()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("values"), QStringLiteral("Field 'values' must be a JSON object"));
            return false;
        }

        if (requireMetadata && doc.name.isEmpty()) {
            addDiag(DiagnosticSeverity::Error, QStringLiteral("name"), QStringLiteral("Color scheme must specify a non-empty 'name'"));
            return false;
        }

        *outDoc = std::move(doc);
        return true;
    }

    QJsonObject ColorSchemeEvaluator::serializeSchemeDocumentToJson(const RawSchemeDocument &doc) {
        QJsonObject root;
        if (!doc.id.isEmpty()) {
            root.insert(QStringLiteral("id"), doc.id);
        }
        if (!doc.name.isEmpty()) {
            root.insert(QStringLiteral("name"), doc.name);
        }
        if (doc.appearance.has_value()) {
            root.insert(QStringLiteral("appearance"), appearanceToString(*doc.appearance));
        }
        if (!doc.extends.isEmpty()) {
            root.insert(QStringLiteral("extends"), doc.extends);
        }
        if (!doc.variables.isEmpty()) {
            QJsonObject varsObj;
            for (auto it = doc.variables.constBegin(); it != doc.variables.constEnd(); ++it) {
                varsObj.insert(it.key(), it.value());
            }
            root.insert(QStringLiteral("variables"), varsObj);
        }
        QJsonObject valuesObj;
        for (auto it = doc.values.constBegin(); it != doc.values.constEnd(); ++it) {
            valuesObj.insert(it.key(), it.value());
        }
        root.insert(QStringLiteral("values"), valuesObj);
        return root;
    }

    ColorSchemeSnapshot ColorSchemeEvaluator::evaluate(
        const QString &targetPresetId,
        const QHash<QString, RawSchemeDocument> &presets,
        const QHash<QString, QList<RawSchemeDocument>> &fragments,
        const QList<ColorSchemeEntry> &registeredEntries,
        const QHash<QString, QString> &overrideVariables,
        const QHash<QString, QString> &overrideValues) {
        QSharedDataPointer<ColorSchemeSnapshotData> data(new ColorSchemeSnapshotData);
        data->presetId = targetPresetId;
        data->valid = true;

        QList<const RawSchemeDocument *> chain;
        QSet<QString> visitedPresets;
        QString cursorId = targetPresetId;
        while (!cursorId.isEmpty()) {
            if (visitedPresets.contains(cursorId)) {
                data->diagnostics.append(ColorSchemeDiagnostic(
                    DiagnosticSeverity::Error,
                    QStringLiteral("extends"),
                    -1,
                    QStringLiteral("Cyclic 'extends' inheritance detected at preset '%1'").arg(cursorId)));
                break;
            }
            const auto it = presets.constFind(cursorId);
            if (it == presets.constEnd()) {
                data->diagnostics.append(ColorSchemeDiagnostic(
                    DiagnosticSeverity::Error,
                    QStringLiteral("extends"),
                    -1,
                    QStringLiteral("Preset '%1' was not found").arg(cursorId)));
                break;
            }
            visitedPresets.insert(cursorId);
            chain.append(&(*it));
            cursorId = it->extends;
        }
        std::reverse(chain.begin(), chain.end());

        Appearance appearance = Appearance::Dark;
        QHash<QString, QString> mergedVariables;
        QHash<QString, QString> mergedValues;

        for (const RawSchemeDocument *doc : chain) {
            if (doc->appearance.has_value()) {
                appearance = *doc->appearance;
            }
            for (auto it = doc->variables.constBegin(); it != doc->variables.constEnd(); ++it) {
                mergedVariables.insert(it.key(), it.value());
            }
            for (auto it = doc->values.constBegin(); it != doc->values.constEnd(); ++it) {
                mergedValues.insert(it.key(), it.value());
            }
            const auto fragIt = fragments.constFind(doc->id);
            if (fragIt != fragments.constEnd()) {
                for (const RawSchemeDocument &fragment : *fragIt) {
                    for (auto it = fragment.variables.constBegin(); it != fragment.variables.constEnd(); ++it) {
                        mergedVariables.insert(it.key(), it.value());
                    }
                    for (auto it = fragment.values.constBegin(); it != fragment.values.constEnd(); ++it) {
                        mergedValues.insert(it.key(), it.value());
                    }
                }
            }
        }

        for (auto it = overrideVariables.constBegin(); it != overrideVariables.constEnd(); ++it) {
            mergedVariables.insert(it.key(), it.value());
        }
        for (auto it = overrideValues.constBegin(); it != overrideValues.constEnd(); ++it) {
            mergedValues.insert(it.key(), it.value());
        }

        data->appearance = appearance;

        QHash<QString, ColorSchemeEntry> entryById;
        entryById.reserve(registeredEntries.size());
        for (const ColorSchemeEntry &entry : registeredEntries) {
            entryById.insert(entry.id(), entry);
        }

        EvaluationSession session(appearance, mergedVariables, mergedValues, entryById, &data->diagnostics);
        for (const ColorSchemeEntry &entry : registeredEntries) {
            const auto value = session.evaluateRegisteredEntry(entry);
            if (entry.type() == ValueType::Color) {
                if (value.has_value() && std::holds_alternative<QColor>(*value)) {
                    data->colors.insert(entry.id(), std::get<QColor>(*value));
                } else {
                    data->colors.insert(entry.id(), entry.fallbackColor());
                }
            } else {
                if (value.has_value() && std::holds_alternative<SVS::ColorChange>(*value)) {
                    data->colorChanges.insert(entry.id(), std::get<SVS::ColorChange>(*value));
                } else {
                    data->colorChanges.insert(entry.id(), entry.fallbackColorChange());
                }
            }
        }

        return ColorSchemeSnapshot(std::move(data));
    }

}
