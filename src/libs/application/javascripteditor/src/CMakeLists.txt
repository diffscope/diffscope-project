# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

project(javascripteditor VERSION ${APPLICATION_VERSION})

qm_import(QtQml)

file(GLOB_RECURSE _src CONFIGURE_DEPENDS *.h *.cpp)
file(GLOB_RECURSE _qml_files CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} *.qml)

ck_add_library(${PROJECT_NAME} SHARED AUTOGEN)

qm_configure_target(${PROJECT_NAME}
    SOURCES ${_src}
    LINKS_PRIVATE svscraft::FluentSystemIcons
    QT_LINKS Core Gui Qml Quick QuickControls2
    INCLUDE_PRIVATE *
    PREFIX JAVASCRIPTEDITOR
)

target_link_libraries(${PROJECT_NAME} PRIVATE javascripteditor_lexilla javascripteditor_scintilla)
target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../3rdparty/scintilla/src")

if(QT_KNOWN_POLICY_QTP0001)
    qt_policy(SET QTP0001 NEW)
endif()
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_qml_module(${PROJECT_NAME}
    URI DiffScope.JavaScriptEditor
    QML_FILES ${_qml_files}
    NAMESPACE JavaScriptEditor
    OUTPUT_DIRECTORY ${QMSETUP_BUILD_DIR}/qml/DiffScope/JavaScriptEditor
)

qm_install_qml_modules(${PROJECT_NAME})
ck_sync_include(${PROJECT_NAME} FORCE)

set_target_properties(${PROJECT_NAME} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED TRUE
)
