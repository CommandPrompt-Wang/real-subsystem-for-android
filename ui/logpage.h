// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef LOGPAGE_H
#define LOGPAGE_H

#include "ElaScrollPage.h"
#include "logbus.h"
#include "usblinkspeed.h"

#include <QElapsedTimer>
#include <future>

class QWidget;
class AdbCommand;
class BandwidthChart;
class ElaCheckBox;
class ElaLineEdit;
class ElaText;

namespace Ui {
class LogPageContent;
}

/**
 * “运行状况”页。
 *
 * 结构与 HomePage 一致（见 homepage.h 的说明）：.ui 根是普通 QWidget，
 * setupUi() 后经 addCentralWidget() 挂进 ElaScrollPage。
 *
 * 数据源不是自己攒的，而是 LogBus 单例 —— 连接由 HomePage 发起，
 * 日志却要显示在这里，两者通过总线解耦。好处是本页**不可见时也在累计**：
 * 用户切过来时能看到之前发生的一切，而不是从零开始。
 *
 * 展示用 ElaPlainTextEdit（QPlainTextEdit 的子类）而不是一堆 ElaText：日志行数多、
 * 要能选中复制、还要按级别上色。它自带 maximumBlockCount 做环形裁剪，
 * 正好和 LogBus 的上限对应上，不用手写裁行逻辑；右键菜单和滚动条走 Ela 的那套。
 */
class LogPage : public ElaScrollPage
{
    Q_OBJECT

public:
    explicit LogPage(QWidget* parent = nullptr);
    ~LogPage() override;

private:
    void initResources();
    void sampleBandwidth();
    void updateUsbProbe(const QString& serial, qint64 now);
    void initLogView();
    void initFileSync();
    void updateFileSync();
    void showFileSyncError(const QString& reason);
    void initConnections();

    void onAppended(const LogEntry& entry);
    void onCleared();

    void onCopyAllClicked();
    void onClearClicked();

    /// 按当前主题色重刷文本框配色（浅/深色切换时调用）。
    void applyTheme();

    /// 把一条日志按级别渲染成 HTML 行。
    QString formatEntry(const LogEntry& entry) const;

    Ui::LogPageContent* ui;
    QWidget* m_content{nullptr};
    BandwidthChart* m_usbChart{nullptr};
    BandwidthChart* m_networkChart{nullptr};
    ElaText* m_usbRate{nullptr};
    ElaText* m_usbDetail{nullptr};
    ElaText* m_networkRate{nullptr};
    ElaCheckBox* m_syncLogs{nullptr};
    ElaLineEdit* m_logPath{nullptr};
    AdbCommand* m_usbProbe{nullptr};
    QString m_usbSerial;
    QString m_hostProbeSerial;
    UsbLinkSpeed m_hostSpeed;
    UsbLinkSpeed m_androidSpeed;
    std::future<UsbLinkSpeed> m_hostProbe;
    QElapsedTimer m_sampleClock;
    qint64 m_lastSampleMs = 0;
    qint64 m_nextUsbProbeMs = 0;
};

#endif // LOGPAGE_H
