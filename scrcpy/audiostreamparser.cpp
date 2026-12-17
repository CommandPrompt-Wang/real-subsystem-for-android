// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "audiostreamparser.h"
#include <QCoreApplication>

#include <QtEndian>

#include "scrcpyprotocol.h"

using namespace ScrcpyProtocol;

AudioStreamParser::AudioStreamParser(QObject* parent)
    : QObject(parent)
{
}

void AudioStreamParser::reset()
{
    m_buf.clear();
    m_pos = 0;
    m_phase = Phase::CodecId;
    m_draining = false;
    m_packetLen = 0;
}

void AudioStreamParser::compact()
{
    if (m_pos <= 0)
    {
        return;
    }
    m_buf.remove(0, m_pos);
    m_pos = 0;
}

bool AudioStreamParser::peek(int n, const char** at) const
{
    if (m_buf.size() - m_pos < n)
    {
        return false;
    }
    *at = m_buf.constData() + m_pos;
    return true;
}

void AudioStreamParser::skip(int n)
{
    m_pos += n;
}

void AudioStreamParser::feed(const QByteArray& data)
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

void AudioStreamParser::drain()
{
    bool progressed = true;
    while (progressed && m_phase != Phase::Dead)
    {
        switch (m_phase)
        {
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

bool AudioStreamParser::consumeCodecId()
{
    const char* at = nullptr;
    if (!peek(kCodecMetaSize, &at))
    {
        return false;
    }
    const quint32 codecId = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(at));
    skip(kCodecMetaSize);

    Q_EMIT codecParsed(codecId);

    if (codecId == kCodecDisabled)
    {
        Q_EMIT streamDisabled();
        m_phase = Phase::Dead;
        return false;
    }

    if (codecId == kCodecConfigError)
    {
        die(QCoreApplication::translate("rs4a", "设备端音频配置错误"));
        return false;
    }

    if (codecId != kCodecRaw)
    {
        // 我们只请求 raw；设备端给了别的编码说明请求/版本不一致，不去猜怎么解。
        die(QCoreApplication::translate("rs4a", "不支持的音频编码（0x%1）").arg(codecId, 8, 16, QLatin1Char('0')));
        return false;
    }

    m_phase = Phase::PacketHeader;
    return true;
}

bool AudioStreamParser::consumePacketHeader()
{
    const char* at = nullptr;
    if (!peek(kPacketHeaderSize, &at))
    {
        return false;
    }

    // [8B pts|flags] 音频用不到（不做事后同步），只取长度。
    const quint32 packetSize =
        qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(at + 8));
    skip(kPacketHeaderSize);

    if (packetSize == 0)
    {
        // 空包：跳过即可，保持循环。
        return true;
    }

    m_packetLen = int(packetSize);
    m_phase = Phase::PacketBody;
    return true;
}

bool AudioStreamParser::consumePacketBody()
{
    const char* at = nullptr;
    if (!peek(m_packetLen, &at))
    {
        return false;
    }

    const QByteArray pcm(at, m_packetLen);
    skip(m_packetLen);
    m_packetLen = 0;
    m_phase = Phase::PacketHeader;

    Q_EMIT pcmParsed(pcm);
    return true;
}

void AudioStreamParser::die(const QString& reason)
{
    m_phase = Phase::Dead;
    Q_EMIT fatalError(reason);
}
