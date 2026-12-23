// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "CoreMetadataRegistry.h"

#include <algorithm>
#include <utility>

#include <QJsonArray>
#include <QLoggingCategory>
#include <QMap>
#include <QQmlComponent>
#include <QScopedValueRollback>

#include <CoreApi/runtimeinterface.h>

#include <coreplugin/CoreInterface.h>
#include <singercatalog/ArchitectureInfo.h>
#include <singercatalog/SingerInfo.h>
#include <singercatalog/SingerRegistry.h>

#include <synth/internal/ParameterRuntimeRegistry.h>

namespace Synth::Internal {

    Q_STATIC_LOGGING_CATEGORY(lcCoreMetadataRegistry, "diffscope.synth.coremetadataregistry")

    namespace {

        struct DesiredArchitecture {
            QString name;
            QJsonArray parameters;
        };

        struct DesiredMetadata {
            QMap<QString, DesiredArchitecture> architectures;
            QMap<QString, QMap<QString, SingerMetadata>> singers;
        };

        DesiredMetadata mergeMetadata(const QList<ServiceInstanceConfiguration> &serviceOrder,
                                      const QList<ServiceInstanceDetails> &details) {
            QHash<QUuid, ServiceInstanceDetails> detailsById;
            for (const auto &item : details)
                detailsById.insert(item.configuration().id(), item);

            DesiredMetadata result;
            for (const auto &service : serviceOrder) {
                if (!service.isEnabled())
                    continue;
                const auto detailsIt = detailsById.constFind(service.id());
                if (detailsIt == detailsById.cend())
                    continue;
                const auto metadata = detailsIt->metadata();
                for (const auto &architecture : metadata.architectures()) {
                    auto it = result.architectures.find(architecture.id());
                    if (it == result.architectures.end()) {
                        DesiredArchitecture desired;
                        desired.name = architecture.name();
                        it = result.architectures.insert(architecture.id(), desired);
                    }
                    const auto parameters = architecture.parameters();
                    for (const auto &parameter : parameters) {
                        const auto id = parameter.toObject().value(QStringLiteral("id")).toString();
                        const auto &existing = it->parameters;
                        const auto duplicate = std::any_of(existing.cbegin(), existing.cend(), [&id](const QJsonValue &item) {
                            return item.toObject().value(QStringLiteral("id")).toString() == id;
                        });
                        if (!duplicate)
                            it->parameters.append(parameter);
                    }
                }
                for (const auto &singer : metadata.singers()) {
                    if (!result.architectures.contains(singer.architectureId()))
                        continue;
                    auto &architectureSingers = result.singers[singer.architectureId()];
                    if (!architectureSingers.contains(singer.id()))
                        architectureSingers.insert(singer.id(), singer);
                }
            }
            return result;
        }

        SingerCatalog::ArchitectureInfo architectureInfo(const DesiredArchitecture &desired) {
            SingerCatalog::ArchitectureInfo info;
            info.setName(desired.name);
            SingerCatalog::ArchitectureInfo::ParameterList parameters;
            for (const auto &parameter : desired.parameters) {
                const auto id = parameter.toObject().value(QStringLiteral("id")).toString();
                if (id == QStringLiteral("pitch"))
                    continue;
                Api::V1::ParameterDefinition definition;
                SingerCatalog::ParameterInfo parameterInfo;
                QString errorMessage;
                if (!Api::V1::ParameterDefinition::fromJson(parameter, definition, &errorMessage)
                    || !ParameterRuntimeRegistry::instance().parameterInfo(definition, &parameterInfo, &errorMessage)) {
                    qCWarning(lcCoreMetadataRegistry) << "Could not create runtime metadata for parameter" << id << errorMessage;
                    continue;
                }
                parameters.append(parameterInfo);
            }
            info.setParameters(parameters);
            return info;
        }

