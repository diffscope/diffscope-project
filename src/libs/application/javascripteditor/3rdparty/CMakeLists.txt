# SPDX-FileCopyrightText: Team OpenVPI
# SPDX-License-Identifier: LGPL-3.0-or-later

set(SCINTILLA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/scintilla")
set(LEXILLA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lexilla")

if(NOT EXISTS "${SCINTILLA_DIR}/src/ScintillaBase.cxx" OR NOT EXISTS "${LEXILLA_DIR}/src/Lexilla.cxx")
    message(FATAL_ERROR "Scintilla sources are missing or the Lexilla submodule is not initialized")
endif()

file(GLOB SCINTILLA_SOURCES CONFIGURE_DEPENDS "${SCINTILLA_DIR}/src/*.cxx")
file(GLOB LEXILLA_LEXLIB_SOURCES CONFIGURE_DEPENDS "${LEXILLA_DIR}/lexlib/*.cxx")
file(GLOB LEXILLA_LEXER_SOURCES CONFIGURE_DEPENDS "${LEXILLA_DIR}/lexers/Lex*.cxx")

add_library(javascripteditor_scintilla STATIC ${SCINTILLA_SOURCES})
target_include_directories(javascripteditor_scintilla SYSTEM
    PUBLIC "${SCINTILLA_DIR}/include"
    PRIVATE "${SCINTILLA_DIR}/src"
)
target_compile_definitions(javascripteditor_scintilla PRIVATE SCINTILLA_QT_QML=1)
if(MSVC)
    target_compile_definitions(javascripteditor_scintilla PRIVATE _CRT_SECURE_NO_DEPRECATE=1 _CRT_SECURE_NO_WARNINGS=1)
endif()
set_target_properties(javascripteditor_scintilla PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED TRUE
    CXX_EXTENSIONS FALSE
    POSITION_INDEPENDENT_CODE TRUE
)

add_library(javascripteditor_lexilla STATIC
    "${LEXILLA_DIR}/src/Lexilla.cxx"
    ${LEXILLA_LEXLIB_SOURCES}
    ${LEXILLA_LEXER_SOURCES}
)
target_include_directories(javascripteditor_lexilla SYSTEM
    PUBLIC "${LEXILLA_DIR}/include" "${SCINTILLA_DIR}/include"
    PRIVATE "${LEXILLA_DIR}/lexlib"
)
target_compile_definitions(javascripteditor_lexilla PRIVATE LEXILLA_NO_EXPORT=1)
if(MSVC)
    target_compile_definitions(javascripteditor_lexilla PRIVATE _CRT_SECURE_NO_DEPRECATE=1 _CRT_SECURE_NO_WARNINGS=1)
    target_compile_options(javascripteditor_lexilla PRIVATE /bigobj)
endif()
set_target_properties(javascripteditor_lexilla PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED TRUE
    CXX_EXTENSIONS FALSE
    POSITION_INDEPENDENT_CODE TRUE
)
