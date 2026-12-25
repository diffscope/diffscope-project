// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BatchProcessColorSchemeProvider.h"

#include <batchprocess/internal/BatchProcessTheme.h>

namespace BatchProcess::Internal {

    BatchProcessColorSchemeProvider::BatchProcessColorSchemeProvider(QObject *parent)
        : ColorScheme::IColorSchemeProvider(parent) {
    }

    BatchProcessColorSchemeProvider::~BatchProcessColorSchemeProvider() = default;

    QString BatchProcessColorSchemeProvider::providerId() const {
        return QStringLiteral("org.diffscope.batchprocess");
    }

    QList<ColorScheme::ColorSchemeEntry> BatchProcessColorSchemeProvider::entries() const {
        using Entry = ColorScheme::ColorSchemeEntry;
        const QString cat = QStringLiteral("batchProcess");
        return {
            Entry::color(
                QStringLiteral("batchProcess.console.warningRow"),
                QStringLiteral("@ui.warning | alpha(0.25)"),
                QColor::fromRgba(0x40cb8743),
                cat),
            Entry::color(
                QStringLiteral("batchProcess.console.errorRow"),
                QStringLiteral("@ui.error | alpha(0.25)"),
                QColor::fromRgba(0x40cc4455),
                cat),
        };
    }

    void BatchProcessColorSchemeProvider::apply(const ColorScheme::ColorSchemeSnapshot &snapshot) {
        auto *theme = BatchProcessTheme::instance();
        theme->setWarningRowColor(snapshot.color(QStringLiteral("batchProcess.console.warningRow")));
        theme->setErrorRowColor(snapshot.color(QStringLiteral("batchProcess.console.errorRow")));
    }

}
