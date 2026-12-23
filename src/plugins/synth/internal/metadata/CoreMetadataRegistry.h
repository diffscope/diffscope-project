// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_SYNTH_INTERNAL_COREMETADATAREGISTRY_H
#define DIFFSCOPE_SYNTH_INTERNAL_COREMETADATAREGISTRY_H

#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include <synth/ServiceTypes.h>

class QQmlComponent;

namespace Synth::Internal {

    class CoreMetadataRegistry : public QObject {
        Q_OBJECT

    public:
        explicit CoreMetadataRegistry(QObject *parent = nullptr);
        ~CoreMetadataRegistry() override;

        bool managesArchitecture(const QString &architectureId) const;
        QVariantMap managedSingerIds() const;
        QMap<QString, QStringList> managedSingerMap() const;

        void reconcile(const QList<ServiceInstanceConfiguration> &serviceOrder,
                       const QList<ServiceInstanceDetails> &details);
        void clear();

    Q_SIGNALS:
        void managedArchitecturesChanged();
        void managedSingersChanged();

    private:
        QQmlComponent *controlPanelComponent(const QString &architectureId);

        // Registry ownership is retained for safe cleanup even while an architecture is not
        // currently offered by a synthesis service. Management is the narrower set that the
        // project scheduler is allowed to handle.
        QSet<QString> m_ownedArchitectures;
        QSet<QString> m_managedArchitectures;
        QHash<QString, QSet<QString>> m_ownedSingers;
        QHash<QString, QObject *> m_controlPanelProviders;
        bool m_registryMutation{};
    };

}

#endif // DIFFSCOPE_SYNTH_INTERNAL_COREMETADATAREGISTRY_H
