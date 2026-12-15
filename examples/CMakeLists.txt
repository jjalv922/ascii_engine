# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 jjalv922 - ASCII Engine
foreach(ex hello_cube model_viewer)
    add_executable(${ex} ${ex}.c)
    target_link_libraries(${ex} PRIVATE ascii_engine)
    ae_strict(${ex})
    ae_copy_dll(${ex})
endforeach()
