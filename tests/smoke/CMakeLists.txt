# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.21)
project(ela_smoke LANGUAGES CXX)

# 用独立构建目录即可，例如：
#   cmake -S tests/smoke -B build/smoke -G Ninja -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/mingw_64
#   cmake --build build/smoke
#   ./build/smoke/ela_smoke.exe      # 正常退出并生成 smoke_light.png / smoke_dark.png / smoke.log
#   ./build/smoke/ela_smoke.exe --toast-stack
#       ← 只跑提示条的自动消失回归（含连弹堆叠、界面线程卡死、最小化窗口、
#         ElaWindow 宿主四种场景，约 80s，结果写 toast_stack.log）

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# LogBus 是 QObject，独立构建时没有 moc 产物会缺 vtable 而链接失败
# （主工程由 qt_standard_project_setup() 打开）。
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Sql)

# ---------------------------------------------------------------------------
#  非侵入接入 ELA：暂存子模块 + 打 Qt6.11 补丁 + 引入目标
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/ElaWidgetTools.cmake")
ela_widget_tools_info()
ela_widget_tools_mount()

add_executable(ela_smoke main.cpp
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/mirrorwindow.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/mirrorwindow.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapprofile.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapprofile.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapeditor.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapeditor.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapoverlay.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/keymapoverlay.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../mirror/keymapmapper.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../mirror/keymapmapper.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../scrcpy/yuvconvert.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../scrcpy/yuvconvert.h"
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
    # 提示条的"到点自动消失"是纯动画 + 定时器逻辑，能离屏复现（--toast-stack）。
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/toast.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/toast.h"
    # 任务中心：图标居中 / 三种状态（转圈·完成·失败）都要能离屏断言。
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/taskcenter.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/taskcenter.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/elateachingtip.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets/elateachingtip.h"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/taskbus.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../../app/taskbus.h"
)
target_include_directories(ela_smoke PRIVATE
    "${ELA_STAGE_DIR}/ElaWidgetTools"
    "${CMAKE_CURRENT_LIST_DIR}/../.."
    "${CMAKE_CURRENT_LIST_DIR}/../../adb"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui"
    "${CMAKE_CURRENT_LIST_DIR}/../../ui/widgets"
    "${CMAKE_CURRENT_LIST_DIR}/../../app")
ela_widget_tools_link(ela_smoke)
target_link_libraries(ela_smoke PRIVATE Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Sql)

# adb/utils.cpp 里的本地端口体检会调 winsock 的 bind()；
# elateachingtip.cpp 用 DwmSetWindowAttribute 关掉窗口圆角/描边。
if(WIN32)
    target_link_libraries(ela_smoke PRIVATE ws2_32 dwmapi shell32 ole32 propsys shlwapi uuid)
endif()

enable_testing()
qt_add_resources(ela_smoke pinyin_test_dictionary
    PREFIX "/pinyin"
    BASE "../../third_party/pinyin-data"
    FILES ../../third_party/pinyin-data/pinyin.txt)
add_test(NAME pinyin_search COMMAND ela_smoke --pinyin-search)
add_test(NAME ela_smoke COMMAND ela_smoke)
add_test(NAME ela_appbar_close COMMAND ela_smoke --appbar-close)
add_test(NAME mirror_resize_mask COMMAND ela_smoke --resize-mask)
add_test(NAME keymap_editor COMMAND ela_smoke --keymap-editor)
add_test(NAME keymap_toggle COMMAND ela_smoke --keymap-toggle)
add_test(NAME keymap_close_prompt COMMAND ela_smoke --keymap-close-prompt)
add_test(NAME keymap_mouse_lock COMMAND ela_smoke --keymap-mouse-lock)
add_test(NAME keymap_pinch COMMAND ela_smoke --keymap-pinch)
add_test(NAME keymap_look_props COMMAND ela_smoke --keymap-look-props)
add_test(NAME keymap_key_repeat COMMAND ela_smoke --keymap-key-repeat)
set_tests_properties(mirror_resize_mask PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_editor PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_toggle PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_close_prompt PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_mouse_lock PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_pinch PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_look_props PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(keymap_key_repeat PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
set_tests_properties(ela_appbar_close PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# 离屏渲染：headless 环境（CI / 远程会话）也能跑，不弹真实窗口。
set_tests_properties(ela_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Exercise the Windows 11 native style, where pixel-sized fonts previously
# produced QFont::setPointSize(-1). Offscreen does not use that style plugin.
if(WIN32)
    add_test(NAME native_combo_font COMMAND ela_smoke --native-combo-font)
    set_tests_properties(native_combo_font PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows")
endif()
