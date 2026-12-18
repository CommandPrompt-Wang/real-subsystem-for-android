// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef IMESUPPRESSOR_H
#define IMESUPPRESSOR_H

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class AdbCommand;

/// “使用更强的阻止策略”：设备有活动连接时暂时禁用全部 Android 输入法，断开或关闭开关后恢复。
///
/// 禁用前的启用列表和默认输入法会写入 AppConfigLocation，程序异常退出后下次启动仍能恢复。
class ImeSuppressor : public QObject
{
    Q_OBJECT

public:
    explicit ImeSuppressor(QObject* parent = nullptr);
    ~ImeSuppressor() override;

    void setEnabled(bool enabled);
    /// 传活动连接的序列号；没有连接时传空串。
    void setConnectedSerial(const QString& serial);
    /// 退出程序时同步恢复，避免事件循环结束后异步 adb 命令来不及执行。
    void restoreNowBlocking();

private:
    void pump();
    void startSnapshot();
    void startDisable();
    void disableNext();
    void startRestore();
    void enableNext();
    void finishRestore(bool ok);
    void startCommand(const QStringList& args,
                      std::function<void(bool, const QString&, const QString&)> done);
    void onCommandFinished(bool ok, const QString& output, const QString& error);
    void clearSnapshot();
    void saveSnapshot() const;
    bool loadSnapshot();

    static QStringList shellArgs(const QString& serial, const QStringList& command);
    static QString backupPath();
    void appendLog(bool warning, const QString& text);

    AdbCommand* m_command{nullptr};
    std::function<void(bool, const QString&, const QString&)> m_commandDone;
    bool m_busy{false};
    bool m_enabled{false};
    QString m_serial;

    bool m_snapshotValid{false};
    QString m_snapshotSerial;
    QStringList m_originalEnabled;
    QString m_originalDefault;
    bool m_disableApplied{false};
    int m_workIndex{0};
    bool m_workFailed{false};
};

#endif // IMESUPPRESSOR_H
