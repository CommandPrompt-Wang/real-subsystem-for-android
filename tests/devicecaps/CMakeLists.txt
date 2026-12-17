# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(devicecaps_test LANGUAGES CXX)

# “功能完整性”能力判定测试（DeviceCaps）。
#
#   cmake -S tests/devicecaps -B build/devicecaps -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/devicecaps
#   ./build/devicecaps/devicecaps_test.exe      # 末尾输出 RESULT=OK
#
# 只用 Qt Core：判定的是 SDK/探测输出，不碰界面，也不需要真机。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(devicecaps_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/devicecaps.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/devicecaps.h"
)

target_include_directories(devicecaps_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../adb")

target_link_libraries(devicecaps_test PRIVATE Qt::Core)

enable_testing()
add_test(NAME devicecaps COMMAND devicecaps_test)
