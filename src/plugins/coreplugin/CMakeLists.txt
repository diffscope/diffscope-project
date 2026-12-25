# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: Apache-2.0

project(coreplugin
    VERSION ${APPLICATION_VERSION}
    DESCRIPTION ${CURRENT_PLUGIN_DESC}
)

set(_qak_not_macos)
if(APPLE)
    set(_qak_not_macos false)
else()
    set(_qak_not_macos true)
endif()

diffscope_add_builtin_plugin(${PROJECT_NAME}
    NAME org.diffscope.core
    DISPLAY_NAME Core
    MACRO_PREFIX CORE
    QML_MODULE_NAME Core
    QT_LINKS
        Core
        Gui
        Widgets
        Qml
        Quick
        QuickControls2
        QuickTemplates2
        QuickDialogs2
        Network
    QT_INCLUDE_PRIVATE
        Core
        Gui
        Widgets
        Qml
        Quick
        QuickControls2
        QuickTemplates2
    LINKS
        colorscheme
        dspxproject
        ExtensionSystem::ExtensionSystem
        ChorusKit::AppCore
        loadapi
        notifications
        singercatalog
        uishell
        QAKCore
        QAKQuick
        QAKWidgets
        svscraft::Gui
        svscraft::Quick
        svscraft::QmlExtras
        dspxmodelCore
        dspxmodelORM
        dspxmodelSelectionModel
        dspxmodelPropertyMapper
        opendspx::model
        opendspx::serializer
        transactional
    LINKS_PRIVATE
        jsonconv::stdcorelib
    INCLUDE_PRIVATE
        core
        windows
        internal/**
    QAK_DEFINES
        NOT_MACOS=${_qak_not_macos}
)

file(GLOB _res_icons res/icons/*)

qt_add_resources(${PROJECT_NAME} ${PROJECT_NAME}_icons
    PREFIX /diffscope/coreplugin/icons
    BASE res/icons
    FILES ${_res_icons}
)

file(GLOB _res_logos res/logos/*)

qt_add_resources(${PROJECT_NAME} logos
    PREFIX /diffscope/coreplugin/logos
    BASE res/logos
    FILES ${_res_logos}
)

file(GLOB _res_colorschemes res/colorschemes/*.json)

qt_add_resources(${PROJECT_NAME} ${PROJECT_NAME}_colorschemes
    PREFIX /diffscope/coreplugin/colorschemes
    BASE res/colorschemes
    FILES ${_res_colorschemes}
)
