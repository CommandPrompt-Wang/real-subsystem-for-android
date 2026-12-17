// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "ElaWindow.h"

class ElaContentDialog;
class HomePage;
class FilesystemMount;
class QCloseEvent;
class QResizeEvent;
class QTimer;
class TaskCenter;

/// 启动顺序的三个阶段（应用列表&图标 → 手机磁盘 → 电脑磁盘）。
class MainWindow : public ElaWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    enum class StartupStage
    {
        Apps = 0,
        PhoneDisk = 1,
        PcDisk = 2,
    };

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void initWindow();
    void initNavigation();
    /// 建左下角的任务中心按钮。
    void initTaskCenter();
    /// 启动顺序：应用列表&图标 → 手机磁盘 → 电脑磁盘。
    void advanceStartup();

    /// 配置退出确认框（文案 + 三个按钮的语义）。
    void initCloseDialog();

    ElaContentDialog *m_closeDialog{nullptr};
    HomePage* m_homePage{nullptr};
    FilesystemMount* m_filesystemMount{nullptr};
    TaskCenter* m_taskCenter{nullptr};
    QTimer* m_startupPoll{nullptr};
    /// “设置”导航页的 key（ElaWindow::navigation 用）。
    QString m_settingsPageKey;
    bool m_shuttingDown = false;
};

#endif // MAINWINDOW_H
