// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "CoreModuleExtension.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <QColor>
#include <QCoreApplication>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMetaProperty>
#include <QPointF>
#include <QPointer>
#include <QQuickWindow>
#include <QSet>
#include <QVariant>
#include <QWindow>

#include <CoreApi/filelocker.h>
#include <CoreApi/windowsystem.h>

#include <opendspx/model.h>

#include <SVSCraftCore/MusicTime.h>
#include <SVSCraftCore/MusicTimeSignature.h>
#include <SVSCraftCore/MusicTimeline.h>

#include <dspxmodelORM/FreeValueDataArray.h>
#include <dspxmodelORM/Handle.h>
#include <dspxmodelORM/Note.h>
#include <dspxmodelSelectionModel/ClipSelectionModel.h>
#include <dspxmodelSelectionModel/FreeParameterSelectionModel.h>
#include <dspxmodelSelectionModel/SelectionModel.h>

#include <dspxproject/ClipboardEditScenario.h>
#include <coreplugin/CoreInterface.h>
#include <dspxproject/Clipboard.h>
#include <dspxproject/Document.h>
#include <dspxproject/DocumentProblemManager.h>
#include <dspxproject/EditItemsScenario.h>
#include <coreplugin/HomeWindowInterface.h>
#include <dspxproject/ProjectDocumentContext.h>
#include <dspxproject/ProjectLifecycleScenario.h>
#include <dspxproject/ProjectTimeline.h>
#include <coreplugin/ProjectWindowInterface.h>
#include <coreplugin/TrackColorSchema.h>
#include <singercatalog/ArchitectureInfo.h>
#include <singercatalog/DefaultLyricManager.h>
#include <singercatalog/SingerRegistry.h>

#include <batchprocess/BatchProcessInterface.h>
#include <batchprocess/DocumentInterface.h>
#include <batchprocess/FileSystemAccessInterface.h>
#include <batchprocess/ScriptExecutionContext.h>
#include <batchprocess/ShellInterface.h>
#include <batchprocess/Storage.h>
#include <batchprocess/StorageInterface.h>
#include <batchprocess/internal/CoreModelOperations.h>
#include <batchprocess/internal/JavaScriptEngineHelper.h>
#include <batchprocess/private/DocumentInterface_p.h>

#include <transactional/TransactionController.h>

namespace BatchProcess::Internal {
    Q_STATIC_LOGGING_CATEGORY(lcCoreModule, "diffscope.batchprocess.coremodule")

    namespace {

        QString problemSeverityName(DspxProject::DocumentProblemSeverity severity) {
            switch (severity) {
                case DspxProject::DocumentProblemSeverity::Error:
                    return QStringLiteral("error");
                case DspxProject::DocumentProblemSeverity::Warning:
                    return QStringLiteral("warning");
                case DspxProject::DocumentProblemSeverity::Notice:
                    return QStringLiteral("notice");
            }
            return QStringLiteral("error");
        }

        template <typename Id>
        Id parseProblemId(const QJSValue &value) {
            if (!value.isString()) {
                return Id::Invalid;
            }
            bool ok = false;
            const auto id = value.toString().toULongLong(&ok);
            return ok && id != 0 ? static_cast<Id>(id) : Id::Invalid;
        }

        bool parseProblemFilter(const QJSValue &value, DspxProject::DocumentProblemFilter *filter, QString *errorMessage) {
            *filter = DspxProject::DocumentProblemFilter{};
            if (value.isUndefined() || value.isNull()) {
                return true;
            }
            if (!value.isObject()) {
                *errorMessage = QStringLiteral("The problem query options must be an object.");
                return false;
            }
            const auto scope = value.property(QStringLiteral("scope"));
            if (!scope.isUndefined()) {
                if (!scope.isString()) {
                    *errorMessage = QStringLiteral("The problem query scope must be a string.");
                    return false;
                }
                const auto scopeName = scope.toString();
                if (scopeName == QStringLiteral("direct")) {
                    filter->scope = DspxProject::DocumentProblemScope::Direct;
                } else if (scopeName == QStringLiteral("includeDescendants")) {
                    filter->scope = DspxProject::DocumentProblemScope::IncludeDescendants;
                } else {
                    *errorMessage = QStringLiteral("The problem query scope is not supported.");
                    return false;
                }
            }
            const auto severities = value.property(QStringLiteral("severities"));
            if (!severities.isUndefined()) {
                if (!severities.isArray()) {
                    *errorMessage = QStringLiteral("The problem query severities must be an array.");
                    return false;
                }
                filter->severities = DspxProject::DocumentProblemSeverities{};
                const auto count = severities.property(QStringLiteral("length")).toUInt();
                for (uint i = 0; i < count; ++i) {
                    const auto entry = severities.property(i);
                    if (!entry.isString()) {
                        *errorMessage = QStringLiteral("The problem query severity must be a string.");
                        return false;
                    }
                    const auto severity = entry.toString();
                    if (severity == QStringLiteral("error")) {
                        filter->severities |= DspxProject::DocumentProblemSeverity::Error;
                    } else if (severity == QStringLiteral("warning")) {
                        filter->severities |= DspxProject::DocumentProblemSeverity::Warning;
                    } else if (severity == QStringLiteral("notice")) {
                        filter->severities |= DspxProject::DocumentProblemSeverity::Notice;
                    } else {
                        *errorMessage = QStringLiteral("The problem query severity is not supported.");
                        return false;
                    }
                }
            }
            const auto types = value.property(QStringLiteral("types"));
            if (!types.isUndefined()) {
                if (!types.isArray()) {
                    *errorMessage = QStringLiteral("The problem query types must be an array.");
                    return false;
                }
                filter->types.clear();
                const auto count = types.property(QStringLiteral("length")).toUInt();
                for (uint i = 0; i < count; ++i) {
                    const auto entry = types.property(i);
                    if (!entry.isString()) {
                        *errorMessage = QStringLiteral("The problem query type must be a string.");
                        return false;
                    }
                    filter->types.append(entry.toString());
                }
            }
            return true;
        }

    }

    class CoreModuleBridge : public QObject {
        Q_OBJECT
    public:
        CoreModuleBridge(DocumentInterface *documents, ScriptExecutionContext *context, QJSEngine *engine)
            : QObject(engine), m_documents(documents), m_context(context), m_engine(engine) {}
        ~CoreModuleBridge() override { finish(); }

        Q_INVOKABLE QString kind(QObject *object) const;
        Q_INVOKABLE QString generation(QObject *object) const;
        Q_INVOKABLE bool valid(QObject *object, const QString &generation) const;
        Q_INVOKABLE bool sameDocument(QObject *left, QObject *right) const { return document(left) && document(left) == document(right); }
        Q_INVOKABLE QString identity(QObject *object) const { auto *entity = qobject_cast<dspx::EntityObject *>(object); return entity ? QString::number(entity->handle().d) : QString(); }
        Q_INVOKABLE QJSValue model(QObject *object) { return guarded(object, QStringLiteral("model"), false, [&] { return success(raw(document(object)->model())); }); }
        Q_INVOKABLE QJSValue read(QObject *object, const QString &property);
        Q_INVOKABLE QJSValue write(QObject *object, const QString &property, const QJSValue &value);
        Q_INVOKABLE QJSValue items(QObject *container);
        Q_INVOKABLE QJSValue effectiveItems(QObject *container, int position, int length);
        Q_INVOKABLE QJSValue findEntity(QObject *object, const QString &handle);
        Q_INVOKABLE QJSValue allocate(QObject *container, const QString &kind, bool original);
        Q_INVOKABLE QJSValue attach(QObject *container, QObject *entity, int index, const QString &key);
        Q_INVOKABLE QJSValue transfer(QObject *container, QObject *entity, int index, const QString &key);
        Q_INVOKABLE QJSValue rotate(QObject *container, int leftIndex, int middleIndex, int rightIndex);
        Q_INVOKABLE QJSValue deleteEntity(QObject *entity);
        Q_INVOKABLE QJSValue replace(QObject *object, const QJSValue &data, bool initializing);
        Q_INVOKABLE QJSValue snapshot(QObject *object);
        Q_INVOKABLE QJSValue slice(QObject *object, int index, int length);
        Q_INVOKABLE QJSValue splice(QObject *array, int index, int count, const QJSValue &values);
        Q_INVOKABLE QJSValue begin(QObject *object);
        Q_INVOKABLE QJSValue transaction(const QString &token, const QString &operation, const QString &name);
        Q_INVOKABLE QJSValue moveNotes(const QString &token, const QJSValue &values, const QString &pitchFollow);
        Q_INVOKABLE QJSValue acquireReadLock(QObject *object, bool required);
        Q_INVOKABLE bool isReadLockActive(const QString &token) const;
        Q_INVOKABLE bool releaseReadLock(const QString &token);
        Q_INVOKABLE QJSValue complete(QObject *object);
        Q_INVOKABLE QJSValue command(QObject *object, const QString &operation, const QJSValue &arguments);
        Q_INVOKABLE QJSValue service(const QString &operation, const QJSValue &arguments);
        void start(const QJSValue &wrap);
        void finish(DspxProject::Document *only = nullptr);
        bool ownsWriteTransaction(ScriptExecutionContext *context, DspxProject::Document *document) { return context == m_context && context->isExecuting() && edit(document); }

