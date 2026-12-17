# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(mdnsdiscovery_test LANGUAGES CXX)

# mDNS 服务聚合测试（MdnsDiscovery）。
#
#   cmake -S tests/mdnsdiscovery -B build/mdnsdiscovery -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/mdnsdiscovery
#   ./build/mdnsdiscovery/mdnsdiscovery_test.exe      # 末尾输出 RESULT=OK
#
# 纯 Qt Core：不碰 Win32 DNS-SD、不需要真机。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(mdnsdiscovery_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../mdns/mdnsdiscovery.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../mdns/mdnsdiscovery.h"
)

target_include_directories(mdnsdiscovery_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../mdns")

target_link_libraries(mdnsdiscovery_test PRIVATE Qt::Core)

enable_testing()
add_test(NAME mdnsdiscovery COMMAND mdnsdiscovery_test)
