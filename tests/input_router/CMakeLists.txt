# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(input_router_test LANGUAGES CXX)

add_executable(input_router_test main.cpp)
target_include_directories(input_router_test PRIVATE ../..)
target_link_libraries(input_router_test PRIVATE Qt6::Core)
# Preserve the documented executable paths and shared runtime DLL location.
set_target_properties(input_router_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME input_router COMMAND input_router_test)
