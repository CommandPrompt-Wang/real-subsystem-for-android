# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

cmake_minimum_required(VERSION 3.19)
project(rs4a LANGUAGES CXX)

# 各 tests/* 子工程用 add_test() 注册用例，构建后可用 ctest 统一跑：
#   ctest --test-dir <构建目录> --output-on-failure
enable_testing()

# ELA 需要 C++17（Qt 6 本身也要求 >= 17）
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Network 是 scrcpy 收流链路要的：隧道用 QTcpServer 监听、QTcpSocket 收流。
# Multimedia 是“声音共享”的播放端：QAudioSink（Windows 上走 WASAPI）直接播裸 PCM。
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network OpenGL OpenGLWidgets Sql Multimedia LinguistTools)

qt_standard_project_setup()

# =============================================================================
#  ElaWidgetTools 非侵入接入
# -----------------------------------------------------------------------------
#  ela_widget_tools_mount() 做三件事：
#    1) 把 third_party/ElaWidgetTools 拷成构建树内的暂存副本
#       （子模块本身保持只读，git status 恒为空）
#    2) 在副本上施加 patches/ela-qt611.patch（Qt 6.11 兼容 + ElaContentDialog 崩溃修复）
#    3) add_subdirectory 引入目标 ElaWidgetTools
#
#  暂存步骤按“子模块 SHA + 补丁哈希”幂等，未变化时自动跳过。
#  换 Qt 版本或改补丁后重新 configure 即可。
# =============================================================================
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ElaWidgetTools.cmake)
ela_widget_tools_info()
ela_widget_tools_mount()

qt_add_executable(rs4a
    WIN32 MACOSX_BUNDLE
    main.cpp
    ui/mainwindow.h ui/mainwindow.cpp
    ui/homepage.h ui/homepage.cpp ui/homepage.ui
    ui/widgets/expandabledevicerow.h ui/widgets/expandabledevicerow.cpp
    ui/widgets/adbdevicerow.h ui/widgets/adbdevicerow.cpp
    mdns/mdnsdiscovery.h mdns/mdnsdiscovery.cpp
    mdns/mdnsbrowser.h mdns/mdnsbrowser.cpp
    ui/widgets/mdnsdevicerow.h ui/widgets/mdnsdevicerow.cpp
    ui/widgets/pairingdialog.h ui/widgets/pairingdialog.cpp
    ui/mirrorpage.h ui/mirrorpage.cpp ui/mirrorpage.ui
    ui/mirrorwindow.h ui/mirrorwindow.cpp
    ui/keymapprofile.h ui/keymapprofile.cpp
    ui/keymapeditor.h ui/keymapeditor.cpp
    ui/keymapoverlay.h ui/keymapoverlay.cpp
    ui/settingspage.h ui/settingspage.cpp
    mirror/mirrorsession.h mirror/mirrorsession.cpp
    mirror/keymapmapper.h mirror/keymapmapper.cpp
    mirror/uhidtouchscreen.h mirror/uhidtouchscreen.cpp
    mirror/virtualdisplaycleanup.h
    scrcpy/videodecodeworker.h scrcpy/videodecodeworker.cpp
    scrcpy/yuvconvert.h scrcpy/yuvconvert.cpp
    ui/logpage.h ui/logpage.cpp ui/logpage.ui
    app/notificationwatcher.h app/notificationwatcher.cpp app/notificationsnapshot.cpp
    app/logbus.h app/logbus.cpp
    app/taskbus.h app/taskbus.cpp
    app/bandwidth.h app/bandwidth.cpp
    adb/usblinkspeed.h adb/usblinkspeed.cpp
    ui/widgets/bandwidthchart.h ui/widgets/bandwidthchart.cpp
    app/applauncher.h
    app/sessionbus.h app/sessionbus.cpp
    app/imesuppressor.h app/imesuppressor.cpp
    app/pcsmbcredentials.h app/pcsmbcredentials.cpp
    app/linkedconnections.h app/linkedconnections.cpp
    app/pcdisksession.h app/pcdisksession.cpp
    app/storageforwardcleanup.h
    app/filesystemmount.h app/filesystemmount.cpp
    ui/widgets/notify.h ui/widgets/notify.cpp
    ui/widgets/drawerrow.h ui/widgets/drawerrow.cpp
    ui/widgets/toast.h ui/widgets/toast.cpp
    ui/widgets/dangerpushbutton.h ui/widgets/dangerpushbutton.cpp
    ui/widgets/taskcenter.h ui/widgets/taskcenter.cpp
    ui/widgets/confirmdialog.h ui/widgets/confirmdialog.cpp
    adb/utils.h adb/utils.cpp
    adb/processcleanup.h
    app/appconfig.h app/appconfig.cpp
    app/localization.h app/localization.cpp
    ui/themecontroller.h ui/themecontroller.cpp
    adb/devicestate.h adb/devicestate.cpp
    app/appiconstream.h app/appiconstream.cpp
    app/appiconloader.h app/appiconloader.cpp
    audio/audioplayer.h audio/audioplayer.cpp
    audio/audiorouter.h audio/audiorouter.cpp
    adb/devicecaps.h adb/devicecaps.cpp
    ui/widgets/elateachingtip.h ui/widgets/elateachingtip.cpp
    adb/adbservice.h adb/adbservice.cpp
    adb/devicewatcher.h adb/devicewatcher.cpp
    ui/uistyle.h
    audio/sndcpysession.h audio/sndcpysession.cpp
    app/appwindowmemory.h app/appwindowmemory.cpp
    app/smallwindowcompat.h app/smallwindowcompat.cpp
    scrcpy/scrcpyprotocol.h
    scrcpy/sessioninfo.h
    scrcpy/scrcpystreamparser.h scrcpy/scrcpystreamparser.cpp
    scrcpy/audiostreamparser.h scrcpy/audiostreamparser.cpp
    scrcpy/scrcpyconnection.h scrcpy/scrcpyconnection.cpp
    scrcpy/h26xconfigmerger.h scrcpy/h26xconfigmerger.cpp
    scrcpy/videodecoder.h
    scrcpy/videodecoderfactory.h scrcpy/videodecoderfactory.cpp
    adb/execexception.h adb/execexception.cpp
    shell/pcpathvars.h shell/pcpathvars.cpp
    shell/openshelllauncher.h shell/openshelllauncher.cpp
)

