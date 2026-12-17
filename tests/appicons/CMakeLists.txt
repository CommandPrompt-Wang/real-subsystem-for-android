# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(appicons_test LANGUAGES CXX)

# 图标行流解析测试（AppIconStream）。
#
#   cmake -S tests/appicons -B build/appicons -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/appicons
#   ./build/appicons/appicons_test.exe            # 末尾输出 RESULT=OK
#
# 只用 Qt Core：解析的是服务端 stdout 文本，不碰界面，也不需要真机。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(appicons_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appiconstream.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appiconstream.h"
)

target_include_directories(appicons_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../app")

target_link_libraries(appicons_test PRIVATE Qt::Core)

enable_testing()
add_test(NAME appicons COMMAND appicons_test)
