cmake_minimum_required(VERSION 3.21)
project(ela_smoke LANGUAGES CXX)

# 用独立构建目录即可，例如：
#   cmake -S tests/smoke -B build/smoke -G Ninja -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/mingw_64
#   cmake --build build/smoke
#   ./build/smoke/ela_smoke.exe      # 正常退出并生成 smoke_light.png / smoke_dark.png / smoke.log

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# ---------------------------------------------------------------------------
#  非侵入接入 ELA：暂存子模块 + 打 Qt6.11 补丁 + 引入目标
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/ElaWidgetTools.cmake")
ela_widget_tools_info()
ela_widget_tools_mount()

add_executable(ela_smoke main.cpp)
target_include_directories(ela_smoke PRIVATE "${ELA_STAGE_DIR}/ElaWidgetTools")
ela_widget_tools_link(ela_smoke)
