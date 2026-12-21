// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_BATCHPROCESS_SCRIPTEDITORSETTINGS_H
#define DIFFSCOPE_BATCHPROCESS_SCRIPTEDITORSETTINGS_H

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <qqmlintegration.h>

class QJSEngine;
class QQmlEngine;

namespace BatchProcess {
    class Storage;
}

namespace BatchProcess::Internal {

    class BatchProcessPlugin;
    class StorageModuleExtension;

    class ScriptEditorSettings : public QObject {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        Q_PROPERTY(QStringList fontFamilies READ fontFamilies CONSTANT)
        Q_PROPERTY(QVariantMap defaultTheme READ defaultTheme CONSTANT)
        Q_PROPERTY(QVariantMap theme READ theme NOTIFY themeChanged)

    public:
        ~ScriptEditorSettings() override;

        static ScriptEditorSettings *create(QQmlEngine *, QJSEngine *);

        QStringList fontFamilies() const;
        QVariantMap defaultTheme() const;
        QVariantMap theme() const;

        Q_INVOKABLE QString save(const QVariantMap &theme);

    Q_SIGNALS:
        void themeChanged();

    private:
        friend class BatchProcessPlugin;
        explicit ScriptEditorSettings(StorageModuleExtension *storageModule, QObject *parent = nullptr);

        QVariantMap normalizedTheme(const QVariantMap &theme) const;

        Storage *m_storage;
        QVariantMap m_defaultTheme;
        QVariantMap m_theme;
    };

}

#endif // DIFFSCOPE_BATCHPROCESS_SCRIPTEDITORSETTINGS_H
