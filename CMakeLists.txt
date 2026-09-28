# =============================================================================
#  RealSubsystem4Android
# -----------------------------------------------------------------------------
#  本仓库目前的职责：把 ElaWidgetTools（Fluent/WinUI3 风格的 Qt Widgets
#  控件库）以「git 子模块 + 非侵入补丁」的方式部署好，供主项目接入。
#
#  子模块 third_party/ElaWidgetTools 始终保持在 pin 住的上游提交上，
#  不做任何本地修改；Qt 6.11 兼容补丁只施加到构建树内的暂存副本上。
#  详见 README.md 与 cmake/ElaWidgetTools.cmake。
#
#  构建（先确认 Qt 路径）：
#     cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
#           -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/mingw_64
#     cmake --build build
# =============================================================================
cmake_minimum_required(VERSION 3.21)

project(RealSubsystem4Android LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ELA 是一个 Qt Widgets 库，这三个开关要由父作用域打开
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
    # 源码里有中文注释，避免 C4819
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# -----------------------------------------------------------------------------
#  ElaWidgetTools 非侵入接入
#    ela_widget_tools_info()  打印子模块/补丁/暂存目录状态（含子模块是否干净）
#    ela_widget_tools_mount() 暂存子模块 -> 施加补丁 -> 引入目标 ElaWidgetTools
# -----------------------------------------------------------------------------
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ElaWidgetTools.cmake)

ela_widget_tools_info()
ela_widget_tools_mount()

# -----------------------------------------------------------------------------
#  接入冒烟测试：验证「子模块 + 补丁 + 链接 + 运行」链路完好
#  关掉：-DELA_BUILD_SMOKE=OFF
# -----------------------------------------------------------------------------
option(ELA_BUILD_SMOKE "构建 ElaWidgetTools 接入冒烟测试" ON)
if(ELA_BUILD_SMOKE)
    add_subdirectory(tests/smoke)
endif()

# =============================================================================
#  主项目接入点
# -----------------------------------------------------------------------------
#  主项目建好后，在下面 add_subdirectory() 引入，然后对每个用到 ELA 控件的
#  可执行目标调用 ela_widget_tools_link()。它会一并完成：
#     1) target_link_libraries(<target> PRIVATE ElaWidgetTools)
#     2) Windows 上把 ElaWidgetTools.dll 拷到 exe 旁边（避免运行时找不到）
#
#  示例：
#     add_subdirectory(src/app)              # 你的主项目
#     ela_widget_tools_link(my_app)          # 链接 + 部署 DLL
#
#  注意：ElaWidgetTools 是逐控件自绘 + 逐控件注入 style 的实现
#  （不是全局 QProxyStyle），因此标准 QWidget 不会被自动主题化，
#  需要 Fluent 外观的地方要使用 Ela 版控件（ElaPushButton / ElaTableView ...）。
# =============================================================================
