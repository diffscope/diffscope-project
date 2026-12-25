// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

#ifndef DIFFSCOPE_COREPLUGIN_FILEOPENCONTEXT_H
#define DIFFSCOPE_COREPLUGIN_FILEOPENCONTEXT_H

#include <coreplugin/FileOpenOrigin.h>
#include <coreplugin/coreglobal.h>

class QWindow;

namespace Core {

    class WindowInterface;

    class CORE_EXPORT FileOpenContext {
    public:
        FileOpenContext() = default;
        FileOpenContext(FileOpenOrigin origin, QWindow *parentWindow = nullptr, WindowInterface *windowInterface = nullptr)
            : m_origin(origin), m_parentWindow(parentWindow), m_windowInterface(windowInterface) {
        }

        FileOpenOrigin origin() const {
            return m_origin;
        }

        QWindow *parentWindow() const {
            return m_parentWindow;
        }

        WindowInterface *windowInterface() const {
            return m_windowInterface;
        }

    private:
        FileOpenOrigin m_origin = FileOpenOrigin::External;
        QWindow *m_parentWindow = nullptr;
        WindowInterface *m_windowInterface = nullptr;
    };

}

#endif // DIFFSCOPE_COREPLUGIN_FILEOPENCONTEXT_H
