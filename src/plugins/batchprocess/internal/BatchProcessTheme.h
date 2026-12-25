// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_BATCHPROCESSTHEME_H
#define DIFFSCOPE_BATCHPROCESS_BATCHPROCESSTHEME_H

#include <QColor>
#include <QObject>

namespace BatchProcess::Internal {

    class BatchProcessPlugin;

    class BatchProcessTheme : public QObject {
        Q_OBJECT
    public:
        static BatchProcessTheme *instance();

        QColor warningRowColor() const { return m_warningRowColor; }
        void setWarningRowColor(const QColor &color);

        QColor errorRowColor() const { return m_errorRowColor; }
        void setErrorRowColor(const QColor &color);

    Q_SIGNALS:
        void warningRowColorChanged();
        void errorRowColorChanged();

    private:
        explicit BatchProcessTheme(QObject *parent = nullptr);
        ~BatchProcessTheme() override;

        friend class BatchProcessPlugin;

        QColor m_warningRowColor{QColor::fromRgba(0x40cb8743)};
        QColor m_errorRowColor{QColor::fromRgba(0x40cc4455)};
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_BATCHPROCESSTHEME_H
