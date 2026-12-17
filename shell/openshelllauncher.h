// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

#include <memory>

class QProcess;
class QTemporaryDir;
class PcDiskSession;

/// 打开独立 Windows 控制台里的交互式 ADB Shell。
///
/// 无模拟磁盘挂载时直接启动普通 adb shell；有挂载时先在设备上准备一份
/// 本次会话独有的 env_win.rc 和 pcpath 变量文件，再以 env ... /system/bin/sh -i
/// 启动。准备与推送是异步的，期间可随时取消。
class OpenShellLauncher final : public QObject
{
    Q_OBJECT
public:
    explicit OpenShellLauncher(QObject* parent = nullptr);
    ~OpenShellLauncher() override;

    bool isPreparing() const { return m_prep.active; }
    QString preparingSerial() const { return m_prep.active ? m_prep.serial : QString(); }
    bool isPreparingForMount(const PcDiskSession* session) const;
    int mountedShellCountFor(const PcDiskSession* session) const;

    /// 挂载停止前调用：先结束所有与它关联的映射 Shell，再让挂载继续卸载。
    /// 返回 false 表示有关联进程未能退出，调用方不应继续停止挂载。
    bool stopMountedShellsFor(PcDiskSession* session, int* closedCount = nullptr);

    void cancelPreparation(const QString& reason);
    void cancelPreparationForMount(const PcDiskSession* session, const QString& reason);

    /// 程序退出：取消准备并结束本启动器创建的 Shell。
    void shutdown();

    void start(const QString& serial, const QString& adb, bool mapped,
               const QString& volume, const QJsonObject& nodes, PcDiskSession* mountSession);

signals:
    void busyChanged(bool busy);
    void launchFailed(const QString& title, const QString& message);
    void shellStarted(const QString& serial, bool mapped, int nodeCount);
    void preparationCancelled(const QString& reason);

private:
    enum class PrepStep { None, Mkdir, Push };

    struct Prep
    {
        bool active{false};
        bool mapped{false};
        PrepStep step{PrepStep::None};
        QString serial;
        QString adb;
        QString stage;
        QString envLocal;
        QString varsLocal;
        QString volume;
        int nodeCount{0};
        PcDiskSession* mountSession{nullptr};
        QProcess* process{nullptr};
        std::unique_ptr<QTemporaryDir> tempDir;
    };

    struct Shell
    {
        QString serial;
        QString adb;
        QString stage;
        bool mapped{false};
        PcDiskSession* mountSession{nullptr};
        void* processHandle{nullptr};
    };

    struct CleanupJob
    {
        QString adb;
        QString serial;
        QString stage;
    };

    void startMkdir();
    void startPush();
    void startPrepProcess(const QStringList& args);
    void completeMappedLaunch();
    void failPreparation(const QString& title, const QString& message);
    void clearPreparation();
    bool launchConsole(const QString& adb, const QStringList& args, Shell* shell, QString* error);
    void pollShells();
    bool closeShellAt(int index, bool terminate);
    void enqueueCleanup(const QString& adb, const QString& serial, const QString& stage);
    void startNextCleanup();
    void finishCleanupProcess(QProcess* process, bool ok);

    Prep m_prep;
    QList<Shell> m_shells;
    QTimer m_poll;
    QList<CleanupJob> m_cleanupJobs;
    QProcess* m_cleanupProcess{nullptr};
    QTimer m_cleanupRetry;
};
