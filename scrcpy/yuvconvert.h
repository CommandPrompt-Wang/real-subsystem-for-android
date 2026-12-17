// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef YUVCONVERT_H
#define YUVCONVERT_H

#include <QImage>

#include "scrcpy/videodecoder.h"

/**
 * 解码输出（NV12）→ 显示用位图（RGB）的转换。
 *
 * ## 为什么单独成一个文件
 *
 * 这段是**手工写的色彩算路**：色彩矩阵的系数、色度上采样、stride 定位、
 * 有限范围偏移 —— 每一项写错都会得到"能显示但颜色/位置不对"的画面，而这种错误
 * 在真机上肉眼很难一眼断定是编码问题还是渲染问题。抽成独立纯函数后可以拿
 * **已知颜色的码流**去断言（见 tests/scrcpy_decoder）。
 *
 * 它只依赖 Qt Gui（QImage）与 VideoFrame，**不依赖任何渲染 API，也不依赖 FFmpeg** ——
 * 所以换 GPU 渲染时这段可以直接被取代，而不必连带改测试之外的东西。
 */
namespace Yuv {

/// NV12（有限范围，即黑 16 / 白 235）→ QImage(Format_RGB32)。
///
/// 尺寸变化时自动重建 image（尺寸没变则复用同一块缓冲）。
/// 数据长度与 stride 对不上等异常一律返回 false 并保持 image 不变 ——
/// 宁可显示上一帧，也不要越界读。
///
/// 色彩矩阵按高度选：>= 720 行用 BT.709，否则 BT.601。
bool nv12ToRgb32(const Scrcpy::VideoFrame& frame, QImage& image);

} // namespace Yuv

#endif // YUVCONVERT_H
