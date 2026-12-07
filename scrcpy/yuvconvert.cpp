#include "yuvconvert.h"

namespace {

inline int clamp8(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

} // namespace

namespace Yuv {

bool yuv420pToRgb32(const Scrcpy::VideoFrame& f, QImage& image)
{
    const int sourceW = f.size.width();
    const int sourceH = f.size.height();
    const int targetW = image.width();
    const int targetH = image.height();
    if (sourceW <= 0 || sourceH <= 0 || targetW <= 0 || targetH <= 0)
    {
        return false;
    }

    // 数据量对不上就直接拒绝，宁可显示上一帧也不要越界读 —— 越界读在这条链路上
    // 是那种"平时好好的、换个码流就崩"的问题。
    const int chromaH = (sourceH + 1) / 2;
    const int chromaW = (sourceW + 1) / 2;
    if (f.strideY < sourceW || f.strideU < chromaW || f.strideV < chromaW
        || f.y.size() < f.strideY * sourceH || f.u.size() < f.strideU * chromaH
        || f.v.size() < f.strideV * chromaH)
    {
        return false;
    }

    const auto* yp = reinterpret_cast<const uchar*>(f.y.constData());
    const auto* up = reinterpret_cast<const uchar*>(f.u.constData());
    const auto* vp = reinterpret_cast<const uchar*>(f.v.constData());

    const bool bt709 = sourceH >= 720;

    for (int j = 0; j < targetH; ++j)
    {
        auto* dst = reinterpret_cast<QRgb*>(image.scanLine(j));
        const int sourceY = j * sourceH / targetH;
        const uchar* yRow = yp + sourceY * f.strideY;
        const uchar* uRow = up + (sourceY / 2) * f.strideU;
        const uchar* vRow = vp + (sourceY / 2) * f.strideV;

        for (int i = 0; i < targetW; ++i)
        {
            const int sourceX = i * sourceW / targetW;
            const int c = int(yRow[sourceX]) - 16;
            const int d = int(up[(sourceY / 2) * f.strideU + (sourceX / 2)]) - 128;
            const int e = int(vp[(sourceY / 2) * f.strideV + (sourceX / 2)]) - 128;

            int r;
            int g;
            int b;
            if (bt709)
            {
                r = (298 * c + 459 * e + 128) >> 8;
                g = (298 * c - 55 * d - 136 * e + 128) >> 8;
                b = (298 * c + 541 * d + 128) >> 8;
            }
            else
            {
                r = (298 * c + 409 * e + 128) >> 8;
                g = (298 * c - 100 * d - 208 * e + 128) >> 8;
                b = (298 * c + 516 * d + 128) >> 8;
            }
            dst[i] = qRgb(clamp8(r), clamp8(g), clamp8(b));
        }
    }

    return true;
}

} // namespace Yuv
