// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_COLORSCHEME_COLORSCHEMEDSL_P_H
#define DIFFSCOPE_COLORSCHEME_COLORSCHEMEDSL_P_H

#include <memory>
#include <variant>

#include <QColor>
#include <QList>
#include <QString>
#include <QStringView>

namespace ColorScheme {

    struct DslNode;

    struct HexColorNode {
        QColor color;
        QString rawText;
    };

    struct NumberNode {
        double value = 0.0;
        QString rawText;
    };

    struct IdentNode {
        QString name;
    };

    struct VarRefNode {
        QString name;
    };

    struct TokenRefNode {
        QString name;
    };

    struct CallNode {
        QString name;
        QList<std::shared_ptr<DslNode>> arguments;
    };

    struct PipeNode {
        QList<std::shared_ptr<DslNode>> terms;
    };

    struct DslNode {
        using Variant = std::variant<
            HexColorNode,
            NumberNode,
            IdentNode,
            VarRefNode,
            TokenRefNode,
            CallNode,
            PipeNode>;

        Variant value;
        int column = 0;
    };

    struct DslParseResult {
        std::shared_ptr<DslNode> root;
        int errorColumn = -1;
        QString errorMessage;

        bool ok() const {
            return root != nullptr && errorMessage.isEmpty();
        }
    };

    DslParseResult parseDsl(QStringView source);
    QString formatDsl(const DslNode &node);

}

#endif // DIFFSCOPE_COLORSCHEME_COLORSCHEMEDSL_P_H
