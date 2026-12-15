# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 jjalv922 - ASCII Engine
cmake_minimum_required(VERSION 3.16)
# La version se lee de include/ae/ae.h (unica fuente de verdad)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/ae/ae.h" _ae_ver REGEX "^#define AE_VERSION_(MAJOR|MINOR|PATCH) ")
string(REGEX REPLACE ".*MAJOR ([0-9]+).*" "\\1" _ae_major "${_ae_ver}")
string(REGEX REPLACE ".*MINOR ([0-9]+).*" "\\1" _ae_minor "${_ae_ver}")
string(REGEX REPLACE ".*PATCH ([0-9]+).*" "\\1" _ae_patch "${_ae_ver}")
project(ascii_engine VERSION ${_ae_major}.${_ae_minor}.${_ae_patch} LANGUAGES C CXX)
message(STATUS "ASCII Engine ${PROJECT_VERSION}")

# Como subproyecto (add_subdirectory / FetchContent) solo se compila la libreria por defecto
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_ae_top ON)
else()
    set(_ae_top OFF)
endif()
option(AE_BUILD_EXAMPLES "Compilar ejemplos" ${_ae_top})
option(AE_BUILD_GAME "Compilar el juego de prueba (Void Runner)" ${_ae_top})
option(AE_BUILD_TESTS "Compilar tests de calidad" ${_ae_top})
option(AE_WARNINGS_AS_ERRORS "Tratar warnings como errores" ${_ae_top})
option(AE_ASAN "Compilar con AddressSanitizer" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(AE_SOURCES
    src/ae_core.c
    src/ae_glyph.c
    src/ae_raster.c
    src/ae_resolve.c
    src/ae_present.c
    src/ae_ui.c
    src/ae_input.c
    src/ae_mesh.c
    src/ae_texture.c
    src/ae_audio.c
)
if(WIN32)
    list(APPEND AE_SOURCES src/platform/ae_platform_win32.c)
else()
    list(APPEND AE_SOURCES src/platform/ae_platform_null.c)
endif()

# estatica por defecto; dinamica con -DBUILD_SHARED_LIBS=ON
add_library(ascii_engine ${AE_SOURCES})
# La DLL exporta solo el API publico (AE_API en ae.h). Los tests llaman a funciones internas (ae__*):
# si se compilan, se exporta todo (solo afecta a la build dinamica de desarrollo, no a los paquetes).
if(AE_BUILD_TESTS)
    set_target_properties(ascii_engine PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
else()
    set_target_properties(ascii_engine PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS OFF)
endif()
if(BUILD_SHARED_LIBS)
    target_compile_definitions(ascii_engine PRIVATE AE_BUILDING_DLL PUBLIC AE_SHARED)
endif()
target_include_directories(ascii_engine
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(WIN32)
    target_link_libraries(ascii_engine PUBLIC user32 gdi32 winmm)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(ascii_engine PUBLIC m Threads::Threads)
endif()

# Flags de calidad
# Con la build dinamica, copia ascii_engine.dll junto al ejecutable (si no, queda una DLL antigua o ninguna)
function(ae_copy_dll target)
    if(BUILD_SHARED_LIBS AND WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:ascii_engine> $<TARGET_FILE_DIR:${target}>
            VERBATIM)
    endif()
endfunction()

function(ae_strict target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(AE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
        if(AE_ASAN)
            target_compile_options(${target} PRIVATE /fsanitize=address /Zi)
            target_link_options(${target} PRIVATE /INCREMENTAL:NO)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -Wno-unused-parameter)
        if(AE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
        if(AE_ASAN)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

ae_strict(ascii_engine)
if(MSVC)
    # optimizacion fuerte incluso en Debug para el raster (opcional)
    target_compile_options(ascii_engine PRIVATE $<$<CONFIG:Release>:/O2 /fp:fast>)
endif()

if(AE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(AE_BUILD_GAME)
    add_subdirectory(game)
endif()
if(AE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
