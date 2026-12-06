# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: Apache-2.0

# Install data files
install(DIRECTORY ${CK_BUILD_MAIN_DIR}/share/
    DESTINATION ${CK_INSTALL_SHARE_DIR}
)

qm_find_qt(Core)

# QT_PLUGINS deploys the plugins of every Qt module in the deployment. The OpenSSL backend requires
# OpenSSL, which the deployment does not include. The QML debugging plugins serve development only.
set(_qt_plugins_exclude
    generic/qinsighttracker
    tls/qopensslbackend
    qmltooling/qmldbg_debugger
    qmltooling/qmldbg_inspector
    qmltooling/qmldbg_local
    qmltooling/qmldbg_messages
    qmltooling/qmldbg_native
    qmltooling/qmldbg_nativedebugger
    qmltooling/qmldbg_preview
    qmltooling/qmldbg_profiler
    qmltooling/qmldbg_quickeventreplay
    qmltooling/qmldbg_quickprofiler
    qmltooling/qmldbg_server
    qmltooling/qmldbg_tcp
)

set(_qt_plugins_exclude_modules
    Sql
)

if(WIN32)
    set(_lib_dir ${CK_INSTALL_RUNTIME_DIR})
else()
    set(_lib_dir ${CK_INSTALL_LIBRARY_DIR})
endif()

if(WIN32)
    set(_extra_search_path ${CK_BUILD_RUNTIME_DIR})
else()
    set(_extra_search_path ${CK_BUILD_LIBRARY_DIR})
endif()

set(_exclude)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Native driver modules are loaded at runtime and are not link dependencies of the audio plugin.
    install(TARGETS TalcsPipeWire TalcsPulseAudio TalcsJack TalcsAlsa
        LIBRARY DESTINATION ${CK_INSTALL_LIBRARY_DIR}
    )
    # Native audio clients and their backend modules must use the deployment environment.
    list(APPEND _exclude
        "/lib(pipewire-0[.]3|pulse(-simple|-mainloop-glib|-common-[^/]*)?|jack(net|server)?|asound|atopology)[.]so([.][^/]*)?$"
        "/(pipewire-0[.]3|spa-0[.]2|pulseaudio)/"
    )
endif()

if(UNIX AND NOT APPLE)
    # Libraries resolved from the system library directories (glibc, graphics drivers, X11, D-Bus,
    # ...) must come from the target system. Qt and vcpkg libraries resolve from their own
    # directories and are still deployed.
    list(APPEND _exclude "^/(usr/)?lib(64)?/")
endif()

# Qt Labs Folder List Model is imported by the non-native file and folder dialogs of Qt Quick
# Dialogs. DiffScope imports no other Qt Labs module.
set(_qml
    Qt/labs/folderlistmodel
    Qt5Compat
    QtCore
    QtQml
    QtQuick
)

if(UNIX AND NOT APPLE AND DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    list(PREPEND _extra_search_path "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib")
endif()

qm_deploy_directory(.
    PLUGINS sqldrivers/qsqlite
    QT_PLUGINS
    QT_PLUGINS_EXCLUDE ${_qt_plugins_exclude}
    QT_PLUGINS_EXCLUDE_MODULES ${_qt_plugins_exclude_modules}
    LIBRARY_DIR ${_lib_dir}
    PLUGIN_DIR ${CK_INSTALL_LIBRARY_DIR}/Qt/plugins
    EXTRA_SEARCHING_PATHS ${_extra_search_path}
    EXCLUDE ${_exclude}
    QML ${_qml}
    QML_DIR ${CK_INSTALL_QML_DIR}
    VERBOSE
)

if(APPLE)
    install(DIRECTORY ${CMAKE_INSTALL_PREFIX}/qml/
        DESTINATION ${CK_INSTALL_QML_DIR}
        USE_SOURCE_PERMISSIONS
    )
endif()
