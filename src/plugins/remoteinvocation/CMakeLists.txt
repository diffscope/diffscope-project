# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: GPL-3.0-only

project(remoteinvocation
    VERSION ${APPLICATION_VERSION}
    DESCRIPTION ${CURRENT_PLUGIN_DESC}
)

qm_find_qt(Network HttpServer)

diffscope_add_builtin_plugin(${PROJECT_NAME}
    NAME org.diffscope.remoteinvocation
    DISPLAY_NAME "Remote Invocation"
    MACRO_PREFIX REMOTE_INVOCATION
    QML_MODULE_NAME RemoteInvocation
    QT_LINKS
        Core
        Gui
        Network
        HttpServer
        Qml
        Quick
    LINKS
        ExtensionSystem::ExtensionSystem
        ChorusKit::AppCore
        QAKCore
        QAKQuick
        uishell
        coreplugin
        batchprocess
        svscraft::Core
        svscraft::Quick
    INCLUDE_PRIVATE
        internal/**
)
