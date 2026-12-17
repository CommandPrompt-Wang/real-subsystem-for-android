// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "devicestate.h"
#include <QCoreApplication>

#include <QRegularExpression>

namespace {

/// 设备序列号在 adb 报错里的两种写法都认：
///     device 'NOPE0000' not found
///     device not found
const QRegularExpression& deviceNotFoundPattern()
{
    static const QRegularExpression re(
        QStringLiteral("device\\s+'[^']*'\\s+not\\s+found"),
        QRegularExpression::CaseInsensitiveOption);
    return re;
}

} // namespace

QString DeviceState::adbGoneReason(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    const QString lower = text.toLower();

    if (lower.contains(QStringLiteral("no devices/emulators found")))
    {
        return QCoreApplication::translate("rs4a", "adb 找不到任何设备");
    }
    if (lower.contains(QStringLiteral("device offline")))
    {
        return QCoreApplication::translate("rs4a", "设备处于 offline 状态");
    }
    if (lower.contains(QStringLiteral("error: closed")))
    {
        return QCoreApplication::translate("rs4a", "adb 连接被关闭");
    }
    if (lower.contains(QStringLiteral("device not found"))
        || deviceNotFoundPattern().match(text).hasMatch())
    {
        return QCoreApplication::translate("rs4a", "adb 上已经没有这台设备");
    }

    // 其余情况一律不认：宁可漏报一次"断开"，也不能把 adb 自己挂掉说成设备断开。
    return {};
}

QString DeviceState::sessionGoneReason(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    // 这一句是我们自己在 scrcpyconnection.cpp 里拼的，出现即"设备端关闭了视频 socket"。
    // 该句会随界面语言翻译，因此同时匹配原文和当前语言的译文。
    if (text.contains(QStringLiteral("设备端断开了连接"))
        || text.contains(QCoreApplication::translate("rs4a", "设备端断开了连接")))
    {
        return QCoreApplication::translate("rs4a", "设备端关闭了连接");
    }

    const QString lower = text.toLower();
    const bool peerClosed = lower.contains(QStringLiteral("remote host closed the connection"))
                            || lower.contains(QStringLiteral("connection reset"))
                            || lower.contains(QStringLiteral("connection aborted"))
                            || text.contains(QStringLiteral("远程主机强迫关闭"));
    if (peerClosed)
    {
        return QCoreApplication::translate("rs4a", "连接被对端关闭");
    }

    // 注意这里**不认** "connection refused"：那是启动阶段端口没开，不是断开。
    return {};
}

QString DeviceState::deviceStateGoneReason(const QString& text)
{
    if (text.isEmpty())
    {
        return {};
    }

    const QString trimmed = text.trimmed();
    const QString lower = trimmed.toLower();
    if (lower.isEmpty())
    {
        return {};
    }

    // adb 自身的问题不是设备断开。
    if (lower.contains(QStringLiteral("failed to start daemon"))
        || lower.contains(QStringLiteral("cannot connect to daemon")))
    {
        return {};
    }

    if (lower == QStringLiteral("device"))
    {
        return {};
    }
    if (lower == QStringLiteral("offline"))
    {
        return QCoreApplication::translate("rs4a", "设备已离线");
    }
    if (lower == QStringLiteral("unknown"))
    {
        return QCoreApplication::translate("rs4a", "设备状态未知");
    }
    if (lower.contains(QStringLiteral("device not found"))
        || deviceNotFoundPattern().match(trimmed).hasMatch())
    {
        return QCoreApplication::translate("rs4a", "设备已从系统移除");
    }

    // unauthorized / bootloader 等：不按断开处理。
    return {};
}

QString DeviceState::targetSerial(const QString& activeSessionSerial, const QString& selectedSerial)
{
    const QString active = activeSessionSerial.trimmed();
    if (!active.isEmpty())
    {
        return active;
    }
    return selectedSerial.trimmed();
}
