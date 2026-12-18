# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(uhid_touchscreen_test LANGUAGES CXX)

add_executable(uhid_touchscreen_test main.cpp
    ../../mirror/uhidtouchscreen.cpp ../../mirror/uhidtouchscreen.h)
target_include_directories(uhid_touchscreen_test PRIVATE ../.. ../../mirror ../../scrcpy)
target_link_libraries(uhid_touchscreen_test PRIVATE Qt6::Core)
set_target_properties(uhid_touchscreen_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME uhid_touchscreen COMMAND uhid_touchscreen_test)
