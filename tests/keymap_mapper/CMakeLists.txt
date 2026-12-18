# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(keymap_mapper_test LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Sql)

add_executable(keymap_mapper_test main.cpp
    ../../mirror/keymapmapper.cpp ../../mirror/keymapmapper.h
    ../../ui/keymapprofile.cpp ../../ui/keymapprofile.h)
target_include_directories(keymap_mapper_test PRIVATE ../.. ../../ui)
target_link_libraries(keymap_mapper_test PRIVATE Qt6::Core Qt6::Gui Qt6::Sql)
set_target_properties(keymap_mapper_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME keymap_mapper COMMAND keymap_mapper_test)