        SingerCatalog::SingerInfo singerInfo(const SingerMetadata &source) {
            SingerCatalog::SingerInfo info;
            info.setName(source.name());
            info.setAvatarUrl(source.avatarUrl());
            info.setBackgroundUrl(source.backgroundUrl());
            info.setDefaultLanguage(source.defaultLanguage());
            SingerCatalog::SingerInfo::LanguageMap languages;
            const auto sourceLanguages = source.languages();
            for (auto it = sourceLanguages.cbegin(); it != sourceLanguages.cend(); ++it) {
                SingerCatalog::SingerLanguageInfo language;
                language.name = it->name;
                language.defaultLyric = it->defaultLyric;
                languages.insert(it.key(), language);
            }
            info.setLanguages(languages);
            auto supportedParameters = source.supportedParameters();
            supportedParameters.removeAll(QStringLiteral("pitch"));
            info.setSupportedParameters(supportedParameters);
            info.setMixGroup(source.mixGroup());
            info.setDefaultExtra(source.defaultExtra());
            info.setUserData(source.architectureSpecificInfo());
            return info;
        }

    }

    CoreMetadataRegistry::CoreMetadataRegistry(QObject *parent)
        : QObject(parent) {
        auto registry = Core::CoreInterface::singerRegistry();
        if (!registry)
            return;
        connect(registry, &SingerCatalog::SingerRegistry::architectureRemoved, this,
                [this](const QString &architectureId) {
            if (m_registryMutation)
                return;
            m_ownedArchitectures.remove(architectureId);
            m_ownedSingers.remove(architectureId);
            const bool changed = m_managedArchitectures.remove(architectureId);
            Q_EMIT managedSingersChanged();
            if (changed)
                Q_EMIT managedArchitecturesChanged();
        });
        connect(registry, &SingerCatalog::SingerRegistry::architectureUpdated, this,
                [this](const QString &architectureId) {
            if (m_registryMutation)
                return;
            // Ownership is deliberately conservative: an entry changed by another component
            // must never subsequently be overwritten or removed by synth.
            m_ownedArchitectures.remove(architectureId);
            m_ownedSingers.remove(architectureId);
            const bool changed = m_managedArchitectures.remove(architectureId);
            Q_EMIT managedSingersChanged();
            if (changed)
                Q_EMIT managedArchitecturesChanged();
        });
        connect(registry, &SingerCatalog::SingerRegistry::singerRemoved, this,
                [this](const QString &architectureId, const QString &singerId) {
            if (m_registryMutation)
                return;
            auto it = m_ownedSingers.find(architectureId);
            if (it == m_ownedSingers.end())
                return;
            if (it->remove(singerId)) {
                if (it->isEmpty())
                    m_ownedSingers.erase(it);
                Q_EMIT managedSingersChanged();
            }
        });
        connect(registry, &SingerCatalog::SingerRegistry::singerUpdated, this,
                [this](const QString &architectureId, const QString &singerId) {
            if (m_registryMutation)
                return;
            auto it = m_ownedSingers.find(architectureId);
            if (it == m_ownedSingers.end())
                return;
            if (it->remove(singerId)) {
                if (it->isEmpty())
                    m_ownedSingers.erase(it);
                Q_EMIT managedSingersChanged();
            }
        });
    }

    CoreMetadataRegistry::~CoreMetadataRegistry() = default;

    bool CoreMetadataRegistry::managesArchitecture(const QString &architectureId) const {
        return m_managedArchitectures.contains(architectureId);
    }

    QVariantMap CoreMetadataRegistry::managedSingerIds() const {
        QVariantMap result;
        for (const auto &id : m_managedArchitectures)
            result.insert(id, m_ownedSingers.value(id).values());
        return result;
    }

    QMap<QString, QStringList> CoreMetadataRegistry::managedSingerMap() const {
        QMap<QString, QStringList> result;
        for (const auto &id : m_managedArchitectures) {
            auto singers = m_ownedSingers.value(id).values();
            singers.sort();
            result.insert(id, std::move(singers));
        }
        return result;
    }

    QQmlComponent *CoreMetadataRegistry::controlPanelComponent(const QString &architectureId) {
        auto provider = m_controlPanelProviders.value(architectureId);
        if (!provider) {
            QQmlComponent component(Core::RuntimeInterface::qmlEngine(), QStringLiteral("DiffScope.Synth"), QStringLiteral("SingerControlPanelProvider"));
            if (component.isError())
                qFatal() << component.errorString();
            provider = component.createWithInitialProperties({{QStringLiteral("architectureId"), architectureId}});
            if (!provider)
                qFatal() << component.errorString();
            provider->setParent(this);
            m_controlPanelProviders.insert(architectureId, provider);
        }
        return provider->property("controlPanelComponent").value<QQmlComponent *>();
    }