    private:
        struct Edit {
            QPointer<DspxProject::Document> document;
            Core::TransactionController::TransactionId id{Core::TransactionController::TransactionId::Invalid};
            QString token;
            QHash<quint64, QPointer<dspx::EntityObject>> existingDetached;
        };
        struct ReadLock {
            QPointer<Core::TransactionController> controller;
            Core::TransactionController::ReadLockId id{Core::TransactionController::ReadLockId::Invalid};
        };
        QJSValue success(const QJSValue &value = QJSValue()) const;
        QJSValue record() const;
        QJSValue array(uint size) const;
        QJSValue failure(const QString &code, const QString &operation, const QString &message = {}) const;
        QJSValue raw(QObject *object);
        QJSValue values(const QList<QObject *> &objects);
        DspxProject::Document *document(QObject *object) const;
        Edit *edit(QObject *object);
        bool cleanup(Edit &edit);
        void watch(DspxProject::Document *document);
        bool orphaned(const Edit &edit) const;
        void cleanScope(DspxProject::Document *document);
        void registerProject(Core::ProjectWindowInterface *project);
        QJSValue guarded(QObject *object, const QString &operation, bool mutation, const std::function<QJSValue()> &callback);
        QJSValue propertyValue(const QVariant &value);
        QJSValue registry(const QString &operation, const QJSValue &arguments);
        QJSValue parameter(const SingerCatalog::ParameterInfo &info, const QString &id, bool transform);
        QJSValue projectCommand(Core::ProjectWindowInterface *project, const QString &operation, const QJSValue &arguments);
        QJSValue problemCommand(DspxProject::Document *document, const QString &operation, const QJSValue &arguments);
        QJSValue problemValue(const DspxProject::DocumentProblem &problem);
        QJSValue problemValues(const QList<DspxProject::DocumentProblem> &problems);
        QJSValue editCommand(DspxProject::Document *document, const QString &operation, const QJSValue &args);
        QPointer<DocumentInterface> m_documents;
        QPointer<ScriptExecutionContext> m_context;
        QJSEngine *m_engine;
        QHash<dspx::Model *, Edit> m_edits;
        QHash<dspx::Model *, Edit> m_scopes;
        QHash<QString, ReadLock> m_readLocks;
        QSet<Core::TransactionController *> m_controllers;
        QSet<Core::ProjectWindowInterface *> m_projects;
        QJSValue m_associatedProject{QJSValue::NullValue};
        quint64 m_nextToken{};
    };

    QJSValue CoreModuleBridge::record() const {
        auto result = m_engine->newObject();
        result.setPrototype(QJSValue(QJSValue::NullValue));
        return result;
    }

    QJSValue CoreModuleBridge::array(uint size) const {
        auto result = m_engine->newArray(size);
        result.setPrototype(QJSValue(QJSValue::NullValue));
        return result;
    }

    QJSValue CoreModuleBridge::success(const QJSValue &value) const {
        auto result = record();
        result.setProperty(QStringLiteral("ok"), true);
        result.setProperty(QStringLiteral("value"), value);
        return result;
    }

    QJSValue CoreModuleBridge::failure(const QString &code, const QString &operation, const QString &message) const {
        auto result = record();
        result.setProperty(QStringLiteral("ok"), false);
        result.setProperty(QStringLiteral("code"), code);
        result.setProperty(QStringLiteral("operation"), operation);
        result.setProperty(QStringLiteral("message"), message.isEmpty() ? DocumentInterface::tr("The script document operation is not available in the current state.") : message);
        return result;
    }

    QJSValue CoreModuleBridge::raw(QObject *object) {
        if (!object) return QJSValue(QJSValue::NullValue);
        QJSEngine::setObjectOwnership(object, QJSEngine::CppOwnership);
        return m_engine->newQObject(object);
    }

    QJSValue CoreModuleBridge::values(const QList<QObject *> &objects) {
        auto result = array(static_cast<uint>(objects.size()));
        for (qsizetype i = 0; i < objects.size(); ++i) result.setProperty(static_cast<uint>(i), raw(objects.at(i)));
        return result;
    }

    QJSValue CoreModuleBridge::propertyValue(const QVariant &value) {
        if (!value.isValid()) return QJSValue(QJSValue::NullValue);
        if (value.metaType() == QMetaType::fromType<std::nullptr_t>()) return QJSValue(QJSValue::NullValue);
        if (value.metaType() == QMetaType::fromType<QString>()) {
            return QJSValue(value.toString());
        }
        if (value.metaType().flags().testFlag(QMetaType::PointerToQObject)) return raw(value.value<QObject *>());
        if (value.metaType() == QMetaType::fromType<QVariantMap>()) {
            auto result = record();
            const auto map = value.toMap();
            for (auto it = map.begin(); it != map.end(); ++it) result.setProperty(it.key(), propertyValue(it.value()));
            return result;
        }
        if (value.metaType() == QMetaType::fromType<QPointF>()) {
            const auto point = value.toPointF();
            auto result = record();
            result.setProperty(QStringLiteral("x"), point.x());
            result.setProperty(QStringLiteral("y"), point.y());
            return result;
        }
        if (value.canConvert<QVariantList>()) {
            const auto sequence = value.toList();
            auto result = array(static_cast<uint>(sequence.size()));
            uint index = 0;
            for (const auto &item : sequence) result.setProperty(index++, propertyValue(item));
            return result;
        }
        return m_engine->toScriptValue(value);
    }

    void CoreModuleBridge::registerProject(Core::ProjectWindowInterface *project) {
        if (!project || project->isEffectivelyClosed()) return;
        m_documents->registerDocument(project->projectDocumentContext()->document());
        if (m_projects.contains(project)) return;
        m_projects.insert(project);
        connect(project, &Core::ExecutiveInterface::loadingStateChanged, this, [this, project] {
            if (m_documents && project->isEffectivelyClosed()) m_documents->unregisterDocument(project->projectDocumentContext()->document());
        });
        connect(project, &QObject::destroyed, this, [this, project] { m_projects.remove(project); });
    }

    void CoreModuleBridge::start(const QJSValue &wrap) {
        m_associatedProject = QJSValue(QJSValue::NullValue);
        auto *project = m_context ? m_context->projectWindowInterface() : nullptr;
        if (!project || project->isEffectivelyClosed()) return;
        registerProject(project);
        m_associatedProject = wrap.call({raw(project)});
    }

