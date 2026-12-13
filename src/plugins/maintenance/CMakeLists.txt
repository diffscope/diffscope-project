# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: Apache-2.0

project(maintenance
    VERSION ${APPLICATION_VERSION}
    DESCRIPTION ${CURRENT_PLUGIN_DESC}
)

diffscope_add_builtin_plugin(${PROJECT_NAME}
    NAME org.diffscope.maintenance
    DISPLAY_NAME Maintenance
    MACRO_PREFIX MAINTENANCE
    QML_MODULE_NAME Maintenance
    QT_LINKS
        Core
        Gui
        Widgets
        Qml
        Quick
    LINKS
        appinstall
        dspxproject
        ExtensionSystem::ExtensionSystem
        ChorusKit::AppCore
        notifications
        uishell
        QAKCore
        QAKQuick
        coreplugin
        opendspx::model
        opendspx::serializer
    INCLUDE_PRIVATE
        internal/**
)

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE shell32)
endif()
