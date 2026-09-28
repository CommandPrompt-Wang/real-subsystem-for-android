cmake_minimum_required(VERSION 3.19)
project(RealSubsystem4Android LANGUAGES CXX)

# ELA 需要 C++17（Qt 6 本身也要求 >= 17）
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets LinguistTools)

qt_standard_project_setup()

# =============================================================================
#  ElaWidgetTools 非侵入接入
# -----------------------------------------------------------------------------
#  ela_widget_tools_mount() 做三件事：
#    1) 把 third_party/ElaWidgetTools 拷成构建树内的暂存副本
#       （子模块本身保持只读，git status 恒为空）
#    2) 在副本上施加 patches/ela-qt611.patch（Qt 6.11 兼容修复）
#    3) add_subdirectory 引入目标 ElaWidgetTools
#
#  暂存步骤按「子模块 SHA + 补丁哈希」幂等，未变化时自动跳过。
#  换 Qt 版本或改补丁后重新 configure 即可。
# =============================================================================
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ElaWidgetTools.cmake)
ela_widget_tools_info()
ela_widget_tools_mount()

qt_add_executable(RealSubsystem4Android
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
)

qt_add_translations(
    TARGETS RealSubsystem4Android
    TS_FILES RealSubsystem4Android_zh_CN.ts
)

target_link_libraries(RealSubsystem4Android
    PRIVATE
        Qt::Core
        Qt::Widgets
)

# =============================================================================
#  链接 ELA：附带把 ElaWidgetTools.dll 部署到 exe 旁
# =============================================================================
ela_widget_tools_link(RealSubsystem4Android)

include(GNUInstallDirs)

install(TARGETS RealSubsystem4Android
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET RealSubsystem4Android
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

# =============================================================================
#  ELA 接入冒烟测试（可选，默认开）
#    离屏渲染 ElaWindow 应用壳 + 打印主题色，末尾输出 RESULT=OK。
#    只想构建主程序时：-DELA_BUILD_SMOKE=OFF
#    也可脱离本工程单独构建：cmake -S tests/smoke -B build/smoke
# =============================================================================
option(ELA_BUILD_SMOKE "构建 ElaWidgetTools 接入冒烟测试" ON)
if(ELA_BUILD_SMOKE)
    add_subdirectory(tests/smoke)
endif()
