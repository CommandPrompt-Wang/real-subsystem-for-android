# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(app_launcher_test LANGUAGES CXX)
add_executable(app_launcher_test main.cpp)
target_include_directories(app_launcher_test PRIVATE ../..)
target_link_libraries(app_launcher_test PRIVATE Qt6::Core)
set_target_properties(app_launcher_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME app_launcher COMMAND app_launcher_test)
