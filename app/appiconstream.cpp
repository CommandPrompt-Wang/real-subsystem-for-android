// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "appiconstream.h"

namespace {

constexpr char kIconPrefix[] = "APP_ICON ";
constexpr char kBeginPrefix[] = "APP_ICONS_BEGIN ";
constexpr char kEndPrefix[] = "APP_ICONS_END ";

// fromBase64 容忍无效输入，解码后还需检查 PNG 签名。
const QByteArray kPngSignature = QByteArray::fromRawData("\x89PNG\r\n\x1a\n", 8);

int trailingInt(const QByteArray& line, int prefixLength)
{
    bool ok = false;
    const int value = line.mid(prefixLength).trimmed().toInt(&ok);
    return ok ? value : -1;
}

} // namespace

void AppIconStream::feed(const QByteArray& chunk)
{
    if (chunk.isEmpty())
    {
        return;
    }
    m_buffer += chunk;
    consumeLines();
}

QList<AppIconStream::Icon> AppIconStream::takeIcons()
{
    QList<Icon> icons;
    icons.swap(m_icons);
    return icons;
}

void AppIconStream::consumeLines()
{
    for (;;)
    {
        const int newline = m_buffer.indexOf('\n');
        if (newline < 0)
        {
            return;
        }

        QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);

        // adb 输出可能使用 CRLF。
        if (line.endsWith('\r'))
        {
            line.chop(1);
        }

        handleLine(line);
    }
}

void AppIconStream::handleLine(const QByteArray& line)
{
    if (line.startsWith(kBeginPrefix))
    {
        m_declaredSize = trailingInt(line, int(sizeof(kBeginPrefix)) - 1);
        return;
    }

    if (line.startsWith(kEndPrefix))
    {
        m_declaredCount = trailingInt(line, int(sizeof(kEndPrefix)) - 1);
        return;
    }

    if (line.startsWith(kIconPrefix))
    {
        const QByteArray rest = line.mid(int(sizeof(kIconPrefix)) - 1);

        const int separator = rest.indexOf(' ');
        if (separator <= 0 || separator == rest.size() - 1)
        {
            ++m_dropped;
            return;
        }

        Icon icon;
        icon.package = QString::fromUtf8(rest.left(separator));
        if (icon.package.isEmpty())
        {
            ++m_dropped;
            return;
        }

        icon.png = QByteArray::fromBase64(rest.mid(separator + 1));
        if (!icon.png.startsWith(kPngSignature))
        {
            ++m_dropped;
            return;
        }

        m_icons.append(icon);
        return;
    }

    // 保留旧服务端警告和错误日志，供调用方处理。
    if (line.contains("Unknown server option"))
    {
        m_sawUnknownOption = true;
        return;
    }

    if (line.contains("[server] ERROR:"))
    {
        m_sawError = true;
        m_lastErrorLine = QString::fromUtf8(line);
    }
}
