# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(shellvars_test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

add_executable(shellvars_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../shell/pcpathvars.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../shell/pcpathvars.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/utils.h"
)

target_include_directories(shellvars_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../shell"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb"
)

target_link_libraries(shellvars_test PRIVATE Qt6::Core Qt6::Gui)
set_target_properties(shellvars_test PROPERTIES AUTOMOC OFF)

qt_add_resources(shellvars_test open_shell
    PREFIX "/shell"
    BASE "${CMAKE_CURRENT_LIST_DIR}/../../shell"
    FILES "${CMAKE_CURRENT_LIST_DIR}/../../shell/env_win.rc")

enable_testing()
add_test(NAME shellvars COMMAND shellvars_test)