qt_add_translations(
    TARGETS rs4a
    TS_FILES rs4a_zh_CN.ts rs4a_en.ts
)

# 源码按功能分目录存放（ui / adb / app / audio / mdns / mirror / scrcpy）。
# 这里把根目录和各功能目录都加进包含路径，源码里的 #include "xxx.h" 保持
# 原来的写法，不用为了挪目录去改几十处 include。
target_include_directories(rs4a PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/ui/widgets
    ${CMAKE_CURRENT_SOURCE_DIR}/adb
    ${CMAKE_CURRENT_SOURCE_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/audio
    ${CMAKE_CURRENT_SOURCE_DIR}/mdns
    ${CMAKE_CURRENT_SOURCE_DIR}/mirror
    ${CMAKE_CURRENT_SOURCE_DIR}/scrcpy
)

# =============================================================================
#  应用图标
# -----------------------------------------------------------------------------
#  Windows 上图标分两处，缺任一处都会退回系统默认图标：
#    appicon.rc  -> misc/icon.ico     PE 资源：资源管理器 / 快捷方式 / 任务栏钉选
#    appicon.qrc -> misc/png/*.png    Qt 资源：标题栏 / 任务栏 / Alt-Tab
#                                     （main.cpp 里 setWindowIcon 装上）
#  qrc 里只放位图：工程没链 Qt::Svg，QIcon 读不了 svg。
# =============================================================================
set(APP_ICON_ICO "${CMAKE_CURRENT_SOURCE_DIR}/misc/icon.ico")
set(APP_ICON_QRC "${CMAKE_CURRENT_SOURCE_DIR}/appicon.qrc")
foreach(_required IN ITEMS "${APP_ICON_ICO}" "${APP_ICON_QRC}")
    if(NOT EXISTS "${_required}")
        message(FATAL_ERROR "Missing icon assets: ${_required}")
    endif()
endforeach()
unset(_required)

# AUTORCC 默认没开（qt_standard_project_setup 只管 AUTOMOC/AUTOUIC），
# 不显式打开的话 appicon.qrc 会被当普通文件忽略，程序里 :/appicon 全是空路径。
set_target_properties(rs4a PROPERTIES AUTORCC ON)
target_sources(rs4a PRIVATE "${APP_ICON_QRC}")

if(WIN32)
    # .rc 只有 Windows 编译期有意义；其他平台靠 appicon.qrc 的窗口图标。
    enable_language(RC)
    target_sources(rs4a PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/appicon.rc")
    # .rc 引用的 .ico 不在编译器的依赖图里：不显式声明的话，只换图标不碰 .rc
    # 时 rc 不会重编，exe 里留的仍是旧图标。
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/appicon.rc"
        PROPERTIES OBJECT_DEPENDS "${APP_ICON_ICO}")
endif()

target_link_libraries(rs4a
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt::Network
        Qt::OpenGLWidgets
        Qt::Sql
        Qt::Multimedia
)
if(WIN32)
    # dnsapi：Windows 系统 DNS-SD（mDNS 发现）。见 mdnsbrowser.cpp。
    # ws2_32：adb/utils.cpp 里的本地端口体检（winsock bind 探测）。
    target_link_libraries(rs4a PRIVATE dwmapi dnsapi cfgmgr32 advapi32 shell32 ole32 propsys shlwapi uuid ws2_32)
endif()

# =============================================================================
#  FFmpeg（画面解码，必需）
# -----------------------------------------------------------------------------
#  找不到就 configure 失败：缺了它程序能启动，但投屏必然失败，不该留到运行期。
#  查找顺序与 Windows 上的 UCRT 约束见 cmake/FfmpegOptional.cmake。
#  要做无解码构建：-DSCRCPY_REQUIRE_FFMPEG=OFF
# =============================================================================
option(SCRCPY_REQUIRE_FFMPEG "找不到 FFmpeg 就立刻让 configure 失败（关掉则退化为无解码构建）" ON)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FfmpegOptional.cmake)
scrcpy_detect_ffmpeg(SCRCPY_FFMPEG_FOUND SCRCPY_FFMPEG_TARGET SCRCPY_FFMPEG_BIN_DIR)

