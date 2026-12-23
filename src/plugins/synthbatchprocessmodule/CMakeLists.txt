# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

project(synthbatchprocessmodule
    VERSION ${APPLICATION_VERSION}
    DESCRIPTION ${CURRENT_PLUGIN_DESC}
)

diffscope_add_builtin_plugin(${PROJECT_NAME}
    NAME org.diffscope.synthbatchprocessmodule
    DISPLAY_NAME "Synth Batch Process Module"
    MACRO_PREFIX SYNTH_BATCH_PROCESS_MODULE
    NO_ACTION
    NO_QML_MODULE
    QT_LINKS
        Core
        Qml
    LINKS
        dspxproject
        dspxmodelORM
        transactional
        notifications
        singercatalog
        opendspx::model
        jsonconv::stdcorelib
        talcs::Core
        talcs::Format
        svscraft::Core
        ExtensionSystem::ExtensionSystem
        ChorusKit::AppCore
        coreplugin
        audio
        batchprocess
        synth
    INCLUDE_PRIVATE
        internal/**
)

file(GLOB_RECURSE _internal_scripts CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/internalscripts/*")
file(GLOB_RECURSE _attached_files CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/res/builtin/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/res/types/*"
)

qt_add_resources(${PROJECT_NAME} synthbatchprocessmodule_runtime
    PREFIX "/diffscope/synthbatchprocessmodule/internalscripts"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/res/internalscripts"
    FILES ${_internal_scripts}
)

set(_resource_output_dir $<TARGET_FILE_DIR:${PROJECT_NAME}>)
set(_resource_deploy_stamp_dir ${CMAKE_CURRENT_BINARY_DIR}/deploy-resources/$<CONFIG>)
set(_resource_deploy_stamps)
foreach(_resource IN LISTS _attached_files)
    file(RELATIVE_PATH _resource_relative_path "${CMAKE_CURRENT_SOURCE_DIR}/res" "${_resource}")
    get_filename_component(_resource_relative_dir "${_resource_relative_path}" DIRECTORY)
    set(_resource_deploy_stamp "${_resource_deploy_stamp_dir}/${_resource_relative_path}.stamp")

    add_custom_command(
        OUTPUT "${_resource_deploy_stamp}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_resource_output_dir}/${_resource_relative_dir}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_resource_deploy_stamp_dir}/${_resource_relative_dir}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_resource}"
            "${_resource_output_dir}/${_resource_relative_path}"
        COMMAND ${CMAKE_COMMAND} -E touch "${_resource_deploy_stamp}"
        DEPENDS "${_resource}"
        COMMENT "Deploying synth batch process module resource ${_resource_relative_path}"
        VERBATIM
    )
    list(APPEND _resource_deploy_stamps "${_resource_deploy_stamp}")
endforeach()

add_custom_target(${PROJECT_NAME}_deploy_resources ALL
    DEPENDS ${_resource_deploy_stamps}
)
add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_deploy_resources)
add_dependencies(${CK_APPLICATION_TARGET} ${PROJECT_NAME}_deploy_resources)

ck_add_attached_files(${PROJECT_NAME}
    SKIP_BUILD
    SRC "${CMAKE_CURRENT_SOURCE_DIR}/res/builtin" DEST .
    SRC "${CMAKE_CURRENT_SOURCE_DIR}/res/types" DEST .
)
