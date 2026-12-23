// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

#ifndef DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEBRIDGE_H
#define DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEBRIDGE_H

#include <QByteArray>
#include <QHash>
#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPointer>

class QJSEngine;

namespace BatchProcess {
    class ScriptExecutionContext;
}

namespace Core {
    class ProjectWindowInterface;
}

namespace dspx {
    class Track;
}

namespace DspxProject {
    class Document;
}

namespace VisualEditor {
    class ParameterEditorContext;
    class ParameterEditorRow;
}

namespace EditorBatchProcessModule::Internal {

    class EditorModuleBridge : public QObject {
        Q_OBJECT
    public:
        explicit EditorModuleBridge(BatchProcess::ScriptExecutionContext *context, QJSEngine *engine);

        Q_INVOKABLE QJSValue invoke(const QString &operation, const QJSValue &args, const QByteArray &bytes);

    private:
        struct EditorState {
            QPointer<Core::ProjectWindowInterface> window;
            QPointer<DspxProject::Document> document;
        };

        struct RowState {
            QPointer<VisualEditor::ParameterEditorRow> row;
            QPointer<VisualEditor::ParameterEditorContext> context;
            QPointer<Core::ProjectWindowInterface> window;
            QPointer<DspxProject::Document> document;
        };

        QJSValue success(const QJSValue &value = {}) const;
        QJSValue failure(const QString &category, const QString &code, const QString &message = {}) const;
        QJSValue wrap(QObject *object) const;
        QJSValue tracksToJavaScript(const QList<dspx::Track *> &tracks) const;

        EditorState *editor(int id);
        Core::ProjectWindowInterface *window(int id);
        DspxProject::Document *document(int id);

        int editorId(Core::ProjectWindowInterface *window, DspxProject::Document *document);
        int rowId(VisualEditor::ParameterEditorRow *row, VisualEditor::ParameterEditorContext *context, Core::ProjectWindowInterface *window);
        QJSValue rowInfo(int id);

        QJSValue openEditor(const QJSValue &args);
        QJSValue editorInfo(int id);
        QJSValue revealEntity(int id, const QJSValue &entity, const QJSValue &options);
        QJSValue panelInfo(int id, const QString &panel);
        QJSValue screenshot(int id, const QString &panel);
        QJSValue arrangement(int id, const QString &operation, const QJSValue &args);
        QJSValue pianoRoll(int id, const QString &operation, const QJSValue &args);
        QJSValue mixer(int id, const QString &operation, const QJSValue &args);
        QJSValue additionalTracks(int id, const QString &operation, const QJSValue &args);
        QJSValue parameterEditor(int id, const QString &operation, const QJSValue &args);
        QJSValue parameterRow(int id, const QString &operation, const QJSValue &args);

        BatchProcess::ScriptExecutionContext *m_context;
        QJSEngine *m_engine;
        QString m_operation;
        QHash<int, EditorState> m_editors;
        QHash<Core::ProjectWindowInterface *, int> m_editorIds;
        QHash<int, RowState> m_rows;
        QHash<VisualEditor::ParameterEditorRow *, int> m_rowIds;
        int m_nextEditorId{1};
        int m_nextRowId{1};
    };

}

#endif // DIFFSCOPE_EDITORBATCHPROCESSMODULE_EDITORMODULEBRIDGE_H