if(SCRCPY_FFMPEG_FOUND)
    target_link_libraries(rs4a PRIVATE ${SCRCPY_FFMPEG_TARGET})
    # 实现只在找到 FFmpeg 时参与编译：它的 .cpp 里 include 了 libavcodec 的头文件，
    # 缺库时无条件加进源码表必然编译失败。用 target_sources 而不是写进上面的
    # 主列表，就是为了让"有没有 FFmpeg"这件事只在这里分叉一次。
    target_sources(rs4a PRIVATE
        scrcpy/ffmpegvideodecoder.h
        scrcpy/ffmpegvideodecoder.cpp
    )
    # 这个宏同时决定了 videodecoderfactory.cpp 是否把 FFmpeg 实现编进来。
    target_compile_definitions(rs4a PRIVATE SCRCPY_HAVE_FFMPEG=1)
    message(STATUS "Video decoding: FFmpeg enabled")

    # -------------------------------------------------------------------------
    #  把 FFmpeg 的**传递依赖闭包**拷到 exe 旁（仅 Windows）
    # -------------------------------------------------------------------------
    #  exe 只直接导入 avcodec-63.dll / avutil-61.dll，但 avcodec 自己还静态导入
    #  libx264、libx265、zlib……一路下去近九十个 DLL，且都在**进程启动时**就由
    #  loader 解析 —— 晚一步（比如在 main 里 AddDllDirectory）已经来不及。
    #  所以提前摆到 exe 旁边，既不动系统 PATH，构建产物也自包含。
    #  实测 90 个 / 约 180MB。细节与取舍见脚本头部注释。
    #
    #  为什么只在 Windows 上做：Linux 上共享库走 rpath / 系统路径，没有这个问题。
    if(WIN32 AND SCRCPY_FFMPEG_BIN_DIR)
        # 依赖闭包的缓存。放在构建树根、**不分 Debug/Release** —— 闭包是 FFmpeg
        # 安装的属性，与构建类型无关，两种配置共用一份即可。
        #
        # configure 时删掉它：会改变闭包的只有"换 FFmpeg"和"改链接的库"两件事，
        # 前者由脚本内的指纹兜住（见脚本头部），后者必然要改本文件、也就必然触发
        # reconfigure，正好在这里把缓存清掉，逼下次构建重新解析。
        set(_ffmpeg_dll_cache "${CMAKE_BINARY_DIR}/.ffmpeg_dll_cache.txt")
        file(REMOVE "${_ffmpeg_dll_cache}")

        add_custom_command(TARGET rs4a POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                    -DEXE=$<TARGET_FILE:rs4a>
                    -DFFMPEG_BIN=${SCRCPY_FFMPEG_BIN_DIR}
                    -DDEST=$<TARGET_FILE_DIR:rs4a>
                    -DCACHE=${_ffmpeg_dll_cache}
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DeployFfmpegDlls.cmake"
            COMMENT "部署 FFmpeg 运行时 DLL 到 exe 旁"
            VERBATIM
        )
    elseif(WIN32)
        message(WARNING "FFmpeg is enabled but its bin directory could not be resolved; the exe may fail to start without av*.dll")
    endif()