    void CoreMetadataRegistry::reconcile(
        const QList<ServiceInstanceConfiguration> &serviceOrder,
        const QList<ServiceInstanceDetails> &details) {
        auto registry = Core::CoreInterface::singerRegistry();
        if (!registry) {
            const bool managementChanged = !m_managedArchitectures.isEmpty();
            m_ownedArchitectures.clear();
            m_managedArchitectures.clear();
            m_ownedSingers.clear();
            Q_EMIT managedSingersChanged();
            if (managementChanged)
                Q_EMIT managedArchitecturesChanged();
            return;
        }
        const auto previousManagedArchitectures = m_managedArchitectures;
        m_managedArchitectures.clear();
        const auto mutateRegistry = [this](auto &&operation) {
            QScopedValueRollback guard(m_registryMutation, true);
            return operation();
        };

        const auto desired = mergeMetadata(serviceOrder, details);
        // Remove singers first. SingerRegistry::removeArchitecture removes all singers, including
        // entries another plugin may have attached to an architecture originally owned by synth.
        for (auto architectureIt = m_ownedSingers.begin(); architectureIt != m_ownedSingers.end();) {
            const auto desiredSingers = desired.singers.value(architectureIt.key());
            auto &owned = architectureIt.value();
            for (auto singerIt = owned.begin(); singerIt != owned.end();) {
                if (!desired.architectures.contains(architectureIt.key()) ||
                    !desiredSingers.contains(*singerIt)) {
                    mutateRegistry([&] {
                        return registry->removeSinger(architectureIt.key(), *singerIt);
                    });
                    singerIt = owned.erase(singerIt);
                } else {
                    ++singerIt;
                }
            }
            if (owned.isEmpty())
                architectureIt = m_ownedSingers.erase(architectureIt);
            else
                ++architectureIt;
        }

        QSet<QString> blockedArchitectures;
        for (auto it = desired.architectures.cbegin(); it != desired.architectures.cend(); ++it) {
            const auto id = it.key();
            auto info = architectureInfo(it.value());
            info.setControlPanelComponent(controlPanelComponent(id));
            if (m_ownedArchitectures.contains(id)) {
                if (!registry->containsArchitecture(id)) {
                    m_ownedArchitectures.remove(id);
                    m_ownedSingers.remove(id);
                } else {
                    if (mutateRegistry([&] { return registry->updateArchitecture(id, info); })) {
                        m_managedArchitectures.insert(id);
                        continue;
                    }
                    m_ownedArchitectures.remove(id);
                    m_ownedSingers.remove(id);
                }
            }
            if (registry->containsArchitecture(id)) {
                qCWarning(lcCoreMetadataRegistry)
                    << "Architecture id is already owned by another plugin; skipping" << id;
                blockedArchitectures.insert(id);
                continue;
            }
            if (mutateRegistry([&] { return registry->registerArchitecture(id, info); })) {
                m_ownedArchitectures.insert(id);
                m_managedArchitectures.insert(id);
            }
        }

        for (auto architectureIt = desired.singers.cbegin();
             architectureIt != desired.singers.cend(); ++architectureIt) {
            const auto &architectureId = architectureIt.key();
            if (blockedArchitectures.contains(architectureId) ||
                !m_ownedArchitectures.contains(architectureId)) {
                continue;
            }
            for (auto singerIt = architectureIt->cbegin(); singerIt != architectureIt->cend(); ++singerIt) {
                const auto &singerId = singerIt.key();
                auto info = singerInfo(singerIt.value());
                if (m_ownedSingers.value(architectureId).contains(singerId)) {
                    if (registry->containsSinger(architectureId, singerId))
                        mutateRegistry([&] {
                            return registry->updateSinger(architectureId, singerId, info);
                        });
                    else
                        m_ownedSingers[architectureId].remove(singerId);
                }
                if (!m_ownedSingers.value(architectureId).contains(singerId)) {
                    if (registry->containsSinger(architectureId, singerId)) {
                        qCWarning(lcCoreMetadataRegistry)
                            << "Singer id is already owned by another plugin; skipping"
                            << architectureId << singerId;
                        continue;
                    }
                    if (mutateRegistry([&] {
                            return registry->registerSinger(architectureId, singerId, info);
                        }))
                        m_ownedSingers[architectureId].insert(singerId);
                }
            }
        }

        for (auto it = m_ownedArchitectures.begin(); it != m_ownedArchitectures.end();) {
            if (desired.architectures.contains(*it)) {
                ++it;
                continue;
            }
            const auto id = *it;
            if (!registry->containsArchitecture(id)) {
                m_ownedSingers.remove(id);
                it = m_ownedArchitectures.erase(it);
                continue;
            }
            if (registry->singerIds(id).isEmpty() &&
                mutateRegistry([&] { return registry->removeArchitecture(id); })) {
                m_ownedSingers.remove(id);
                it = m_ownedArchitectures.erase(it);
            } else {
                auto neutralInfo = registry->architectureInfo(id);
                neutralInfo.setParameters(SingerCatalog::ArchitectureInfo::ParameterList{});
                neutralInfo.setControlPanelComponent(nullptr);
                mutateRegistry([&] { return registry->updateArchitecture(id, neutralInfo); });
                qCWarning(lcCoreMetadataRegistry)
                    << "Keeping an unused synth architecture because it contains foreign singers" << id;
                ++it;
            }
        }

        qsizetype singerCount{};
        for (const auto &singers : std::as_const(m_ownedSingers))
            singerCount += singers.size();
        qCInfo(lcCoreMetadataRegistry)
            << "Reconciled synthesis metadata with Core"
            << "registeredArchitectures=" << m_ownedArchitectures.size()
            << "managedArchitectures=" << m_managedArchitectures.size()
            << "singers=" << singerCount
            << "blockedArchitectures=" << blockedArchitectures.size();
        Q_EMIT managedSingersChanged();
        if (m_managedArchitectures != previousManagedArchitectures)
            Q_EMIT managedArchitecturesChanged();
    }

