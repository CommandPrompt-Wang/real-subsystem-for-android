# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(notify_json_test LANGUAGES CXX)

# 通知 helper（rs4a-notify）的 JSON 协议解析测试。
#
#   cmake -S tests/notify_json -B build/notify_json -G Ninja
#   cmake --build build/notify_json
#   ./build/notify_json/notify_json_test.exe      # 末尾输出 RESULT=OK
#
# helper 的入参是自家协议，所以解析器是手写的：这里钉住转义、\u → UTF-8、
# 代理对，以及"坏输入必须报错"（静默丢字段比直接报错更难查）。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(notify_json_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../notify/src/json.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../notify/src/json.h"
)

target_include_directories(notify_json_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../notify/src")

if(MSVC)
    target_compile_options(notify_json_test PRIVATE /W4 /utf-8)
else()
    target_compile_options(notify_json_test PRIVATE -Wall -Wextra)
endif()

if(MINGW)
    # 纯标准 C++ 的小测试：静态链接，跑 ctest 时不依赖 PATH 里有 libc++/libunwind。
    target_link_options(notify_json_test PRIVATE -static)
endif()

enable_testing()
add_test(NAME notify_json COMMAND notify_json_test)