elseif(SCRCPY_REQUIRE_FFMPEG)
    set(_ffmpeg_hint "")
    foreach(_candidate IN ITEMS
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg"
            "E:/rs4a-deps/ffmpeg-min")
        if(EXISTS "${_candidate}/include/libavcodec/avcodec.h")
            string(APPEND _ffmpeg_hint "\nFound a usable FFmpeg tree: ${_candidate}")
        endif()
    endforeach()
    unset(_candidate)

    message(FATAL_ERROR
        "FFmpeg (avcodec/avutil) not found. Video decoding is a required dependency.\n"
        "Point FFMPEG_ROOT at a prefix that has include/libavcodec/avcodec.h and lib/, e.g.\n"
        "    -DFFMPEG_ROOT=E:/rs4a-deps/ffmpeg-min\n"
        "Qt Creator: Projects -> Build -> CMake -> Initial Configuration, add FFMPEG_ROOT, then Run CMake.\n"
        "Other sources: MSYS2 mingw-w64-ucrt-x86_64-ffmpeg (<msys2>/ucrt64, UCRT build only),\n"
        "or build the minimal one with tools/build-minimal-ffmpeg.sh.\n"
        "To build without the decoder on purpose: -DSCRCPY_REQUIRE_FFMPEG=OFF."
        "${_ffmpeg_hint}")
else()
    message(STATUS "Video decoding: FFmpeg not found (SCRCPY_REQUIRE_FFMPEG=OFF), building without decoder")
endif()

