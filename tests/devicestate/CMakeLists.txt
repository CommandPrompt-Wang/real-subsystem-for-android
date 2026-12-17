# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(devicestate_test LANGUAGES CXX)

# “设备断开”文本判定测试（DeviceState）。
#
#   cmake -S tests/devicestate -B build/devicestate -G Ninja -DCMAKE_PREFIX_PATH=<Qt>
#   cmake --build build/devicestate
#   ./build/devicestate/devicestate_test.exe      # 末尾输出 RESULT=OK
#
# 只用 Qt Core：判定的是 adb / 会话的文本，不碰界面，也不需要真机。
# 其中两条用例使用本机真实序列号与无线地址，取自仓库根目录的 testconfig.local
# （不入库，格式见 README“测试配置”）；文件缺失时测试以退出码 2 报错。

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(devicestate_test
    main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/devicestate.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/devicestate.h"
)

target_include_directories(devicestate_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../adb")

target_link_libraries(devicestate_test PRIVATE Qt::Core)

# 本机私有测试值的位置：仓库根目录的 testconfig.local（已在 .gitignore 中）。
# 也可在运行前用环境变量 RS4A_TESTCONFIG 覆盖。
get_filename_component(RS4A_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
target_compile_definitions(devicestate_test PRIVATE
    RS4A_TESTCONFIG_PATH="${RS4A_REPO_ROOT}/testconfig.local")

enable_testing()
add_test(NAME devicestate COMMAND devicestate_test)
