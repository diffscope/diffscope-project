# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

project(uishell VERSION 0.0.1.0)

qm_import(QtQml)

file(GLOB_RECURSE _src CONFIGURE_DEPENDS *.h *.cpp)

find_package(QWindowKit REQUIRED)
find_package(ExtensionSystem REQUIRED)

ck_add_library(${PROJECT_NAME} SHARED AUTOGEN)

qm_configure_target(${PROJECT_NAME}
    SOURCES ${_src}
    LINKS
        svscraft::Gui svscraft::Quick
        QWindowKit::Core QWindowKit::Quick
        ChorusKit::AppCore
        ExtensionSystem::ExtensionSystem
        QActionKit::Core QActionKit::Quick
    QT_LINKS Core Gui Widgets Qml Quick QuickControls2 QuickTemplates2
    QT_INCLUDE_PRIVATE Core Gui Widgets Qml Quick QuickControls2 QuickTemplates2
    INCLUDE_PRIVATE *
    PREFIX UISHELL
)

if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(${PROJECT_NAME} PRIVATE QActionKit::Platform)
endif()
if(APPLE)
    target_sources(${PROJECT_NAME} PRIVATE PlatformWindowHelper_macos.mm)
    target_link_libraries(${PROJECT_NAME} PRIVATE "-framework AppKit")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    qm_find_qt(DBus)
    target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::DBus)
endif()

if(QT_KNOWN_POLICY_QTP0001)
    qt_policy(SET QTP0001 NEW)
endif()
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

file(GLOB_RECURSE _qml_files CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} *.qml *.js *.mjs)
file(GLOB_RECURSE _resource_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} assets/*)

qt_add_qml_module(${PROJECT_NAME}
    URI DiffScope.UIShell
    QML_FILES ${_qml_files}
    RESOURCES ${_resource_files}
    NAMESPACE UIShell
    OUTPUT_DIRECTORY ${QMSETUP_BUILD_DIR}/qml/DiffScope/UIShell
)

qm_install_qml_modules(${PROJECT_NAME})

ck_sync_include(${PROJECT_NAME} FORCE)

set_target_properties(${PROJECT_NAME} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED TRUE
)

