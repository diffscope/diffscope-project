# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: Apache-2.0

if(APPLICATION_INSTALL AND APPLICATION_ENABLE_DEVEL)
    set(CHORUSKIT_INSTALL ON)
    set(SVSCRAFT_INSTALL ON)
    set(SCOPIC_FLOW_INSTALL ON)
    set(QACTIONKIT_INSTALL ON)
    set(TALCS_INSTALL ON)
    set(DSPXMODEL_INSTALL ON)
    set(QJSENGINE_POLYFILLS_INSTALL ON)
else()
    set(CHORUSKIT_INSTALL OFF)
    set(SVSCRAFT_INSTALL OFF)
    set(SCOPIC_FLOW_INSTALL OFF)
    set(QACTIONKIT_INSTALL OFF)
    set(TALCS_INSTALL OFF)
    set(DSPXMODEL_INSTALL OFF)
    set(QJSENGINE_POLYFILLS_INSTALL OFF)
endif()

set(CK_CMAKE_MODULES_DIR ${CMAKE_CURRENT_LIST_DIR}/choruskit/cmake PARENT_SCOPE)

add_subdirectory(choruskit)

add_subdirectory(qjsonsettings)

add_subdirectory(svscraft)

add_subdirectory(scopicflow)

if(NOT WIN32)
    set(QACTIONKIT_BUILD_PLATFORM ON)
endif()
add_subdirectory(qactionkit)
set(QAK_AEC_EXECUTABLE "$<TARGET_FILE:qak_aec>" PARENT_SCOPE)
set(QAK_AEC_EXECUTABLE "$<TARGET_FILE:qak_aec>")
include("${CMAKE_CURRENT_LIST_DIR}/qactionkit/src/QActionKitMacros.cmake")

set(TALCS_DSPX ON)
set(TALCS_MIDI ON)
set(TALCS_WIDGETS ON)
set(TALCS_ASIO ${WIN32})
add_subdirectory(talcs)

if(DSPXMODEL_SOURCE_DIR)
    add_subdirectory("${DSPXMODEL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/dspxmodel")
else()
    add_subdirectory(dspxmodel)
endif()

add_subdirectory(qjsengine-polyfills)
