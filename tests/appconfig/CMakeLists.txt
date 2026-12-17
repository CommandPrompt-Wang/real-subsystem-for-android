# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(appconfig_test LANGUAGES CXX)

# YAML 设置的读写测试。
#
#   cmake -S tests/appconfig -B build/appconfig -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/appconfig
#   ./build/appconfig/appconfig_test.exe        # 末尾输出 RESULT=OK
#
# 只用 Qt Core：配置的读写不涉及界面，也不需要真机。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(appconfig_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appconfig.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appconfig.h"
)

target_include_directories(appconfig_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../app")

target_link_libraries(appconfig_test PRIVATE Qt::Core)

enable_testing()
add_test(NAME appconfig COMMAND appconfig_test)