# =============================================================================
#  scrcpy server jar 的部署
# -----------------------------------------------------------------------------
# scrcpy 要求 client 与 server 版本**精确相等**（不一致服务端直接拒绝），
# 所以 jar 连同 SHA256SUMS.txt 一起 vendored 在 third_party/scrcpy/。
#
# 推送前它得在本机有个真实文件路径（QProcess 只能传路径，喂不了内存），
# 于是拷到 exe 旁；同时把源码树里的位置编成兜底路径，
# 这样在 IDE 里直接跑尚未部署的构建产物也能用（见 ScrcpyConnection::serverJarPath）。
# =============================================================================
set(SCRCPY_SERVER_JAR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/scrcpy/scrcpy-server-v4.1")
if(NOT EXISTS "${SCRCPY_SERVER_JAR}")
    message(FATAL_ERROR "Missing vendored scrcpy server jar: ${SCRCPY_SERVER_JAR}")
endif()

# =============================================================================
#  sndcpy.apk 的部署（Android 10 的声音转发）
# -----------------------------------------------------------------------------
#  sndcpy 不在 scrcpy server 里：它是独立 APK，需要 adb install。
#  APK 取官方 v1.1 release，许可证一并保存在 third_party/sndcpy-payload/。
#  （SHA-256 4216B69B…；构建工具链要访问 dl.google.com，本机不通，见 README）。
#  与 server jar 一样：拷到 exe 旁，同时把源码树位置编成兜底路径。
# =============================================================================
set(SNDCPY_APK "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sndcpy-payload/sndcpy.apk")
if(NOT EXISTS "${SNDCPY_APK}")
    message(WARNING "Missing sndcpy.apk: ${SNDCPY_APK} - audio forwarding on Android 10 will be unavailable")
else()
    add_custom_command(TARGET rs4a POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${SNDCPY_APK}"
                "$<TARGET_FILE_DIR:rs4a>/sndcpy.apk"
        COMMENT "部署 sndcpy.apk 到 exe 旁"
        VERBATIM
    )
    target_compile_definitions(rs4a PRIVATE
        SNDCPY_APK_FALLBACK="${SNDCPY_APK}"
    )
    install(FILES "${SNDCPY_APK}" DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

target_compile_definitions(rs4a PRIVATE
    SCRCPY_SERVER_JAR_FALLBACK="${SCRCPY_SERVER_JAR}"
)

add_custom_command(TARGET rs4a POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SCRCPY_SERVER_JAR}"
            "$<TARGET_FILE_DIR:rs4a>/scrcpy-server-v4.1"
    COMMENT "部署 scrcpy-server-v4.1 到 exe 旁"
    VERBATIM
)

# Qt SQLite 插件是按需加载的共享库，不会因链接 Qt::Sql 自动复制。
# 若 exe 旁没有 sqldrivers/qsqlite*.dll，AppWindowMemory 的每次 open 都会失败。
if(WIN32)
    get_target_property(_qt_qmake_location Qt6::qmake IMPORTED_LOCATION)
    if(_qt_qmake_location)
        get_filename_component(_qt_bin_dir "${_qt_qmake_location}" DIRECTORY)
        get_filename_component(_qt_prefix_dir "${_qt_bin_dir}" DIRECTORY)
        set(_qt_sql_plugins_dir "${_qt_prefix_dir}/plugins/sqldrivers")
        set(_qt_sql_plugin "${_qt_sql_plugins_dir}/qsqlite.dll")
        if(EXISTS "${_qt_sql_plugin}")
            add_custom_command(TARGET rs4a POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                        "$<TARGET_FILE_DIR:rs4a>/sqldrivers"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt_sql_plugin}"
                        "$<TARGET_FILE_DIR:rs4a>/sqldrivers/qsqlite.dll"
                COMMENT "部署 Qt SQLite 驱动到 exe 旁"
                VERBATIM
            )
        else()
            message(WARNING "Qt SQLite plugin not found: ${_qt_sql_plugin}")
        endif()

        # Qt6Sql 运行时 DLL 同样不会被自动复制：插件 qsqlite.dll 由它加载，
        # 缺了就直接报"找不到 Qt6Sql"起不来（链接了 Qt::Sql 也不会替你拷）。
        set(_qt_sql_runtime "${_qt_bin_dir}/Qt6Sql.dll")
        if(EXISTS "${_qt_sql_runtime}")
            add_custom_command(TARGET rs4a POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt_sql_runtime}"
                        "$<TARGET_FILE_DIR:rs4a>/Qt6Sql.dll"
                COMMENT "部署 Qt6Sql.dll 到 exe 旁"
                VERBATIM
            )
        else()
            message(WARNING "Qt6Sql.dll not found: ${_qt_sql_runtime}")
        endif()

        # Qt Multimedia 的运行时与插件：QAudioSink 不是纯头文件实现，Windows 上
        # 实际后端在 plugins/multimedia/windowsmediaplugin.dll 里。链接了 Qt::Multimedia
        # 也不会自动把它们摆到 exe 旁，缺了就是"没有可用的音频输出设备"。
        set(_qt_mm_runtime "${_qt_bin_dir}/Qt6Multimedia.dll")
        set(_qt_mm_plugins_dir "${_qt_prefix_dir}/plugins/multimedia")
        set(_qt_mm_plugin_dlls
            "${_qt_mm_plugins_dir}/windowsmediaplugin.dll"
            "${_qt_mm_plugins_dir}/ffmpegmediaplugin.dll")
        if(EXISTS "${_qt_mm_runtime}")
            add_custom_command(TARGET rs4a POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt_mm_runtime}"
                        "$<TARGET_FILE_DIR:rs4a>/Qt6Multimedia.dll"
                COMMENT "部署 Qt6Multimedia.dll 到 exe 旁"
                VERBATIM
            )
        else()
            message(WARNING "Qt6Multimedia.dll not found: ${_qt_mm_runtime}")
        endif()
        if(EXISTS "${_qt_mm_plugins_dir}")
            add_custom_command(TARGET rs4a POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                        "$<TARGET_FILE_DIR:rs4a>/multimedia"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${_qt_mm_plugin_dlls}
                        "$<TARGET_FILE_DIR:rs4a>/multimedia"
                COMMENT "部署 Qt 多媒体插件到 exe 旁"
                VERBATIM
            )
        else()
            message(WARNING "Qt multimedia plugin directory not found: ${_qt_mm_plugins_dir}")
        endif()
    endif()
endif()

# =============================================================================
#  链接 ELA：附带把 ElaWidgetTools.dll 部署到 exe 旁
# =============================================================================
ela_widget_tools_link(rs4a)

