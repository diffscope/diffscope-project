// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "BatchProcessTheme.h"

namespace BatchProcess::Internal {

    static BatchProcessTheme *m_instance = nullptr;

    BatchProcessTheme::BatchProcessTheme(QObject *parent)
        : QObject(parent) {
        Q_ASSERT(!m_instance);
        m_instance = this;
    }

    BatchProcessTheme::~BatchProcessTheme() {
        m_instance = nullptr;
    }

    BatchProcessTheme *BatchProcessTheme::instance() {
        return m_instance;
    }

    void BatchProcessTheme::setWarningRowColor(const QColor &color) {
        if (m_warningRowColor == color) {
            return;
        }
        m_warningRowColor = color;
        Q_EMIT warningRowColorChanged();
    }

    void BatchProcessTheme::setErrorRowColor(const QColor &color) {
        if (m_errorRowColor == color) {
            return;
        }
        m_errorRowColor = color;
        Q_EMIT errorRowColorChanged();
    }

}
