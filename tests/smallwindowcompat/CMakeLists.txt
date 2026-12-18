# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(smallwindowcompat_test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Sql)

add_executable(smallwindowcompat_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../app/smallwindowcompat.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/smallwindowcompat.h"
)

target_include_directories(smallwindowcompat_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../app")

target_link_libraries(smallwindowcompat_test PRIVATE Qt::Core Qt::Sql)

enable_testing()
add_test(NAME smallwindowcompat COMMAND smallwindowcompat_test)
