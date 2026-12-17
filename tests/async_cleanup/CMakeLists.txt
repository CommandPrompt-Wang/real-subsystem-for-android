# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(async_cleanup_test LANGUAGES CXX)
add_executable(async_cleanup_test main.cpp)
target_include_directories(async_cleanup_test PRIVATE ../..)
target_link_libraries(async_cleanup_test PRIVATE Qt6::Core)
set_target_properties(async_cleanup_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME async_cleanup COMMAND async_cleanup_test)
