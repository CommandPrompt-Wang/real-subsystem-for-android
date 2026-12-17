// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QObject>
#include <QString>

class QProcess;

/// 读写 HKLM 里的 EnableLinkedConnections（需要 UAC 提升）。
///
/// 这个值决定"UAC 提升的进程能不能共用当前用户映射的网络驱动器"：
/// 关着时管理员命令行看不到普通会话里的 Z:，仓库的 SMB 挂载在提权终端里就不可用。
/// 开启后任何提权进程都能访问用户的映射，安全性明显下降，所以不默认修改。
/// Windows 只在登录时读这个值，改动要注销或重启才生效。
class LinkedConnections : public QObject
{
    Q_OBJECT

public:
    explicit LinkedConnections(QObject* parent = nullptr);

    /// 当前状态；值不存在或为 0 都算关闭。
    static bool isEnabled();

    /// 异步把状态切成 enabled，UAC 由系统弹窗确认。
    ///
    /// 结束（无论成败）都会发 finished：用户在 UAC 上点取消时 declined 为 true，
    /// 便于界面区分"用户放弃"和"执行失败"。
    void requestSetEnabled(bool enabled);
    bool isBusy() const { return m_busy; }

signals:
    void finished(bool success, bool declined, const QString& error);

private:
    void finish(bool success, bool declined, const QString& error);

    QProcess* m_process{nullptr};
    bool m_busy{false};
    bool m_pendingValue{false};
};
