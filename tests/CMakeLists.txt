# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 jjalv922 - ASCII Engine
add_executable(ae_tests
    test_main.c
    test_math_mesh.c
    test_glyph_layout.c
    test_render.c
    test_audio_input.c
    test_perf.c
    test_audit.c
    test_cpp_compat.cpp)
target_link_libraries(ae_tests PRIVATE ascii_engine)
target_include_directories(ae_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
ae_strict(ae_tests)
ae_copy_dll(ae_tests)

add_test(NAME ae_tests_quality COMMAND ae_tests --no-perf WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME ae_tests_perf COMMAND ae_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
