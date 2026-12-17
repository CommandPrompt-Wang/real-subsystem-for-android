# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# =============================================================================
#  可选地发现 FFmpeg（libavcodec + libavutil）
# -----------------------------------------------------------------------------
#  为什么必须做成"可选"：FFmpeg 是重依赖，没装时**必须**仍然能 configure、
#  能构建、能运行主程序 —— 只是画面提示"解码器未就绪"。把可选依赖做成硬依赖，
#  是这类工程最容易踩的坑（换台机器就编不过）。
#
#  ⚠️ CRT 必须一致（Windows 上最容易翻车的一点）
#
#  Qt 6.11 的 llvm-mingw 是 **UCRT** 版 —— 实测 Qt6Core.dll 导入的是
#  api-ms-win-crt-*.dll。FFmpeg 也必须是 UCRT，否则 malloc/free、FILE* 跨 CRT
#  会炸（链得上、跑起来崩，最难查）。
#
#  因此 Windows 上**不要**用 vcpkg 的 x64-mingw-* triplet：那是 mingw-w64 gcc
#  编的 MSVCRT 版本。推荐 MSYS2 的 UCRT 包：
#
#      pacman -S mingw-w64-ucrt-x86_64-ffmpeg
#      # 之后把 CMAKE_PREFIX_PATH/FFMPEG_ROOT 指向 <msys2>/ucrt64
#
#  Linux 上直接用发行版包（libavcodec-dev 等），走 pkg-config 即可。
#
#  ## 但 Windows 上更推荐：自编“只留解码”的最小 FFmpeg
#
#  MSYS2 的 ffmpeg 包是**全能包**：它把 x264/x265/aom/SvtAv1Enc/rav1e/vpx/xvid/
#  jxl/cairo/glib/rsvg/openjpeg/webp/theora/vorbis/lame/opus/speex/gsm/amr……
#  全部编成独立共享库，并**硬链接进 avcodec 的导入表**。实测 avcodec-63.dll 有
#  50 条 DLL 导入，于是只要加载 avcodec，这近九十个 DLL 就一个都不能少
#  （都在进程启动时由 loader 解析，晚一步 AddDllDirectory 来不及）。代价：
#
#      依赖闭包      90 个 DLL / 113 MB
#      POST_BUILD    每次构建 41 秒（GET_RUNTIME_DEPENDENCIES 递归解析整条链）
#
#  而我们只做 H.264/H.265 **解码**，上面那几十个编解码器一个都用不上。
#  用 tools/build-minimal-ffmpeg.sh 自编一个之后（实测）：
#
#      avcodec-63.dll  3.38 MB   导入表 13 条，外部编解码器依赖 0
#      avutil-61.dll   0.84 MB
#      POST_BUILD      0.16 秒
#
#  顺带：License 从 GPL 变 **LGPL v2.1+**，再分发更省心。用法见脚本头部注释。
#
#  发现顺序（先精确、后宽松）：
#    1. FFMPEG_ROOT     —— 显式指定的树，路径完全由调用方负责
#    2. pkg-config      —— Linux 发行版包 / 装了 .pc 的 Windows 树（MSYS2 ucrt64）
#    3. 默认搜索路径    —— 吃 CMAKE_PREFIX_PATH，兜底
#
#  ⚠️ 切换 FFMPEG_ROOT 时要清掉 exe 旁上一次部署留下的 DLL。那些旧 DLL 不会自己
#  消失，而它们的存在会让 GET_RUNTIME_DEPENDENCIES 继续沿着旧闭包解析 ——
#  "最小化"就白做了。
# =============================================================================

include_guard(GLOBAL)

