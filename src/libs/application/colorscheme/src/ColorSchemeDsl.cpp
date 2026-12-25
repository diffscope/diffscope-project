// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ColorSchemeDsl_p.h"

#include <type_traits>
#include <utility>

#include <QStringList>

namespace ColorScheme {

    namespace {

        enum class TokenKind {
            EndOfInput,
            Pipe,
            LParen,
            RParen,
            Comma,
            HexColor,
            VarRef,
            TokenRef,
            Number,
            Ident,
        };

        struct Token {
            TokenKind kind = TokenKind::EndOfInput;
            int column = 0;
            QString text;
            QColor colorValue;
            double numberValue = 0.0;
        };

        bool isAsciiWhitespace(QChar ch) {
            return ch == u' ' || ch == u'\t' || ch == u'\r' || ch == u'\n';
        }

        bool isAsciiDigit(QChar ch) {
            return ch >= u'0' && ch <= u'9';
        }

        bool isIdentStart(QChar ch) {
            return (ch >= u'a' && ch <= u'z')
                || (ch >= u'A' && ch <= u'Z')
                || ch == u'_';
        }

        bool isIdentContinue(QChar ch) {
            return isIdentStart(ch) || isAsciiDigit(ch);
        }

        int hexDigitValue(QChar ch) {
            if (ch >= u'0' && ch <= u'9') {
                return ch.unicode() - u'0';
            }
            if (ch >= u'a' && ch <= u'f') {
                return 10 + (ch.unicode() - u'a');
            }
            if (ch >= u'A' && ch <= u'F') {
                return 10 + (ch.unicode() - u'A');
            }
            return -1;
        }

        bool parseCssHexColor(QStringView digits, QColor *outColor) {
            const qsizetype len = digits.size();
            auto hexVal = [&](qsizetype idx) {
                return hexDigitValue(digits.at(idx));
            };
            for (qsizetype i = 0; i < len; ++i) {
                if (hexVal(i) < 0) {
                    return false;
                }
            }
            if (len == 3) {
                const int r = hexVal(0) * 17;
                const int g = hexVal(1) * 17;
                const int b = hexVal(2) * 17;
                *outColor = QColor(r, g, b, 255);
                return true;
            }
            if (len == 4) {
                const int r = hexVal(0) * 17;
                const int g = hexVal(1) * 17;
                const int b = hexVal(2) * 17;
                const int a = hexVal(3) * 17;
                *outColor = QColor(r, g, b, a);
                return true;
            }
            if (len == 6) {
                const int r = (hexVal(0) << 4) | hexVal(1);
                const int g = (hexVal(2) << 4) | hexVal(3);
                const int b = (hexVal(4) << 4) | hexVal(5);
                *outColor = QColor(r, g, b, 255);
                return true;
            }
            if (len == 8) {
                const int r = (hexVal(0) << 4) | hexVal(1);
                const int g = (hexVal(2) << 4) | hexVal(3);
                const int b = (hexVal(4) << 4) | hexVal(5);
                const int a = (hexVal(6) << 4) | hexVal(7);
                *outColor = QColor(r, g, b, a);
                return true;
            }
            return false;
        }

        class Lexer {
        public:
            explicit Lexer(QStringView source)
                : m_source(source) {
            }

