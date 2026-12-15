# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 jjalv922 - ASCII Engine
add_executable(void_runner void_runner.cpp)
target_link_libraries(void_runner PRIVATE ascii_engine)
ae_strict(void_runner)
ae_copy_dll(void_runner)
if(WIN32)
    # aplicacion de ventana sin consola, conservando main()
    set_target_properties(void_runner PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        target_link_options(void_runner PRIVATE /ENTRY:mainCRTStartup)
    endif()
endif()
# el juego busca assets/ junto al directorio de trabajo: copiarlos junto al ejecutable
add_custom_command(TARGET void_runner POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:void_runner>/assets)
