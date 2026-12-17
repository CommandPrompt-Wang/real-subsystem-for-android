// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "scrcpystreamparser.h"
#include <QCoreApplication>

#include <QtEndian>

#include "scrcpyprotocol.h"

using namespace ScrcpyProtocol;

ScrcpyStreamParser::ScrcpyStreamParser(QObject* parent)
    : QObject(parent)
{
}

void ScrcpyStreamParser::setExpectDummyByte(bool expect)
{
    reset();
    m_phase = expect ? Phase::DummyByte : Phase::DeviceName;
}

void ScrcpyStreamParser::reset()
{
    m_buf.clear();
    m_pos = 0;
    m_phase = Phase::DeviceName;
    m_draining = false;
    m_framePts = 0;
    m_frameHasPts = false;
    m_frameKeyFrame = false;
    m_frameLen = 0;
}

void ScrcpyStreamParser::compact()
{
    if (m_pos <= 0)
    {
        return;
    }
    m_buf.remove(0, m_pos);
    m_pos = 0;
}

bool ScrcpyStreamParser::peek(int n, const char** at) const
{
    if (m_buf.size() - m_pos < n)
    {
        return false;
    }
    *at = m_buf.constData() + m_pos;
    return true;
}

void ScrcpyStreamParser::skip(int n)
{
    m_pos += n;
}

void ScrcpyStreamParser::feed(const QByteArray& data)
{
    if (m_phase == Phase::Dead || data.isEmpty())
    {
        return;
    }

    compact();
    m_buf.append(data);

    if (m_draining)
    {
        // 信号处理器里又 feed() 了一次：挂到缓冲上，交给外层 drain() 继续消化。
        return;
    }

    m_draining = true;
    drain();
    m_draining = false;
}

// 只要还能前进就继续；某个 consume 返回 false 表示"数据不够，等下一次 feed"。
void ScrcpyStreamParser::drain()
{
    bool progressed = true;
    while (progressed && m_phase != Phase::Dead)
    {
        switch (m_phase)
        {
        case Phase::DummyByte:
            progressed = consumeDummyByte();
            break;
        case Phase::DeviceName:
            progressed = consumeDeviceName();
            break;
        case Phase::CodecId:
            progressed = consumeCodecId();
            break;
        case Phase::PacketHeader:
            progressed = consumePacketHeader();
            break;
        case Phase::PacketBody:
            progressed = consumePacketBody();
            break;
        case Phase::Dead:
            return;
        }
    }
}

bool ScrcpyStreamParser::consumeDummyByte()
{
    const char* at = nullptr;
    if (!peek(1, &at))
    {
        return false;
    }
    // 内容无意义，只用于探测"adb tunnel 通了但设备端 server 没起来"。
    skip(1);
    m_phase = Phase::DeviceName;
    return true;
}

bool ScrcpyStreamParser::consumeDeviceName()
{
    const char* at = nullptr;
    if (!peek(kDeviceNameFieldLength, &at))
    {
        return false;
    }

    // 服务端以 NUL 补齐到 64 字节，所以实际长度要自己找。
    int len = 0;
    while (len < kDeviceNameFieldLength && at[len] != '\0')
    {
        ++len;
    }
    const QString name = QString::fromUtf8(at, len);

    skip(kDeviceNameFieldLength);
    m_phase = Phase::CodecId;
    emit deviceNameParsed(name);
    return true;
}

bool ScrcpyStreamParser::consumeCodecId()
{
    const char* at = nullptr;
    if (!peek(kCodecMetaSize, &at))
    {
        return false;
    }

    const quint32 codecId = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(at));
    skip(kCodecMetaSize);
    m_phase = Phase::PacketHeader;
    emit codecParsed(codecId);

    // 下面三种情况都是死路：先让 codecParsed 发出去（日志里能看到具体数值），再报错。
    if (codecId == kCodecDisabled)
    {
        die(QCoreApplication::translate("rs4a", "设备端显式禁用了视频流（codec id = 0）"));
        return false;
    }
    if (codecId == kCodecConfigError)
    {
        die(QCoreApplication::translate("rs4a", "设备端视频编码配置失败（codec id = 1）"));
        return false;
    }
    if (codecName(codecId).isEmpty())
    {
        die(QCoreApplication::translate("rs4a", "不认识的 codec id 0x%1").arg(codecId, 8, 16, QLatin1Char('0')));
        return false;
    }
    return true;
}

bool ScrcpyStreamParser::consumePacketHeader()
{
    const char* at = nullptr;
    if (!peek(kPacketHeaderSize, &at))
    {
        return false;
    }

    const uchar* u = reinterpret_cast<const uchar*>(at);
    const quint64 ptsFlags = qFromBigEndian<quint64>(u);

    if (ptsFlags & kPacketFlagSession)
    {
        // session 包：整段 12 字节 header 就是全部内容，没有后续负载。
        //   布局（大端）：[1B flags][3B padding][4B width][4B height]
        //   客户端 resize 标志在 header[3] 的最低位（demuxer.c:138）。
        const quint32 width = qFromBigEndian<quint32>(u + 4);
        const quint32 height = qFromBigEndian<quint32>(u + 8);
        const bool clientResized = (at[3] & 0x01) != 0;

        skip(kPacketHeaderSize);

        if (width == 0 || height == 0)
        {
            die(QCoreApplication::translate("rs4a", "session 包给出的尺寸非法：%1x%2").arg(width).arg(height));
            return false;
        }

        emit sessionParsed(QSize(int(width), int(height)), clientResized);
        return true;
    }

    // 媒体包。config 包没有真实 pts（Streamer.java:110-118 只写 flag，不写 pts）。
    m_framePts = ptsFlags & kPacketPtsMask;
    m_frameHasPts = (ptsFlags & kPacketFlagConfig) == 0;
    m_frameKeyFrame = (ptsFlags & kPacketFlagKeyFrame) != 0;
    m_frameLen = int(qFromBigEndian<quint32>(u + 8));

    skip(kPacketHeaderSize);

    if (m_frameLen <= 0)
    {
        // demuxer.c:146-149 对 0 长度同样直接判错；这里堵住，否则会死循环（等 0 字节永远满足）。
        die(QCoreApplication::translate("rs4a", "媒体包长度非法：%1").arg(m_frameLen));
        return false;
    }

    m_phase = Phase::PacketBody;
    return true;
}

bool ScrcpyStreamParser::consumePacketBody()
{
    const char* at = nullptr;
    if (!peek(m_frameLen, &at))
    {
        return false;
    }

    // 先拷出来再推进游标 —— 信号处理器可能间接动到缓冲区。
    const QByteArray payload(at, m_frameLen);
    skip(m_frameLen);
    m_phase = Phase::PacketHeader;

    emit frameParsed(m_framePts, m_frameHasPts, m_frameKeyFrame, payload);
    return true;
}

void ScrcpyStreamParser::die(const QString& reason)
{
    m_phase = Phase::Dead;
    emit fatalError(reason);
}