    void CoreMetadataRegistry::clear() {
        const bool hadManagedArchitectures = !m_managedArchitectures.isEmpty();
        auto registry = Core::CoreInterface::singerRegistry();
        if (!registry) {
            m_ownedSingers.clear();
            m_ownedArchitectures.clear();
            m_managedArchitectures.clear();
            Q_EMIT managedSingersChanged();
            if (hadManagedArchitectures)
                Q_EMIT managedArchitecturesChanged();
            return;
        }
        const auto mutateRegistry = [this](auto &&operation) {
            QScopedValueRollback guard(m_registryMutation, true);
            return operation();
        };
        for (auto architectureIt = m_ownedSingers.begin(); architectureIt != m_ownedSingers.end();
             ++architectureIt) {
            for (const auto &singerId : std::as_const(architectureIt.value()))
                mutateRegistry([&] {
                    return registry->removeSinger(architectureIt.key(), singerId);
                });
        }
        m_ownedSingers.clear();
        for (const auto &architectureId : std::as_const(m_ownedArchitectures)) {
            if (!registry->containsArchitecture(architectureId))
                continue;
            if (registry->singerIds(architectureId).isEmpty())
                mutateRegistry([&] { return registry->removeArchitecture(architectureId); });
            else {
                auto neutralInfo = registry->architectureInfo(architectureId);
                neutralInfo.setParameters(SingerCatalog::ArchitectureInfo::ParameterList{});
                neutralInfo.setControlPanelComponent(nullptr);
                mutateRegistry([&] {
                    return registry->updateArchitecture(architectureId, neutralInfo);
                });
                qCWarning(lcCoreMetadataRegistry)
                    << "Could not remove synth architecture containing foreign singers"
                    << architectureId;
            }
        }
        m_ownedArchitectures.clear();
        m_managedArchitectures.clear();
        qDeleteAll(m_controlPanelProviders);
        m_controlPanelProviders.clear();
        Q_EMIT managedSingersChanged();
        if (hadManagedArchitectures)
            Q_EMIT managedArchitecturesChanged();
    }

}