            bool tokenize(QList<Token> *outTokens, int *errorColumn, QString *errorMessage) {
                const qsizetype n = m_source.size();
                qsizetype pos = 0;
                while (pos < n) {
                    const QChar ch = m_source.at(pos);
                    if (isAsciiWhitespace(ch)) {
                        ++pos;
                        continue;
                    }
                    const int startCol = static_cast<int>(pos);
                    if (ch == u'|') {
                        outTokens->append({TokenKind::Pipe, startCol, QStringLiteral("|"), {}, 0.0});
                        ++pos;
                        continue;
                    }
                    if (ch == u'(') {
                        outTokens->append({TokenKind::LParen, startCol, QStringLiteral("("), {}, 0.0});
                        ++pos;
                        continue;
                    }
                    if (ch == u')') {
                        outTokens->append({TokenKind::RParen, startCol, QStringLiteral(")"), {}, 0.0});
                        ++pos;
                        continue;
                    }
                    if (ch == u',') {
                        outTokens->append({TokenKind::Comma, startCol, QStringLiteral(","), {}, 0.0});
                        ++pos;
                        continue;
                    }
                    if (ch == u'#') {
                        ++pos;
                        const qsizetype hexStart = pos;
                        while (pos < n && isIdentContinue(m_source.at(pos))) {
                            ++pos;
                        }
                        const QStringView digits = m_source.sliced(hexStart, pos - hexStart);
                        QColor parsedColor;
                        if (!parseCssHexColor(digits, &parsedColor)) {
                            *errorColumn = startCol;
                            *errorMessage = QStringLiteral("Invalid hex color literal '#%1'").arg(digits.toString());
                            return false;
                        }
                        outTokens->append({
                            TokenKind::HexColor,
                            startCol,
                            m_source.sliced(startCol, pos - startCol).toString(),
                            parsedColor,
                            0.0,
                        });
                        continue;
                    }
                    if (ch == u'$' || ch == u'@') {
                        const TokenKind kind = ch == u'$' ? TokenKind::VarRef : TokenKind::TokenRef;
                        ++pos;
                        const qsizetype pathStart = pos;
                        if (pos >= n || !isIdentStart(m_source.at(pos))) {
                            *errorColumn = startCol;
                            *errorMessage = QStringLiteral("Expected identifier path after '%1'").arg(ch);
                            return false;
                        }
                        while (pos < n && isIdentContinue(m_source.at(pos))) {
                            ++pos;
                        }
                        while (pos < n && m_source.at(pos) == u'.') {
                            ++pos;
                            if (pos >= n || !isIdentContinue(m_source.at(pos))) {
                                *errorColumn = static_cast<int>(pos);
                                *errorMessage = QStringLiteral("Expected path segment after '.'");
                                return false;
                            }
                            while (pos < n && isIdentContinue(m_source.at(pos))) {
                                ++pos;
                            }
                        }
                        outTokens->append({
                            kind,
                            startCol,
                            m_source.sliced(pathStart, pos - pathStart).toString(),
                            {},
                            0.0,
                        });
                        continue;
                    }
                    if (ch == u'-' || isAsciiDigit(ch)) {
                        if (ch == u'-') {
                            ++pos;
                            if (pos >= n || !isAsciiDigit(m_source.at(pos))) {
                                *errorColumn = startCol;
                                *errorMessage = QStringLiteral("Expected digit after '-'");
                                return false;
                            }
                        }
                        while (pos < n && isAsciiDigit(m_source.at(pos))) {
                            ++pos;
                        }
                        if (pos < n && m_source.at(pos) == u'.') {
                            ++pos;
                            if (pos >= n || !isAsciiDigit(m_source.at(pos))) {
                                *errorColumn = static_cast<int>(pos);
                                *errorMessage = QStringLiteral("Expected fractional digit after '.'");
                                return false;
                            }
                            while (pos < n && isAsciiDigit(m_source.at(pos))) {
                                ++pos;
                            }
                        }
                        const QStringView numView = m_source.sliced(startCol, pos - startCol);
                        bool ok = false;
                        const double value = numView.toDouble(&ok);
                        if (!ok) {
                            *errorColumn = startCol;
                            *errorMessage = QStringLiteral("Invalid number literal '%1'").arg(numView.toString());
                            return false;
                        }
                        outTokens->append({
                            TokenKind::Number,
                            startCol,
                            numView.toString(),
                            {},
                            value,
                        });
                        continue;
                    }
                    if (isIdentStart(ch)) {
                        while (pos < n && isIdentContinue(m_source.at(pos))) {
                            ++pos;
                        }
                        outTokens->append({
                            TokenKind::Ident,
                            startCol,
                            m_source.sliced(startCol, pos - startCol).toString(),
                            {},
                            0.0,
                        });
                        continue;
                    }
                    *errorColumn = startCol;
                    *errorMessage = QStringLiteral("Unexpected character '%1'").arg(ch);
                    return false;
                }
                outTokens->append({TokenKind::EndOfInput, static_cast<int>(n), {}, {}, 0.0});
                return true;
            }

        private:
            QStringView m_source;
        };

        class Parser {
        public:
            explicit Parser(const QList<Token> &tokens)
                : m_tokens(tokens) {
            }

            DslParseResult parse() {
                DslParseResult result;
                if (peek().kind == TokenKind::EndOfInput) {
                    result.errorColumn = 0;
                    result.errorMessage = QStringLiteral("Empty expression");
                    return result;
                }
                auto root = parseExpr(&result);
                if (!result.errorMessage.isEmpty()) {
                    return result;
                }
                if (peek().kind != TokenKind::EndOfInput) {
                    result.errorColumn = peek().column;
                    result.errorMessage = QStringLiteral("Unexpected token '%1'").arg(peek().text);
                    return result;
                }
                result.root = std::move(root);
                return result;
            }

        private:
            const Token &peek() const {
                return m_tokens.at(m_index);
            }

            const Token &advance() {
                const Token &tok = m_tokens.at(m_index);
                if (m_index + 1 < m_tokens.size()) {
                    ++m_index;
                }
                return tok;
            }

            std::shared_ptr<DslNode> parseExpr(DslParseResult *result) {
                auto first = parseTerm(result);
                if (!first) {
                    return nullptr;
                }
                if (peek().kind != TokenKind::Pipe) {
                    return first;
                }
                PipeNode pipe;
                pipe.terms.append(first);
                const int pipeColumn = first->column;
                while (peek().kind == TokenKind::Pipe) {
                    advance();
                    auto next = parseTerm(result);
                    if (!next) {
                        return nullptr;
                    }
                    pipe.terms.append(std::move(next));
                }
                return std::make_shared<DslNode>(DslNode{std::move(pipe), pipeColumn});
            }

