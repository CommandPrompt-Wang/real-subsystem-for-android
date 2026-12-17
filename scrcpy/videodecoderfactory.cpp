// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "videodecoderfactory.h"

// 有 FFmpeg 时把实现编进来。这个宏由 CMake 在找到 FFmpeg 时定义
// （见根 CMakeLists.txt 的 FFmpeg 发现段）。
#ifdef SCRCPY_HAVE_FFMPEG
#include "ffmpegvideodecoder.h"
#endif

namespace Scrcpy {

std::unique_ptr<VideoDecoder> createVideoDecoder()
{
#ifdef SCRCPY_HAVE_FFMPEG
    return std::make_unique<FfmpegVideoDecoder>();
#else
    return nullptr;
#endif
}

bool hasVideoDecoder()
{
#ifdef SCRCPY_HAVE_FFMPEG
    return true;
#else
    return false;
#endif
}

const char* videoDecoderName()
{
#ifdef SCRCPY_HAVE_FFMPEG
    return "FFmpeg";
#else
    return "";
#endif
}

} // namespace Scrcpy
