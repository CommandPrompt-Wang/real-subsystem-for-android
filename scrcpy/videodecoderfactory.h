// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYVIDEODECODERFACTORY_H
#define SCRCPYVIDEODECODERFACTORY_H

#include <memory>

#include "videodecoder.h"

namespace Scrcpy {

/// 创建当前构建里可用的解码器实现。
///
/// 没有任何实现被编进来时返回 nullptr（典型原因：FFmpeg 未找到）。
/// 刻意**不抛异常**：缺一个可选依赖不是运行时故障，调用方应据此给出可读提示
/// （"解码器未就绪"），而不是把界面打挂。
std::unique_ptr<VideoDecoder> createVideoDecoder();

/// 当前构建里是否有可用的解码器实现。UI 据此决定是提示还是直接开始收流。
bool hasVideoDecoder();

/// 实现的简短可读名（如 "FFmpeg" / ""），用于状态栏与日志。
const char* videoDecoderName();

} // namespace Scrcpy

#endif // SCRCPYVIDEODECODERFACTORY_H