            std::shared_ptr<DslNode> parseTerm(DslParseResult *result) {
                const Token &tok = peek();
                switch (tok.kind) {
                    case TokenKind::HexColor: {
                        advance();
                        return std::make_shared<DslNode>(DslNode{HexColorNode{tok.colorValue, tok.text}, tok.column});
                    }
                    case TokenKind::VarRef: {
                        advance();
                        return std::make_shared<DslNode>(DslNode{VarRefNode{tok.text}, tok.column});
                    }
                    case TokenKind::TokenRef: {
                        advance();
                        return std::make_shared<DslNode>(DslNode{TokenRefNode{tok.text}, tok.column});
                    }
                    case TokenKind::Number: {
                        advance();
                        return std::make_shared<DslNode>(DslNode{NumberNode{tok.numberValue, tok.text}, tok.column});
                    }
                    case TokenKind::Ident: {
                        advance();
                        if (peek().kind != TokenKind::LParen) {
                            return std::make_shared<DslNode>(DslNode{IdentNode{tok.text}, tok.column});
                        }
                        advance();
                        CallNode call;
                        call.name = tok.text;
                        if (peek().kind != TokenKind::RParen) {
                            while (true) {
                                auto arg = parseExpr(result);
                                if (!arg) {
                                    return nullptr;
                                }
                                call.arguments.append(std::move(arg));
                                if (peek().kind == TokenKind::Comma) {
                                    advance();
                                    continue;
                                }
                                break;
                            }
                        }
                        if (peek().kind != TokenKind::RParen) {
                            result->errorColumn = peek().column;
                            result->errorMessage = QStringLiteral("Expected ')' after arguments to '%1'").arg(tok.text);
                            return nullptr;
                        }
                        advance();
                        return std::make_shared<DslNode>(DslNode{std::move(call), tok.column});
                    }
                    case TokenKind::LParen: {
                        advance();
                        auto inner = parseExpr(result);
                        if (!inner) {
                            return nullptr;
                        }
                        if (peek().kind != TokenKind::RParen) {
                            result->errorColumn = peek().column;
                            result->errorMessage = QStringLiteral("Expected ')' to close parenthesized expression");
                            return nullptr;
                        }
                        advance();
                        return inner;
                    }
                    case TokenKind::EndOfInput:
                    case TokenKind::Pipe:
                    case TokenKind::RParen:
                    case TokenKind::Comma: {
                        result->errorColumn = tok.column;
                        result->errorMessage = tok.kind == TokenKind::EndOfInput
                            ? QStringLiteral("Unexpected end of expression")
                            : QStringLiteral("Unexpected token '%1'").arg(tok.text);
                        return nullptr;
                    }
                }
                return nullptr;
            }

            const QList<Token> &m_tokens;
            qsizetype m_index = 0;
        };

        QString formatHexColor(const QColor &color) {
            if (color.alpha() == 255) {
                return QStringLiteral("#%1%2%3")
                    .arg(color.red(), 2, 16, QLatin1Char('0'))
                    .arg(color.green(), 2, 16, QLatin1Char('0'))
                    .arg(color.blue(), 2, 16, QLatin1Char('0'));
            }
            return QStringLiteral("#%1%2%3%4")
                .arg(color.red(), 2, 16, QLatin1Char('0'))
                .arg(color.green(), 2, 16, QLatin1Char('0'))
                .arg(color.blue(), 2, 16, QLatin1Char('0'))
                .arg(color.alpha(), 2, 16, QLatin1Char('0'));
        }

        QString formatNode(const DslNode &node, bool wrapPipe) {
            return std::visit([wrapPipe](const auto &n) -> QString {
                using T = std::decay_t<decltype(n)>;
                if constexpr (std::is_same_v<T, HexColorNode>) {
                    return formatHexColor(n.color);
                } else if constexpr (std::is_same_v<T, NumberNode>) {
                    return QString::number(n.value, 'g', 15);
                } else if constexpr (std::is_same_v<T, IdentNode>) {
                    return n.name;
                } else if constexpr (std::is_same_v<T, VarRefNode>) {
                    return QStringLiteral("$") + n.name;
                } else if constexpr (std::is_same_v<T, TokenRefNode>) {
                    return QStringLiteral("@") + n.name;
                } else if constexpr (std::is_same_v<T, CallNode>) {
                    QStringList args;
                    args.reserve(n.arguments.size());
                    for (const auto &arg : n.arguments) {
                        args.append(formatNode(*arg, false));
                    }
                    return QStringLiteral("%1(%2)").arg(n.name, args.join(QStringLiteral(", ")));
                } else if constexpr (std::is_same_v<T, PipeNode>) {
                    QStringList parts;
                    parts.reserve(n.terms.size());
                    for (const auto &term : n.terms) {
                        parts.append(formatNode(*term, true));
                    }
                    const QString joined = parts.join(QStringLiteral(" | "));
                    return wrapPipe ? QStringLiteral("(%1)").arg(joined) : joined;
                }
            }, node.value);
        }

    }

    DslParseResult parseDsl(QStringView source) {
        QList<Token> tokens;
        DslParseResult result;
        Lexer lexer(source);
        if (!lexer.tokenize(&tokens, &result.errorColumn, &result.errorMessage)) {
            return result;
        }
        Parser parser(tokens);
        return parser.parse();
    }

    QString formatDsl(const DslNode &node) {
        return formatNode(node, false);
    }

}