# scrcpy_detect_ffmpeg(<found_var> <target_var> <bin_var>)
#
# 找到时：<found_var> = TRUE，<target_var> = 可直接 target_link_libraries 的目标名，
#        <bin_var>   = 运行时 DLL 所在目录（Windows 上用来把依赖闭包拷到 exe 旁）。
# 没找到：<found_var> = FALSE，<target_var> = ""，<bin_var> = ""。
function(scrcpy_detect_ffmpeg found_var target_var bin_var)
    set(_found FALSE)
    set(_target "")

    # 把 INTERFACE 目标做成幂等的。
    #
    # 这个函数会被多个目录各调用一次（主工程、以及 tests/scrcpy_decoder 这类子目录），
    # 而 IMPORTED GLOBAL 目标是**全局**的 —— 重复 add_library 同名目标会直接 configure 失败。
    # 因此只在目标不存在时创建；已存在则直接复用（参数本来就相同）。
    function(_scrcpy_make_ffmpeg_interface_target inc avcodec avutil)
        if(TARGET scrcpy_ffmpeg)
            return()
        endif()
        add_library(scrcpy_ffmpeg INTERFACE IMPORTED GLOBAL)
        target_include_directories(scrcpy_ffmpeg INTERFACE "${inc}")
        target_link_libraries(scrcpy_ffmpeg INTERFACE "${avcodec}" "${avutil}")
    endfunction()

    # ---- 环境变量兜底 --------------------------------------------------------
    #  Qt Creator 的 Kit 不会替我们传 -DFFMPEG_ROOT，命令行构建又会把缓存值写进
    #  自己的 build 目录 —— 两边一旦不一致，就会"我这边能解码、IDE 里编出来却说
    #  没找到 FFmpeg"。这里在 cache 没指定时读同名环境变量，让 IDE 和命令行
    #  吃同一份配置（设一次用户环境变量，重启 Qt Creator 即可）。
    if(NOT FFMPEG_ROOT AND DEFINED ENV{FFMPEG_ROOT})
        set(FFMPEG_ROOT "$ENV{FFMPEG_ROOT}" CACHE PATH "FFmpeg 前缀（含 include/ 与 lib/）")
        message(STATUS "FFmpeg: using FFMPEG_ROOT from environment -> ${FFMPEG_ROOT}")
    endif()

    # ---- 1) 显式指定的树：只用它里面的路径，不混默认路径 ----
    if(FFMPEG_ROOT)
        # 必须先清掉缓存，否则换了 FFMPEG_ROOT 也不生效。
        #
        # find_path / find_library 的结果是**写进 CMakeCache 的**：只要变量已经存在，
        # 它们就直接返回缓存值、根本不重新搜索。所以从 MSYS2 的 ucrt64 换成自编的
        # 精简前缀时，_ff_inc / _ff_avcodec / _ff_avutil 仍会指回旧树 —— 而且不报错，
        # 只是"静默地继续用旧的"，非常难查（踩过一次：改了 FFMPEG_ROOT，部署脚本
        # 还在按旧闭包拷 80 个 DLL）。
        #
        # 清掉再 find 是安全的：代价只是几次文件系统探测（reconfigure 时才跑）。
        unset(_ff_inc CACHE)
        unset(_ff_avcodec CACHE)
        unset(_ff_avutil CACHE)

        find_path(_ff_inc libavcodec/avcodec.h
            PATHS "${FFMPEG_ROOT}/include" NO_DEFAULT_PATH)
        find_library(_ff_avcodec NAMES avcodec libavcodec
            PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
        find_library(_ff_avutil NAMES avutil libavutil
            PATHS "${FFMPEG_ROOT}/lib" NO_DEFAULT_PATH)
        if(_ff_inc AND _ff_avcodec AND _ff_avutil)
            _scrcpy_make_ffmpeg_interface_target("${_ff_inc}" "${_ff_avcodec}" "${_ff_avutil}")
            set(_found TRUE)
            set(_target scrcpy_ffmpeg)
            message(STATUS "FFmpeg: using FFMPEG_ROOT -> ${FFMPEG_ROOT}")
        else()
            message(WARNING "FFMPEG_ROOT is set but avcodec/avutil were not found under it: ${FFMPEG_ROOT}")
        endif()
    endif()

    # ---- 2) pkg-config：Linux 与 MSYS2 的主路径 ----
    if(NOT _found)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(SCRCPY_FFMPEG QUIET IMPORTED_TARGET libavcodec libavutil)
            if(SCRCPY_FFMPEG_FOUND)
                set(_found TRUE)
                set(_target PkgConfig::SCRCPY_FFMPEG)
                message(STATUS "FFmpeg: using pkg-config (${SCRCPY_FFMPEG_VERSION})")
            endif()
        else()
            message(STATUS "FFmpeg: pkg-config not available, skipping that lookup")
        endif()
    endif()

    # ---- 3) 默认搜索路径（CMAKE_PREFIX_PATH 等）兜底 ----
    if(NOT _found)
        find_path(_ff_inc libavcodec/avcodec.h)
        find_library(_ff_avcodec NAMES avcodec libavcodec)
        find_library(_ff_avutil NAMES avutil libavutil)
        if(_ff_inc AND _ff_avcodec AND _ff_avutil)
            _scrcpy_make_ffmpeg_interface_target("${_ff_inc}" "${_ff_avcodec}" "${_ff_avutil}")
            set(_found TRUE)
            set(_target scrcpy_ffmpeg)
            message(STATUS "FFmpeg: using default search path -> ${_ff_inc}")
        endif()
    endif()

    # ---- 运行时 DLL 目录：由找到的导入库反推 ----
    #
    #  MSYS2 的布局是 <root>/lib/libavcodec.dll.a + <root>/bin/avcodec-63.dll，
    #  所以拿到 .dll.a 的路径就能推回 <root>/bin。这么做而不是拼 FFMPEG_ROOT：
    #  这样无论走的是 FFMPEG_ROOT 还是默认搜索路径，推导逻辑都成立。
    set(_bin "")
    if(_ff_avcodec)
        get_filename_component(_ff_libdir "${_ff_avcodec}" DIRECTORY)
        get_filename_component(_ff_root "${_ff_libdir}" DIRECTORY)
        if(EXISTS "${_ff_root}/bin")
            set(_bin "${_ff_root}/bin")
        endif()
    elseif(SCRCPY_FFMPEG_LIBDIR)
        # pkg-config 分支（Linux 发行版包）：同样由 libdir 推 bin，纯属顺手，
        # Windows 上不会走到这里。
        list(GET SCRCPY_FFMPEG_LIBDIR 0 _ff_pkg_libdir)
        get_filename_component(_ff_root "${_ff_pkg_libdir}" DIRECTORY)
        if(EXISTS "${_ff_root}/bin")
            set(_bin "${_ff_root}/bin")
        endif()
    endif()

    set(${found_var} ${_found} PARENT_SCOPE)
    set(${target_var} "${_target}" PARENT_SCOPE)
    set(${bin_var} "${_bin}" PARENT_SCOPE)
endfunction()
