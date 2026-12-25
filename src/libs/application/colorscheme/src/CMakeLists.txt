# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

project(colorscheme VERSION ${APPLICATION_VERSION})

qm_import(QtQml)

file(GLOB_RECURSE _src CONFIGURE_DEPENDS *.h *.cpp)
ck_add_library(${PROJECT_NAME} SHARED AUTOGEN)

qm_configure_target(${PROJECT_NAME}
    SOURCES ${_src}
    LINKS svscraft::Gui
    QT_LINKS Core Gui Qml
    INCLUDE_PRIVATE *
    PREFIX COLORSCHEME
)

if(QT_KNOWN_POLICY_QTP0001)
    qt_policy(SET QTP0001 NEW)
endif()

qt_add_qml_module(${PROJECT_NAME}
    URI DiffScope.ColorScheme
    NAMESPACE ColorScheme
    OUTPUT_DIRECTORY ${QMSETUP_BUILD_DIR}/qml/DiffScope/ColorScheme
)

qm_install_qml_modules(${PROJECT_NAME})
ck_sync_include(${PROJECT_NAME} OPTIONS FORCE)

set_target_properties(${PROJECT_NAME} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED TRUE
)
