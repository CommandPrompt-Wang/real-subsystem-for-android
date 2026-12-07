cmake_minimum_required(VERSION 3.21)
project(ela_smoke LANGUAGES CXX)

# 用独立构建目录即可，例如：
#   cmake -S tests/smoke -B build/smoke -G Ninja -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/mingw_64
#   cmake --build build/smoke
#   ./build/smoke/ela_smoke.exe      # 正常退出并生成 smoke_light.png / smoke_dark.png / smoke.log

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# LogBus 是 QObject，独立构建时没有 moc 产物会缺 vtable 而链接失败
# （主工程由 qt_standard_project_setup() 打开）。
set(CMAKE_AUTOMOC ON)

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

add_executable(ela_smoke main.cpp
    # 顺手把 Utils::resolveAdbExecutable() 这种纯逻辑带进来做断言：
    # 它不碰设备、不碰网络，却决定了"设置里填的 adb 路径到底会不会生效"。
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/utils.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/utils.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/execexception.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../adb/execexception.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appconfig.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/appconfig.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/logbus.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/logbus.h"
)
target_include_directories(ela_smoke PRIVATE
    "${ELA_STAGE_DIR}/ElaWidgetTools"
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../adb"
    "${CMAKE_CURRENT_LIST_DIR}/../../app")
ela_widget_tools_link(ela_smoke)

enable_testing()
add_test(NAME ela_smoke COMMAND ela_smoke)
# 离屏渲染：headless 环境（CI / 远程会话）也能跑，不弹真实窗口。
set_tests_properties(ela_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