    DspxProject::Document *CoreModuleBridge::document(QObject *object) const {
        if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(object)) return project->projectDocumentContext()->document();
        if (auto *timeline = qobject_cast<DspxProject::ProjectTimeline *>(object)) {
            for (auto *window : Core::CoreInterface::windowSystem()->windows()) if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(window); project && project->projectTimeline() == timeline) return project->projectDocumentContext()->document();
        }
        return m_documents ? m_documents->documentForObject(object) : nullptr;
    }

    QString CoreModuleBridge::kind(QObject *object) const {
        if (qobject_cast<DspxProject::Document *>(object)) return QStringLiteral("Document");
        if (qobject_cast<Core::ProjectWindowInterface *>(object)) return QStringLiteral("Project");
        if (qobject_cast<DspxProject::ProjectTimeline *>(object)) return QStringLiteral("Timeline");
        if (qobject_cast<dspx::FreeParameterSelectionModel *>(object)) return QStringLiteral("FreeParameterSelection");
        if (qobject_cast<dspx::SelectionModel *>(object)) return QStringLiteral("Selection");
        const auto name = object ? QString::fromLatin1(object->metaObject()->className()).section(QStringLiteral("::"), -1) : QString();
        if (name.endsWith(QStringLiteral("SelectionModel"))) return name;
        return modelObjectKind(object);
    }

    QString CoreModuleBridge::generation(QObject *object) const {
        auto *doc = document(object);
        return doc && m_documents && m_documents->d_func()->documents.contains(doc->model()) ? QString::number(m_documents->d_func()->generations.value(doc->model())) : QString();
    }

    bool CoreModuleBridge::valid(QObject *object, const QString &stamp) const {
        if (!object || stamp.isEmpty() || stamp != generation(object)) return false;
        if (auto *entity = qobject_cast<dspx::EntityObject *>(object)) return liveEntity(entity) && attachedObject(entity);
        if (owningModel(object)) return attachedObject(object);
        return document(object);
    }

    CoreModuleBridge::Edit *CoreModuleBridge::edit(QObject *object) {
        const auto *doc = document(object);
        if (!doc) return nullptr;
        auto it = m_edits.find(doc->model());
        return it != m_edits.end() && it->document && it->document->transactionController()->isTransactionActive() ? &it.value() : nullptr;
    }

    QJSValue CoreModuleBridge::guarded(QObject *object, const QString &operation, bool mutation, const std::function<QJSValue()> &callback) {
        if (!m_context || !m_context->isExecuting()) return failure(QStringLiteral("invalidState"), operation);
        if (object && !document(object)) return failure(QStringLiteral("invalidObject"), operation);
        if (auto *entity = qobject_cast<dspx::EntityObject *>(object); entity && !liveEntity(entity)) return failure(QStringLiteral("invalidObject"), operation);
        if (mutation && (!m_documents || !m_documents->ownsWriteTransaction(m_context, document(object)))) return failure(QStringLiteral("transactionConflict"), operation);
        QPointer<DspxProject::Document> target(document(object));
        if (target) watch(target);
        try {
            const auto value = callback();
            if (target && !m_edits.contains(target->model())) cleanScope(target);
            return value;
        } catch (const std::exception &error) {
            qCWarning(lcCoreModule) << "Native document operation failed" << operation << error.what();
            if (target) finish(target);
            return failure(QStringLiteral("invalidData"), operation, QString::fromUtf8(error.what()));
        } catch (...) {
            qCWarning(lcCoreModule) << "Native document operation failed" << operation;
            if (target) finish(target);
            return failure(QStringLiteral("invalidData"), operation);
        }
    }

    bool CoreModuleBridge::cleanup(Edit &state) {
        if (!state.document) return true;
        auto *model = state.document->model();
        for (const auto &pointer : modelEntities(model)) {
            auto *entity = pointer.data();
            if (!entity || state.existingDetached.value(entity->handle().d) == entity || !liveEntity(entity) || attachedObject(entity)) continue;
            if (!model->destroyItem(entity)) return false;
        }
        return true;
    }

    void CoreModuleBridge::watch(DspxProject::Document *doc) {
        if (!doc || m_scopes.contains(doc->model())) return;
        auto *controller = doc->transactionController();
        if (!m_controllers.contains(controller)) {
            m_controllers.insert(controller);
            auto *model = doc->model();
            connect(controller, &Core::TransactionController::transactionAborted, this, [this, model] { m_edits.remove(model); });
            connect(controller, &Core::TransactionController::transactionCommitted, this, [this, model] { m_edits.remove(model); });
            connect(controller, &QObject::destroyed, this, [this, controller, model] { m_controllers.remove(controller); m_edits.remove(model); m_scopes.remove(model); });
        }
        Edit state;
        state.document = doc;
        for (const auto &pointer : modelEntities(doc->model())) if (pointer && !attachedObject(pointer)) state.existingDetached.insert(pointer->handle().d, pointer);
        m_scopes.insert(doc->model(), state);
    }

    bool CoreModuleBridge::orphaned(const Edit &state) const {
        if (!state.document) return false;
        for (const auto &pointer : modelEntities(state.document->model())) if (pointer && state.existingDetached.value(pointer->handle().d) != pointer && liveEntity(pointer) && !attachedObject(pointer)) return true;
        return false;
    }

    void CoreModuleBridge::cleanScope(DspxProject::Document *doc) {
        if (!doc || m_edits.contains(doc->model())) return;
        auto state = m_scopes.value(doc->model());
        if (!orphaned(state) || !doc->transactionController()->canBeginTransaction()) return;
        const auto id = doc->transactionController()->beginTransaction();
        if (id == Core::TransactionController::TransactionId::Invalid) return;
        try {
            if (cleanup(state)) doc->transactionController()->commitTransaction(id, DocumentInterface::tr("Cleaning up script objects"));
            else doc->transactionController()->abortTransaction(id);
        } catch (...) {
            doc->transactionController()->abortTransaction(id);
            throw;
        }
    }

    void CoreModuleBridge::finish(DspxProject::Document *only) {
        if (!only) m_associatedProject = QJSValue(QJSValue::NullValue);
        const auto *onlyController = only ? only->transactionController() : nullptr;
        const auto readLockTokens = m_readLocks.keys();
        for (const auto &token : readLockTokens) {
            if (!only || m_readLocks.value(token).controller.data() == onlyController)
                releaseReadLock(token);
        }
        const auto models = m_edits.keys();
        for (auto *model : models) {
            auto state = m_edits.value(model);
            if (only && state.document != only) continue;
            m_edits.remove(model);
            if (!state.document) continue;
            try {
                cleanup(state);
                state.document->transactionController()->abortTransaction(state.id);
                // Original phonemes are outside the persistent transaction.
                for (const auto &pointer : modelEntities(model)) {
                    auto *phoneme = qobject_cast<dspx::Phoneme *>(pointer.data());
                    if (phoneme && phoneme->role() == dspx::Phoneme::Original && !attachedObject(phoneme) && state.existingDetached.value(phoneme->handle().d) != phoneme) model->destroyItem(phoneme);
                }
            } catch (const std::exception &error) {
                qCCritical(lcCoreModule) << "Script transaction cleanup failed" << error.what();
                try { state.document->transactionController()->abortTransaction(state.id); }
                catch (...) { qCCritical(lcCoreModule) << "Script transaction abort failed"; }
            } catch (...) {
                qCCritical(lcCoreModule) << "Script transaction cleanup failed";
                try { state.document->transactionController()->abortTransaction(state.id); }
                catch (...) { qCCritical(lcCoreModule) << "Script transaction abort failed"; }
            }
        }
        const auto scopedModels = m_scopes.keys();
        for (auto *model : scopedModels) {
            const auto state = m_scopes.value(model);
            if (only && state.document != only) continue;
            try { if (state.document) cleanScope(state.document); }
            catch (const std::exception &error) { qCCritical(lcCoreModule) << "Script scope cleanup failed" << error.what(); }
            catch (...) { qCCritical(lcCoreModule) << "Script scope cleanup failed"; }
            m_scopes.remove(model);
        }
    }

    QJSValue CoreModuleBridge::begin(QObject *object) {
        return guarded(object, QStringLiteral("beginTransaction"), false, [&] {
            auto *doc = document(object);
            if (!doc || !doc->transactionController()->canBeginTransaction()) return failure(QStringLiteral("transactionConflict"), QStringLiteral("beginTransaction"));
            Edit state;
            state.document = doc;
            for (const auto &pointer : modelEntities(doc->model())) if (pointer && !attachedObject(pointer)) state.existingDetached.insert(pointer->handle().d, pointer);
            state.id = doc->transactionController()->beginTransaction();
            if (state.id == Core::TransactionController::TransactionId::Invalid) return failure(QStringLiteral("transactionConflict"), QStringLiteral("beginTransaction"));
            state.token = QString::number(++m_nextToken);
            m_edits.insert(doc->model(), state);
            return success(state.token);
        });
    }

    QJSValue CoreModuleBridge::transaction(const QString &token, const QString &operation, const QString &name) {
        for (auto it = m_edits.begin(); it != m_edits.end(); ++it) {
            if (it->token != token || !it->document) continue;
            if (operation == QStringLiteral("active")) return success(true);
            auto *doc = it->document.data();
            return guarded(doc, operation, true, [&] {
                if (operation == QStringLiteral("abort")) { finish(doc); return success(); }
                if (operation != QStringLiteral("commit") || name.trimmed().isEmpty()) return failure(QStringLiteral("invalidData"), operation);
                auto state = m_edits.value(doc->model());
                if (!cleanup(state)) return failure(QStringLiteral("invalidData"), operation);
                const auto committed = doc->transactionController()->commitTransaction(state.id, name);
                m_edits.remove(doc->model());
                return committed ? success() : failure(QStringLiteral("transactionConflict"), operation);
            });
        }
        return operation == QStringLiteral("active") ? success(false) : failure(QStringLiteral("invalidState"), operation);
    }

    QJSValue CoreModuleBridge::moveNotes(const QString &token, const QJSValue &values, const QString &pitchFollow) {
        const auto operation = QStringLiteral("moveNotes");
        QPointer<DspxProject::Document> doc;
        for (auto it = m_edits.cbegin(); it != m_edits.cend(); ++it) {
            if (it->token == token) {
                doc = it->document;
                break;
            }
        }
        if (!doc)
            return failure(QStringLiteral("invalidState"), operation);

        return guarded(doc, operation, true, [&] {
            auto policy = Core::NotePitchFollowMode::Auto;
            if (pitchFollow == QStringLiteral("follow"))
                policy = Core::NotePitchFollowMode::Follow;
            else if (pitchFollow == QStringLiteral("doNotFollow"))
                policy = Core::NotePitchFollowMode::DoNotFollow;
            else if (pitchFollow != QStringLiteral("auto"))
                return failure(QStringLiteral("invalidData"), operation);

            if (!values.isArray())
                return failure(QStringLiteral("invalidData"), operation);
            const auto count = values.property(QStringLiteral("length")).toUInt();
            QList<Core::NoteMove> moves;
            for (quint32 index = 0; index < count; ++index) {
                const auto entry = values.property(index);
                auto *note = qobject_cast<dspx::Note *>(entry.property(QStringLiteral("note")).toQObject());
                if (!note || !liveEntity(note))
                    return failure(QStringLiteral("invalidObject"), operation);
                Core::NoteMove move{.note = note};
                const auto readInt = [&entry](const QString &key, std::optional<int> &target) {
                    const auto value = entry.property(key);
                    if (value.isUndefined())
                        return true;
                    if (!value.isNumber() || value.toNumber() != value.toInt())
                        return false;
                    target = value.toInt();
                    return true;
                };
                if (!readInt(QStringLiteral("position"), move.position) ||
                    !readInt(QStringLiteral("keyNumber"), move.keyNumber) ||
                    !readInt(QStringLiteral("length"), move.length))
                    return failure(QStringLiteral("invalidData"), operation);
                moves.append(move);
            }

            switch (Core::CoreInterface::moveNotes(doc, moves, Core::NoteMoveMode::Move, policy)) {
                case Core::NoteMoveResult::Changed:
                    return success(QJSValue(true));
                case Core::NoteMoveResult::NoChange:
                    return success(QJSValue(false));
                case Core::NoteMoveResult::TransactionConflict:
                    return failure(QStringLiteral("transactionConflict"), operation);
                case Core::NoteMoveResult::WriteFailed:
                    finish(doc);
                    return failure(QStringLiteral("unknown"), operation);
                default:
                    return failure(QStringLiteral("invalidData"), operation);
            }
        });
    }

    QJSValue CoreModuleBridge::acquireReadLock(QObject *object, bool required) {
        const auto operation = required ? QStringLiteral("mustAcquireReadLock") : QStringLiteral("tryAcquireReadLock");
        if (!m_context || !m_context->isExecuting())
            return failure(QStringLiteral("invalidState"), operation);
        QPointer<DspxProject::Document> doc(document(object));
        if (!doc)
            return failure(QStringLiteral("invalidObject"), operation);
        QPointer<Core::TransactionController> controller(doc->transactionController());
        const auto id = controller->tryAcquireReadLock();
        if (id == Core::TransactionController::ReadLockId::Invalid || !controller)
            return required ? failure(QStringLiteral("transactionConflict"), operation) : success(QJSValue(QJSValue::NullValue));
        if (!doc || document(doc.data()) != doc.data() || !m_context || !m_context->isExecuting()) {
            controller->releaseReadLock(id);
            return failure(QStringLiteral("invalidState"), operation);
        }
        const auto token = QString::number(++m_nextToken);
        m_readLocks.insert(token, {controller, id});
        return success(QJSValue(token));
    }

    bool CoreModuleBridge::isReadLockActive(const QString &token) const {
        const auto it = m_readLocks.constFind(token);
        return it != m_readLocks.constEnd() && it->controller;
    }

    bool CoreModuleBridge::releaseReadLock(const QString &token) {
        const auto lock = m_readLocks.take(token);
        return lock.controller && lock.controller->releaseReadLock(lock.id);
    }

    QJSValue CoreModuleBridge::complete(QObject *object) {
        return guarded(object, QStringLiteral("complete"), true, [&] { return cleanup(*edit(object)) ? success() : failure(QStringLiteral("invalidData"), QStringLiteral("complete")); });
    }

    QJSValue CoreModuleBridge::items(QObject *container) {
        return guarded(container, QStringLiteral("items"), false, [&] { return success(values(modelItems(container))); });
    }

    QJSValue CoreModuleBridge::findEntity(QObject *object, const QString &handle) {
        return guarded(object, QStringLiteral("findEntity"), false, [&] {
            auto *model = qobject_cast<dspx::Model *>(object);
            bool ok = false;
            const auto id = handle.toULongLong(&ok, 10);
            if (!model || !ok || QString::number(id) != handle) return failure(QStringLiteral("invalidData"), QStringLiteral("findEntity"));
            auto *entity = model->find(dspx::Handle{id});
            if (!entity || entity == model || !attachedObject(entity)) return success(QJSValue(QJSValue::NullValue));
            return success(raw(entity));
        });
    }

    QJSValue CoreModuleBridge::effectiveItems(QObject *container, int position, int length) {
        return guarded(container, QStringLiteral("effectiveInRange"), false, [&] {
            if (position < 0 || length < 0) return failure(QStringLiteral("invalidData"), QStringLiteral("effectiveInRange"));
            QList<QObject *> items;
            if (auto *nodes = qobject_cast<dspx::AnchorNodeSequence *>(container)) {
                for (auto *node : nodes->sliceEffective(position, length)) items.append(node);
            } else if (auto *anchors = qobject_cast<dspx::DynamicMixingAnchorSequence *>(container)) {
                for (auto *anchor : anchors->sliceEffective(position, length)) items.append(anchor);
            } else return failure(QStringLiteral("unsupportedOperation"), QStringLiteral("effectiveInRange"));
            return success(values(items));
        });
    }

    QJSValue CoreModuleBridge::allocate(QObject *container, const QString &type, bool original) {
        return guarded(container, QStringLiteral("create"), true, [&] {
            return success(raw(allocateEntity(document(container)->model(), type, original)));
        });
    }

    QJSValue CoreModuleBridge::attach(QObject *container, QObject *object, int index, const QString &key) {
        return guarded(container, QStringLiteral("create"), true, [&] {
            const auto ok = attachEntity(container, qobject_cast<dspx::EntityObject *>(object), index, key);
            return ok ? success() : failure(QStringLiteral("invalidData"), QStringLiteral("create"));
        });
    }

    QJSValue CoreModuleBridge::transfer(QObject *container, QObject *object, int index, const QString &key) {
        const auto operation = qobject_cast<dspx::SingingClip *>(container) ? QStringLiteral("moveSourcesHere") : QStringLiteral("moveHere");
        return guarded(container, operation, true, [&] {
            return transferEntity(container, qobject_cast<dspx::EntityObject *>(object), index, key) ? success() : failure(QStringLiteral("invalidData"), operation);
        });
    }

    QJSValue CoreModuleBridge::deleteEntity(QObject *object) {
        return guarded(object, QStringLiteral("delete"), true, [&] {
            auto *entity = qobject_cast<dspx::EntityObject *>(object);
            return entity && entity->model()->destroyItem(entity) ? success() : failure(QStringLiteral("invalidObject"), QStringLiteral("delete"));
        });
    }

    QJSValue CoreModuleBridge::rotate(QObject *container, int leftIndex, int middleIndex, int rightIndex) {
        return guarded(container, QStringLiteral("rotate"), true, [&] {
            return rotateContainer(container, leftIndex, middleIndex, rightIndex) ? success() : failure(QStringLiteral("invalidData"), QStringLiteral("rotate"));
        });
    }

    QJSValue CoreModuleBridge::replace(QObject *object, const QJSValue &data, bool initializing) {
        return guarded(object, QStringLiteral("fromOpenDSPX"), true, [&] {
            if (!importDSPX(object, QJsonValue::fromVariant(data.toVariant()), !initializing)) return failure(QStringLiteral("invalidData"), QStringLiteral("fromOpenDSPX"));
            return success();
        });
    }

    QJSValue CoreModuleBridge::snapshot(QObject *object) {
        return guarded(object, QStringLiteral("toOpenDSPX"), false, [&] {
            if (auto *doc = qobject_cast<DspxProject::Document *>(object)) object = doc->model();
            QJsonValue data;
            return exportDSPX(object, &data) ? success(propertyValue(data.toVariant())) : failure(QStringLiteral("invalidData"), QStringLiteral("toOpenDSPX"));
        });
    }

    QJSValue CoreModuleBridge::read(QObject *object, const QString &property) {
        return guarded(object, property, false, [&] {
            if (property == QStringLiteral("document") && qobject_cast<dspx::Model *>(object)) return success(raw(document(object)));
            if (property == QStringLiteral("handle")) {
                auto *entity = qobject_cast<dspx::EntityObject *>(object);
                return success(entity ? QJSValue(QString::number(entity->handle().d)) : QJSValue());
            }
            if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(object)) {
                auto *context = project->projectDocumentContext();
                auto *doc = context->document();
                if (property == QStringLiteral("document")) return success(raw(doc));
                if (property == QStringLiteral("timeline")) return success(raw(project->projectTimeline()));
                if (property == QStringLiteral("window")) return success(ShellInterface::instance()->toJavaScriptValue(m_context, project));
                if (property == QStringLiteral("id")) return success(QString::number(reinterpret_cast<quintptr>(project), 16));
                if (property == QStringLiteral("filePath")) return success(context->fileLocker() && !context->fileLocker()->path().isEmpty() ? QJSValue(context->fileLocker()->path()) : QJSValue(QJSValue::NullValue));
                if (property == QStringLiteral("displayName")) return success(context->fileLocker() && !context->fileLocker()->path().isEmpty() ? QFileInfo(context->fileLocker()->path()).fileName() : context->defaultDocumentName());
                if (property == QStringLiteral("modified")) return success(doc->transactionController()->currentStep() != doc->transactionController()->cleanStep());
                if (property == QStringLiteral("managed")) return success(project->isManaged());
            }
            if (auto *clip = qobject_cast<dspx::AudioClip *>(object); clip && property == QStringLiteral("path")) {
                const auto path = clip->path();
                if (!path.embeddedKey.isEmpty()) {
                    return success(propertyValue(QVariantMap{{"embeddedKey", path.embeddedKey}}));
                }
                QByteArray bytes;
                QDataStream stream(&bytes, QIODevice::WriteOnly);
                stream.setVersion(QDataStream::Qt_5_15);
                stream << path.userData;
                return success(propertyValue(QVariantMap{{"absoluteDir", path.absoluteDir}, {"relativeDir", path.relativeDir}, {"fileName", path.fileName}, {"formatEntryClassName", path.formatEntryClassName}, {"serializedUserData", QString::fromLatin1(bytes.toBase64())}, {"digest", path.digest}}));
            }
            if (auto *parameter = qobject_cast<dspx::Parameter *>(object); parameter && property == QStringLiteral("parameterId")) {
                if (auto *map = parameter->parameterMap()) for (const auto &key : map->keys()) if (map->item(key) == parameter) return success(key);
                return success(QJSValue(QJSValue::NullValue));
            }
            if (auto *freeSelection = qobject_cast<dspx::FreeParameterSelectionModel *>(object); freeSelection && property == QStringLiteral("layer")) {
                return success(freeSelection->role() == dspx::FreeValueDataArray::Transform
                    ? QStringLiteral("transform") : QStringLiteral("edited"));
            }
            const auto variant = object->property(property.toLatin1().constData());
            if (variant.metaType() == QMetaType::fromType<QJsonValue>()) return success(propertyValue(variant.value<QJsonValue>().toVariant()));
            return success(propertyValue(variant));
        });
    }

    QJSValue CoreModuleBridge::write(QObject *object, const QString &property, const QJSValue &value) {
        return guarded(object, property, true, [&] {
            if (auto *clip = qobject_cast<dspx::SingingClip *>(object); clip && property == QStringLiteral("sources") && value.isNull()) { clip->setSources(nullptr); return success(); }
            if (auto *clip = qobject_cast<dspx::AudioClip *>(object); clip && property == QStringLiteral("path")) {
                dspx::AudioPathInfo path;
                const auto key = value.property(QStringLiteral("embeddedKey"));
                if (key.isString() && !key.toString().isEmpty()) {
                    clip->setPath(dspx::AudioPathInfo{.embeddedKey = key.toString()});
                    return success();
                }
                path.absoluteDir = value.property(QStringLiteral("absoluteDir")).toString();
                path.relativeDir = value.property(QStringLiteral("relativeDir")).toString();
                path.fileName = value.property(QStringLiteral("fileName")).toString();
                path.formatEntryClassName = value.property(QStringLiteral("formatEntryClassName")).toString();
                path.digest = value.property(QStringLiteral("digest")).toString();
                auto bytes = QByteArray::fromBase64(value.property(QStringLiteral("serializedUserData")).toString().toLatin1());
                QDataStream stream(&bytes, QIODevice::ReadOnly);
                stream.setVersion(QDataStream::Qt_5_15);
                stream >> path.userData;
                clip->setPath(path);
                return success();
            }
            const auto index = object->metaObject()->indexOfProperty(property.toLatin1().constData());
            if (index < 0) return failure(QStringLiteral("invalidData"), property);
            const auto meta = object->metaObject()->property(index);
            QVariant converted;
            if (meta.metaType() == QMetaType::fromType<QJsonValue>()) converted = QVariant::fromValue(QJsonValue::fromVariant(value.toVariant()));
            else if (meta.metaType() == QMetaType::fromType<QList<double>>()) {
                QList<double> list;
                for (uint i = 0; i < value.property(QStringLiteral("length")).toUInt(); ++i) list.append(value.property(i).toNumber());
                converted = QVariant::fromValue(list);
            } else converted = value.isQObject() ? QVariant::fromValue(value.toQObject()) : value.toVariant();
            if (converted.metaType() != meta.metaType() && !converted.convert(meta.metaType())) return failure(QStringLiteral("invalidData"), property);
            return meta.isWritable() && meta.write(object, converted) ? success() : failure(QStringLiteral("invalidData"), property);
        });
    }

    QJSValue CoreModuleBridge::slice(QObject *object, int index, int length) {
        return guarded(object, QStringLiteral("slice"), false, [&] {
            if (index < 0 || length < 0) return failure(QStringLiteral("invalidData"), QStringLiteral("slice"));
            if (auto *samples = qobject_cast<dspx::FreeValueDataArray *>(object)) return success(propertyValue(QVariant::fromValue(samples->slice(index, length))));
            if (auto *points = qobject_cast<dspx::VibratoPointDataArray *>(object)) return success(propertyValue(QVariant::fromValue(points->slice(index, length))));
            return failure(QStringLiteral("unsupportedOperation"), QStringLiteral("slice"));
        });
    }

    QJSValue CoreModuleBridge::splice(QObject *array, int index, int count, const QJSValue &values) {
        return guarded(array, QStringLiteral("splice"), true, [&] {
            bool ok = false;
            if (auto *samples = qobject_cast<dspx::FreeValueDataArray *>(array)) {
                QList<QVariant> items;
                for (uint i = 0; i < values.property(QStringLiteral("length")).toUInt(); ++i) items.append(values.property(i).isNull() ? QVariant() : QVariant(values.property(i).toInt()));
                ok = samples->splice(index, count, items);
            } else if (auto *points = qobject_cast<dspx::VibratoPointDataArray *>(array)) {
                QList<QPointF> items;
                for (uint i = 0; i < values.property(QStringLiteral("length")).toUInt(); ++i) {
                    const auto point = values.property(i);
                    items.append(QPointF(point.property(QStringLiteral("x")).toNumber(), point.property(QStringLiteral("y")).toNumber()));
                }
                ok = points->splice(index, count, items);
            }
            return ok ? success() : failure(QStringLiteral("invalidData"), QStringLiteral("splice"));
        });
    }

    class ParameterConversionBridge : public QObject {
        Q_OBJECT
    public:
        ParameterConversionBridge(SingerCatalog::ParameterInfo info, QJSEngine *engine) : m_info(std::move(info)), m_engine(engine) {}
        Q_INVOKABLE QJSValue convert(const QString &operation, const QJSValue &input) const {
            auto result = m_engine->newObject();
            result.setPrototype(QJSValue(QJSValue::NullValue));
            try {
                result.setProperty(QStringLiteral("value"), convertValue(operation, input));
                result.setProperty(QStringLiteral("ok"), true);
            } catch (const std::exception &error) {
                result.setProperty(QStringLiteral("ok"), false);
                result.setProperty(QStringLiteral("code"), QStringLiteral("invalidData"));
                result.setProperty(QStringLiteral("operation"), operation);
                result.setProperty(QStringLiteral("message"), QString::fromUtf8(error.what()));
            } catch (...) {
                result.setProperty(QStringLiteral("ok"), false);
                result.setProperty(QStringLiteral("code"), QStringLiteral("invalidData"));
                result.setProperty(QStringLiteral("operation"), operation);
                result.setProperty(QStringLiteral("message"), DocumentInterface::tr("The script document operation is not available in the current state."));
            }
            return result;
        }
    private:
        QJSValue convertValue(const QString &operation, const QJSValue &input) const {
            if (operation == QStringLiteral("fromDSPXValue")) return input.isNull() ? QJSValue(QJSValue::NullValue) : QJSValue(SingerCatalog::ParameterInfo::fromDspxModelValue(input.toInt()));
            auto number = input.toNumber();
            if (operation == QStringLiteral("toDSPXValue")) return SingerCatalog::ParameterInfo::toDspxModelValue(std::isfinite(number) ? number : m_info.defaultValue);
            if (operation == QStringLiteral("fromDisplayValue")) {
                const auto result = m_info.invokeFromDisplayValue(number);
                return std::isfinite(result) ? QJSValue(std::clamp(result, 0.0, 1.0)) : QJSValue(QJSValue::NullValue);
            }
            if (input.isNull() || !std::isfinite(number)) return operation == QStringLiteral("formatValue") ? QJSValue(QString()) : QJSValue(QJSValue::NullValue);
            number = std::clamp(number, 0.0, 1.0);
            if (operation == QStringLiteral("formatValue")) return m_info.invokeToDisplayString(number);
            const auto result = m_info.invokeToDisplayValue(number);
            return std::isfinite(result) ? QJSValue(result) : QJSValue(QJSValue::NullValue);
        }
        SingerCatalog::ParameterInfo m_info;
        QJSEngine *m_engine;
    };

    QJSValue CoreModuleBridge::parameter(const SingerCatalog::ParameterInfo &info, const QString &id, bool transform) {
        auto result = record();
        result.setProperty(QStringLiteral("id"), id);
        result.setProperty(QStringLiteral("transform"), transform);
        result.setProperty(QStringLiteral("displayName"), info.displayName);
        result.setProperty(QStringLiteral("defaultValue"), info.defaultValue);
        result.setProperty(QStringLiteral("baselineValue"), info.baselineValue);
        result.setProperty(QStringLiteral("showDefaultValue"), info.showDefaultValue);
        result.setProperty(QStringLiteral("valueType"), info.valueType == SingerCatalog::ParameterInfo::Absolute ? QStringLiteral("absolute") : QStringLiteral("relative"));
        const QStringList fills{QStringLiteral("none"), QStringLiteral("top"), QStringLiteral("bottom"), QStringLiteral("baseline")};
        result.setProperty(QStringLiteral("fillMode"), fills.value(info.fillMode));
        auto *conversion = new ParameterConversionBridge(info, m_engine);
        QJSEngine::setObjectOwnership(conversion, QJSEngine::JavaScriptOwnership);
        result.setProperty(QStringLiteral("conversion"), m_engine->newQObject(conversion));
        return result;
    }

    QJSValue CoreModuleBridge::registry(const QString &operation, const QJSValue &args) {
        auto *registry = Core::CoreInterface::singerRegistry();
        const auto architectureId = args.property(0).toString();
        if (operation == QStringLiteral("architectures")) return success(propertyValue(registry->architectureIds()));
        if (operation == QStringLiteral("singers")) return success(propertyValue(registry->singerIds(architectureId)));
        if (operation == QStringLiteral("architecture")) {
            if (!registry->containsArchitecture(architectureId)) return success(QJSValue(QJSValue::NullValue));
            const auto info = registry->architectureInfo(architectureId);
            auto result = record();
            result.setProperty(QStringLiteral("id"), architectureId);
            result.setProperty(QStringLiteral("name"), info.name());
            result.setProperty(QStringLiteral("defaultExtra"), propertyValue(info.defaultExtra().isUndefined() ? QVariant::fromValue(nullptr) : info.defaultExtra().toVariant()));
            const auto parameters = info.parameters();
            auto items = array(static_cast<uint>(parameters.size()));
            uint index = 0;
            for (const auto &definition : parameters)
                items.setProperty(index++, parameter(definition, definition.id, false));
            result.setProperty(QStringLiteral("parameters"), items);
            return success(result);
        }
        if (operation == QStringLiteral("singer")) {
            const auto id = args.property(1).toString();
            if (!registry->containsSinger(architectureId, id)) return success(QJSValue(QJSValue::NullValue));
            const auto info = registry->singerInfo(architectureId, id);
            auto result = propertyValue(QVariantMap{{"architectureId", architectureId}, {"singerId", id}, {"name", info.name()}, {"defaultLanguage", info.defaultLanguage()}, {"supportedParameters", info.supportedParameters()}, {"mixGroup", info.mixGroup()}, {"defaultExtra", info.defaultExtra().isUndefined() ? QVariant::fromValue(nullptr) : info.defaultExtra().toVariant()}});
            result.setProperty(QStringLiteral("avatarUrl"), info.avatarUrl().isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(info.avatarUrl().toString()));
            result.setProperty(QStringLiteral("backgroundUrl"), info.backgroundUrl().isEmpty() ? QJSValue(QJSValue::NullValue) : QJSValue(info.backgroundUrl().toString()));
            auto languages = array(static_cast<uint>(info.languages().size()));
            const auto map = info.languages();
            uint index = 0;
            for (auto it = map.begin(); it != map.end(); ++it) languages.setProperty(index++, propertyValue(QVariantMap{{"id", it.key()}, {"name", it->name}, {"defaultLyric", it->defaultLyric}}));
            result.setProperty(QStringLiteral("languages"), languages);
            return success(result);
        }
        if (operation == QStringLiteral("parameter")) {
            const auto id = args.property(1).toString();
            const auto transform = args.property(2).toBool();
            const auto info = id == QStringLiteral("pitch")
                ? std::optional(SingerCatalog::pitchParameterInfo())
                : registry->architectureInfo(architectureId).parameter(id);
            if (!info) return success(QJSValue(QJSValue::NullValue));
            return success(parameter(transform ? SingerCatalog::transformParameterInfo() : *info, id, transform));
        }
        return failure(QStringLiteral("unsupportedOperation"), operation);
    }

    QJSValue CoreModuleBridge::projectCommand(Core::ProjectWindowInterface *project, const QString &operation, const QJSValue &args) {
        auto *doc = project->projectDocumentContext()->document();
        if (doc->transactionController()->isTransactionActive()) return failure(QStringLiteral("transactionConflict"), operation);
        if (operation == QStringLiteral("close")) {
            QPointer<DspxProject::Document> guard(doc);
            bool closed{};
            {
                const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                closed = project->window()->close();
            }
            if (closed && guard) m_documents->unregisterDocument(guard);
            return success(closed);
        }
        if (operation == QStringLiteral("triggerAction")) {
            if (!m_edits.isEmpty()) return failure(QStringLiteral("transactionConflict"), operation);
            const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
            return success(project->triggerAction(args.property(0).toString()));
        }
        auto *scenario = Core::CoreInterface::projectLifecycleScenario();
        auto *context = project->projectDocumentContext();
        auto *parent = project->window();
        using Status = DspxProject::ProjectLifecycleScenario::Status;
        if (operation == QStringLiteral("save")) {
            const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
            return success(scenario->saveProject(context, parent) == Status::Success);
        }
        const auto target = args.property(0);
        QString path;
        if (!target.isUndefined()) {
            FileSystemHandle handle;
            FileSystemError error;
            auto *files = FileSystemAccessInterface::instance();
            if (!files->fromJavaScriptValue(m_context, target, &handle, FileSystemHandle::File, &error) || !files->validateHandle(m_context, handle, FileAccessMode::Write, FileSystemHandle::File, &error)) return failure(QStringLiteral("invalidData"), operation, error.message);
            path = handle.path();
        }
        Status status;
        {
            const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
            status = operation == QStringLiteral("saveAs") ? scenario->saveProjectAs(context, path, parent) : scenario->saveProjectCopy(context, path, parent);
        }
        return success(status == Status::Success);
    }

    QJSValue CoreModuleBridge::service(const QString &operation, const QJSValue &args) {
        return guarded(nullptr, operation, false, [&] {
            if (operation == QStringLiteral("active")) return success();
            if (operation == QStringLiteral("architectures") || operation == QStringLiteral("architecture") || operation == QStringLiteral("singers") || operation == QStringLiteral("singer") || operation == QStringLiteral("parameter")) return registry(operation, args);
            if (operation == QStringLiteral("trackColors")) {
                QVariantList colors;
                for (const auto &color : Core::CoreInterface::trackColorSchema()->colors()) {
                    const auto css = color.alpha() == 255 ? color.name(QColor::HexRgb) : QStringLiteral("rgba(%1, %2, %3, %4)").arg(color.red()).arg(color.green()).arg(color.blue()).arg(QString::number(color.alphaF(), 'g', 8));
                    colors.append(QVariantMap{{"red", color.redF()}, {"green", color.greenF()}, {"blue", color.blueF()}, {"alpha", color.alphaF()}, {"css", css}});
                }
                return success(propertyValue(colors));
            }
            if (operation == QStringLiteral("lyric")) return success(Core::CoreInterface::defaultLyricManager()->getDefaultLyricForSingingClip(qobject_cast<dspx::SingingClip *>(args.property(0).toQObject())));
            if (operation == QStringLiteral("defaultSingerSources")) {
                QJsonValue data;
                if (!exportDefaultSingerSources(&data))
                    return failure(QStringLiteral("invalidData"), operation);
                return data.isNull() ? success(QJSValue(QJSValue::NullValue)) : success(propertyValue(data.toVariant()));
            }
            if (operation == QStringLiteral("showHome")) { Core::CoreInterface::showHome(); return success(); }
            if (operation == QStringLiteral("homeWindow")) {
                for (auto *window : Core::CoreInterface::windowSystem()->windows()) if (auto *home = qobject_cast<Core::HomeWindowInterface *>(window)) return success(ShellInterface::instance()->toJavaScriptValue(m_context, home));
                return success(QJSValue(QJSValue::NullValue));
            }
            if (operation == QStringLiteral("project")) return success(m_associatedProject);
            if (operation == QStringLiteral("projects")) {
                QList<QObject *> projects;
                for (auto *window : Core::CoreInterface::windowSystem()->windows()) if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(window); project && !project->isEffectivelyClosed()) {
                    registerProject(project);
                    projects.append(project);
                }
                return success(values(projects));
            }
            if (operation == QStringLiteral("newProjectFromOpenDSPX")) {
                opendspx::Model native;
                if (!parseDSPXModel(QJsonValue::fromVariant(args.property(0).toVariant()), !args.property(2).toBool(), &native)) {
                    return failure(QStringLiteral("invalidData"), operation);
                }
                auto *parent = m_context->windowInterface() ? m_context->windowInterface()->window() : nullptr;
                DspxProject::ProjectDocumentContext *context{};
                {
                    const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                    context = Core::CoreInterface::projectLifecycleScenario()->newProjectFromModel(native, args.property(1).toString(), parent);
                }
                auto *project = context ? qobject_cast<Core::ProjectWindowInterface *>(context->parent()) : nullptr;
                registerProject(project);
                return success(raw(project));
            }
            if (operation == QStringLiteral("newProject")) {
                auto *parent = m_context->windowInterface() ? m_context->windowInterface()->window() : nullptr;
                DspxProject::ProjectDocumentContext *context{};
                {
                    const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                    context = Core::CoreInterface::projectLifecycleScenario()->newProject(args.property(0).toString(), parent);
                }
                auto *project = context ? qobject_cast<Core::ProjectWindowInterface *>(context->parent()) : nullptr;
                registerProject(project);
                return success(raw(project));
            }
            if (operation == QStringLiteral("openProject") || operation == QStringLiteral("newProjectFromTemplate")) {
                QString path;
                if (!args.property(0).isUndefined()) {
                    FileSystemHandle handle;
                    FileSystemError error;
                    auto *files = FileSystemAccessInterface::instance();
                    if (!files->fromJavaScriptValue(m_context, args.property(0), &handle, FileSystemHandle::File, &error) || !files->validateHandle(m_context, handle, FileAccessMode::Read, FileSystemHandle::File, &error)) return failure(QStringLiteral("invalidData"), operation, error.message);
                    path = handle.path();
                }
                auto *parent = m_context->windowInterface() ? m_context->windowInterface()->window() : nullptr;
                auto *scenario = Core::CoreInterface::projectLifecycleScenario();
                DspxProject::ProjectDocumentContext *context{};
                {
                    const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                    context = operation == QStringLiteral("openProject") ? scenario->openProject(path, parent) : scenario->newProjectFromTemplate(path, parent, args.property(1).toString());
                }
                auto *project = context ? qobject_cast<Core::ProjectWindowInterface *>(context->parent()) : nullptr;
                registerProject(project);
                return success(raw(project));
            }
            return failure(QStringLiteral("unsupportedOperation"), operation);
        });
    }

    QJSValue CoreModuleBridge::problemValue(const DspxProject::DocumentProblem &problem) {
        auto value = record();
        value.setProperty(QStringLiteral("id"), QString::number(static_cast<quint64>(problem.id)));
        value.setProperty(QStringLiteral("type"), problem.info.type);
        value.setProperty(QStringLiteral("severity"), problemSeverityName(problem.info.severity));
        value.setProperty(QStringLiteral("message"), problem.info.message);
        value.setProperty(QStringLiteral("entity"), problem.info.entity ? raw(problem.info.entity.data()) : QJSValue(QJSValue::NullValue));
        value.setProperty(QStringLiteral("data"), propertyValue(problem.info.data));
        return value;
    }

    QJSValue CoreModuleBridge::problemValues(const QList<DspxProject::DocumentProblem> &problems) {
        auto result = array(static_cast<uint>(problems.size()));
        for (qsizetype index = 0; index < problems.size(); ++index) {
            result.setProperty(static_cast<uint>(index), problemValue(problems.at(index)));
        }
        return result;
    }

    QJSValue CoreModuleBridge::problemCommand(DspxProject::Document *doc, const QString &operation, const QJSValue &arguments) {
        auto *manager = doc->problemManager();
        if (!manager) {
            return failure(QStringLiteral("invalidObject"), operation);
        }
        if (operation == QStringLiteral("problems")) {
            const auto entityValue = arguments.property(0);
            auto *entity = qobject_cast<dspx::EntityObject *>(entityValue.toQObject());
            if (!entity) {
                if (!entityValue.isNull() && !entityValue.isUndefined()) {
                    return failure(QStringLiteral("invalidObject"), operation);
                }
                entity = doc->model();
            } else if (document(entity) != doc) {
                return failure(QStringLiteral("invalidObject"), operation);
            }
            DspxProject::DocumentProblemFilter filter;
            QString errorMessage;
            if (!parseProblemFilter(arguments.property(1), &filter, &errorMessage)) {
                return failure(QStringLiteral("invalidData"), operation, errorMessage);
            }
            return success(problemValues(manager->problems(entity, filter)));
        }
        if (operation == QStringLiteral("problem")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            if (id == DspxProject::DocumentProblemId::Invalid) {
                return success(QJSValue(QJSValue::NullValue));
            }
            const auto problem = manager->problem(id);
            return success(problem ? problemValue(*problem) : QJSValue(QJSValue::NullValue));
        }
        if (operation == QStringLiteral("problemEntityPath")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            QList<QObject *> objects;
            if (id != DspxProject::DocumentProblemId::Invalid) {
                const auto path = manager->entityPath(id);
                objects.reserve(path.size());
                for (auto *entity : path) {
                    objects.append(entity);
                }
            }
            return success(values(objects));
        }
        if (operation == QStringLiteral("problemCanNavigate")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            return success(QJSValue(id != DspxProject::DocumentProblemId::Invalid && manager->canNavigate(id)));
        }
        if (operation == QStringLiteral("problemActions")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            const auto actions = id != DspxProject::DocumentProblemId::Invalid ? manager->actions(id) : QList<DspxProject::DocumentProblemAction>{};
            auto result = array(static_cast<uint>(actions.size()));
            for (qsizetype index = 0; index < actions.size(); ++index) {
                auto item = record();
                item.setProperty(QStringLiteral("id"), QString::number(static_cast<quint64>(actions.at(index).id)));
                item.setProperty(QStringLiteral("text"), actions.at(index).text);
                result.setProperty(static_cast<uint>(index), item);
            }
            return success(result);
        }
        if (operation == QStringLiteral("navigateProblem")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            if (id == DspxProject::DocumentProblemId::Invalid) {
                return success(QJSValue(false));
            }
            bool handled = false;
            {
                const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                handled = manager->navigate(id);
            }
            return success(QJSValue(handled));
        }
        if (operation == QStringLiteral("triggerProblemAction")) {
            const auto id = parseProblemId<DspxProject::DocumentProblemId>(arguments.property(0));
            const auto actionId = parseProblemId<DspxProject::DocumentProblemOperationId>(arguments.property(1));
            if (id == DspxProject::DocumentProblemId::Invalid || actionId == DspxProject::DocumentProblemOperationId::Invalid) {
                return success(QJSValue(false));
            }
            bool handled = false;
            {
                const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                handled = manager->triggerAction(id, actionId);
            }
            return success(QJSValue(handled));
        }
        return failure(QStringLiteral("unsupportedOperation"), operation);
    }

    QJSValue CoreModuleBridge::command(QObject *object, const QString &operation, const QJSValue &args) {
        return guarded(object, operation, false, [&] {
            auto *doc = document(object);
            if (!doc) return failure(QStringLiteral("invalidObject"), operation);
            if (operation == QStringLiteral("problems")
                || operation == QStringLiteral("problem")
                || operation == QStringLiteral("problemEntityPath")
                || operation == QStringLiteral("problemCanNavigate")
                || operation == QStringLiteral("problemActions")
                || operation == QStringLiteral("navigateProblem")
                || operation == QStringLiteral("triggerProblemAction")) {
                return problemCommand(doc, operation, args);
            }
            if (auto *project = qobject_cast<Core::ProjectWindowInterface *>(object)) {
                if (operation == QStringLiteral("sessionStorage")) {
                    const auto id = args.property(0).toString();
                    auto &bucket = m_documents->d_func()->storages[doc][id];
                    if (!bucket) bucket = StorageInterface::instance()->createStorage(id, {}, doc);
                    return success(StorageInterface::instance()->toJavaScriptValue(m_context, bucket));
                }
                return projectCommand(project, operation, args);
            }
            if (operation == QStringLiteral("history")) {
                auto *history = doc->transactionController();
                auto value = record();
                const auto position = history->currentStep();
                const auto length = history->totalSteps();
                value.setProperty(QStringLiteral("position"), position);
                value.setProperty(QStringLiteral("length"), length);
                value.setProperty(QStringLiteral("cleanPosition"), history->cleanStep());
                value.setProperty(QStringLiteral("canUndo"), position > 0);
                value.setProperty(QStringLiteral("canRedo"), position < length);
                value.setProperty(QStringLiteral("undoName"), position > 0 ? QJSValue(history->stepName(position - 1)) : QJSValue(QJSValue::NullValue));
                value.setProperty(QStringLiteral("redoName"), position < length ? QJSValue(history->stepName(position)) : QJSValue(QJSValue::NullValue));
                return success(value);
            }
            if (operation == QStringLiteral("historySteps")) {
                auto *history = doc->transactionController();
                const auto count = history->totalSteps();
                auto steps = array(static_cast<uint>(count));
                for (int index = 0; index < count; ++index) {
                    auto step = record();
                    step.setProperty(QStringLiteral("index"), index);
                    step.setProperty(QStringLiteral("name"), history->stepName(index));
                    steps.setProperty(static_cast<uint>(index), step);
                }
                return success(steps);
            }
            if (operation == QStringLiteral("goToHistory")) {
                if (!doc->transactionController()->canMoveCurrentStep()) return failure(QStringLiteral("transactionConflict"), operation);
                doc->transactionController()->setCurrentStep(args.property(0).toInt());
                return success();
            }
            if (operation == QStringLiteral("documentState")) {
                const auto clipboard = DspxProject::Clipboard::instance();
                const bool canPaste = clipboard && doc->resolvePasteTarget(clipboard->availablePasteTypes()).has_value();
                return success(propertyValue(QVariantMap{{"transactionActive", doc->transactionController()->isTransactionActive()}, {"canCopy", doc->anyItemsSelected()}, {"canPaste", canPaste}, {"canBounceSelection", doc->canSafelyBounce()}, {"selectedClipSingerLayoutIdentical", doc->isClipSingerLayoutIdentical()}}));
            }
            if (operation == QStringLiteral("selection")) {
                auto *selection = doc->selectionModel();
                auto *item = args.property(0).toQObject();
                const auto flags = dspx::SelectionModel::SelectionCommand(args.property(1).toInt());
                const auto type = static_cast<dspx::SelectionModel::SelectionType>(args.property(2).toInt());
                auto *hint = args.property(3).toQObject();
                if (item && document(item) != doc) return failure(QStringLiteral("invalidData"), operation);
                if (hint && document(hint) != doc) return failure(QStringLiteral("invalidData"), operation);
                selection->select(item, flags, type, hint);
                return success();
            }
            if (operation == QStringLiteral("freeContext")) {
                auto *clip = qobject_cast<dspx::SingingClip *>(args.property(0).toQObject());
                const auto role = args.property(2).toString() == QStringLiteral("transform")
                    ? dspx::FreeValueDataArray::Transform : dspx::FreeValueDataArray::Edited;
                if (!doc->selectionModel()->setFreeParameterContext(clip, args.property(1).toString(), role)) {
                    return failure(QStringLiteral("invalidData"), operation);
                }
                return success();
            }
            if (operation == QStringLiteral("freeRange")) { doc->selectionModel()->setFreeParameterRange(args.property(0).toInt(), args.property(1).toInt()); return success(); }
            if (operation == QStringLiteral("clearFreeContext")) { doc->selectionModel()->clearFreeParameterContext(); return success(); }
            if (operation == QStringLiteral("selectAll")) {
                if (doc->selectionModel()->selectionType() != dspx::SelectionModel::ST_FreeParameter) {
                    return failure(QStringLiteral("invalidState"), operation, QStringLiteral("A parameter context is required."));
                }
                doc->selectAll();
                return success();
            }
            if (operation == QStringLiteral("renameParameter")) {
                if (!edit(object)) return failure(QStringLiteral("transactionConflict"), operation);
                auto *map = qobject_cast<dspx::ParameterMap *>(object);
                return map && map->moveItem(args.property(0).toString(), map, args.property(1).toString()) ? success() : failure(QStringLiteral("invalidData"), operation);
            }
            if (auto *timeline = qobject_cast<DspxProject::ProjectTimeline *>(object)) {
                if (operation == QStringLiteral("timelineSet")) {
                    const auto name = args.property(0).toString();
                    const auto value = args.property(1).toInt();
                    if (name == QStringLiteral("playhead")) timeline->setPosition(value);
                    else if (name == QStringLiteral("previousPlayhead")) timeline->setLastPosition(value);
                    else if (name == QStringLiteral("contentEndHint")) timeline->setRangeHint(value);
                    else return failure(QStringLiteral("invalidData"), operation);
                    return success();
                }
                if (operation == QStringLiteral("goTo")) { timeline->goTo(args.property(0).toInt()); return success(); }
                if (operation == QStringLiteral("timelineMaps")) {
                    QVariantList tempos;
                    const auto map = timeline->musicTimeline()->tempi();
                    for (auto it = map.begin(); it != map.end(); ++it) tempos.append(QVariantMap{{"position", it.key()}, {"value", it.value()}});
                    QVariantList signatures;
                    const auto signatureMap = timeline->musicTimeline()->timeSignatures();
                    for (auto it = signatureMap.begin(); it != signatureMap.end(); ++it) signatures.append(QVariantMap{{"index", it.key()}, {"numerator", it.value().numerator()}, {"denominator", it.value().denominator()}});
                    return success(propertyValue(QVariantMap{{"tempos", tempos}, {"timeSignatures", signatures}}));
                }
            }
            return editCommand(doc, operation, args);
        });
    }

    QJSValue CoreModuleBridge::editCommand(DspxProject::Document *doc, const QString &operation, const QJSValue &args) {
        auto *controller = doc->transactionController();
        if (controller->isTransactionActive() || (operation != QStringLiteral("copy") && !controller->canBeginTransaction()))
            return failure(QStringLiteral("transactionConflict"), operation);
        const QPointer<DspxProject::Document> target(doc);
        if (operation == QStringLiteral("copy")) {
            if (const auto data = doc->copySelection(args.property(0).toInt())) {
                DspxProject::Clipboard::instance()->copy({*data}, nullptr);
            }
        } else if (operation == QStringLiteral("cut") || operation == QStringLiteral("deleteSelection")) {
            const bool cut = operation == QStringLiteral("cut");
            const auto data = cut ? doc->copySelection(args.property(0).toInt()) : std::nullopt;
            if ((cut && !data) || !doc->anyItemsSelected()) {
                return success();
            }
            if (data) {
                DspxProject::Clipboard::instance()->copy({*data}, nullptr);
                if (!target) {
                    return success();
                }
            }
            const bool freeParameter = doc->selectionModel()->selectionType() == dspx::SelectionModel::ST_FreeParameter;
            bool changed = false;
            if (!controller->beginScopedTransaction(DspxProject::ClipboardEditScenario::deleteTransactionName(doc, doc->selectionModel()->selectedCount()), [&] {
                    changed = doc->deleteSelection();
                    return changed;
                })) {
                return failure(QStringLiteral("transactionConflict"), operation);
            }
            if (changed && target && freeParameter) {
                doc->selectionModel()->setFreeParameterRange(0, 0);
            }
        } else if (operation == QStringLiteral("paste")) {
            const auto mode = static_cast<DspxProject::Document::PasteMode>(args.property(1).toInt());
            const int reference = args.property(0).toInt();
            const auto resample = args.property(2);
            if (resample.isUndefined()) {
                for (auto *project : m_projects) {
                    if (!project->isEffectivelyClosed() && project->projectDocumentContext()->document() == doc) {
                        const BatchProcessInterface::ScopedWatchdogPause watchdogPause;
                        project->clipboardEditScenario()->paste(reference, mode, qobject_cast<QQuickWindow *>(project->window()));
                        return success();
                    }
                }
            }
            const auto clipboard = DspxProject::Clipboard::instance();
            const auto types = clipboard->availablePasteTypes();
            if (!target) {
                return success();
            }
            const auto destination = doc->resolvePasteTarget(types, mode);
            if (!destination) {
                return success();
            }
            bool ok = false;
            const auto data = clipboard->paste(destination->type(), &ok);
            if (!ok) {
                return failure(QStringLiteral("invalidData"), operation);
            }
            if (!target || !doc->isPasteTargetValid(*destination)) {
                return success();
            }
            const int position = doc->pastePosition(data, reference, *destination);
            if (doc->pasteRequiresResampling(data, position) && !resample.toBool()) {
                return failure(QStringLiteral("invalidData"), operation);
            }
            std::optional<DspxProject::Document::PasteResult> result;
            if (!controller->beginScopedTransaction(DspxProject::ClipboardEditScenario::pasteTransactionName(data), [&] {
                    if (target && doc->pastePosition(data, reference, *destination) == position) {
                        result = doc->paste(data, position, *destination);
                    }
                    return result.has_value();
                })) {
                return failure(QStringLiteral("transactionConflict"), operation);
            }
            if (result && target) {
                doc->selectPasteResult(*result, *destination);
            }
        } else if (operation == QStringLiteral("splitSelectionAt")) {
            const auto name = DspxProject::EditItemsScenario::splitTransactionName(doc);
            if (name.isEmpty()) {
                return success();
            }
            QList<QObject *> inserted;
            if (!controller->beginScopedTransaction(name, [&] {
                    inserted = doc->splitItems(args.property(0).toInt());
                    return !inserted.isEmpty();
                })) {
                return failure(QStringLiteral("transactionConflict"), operation);
            }
            if (target) {
                doc->selectItems(inserted);
            }
        } else if (operation == QStringLiteral("bounceSelectionToClip")) {
            if (!doc->canSafelyBounce()) {
                return failure(QStringLiteral("invalidData"), operation);
            }
            const int bounceCount = doc->selectionModel()->clipSelectionModel()->selectedSingingClipCount();
            if (!controller->beginScopedTransaction(QCoreApplication::translate("DspxProject::EditItemsScenario", "Bouncing %Ln clip(s) to clip", nullptr, bounceCount), [doc] {
                    return doc->bounceToClip();
                })) {
                return failure(QStringLiteral("transactionConflict"), operation);
            }
        } else {
            return failure(QStringLiteral("unsupportedOperation"), operation);
        }
        return success();
    }

    CoreModuleExtension::CoreModuleExtension(BatchProcessInterface *runtime, DocumentInterface *documents, QObject *parent)
        : QObject(parent), m_documents(documents) {
        documents->d_func()->extension = this;
        const auto installed = runtime->registerEngineExtension(this, [this](QJSEngine *engine, ScriptExecutionContext *context) { install(engine, context); });
        const auto registered = runtime->registerModule(QStringLiteral("diffscope:core"), this, [this](ScriptExecutionContext *context) { return m_bundles.value(context->engine()).property(QStringLiteral("exports")); });
        const auto started = runtime->registerExecutionStartedCallback(this, [this](ScriptExecutionContext *context) {
            if (auto bridge = m_bridges.value(context->engine())) bridge->start(m_bundles.value(context->engine()).property(QStringLiteral("wrap")));
        });
        const auto finished = runtime->registerExecutionFinishedCallback(this, [this](ScriptExecutionContext *context) {
            if (auto bridge = m_bridges.value(context->engine())) bridge->finish();
        });
        if (!installed || !registered || !started || !finished) qFatal("Failed to register the Batch Process core module");
    }

    CoreModuleExtension::~CoreModuleExtension() {
        if (m_documents) m_documents->d_func()->extension = nullptr;
    }

    void CoreModuleExtension::install(QJSEngine *engine, ScriptExecutionContext *context) {
        QFile file(QStringLiteral(":/diffscope/batchprocess/internalscripts/core/core-module.js"));
        if (!file.open(QIODevice::ReadOnly)) qFatal() << file.errorString();
        const auto factory = engine->evaluate(QString::fromUtf8(file.readAll()), file.fileName());
        if (!factory.isCallable() || factory.isError()) qFatal() << factory.toString();
        auto *bridge = new CoreModuleBridge(m_documents, context, engine);
        QJSEngine::setObjectOwnership(bridge, QJSEngine::CppOwnership);
        m_bridges.insert(engine, bridge);
        connect(engine, &QObject::destroyed, this, [this, engine] { m_bundles.remove(engine); m_bridges.remove(engine); });
        QFile validationFile(QStringLiteral(":/diffscope/batchprocess/internalscripts/core/core-validation.js"));
        if (!validationFile.open(QIODevice::ReadOnly)) qFatal() << validationFile.errorString();
        const auto validation = engine->evaluate(QString::fromUtf8(validationFile.readAll()), validationFile.fileName());
        if (validation.isError() || !validation.isObject()) qFatal() << validation.toString();
        const auto bundle = factory.call({
            engine->newQObject(bridge),
            validation,
            JavaScriptEngineHelper::createWeakMap(engine),
            JavaScriptEngineHelper::createWeakMap(engine),
        });
        if (bundle.isError() || !bundle.property(QStringLiteral("wrap")).isCallable() || !bundle.property(QStringLiteral("unwrap")).isCallable()) qFatal() << bundle.toString();
        m_bundles.insert(engine, bundle);
    }

    QJSValue CoreModuleExtension::wrap(ScriptExecutionContext *context, QObject *object) const {
        if (!context || !context->engine()) return {};
        const auto bundle = m_bundles.value(context->engine());
        const auto helper = bundle.property(QStringLiteral("wrap"));
        if (!helper.isCallable() || !object) return {};
        QJSEngine::setObjectOwnership(object, QJSEngine::CppOwnership);
        const auto result = helper.call({context->engine()->newQObject(object)});
        if (context->engine()->hasError()) { context->engine()->catchError(); return {}; }
        return result.isError() ? QJSValue() : result;
    }

    QObject *CoreModuleExtension::unwrap(ScriptExecutionContext *context, const QJSValue &value) const {
        if (!context || !context->engine()) return nullptr;
        const auto helper = m_bundles.value(context->engine()).property(QStringLiteral("unwrap"));
        if (!helper.isCallable()) return nullptr;
        const auto result = helper.call({value});
        if (context->engine()->hasError()) { context->engine()->catchError(); return nullptr; }
        return result.isQObject() ? result.toQObject() : nullptr;
    }

    void CoreModuleExtension::releaseDocument(DspxProject::Document *document) {
        for (auto bridge : m_bridges) if (bridge) bridge->finish(document);
    }

    bool CoreModuleExtension::ownsWriteTransaction(ScriptExecutionContext *context, DspxProject::Document *document) const {
        auto bridge = m_bridges.value(context->engine());
        return bridge && bridge->ownsWriteTransaction(context, document);
    }

    void CoreModuleExtension::abortWriteTransaction(ScriptExecutionContext *context, DspxProject::Document *document) {
        if (auto bridge = m_bridges.value(context->engine())) {
            bridge->finish(document);
        }
    }
}

#include "CoreModuleExtension.moc"
#include "moc_CoreModuleExtension.cpp"