add_subdirectory(tests/app_launcher)
add_subdirectory(tests/input_router)
add_subdirectory(tests/keymap_mapper)
add_subdirectory(tests/uhid_touchscreen)
add_subdirectory(tests/audio_mixer)
add_subdirectory(tests/async_cleanup)
add_subdirectory(tests/mirror_touch)
add_subdirectory(tests/scrcpy_tunnel)
add_subdirectory(tests/shellvars)
add_subdirectory(tools/input-routing-demo)

include(GNUInstallDirs)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/SmbDeployment.cmake)

# =============================================================================
#  通知 helper（rs4a-notify）
#    WinRT Toast 的 group/tag 能力在 llvm-mingw 里没有投影，编译成一个独立小 exe，
#    主程序用管道喂它。产物落在 exe 旁的 notify/ 下。
# =============================================================================
add_subdirectory(notify)

qt_add_resources(rs4a pinyin_dictionary
    PREFIX "/pinyin"
    BASE "third_party/pinyin-data"
    FILES third_party/pinyin-data/pinyin.txt)

# “打开 Shell”的固定启动脚本；运行时按当前模拟磁盘挂载生成变量文件。
# 其他平台的启动脚本暂未提供，后续再补 env_mac.rc / env_linux.rc。
if(WIN32)
    set(OPEN_SHELL_ENV_RC shell/env_win.rc)
endif()
if(OPEN_SHELL_ENV_RC)
    qt_add_resources(rs4a open_shell
        PREFIX "/shell"
        BASE "shell"
        FILES ${OPEN_SHELL_ENV_RC})
endif()
install(FILES third_party/pinyin-data/LICENSE DESTINATION licenses/pinyin-data)

# 项目与随包分发组件的许可证文本。发行包解压后 LICENSE / NOTICE 位于根目录，
# 其余第三方文本位于 licenses/<组件>/。
install(FILES
    LICENSE
    NOTICE
    DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES licenses/ElaWidgetTools-LICENSE.txt DESTINATION licenses/ElaWidgetTools RENAME LICENSE)
install(FILES licenses/scrcpy-LICENSE.txt DESTINATION licenses/scrcpy RENAME LICENSE)
install(FILES licenses/sndcpy-LICENSE.txt DESTINATION licenses/sndcpy RENAME LICENSE)
install(FILES licenses/Qt-LICENSE.txt DESTINATION licenses/Qt RENAME LICENSE)
install(FILES licenses/FFmpeg-LICENSE.txt DESTINATION licenses/FFmpeg RENAME LICENSE)

