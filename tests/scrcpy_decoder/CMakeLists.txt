# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# 视频解码链路的独立测试（FFmpeg → YUV 帧 → RGB 位图）。
#
# 为什么值得单独一个目标：这是整条投屏链路里**唯一**没法靠"看代码"确认的部分 ——
# 色彩矩阵、色度上采样、stride 定位、编码器映射，写错了都会得到"能出画面但不对"
# 的结果，在真机上很难一眼断定是编码的问题还是渲染的问题。这里用**已知颜色的码流**
# 把整条算路钉死，不需要真机、不需要窗口。
#
# 前提：本机有 FFmpeg（否则连编都不该编 —— 见下方 FATAL_ERROR）。
#   单独构建：
#     cmake -S tests/scrcpy_decoder -B build/scrcpy_decoder -G Ninja ^
#           -DCMAKE_PREFIX_PATH=<Qt> -DFFMPEG_ROOT=<msys2>/ucrt64
#     cmake --build build/scrcpy_decoder
#     # 运行前要让加载器找得到 av*.dll（两种办法任选）：
#     #   set PATH=<msys2>\ucrt64\bin;%PATH%
#     #   或把 build/.../rs4a.exe 旁的 DLL 拷来
#     ./build/scrcpy_decoder/scrcpy_decoder_test.exe      # 末尾输出 RESULT=OK
#
# 也可以作为子目录加进主工程（见根 CMakeLists.txt 的 SCRCPY_BUILD_DECODER_TEST）。
cmake_minimum_required(VERSION 3.19)
project(scrcpy_decoder_test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

# 复用主工程的 FFmpeg 发现逻辑（含 Windows 上的 UCRT 约束与推导规则），
# 免得"测试能编、主工程编不出"这种两套规则打架的事。
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/FfmpegOptional.cmake")
scrcpy_detect_ffmpeg(SCRCPY_FFMPEG_FOUND SCRCPY_FFMPEG_TARGET SCRCPY_FFMPEG_BIN_DIR)

if(NOT SCRCPY_FFMPEG_FOUND)
    message(FATAL_ERROR
        "scrcpy_decoder test requires FFmpeg (pass -DFFMPEG_ROOT=<prefix>)."
        "The point of this test is verifying decoding; without FFmpeg there is nothing to test.")
endif()

set(SCRCPY_DIR "${CMAKE_CURRENT_LIST_DIR}/../../scrcpy")
set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")

add_executable(scrcpy_decoder_test
    main.cpp
    "${SCRCPY_DIR}/ffmpegvideodecoder.cpp"
    "${SCRCPY_DIR}/ffmpegvideodecoder.h"
    "${SCRCPY_DIR}/videodecoder.h"
    "${SCRCPY_DIR}/sessioninfo.h"
    "${SCRCPY_DIR}/scrcpyprotocol.h"
    "${SCRCPY_DIR}/h26xconfigmerger.cpp"
    "${SCRCPY_DIR}/h26xconfigmerger.h"
    "${SCRCPY_DIR}/yuvconvert.cpp"
    "${SCRCPY_DIR}/yuvconvert.h"
)

target_include_directories(scrcpy_decoder_test PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${SCRCPY_DIR}"
    "${ROOT_DIR}"
)

target_compile_definitions(scrcpy_decoder_test PRIVATE
    SCRCPY_HAVE_FFMPEG=1
    # 测试素材目录（已知颜色的 h264/h265 码流，见 tests/data）。
    TEST_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/../data"
)

target_link_libraries(scrcpy_decoder_test PRIVATE
    Qt::Core
    Qt::Gui
    ${SCRCPY_FFMPEG_TARGET}
)

enable_testing()
add_test(NAME scrcpy_decoder COMMAND scrcpy_decoder_test)
# 解码器是动态链接的，运行时要先能找到 av*.dll；ctest 也要带上同样的 PATH。
if(WIN32 AND SCRCPY_FFMPEG_BIN_DIR AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    set_tests_properties(scrcpy_decoder PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${SCRCPY_FFMPEG_BIN_DIR}")
endif()

message(STATUS "scrcpy_decoder test: FFmpeg = ${SCRCPY_FFMPEG_BIN_DIR}")
