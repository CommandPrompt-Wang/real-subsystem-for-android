# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# scrcpy 线格式解析器的独立测试。
#
# 刻意只依赖 Qt Core、不依赖 ELA，也不需要真机 —— 手搓字节流即可覆盖协议。
#
#   cmake -S tests/scrcpy_parser -B build/scrcpy_parser -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/scrcpy_parser
#   ./build/scrcpy_parser/scrcpy_parser_test.exe      # 末尾输出 RESULT=OK
#
# 也可以作为子目录加进主工程（见根 CMakeLists.txt 的 SCRCPY_BUILD_PARSER_TEST）。
cmake_minimum_required(VERSION 3.19)
project(scrcpy_parser_test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ScrcpyStreamParser 是 QObject，有 signals —— 没有 moc 产物就会缺
# staticMetaObject / vtable 而链接失败。主工程那边由 qt_standard_project_setup() 打开。
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

set(SCRCPY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../scrcpy")

add_executable(scrcpy_parser_test
    main.cpp
    "${SCRCPY_DIR}/scrcpystreamparser.cpp"
    "${SCRCPY_DIR}/scrcpystreamparser.h"
    "${SCRCPY_DIR}/audiostreamparser.cpp"
    "${SCRCPY_DIR}/audiostreamparser.h"
    "${SCRCPY_DIR}/scrcpyprotocol.h"
    "${SCRCPY_DIR}/h26xconfigmerger.cpp"
    "${SCRCPY_DIR}/h26xconfigmerger.h"
)

# 解析器自身按 "scrcpyprotocol.h" 这种同目录风格 include，所以带上 scrcpy/ 目录。
target_include_directories(scrcpy_parser_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${SCRCPY_DIR}"
)

target_link_libraries(scrcpy_parser_test PRIVATE Qt::Core)

enable_testing()
add_test(NAME scrcpy_parser COMMAND scrcpy_parser_test)