install(TARGETS rs4a
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# 与 exe 同目录：ScrcpyConnection::serverJarPath() 找的就是 applicationDirPath()。
install(FILES "${SCRCPY_SERVER_JAR}" DESTINATION ${CMAKE_INSTALL_BINDIR})

qt_generate_deploy_app_script(
    TARGET rs4a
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

# =============================================================================
#  scrcpy 线格式解析器测试（可选，默认开）
#   纯 Qt Core，不依赖 ELA，也不需要真机 —— 手搓字节流覆盖协议。
#   只想构建主程序时：-DSCRCPY_BUILD_PARSER_TEST=OFF
#   也可脱离本工程单独构建：cmake -S tests/scrcpy_parser -B build/scrcpy_parser
# =============================================================================
option(SCRCPY_BUILD_PARSER_TEST "构建 scrcpy 线格式解析器测试" ON)
if(SCRCPY_BUILD_PARSER_TEST)
    add_subdirectory(tests/scrcpy_parser)
endif()

# =============================================================================
#  YAML 设置读写的测试（可选，默认开）
#   纯 Qt Core。覆盖默认值、保存/读取往返、手工编辑、坏值退回、旧 QSettings 迁移。
#   只想构建主程序时：-DAPPCONFIG_BUILD_TEST=OFF
#   也可脱离本工程单独构建：cmake -S tests/appconfig -B build/appconfig
# =============================================================================
option(APPCONFIG_BUILD_TEST "构建 YAML 设置读写测试" ON)
if(APPCONFIG_BUILD_TEST)
    add_subdirectory(tests/appconfig)
endif()

# =============================================================================
#  图标行流解析测试（可选，默认开）
#   纯 Qt Core，不依赖 ELA，也不需要真机 —— 手搓字节流覆盖"半行到达"这类边界。
#   只想构建主程序时：-DAPPICONS_BUILD_TEST=OFF
#   也可脱离本工程单独构建：cmake -S tests/appicons -B build/appicons
# =============================================================================
option(APPICONS_BUILD_TEST "构建图标行流解析测试" ON)
if(APPICONS_BUILD_TEST)
    add_subdirectory(tests/appicons)
endif()

# =============================================================================
#  “设备断开”文本判定测试（可选，默认开）
#   纯 Qt Core，不依赖 ELA，也不需要真机。
#   正例（adb 报 not found / offline / error: closed，会话报对端关闭）和
#   负例（adb 守护进程挂了、启动阶段 refused、超时、取消）都要钉住 —— 误报更糟。
#   只想构建主程序时：-DDEVICESTATE_BUILD_TEST=OFF
#   也可脱离本工程单独构建：cmake -S tests/devicestate -B build/devicestate
# =============================================================================
option(DEVICESTATE_BUILD_TEST "构建设备断开文本判定测试" ON)
if(DEVICESTATE_BUILD_TEST)
    add_subdirectory(tests/devicestate)
endif()

# =============================================================================
#  设备能力判定测试（可选，默认开）
#   纯 Qt Core，不依赖 ELA，也不需要真机。
#   SDK 边界（28/29/30/32/33）、强制混合、uiautomator/UHID 缺失都要钉住。
#   只想构建主程序时：-DDEVICECAPS_BUILD_TEST=OFF
#   也可脱离本工程单独构建：cmake -S tests/devicecaps -B build/devicecaps
# =============================================================================
option(DEVICECAPS_BUILD_TEST "构建设备能力判定测试" ON)
if(DEVICECAPS_BUILD_TEST)
    add_subdirectory(tests/devicecaps)
endif()

# =============================================================================
#  小窗适配目标列表测试（可选，默认开）
#    纯 Qt Core + Sql，不需要真机：预设型号、通配符/校验、设备 ID、删空不重建预设。
# =============================================================================
option(SMALLWINDOWCOMPAT_BUILD_TEST "构建小窗适配目标列表测试" ON)
if(SMALLWINDOWCOMPAT_BUILD_TEST)
    add_subdirectory(tests/smallwindowcompat)
endif()

# =============================================================================
#  mDNS 服务聚合测试（可选，默认开）
#  纯 Qt Core：只测实例名解析与“连接/配对按 IP 聚合”，不碰网络、不需要真机。
#  只想构建主程序时：-DMDNS_BUILD_TEST=OFF
#  也可脱离本工程单独构建：cmake -S tests/mdnsdiscovery -B build/mdnsdiscovery
# =============================================================================
option(MDNS_BUILD_TEST "构建 mDNS 设备聚合测试" ON)
if(MDNS_BUILD_TEST)
    add_subdirectory(tests/mdnsdiscovery)
endif()

# =============================================================================
#  通知 helper 的 JSON 协议解析测试（可选，默认开）
#    纯标准 C++：helper 的入参是自家协议（一层扁平对象、值全是字符串），
#    解析器手写，这里钉住转义 / \u → UTF-8 / 代理对 / 坏输入必须报错。
#    只想构建主程序时：-DNOTIFY_BUILD_TEST=OFF
#    也可脱离本工程单独构建：cmake -S tests/notify_json -B build/notify_json
# =============================================================================
option(NOTIFY_BUILD_TEST "构建通知 helper 的 JSON 协议解析测试" ON)
if(NOTIFY_BUILD_TEST)
    add_subdirectory(tests/notify_json)
endif()

# =============================================================================
#  视频解码链路测试（可选，需要 FFmpeg）
#    用已知颜色的码流把“Annex-B → YUV → RGB”整条算路钉死 —— 不需要真机、不需要窗口。
#    没有 FFmpeg 时**不加入**：这个目标离开 FFmpeg 就没有可测的东西。
#    单独构建见 tests/scrcpy_decoder/CMakeLists.txt 顶部。
# =============================================================================
option(SCRCPY_BUILD_DECODER_TEST "构建 scrcpy 视频解码链路测试（需要 FFmpeg）" ON)
if(SCRCPY_BUILD_DECODER_TEST)
    if(SCRCPY_FFMPEG_FOUND)
        add_subdirectory(tests/scrcpy_decoder)
    else()
        message(STATUS "Skipping scrcpy decoder test: FFmpeg not found")
    endif()
endif()

add_subdirectory(tests/notification_snapshot)
