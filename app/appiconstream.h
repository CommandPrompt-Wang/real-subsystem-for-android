// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef APPICONSTREAM_H
#define APPICONSTREAM_H

#include <QByteArray>
#include <QList>
#include <QString>

// 解析 scrcpy app_icons 的 stdout。管道块不保证行完整，未完成的行会保留到下次 feed()。
// 协议实现见 patches/scrcpy-app-icons.patch。
class AppIconStream
{
public:
    struct Icon
    {
        QString package;
        QByteArray png;
    };

    void feed(const QByteArray& chunk);

    /// 取走已解析出的图标，同时清空内部队列（按到达顺序）。
    QList<Icon> takeIcons();

    /// `APP_ICONS_BEGIN` 里报的图标边长；没收到返回 0。
    int declaredSize() const { return m_declaredSize; }

    /// APP_ICONS_END 中的条数；未收到时返回 -1，表示导出未完成。
    int declaredCount() const { return m_declaredCount; }

    /// 被丢弃的坏行数（base64 解不开、没有 PNG 头、缺包名）。
    int droppedCount() const { return m_dropped; }

    /// 旧服务端报告未知选项后会等待 socket，调用方需要终止进程。
    bool sawUnknownOption() const { return m_sawUnknownOption; }

    /// 服务端 ERROR 日志原文可通过 lastErrorLine() 读取。
    bool sawError() const { return m_sawError; }
    QString lastErrorLine() const { return m_lastErrorLine; }

    /// 未完成行的字节数。
    int pendingBytes() const { return int(m_buffer.size()); }

private:
    void consumeLines();
    void handleLine(const QByteArray& line);

    QByteArray m_buffer;
    QList<Icon> m_icons;
    int m_declaredSize{0};
    int m_declaredCount{-1};
    int m_dropped{0};
    bool m_sawUnknownOption{false};
    bool m_sawError{false};
    QString m_lastErrorLine;
};

#endif // APPICONSTREAM_H
