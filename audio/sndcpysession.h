// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SNDCPYSESSION_H
#define SNDCPYSESSION_H

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class AdbCommand;
class QTcpSocket;

/**
 * Android 10 的声音转发（sndcpy）。
 *
 * ## 为什么 Android 10 不能用 scrcpy 自己的音频
 *
 * scrcpy 的音频采集要求 Android 11+（服务端 `AudioRawRecorder` 里显式判断 API 30，
 * 低于就回"禁用"码）。Android 10 只能靠 sndcpy：一个独立 APK，用 MediaProjection +
 * AudioPlaybackCapture 抓 **48000Hz / 立体声 / 16-bit 裸 PCM**，写进 abstract socket
 * `sndcpy`；主机侧 `adb forward` 之后直接读到裸流。
 *
 * ## 步骤与官方脚本一致（见 sndcpy 仓库的 sndcpy 脚本）
 *
 *   1. `pm list packages` 看装没装 → 没装就 `adb install -t -r -g sndcpy.apk`
 *      （`-t` 是因为它的 APK 带 testOnly 标记）
 *   2. `appops set com.rom1v.sndcpy PROJECT_MEDIA allow`
 *   3. `adb forward tcp:28200 localabstract:sndcpy`
 *   4. `am start -n com.rom1v.sndcpy/.MainActivity`
 *   5. 连上 127.0.0.1:28200 收 PCM
 *
 * ## 必须由用户在设备上点一下
 *
 * 第 4 步之后设备会弹 MediaProjection 的"录制/投放"授权框 —— adb 没法代点。
 * 界面要在启动时提示这一点；用户不点就没有声音（视频不受影响）。
 *
 * ## 清理
 *
 * 停止时关 socket、`forward --remove`、`am force-stop`。清理是"尽力而为"：
 * 失败只记日志，不影响下一次。
 */
class SndcpySession : public QObject
{
    Q_OBJECT

public:
    explicit SndcpySession(QObject* parent = nullptr);
    ~SndcpySession() override;

    /// 开始一轮（会先停掉上一轮）。serial 为空时直接失败。
    void start(const QString& serial);

    /// 停止并清理。可重复调用。
    void stop();

    bool isActive() const { return m_running; }

    /// APK 路径：exe 旁优先，源码树里的 vendored 兜底。
    /// （与 ScrcpyConnection::serverJarPath() 同一套约定。）
    static QString apkPath();

    /// 本地端口。写成常量是因为 `adb forward` 与 QTcpSocket 两边必须一致。
    static constexpr quint16 kPort = 28200;

Q_SIGNALS:
    /// 一段裸 PCM（48000Hz / 2ch / S16LE），直接交给 AudioPlayer。
    void pcmArrived(const QByteArray& pcm);

    /// 整条链路失败（安装失败 / 端口连不上 / 用户拒绝授权）。
    /// **不影响投屏**：调用方只记日志 + 提示。
    void failed(const QString& reason);

private:
    /// 一步 adb 命令。required=false 的步骤失败只记日志、不打断整条链路
    /// （例如 `pm grant`：有些 ROM 上已经授权过会非零退出）。
    struct Step
    {
        QStringList args;
        bool required = true;
    };

    void runNextStep();
    void onStepFinished(bool ok, const QString& output, const QString& errorMessage);
    void connectSocket();
    void startConnectAttempt();
    void onLinkLost();
    void scheduleRetry();
    void fail(const QString& reason);

    AdbCommand* m_cmd{nullptr};
    /// 清理用：与 m_cmd 分开，免得 stop() 打断正在跑的主链（或反过来）。
    AdbCommand* m_cleanup{nullptr};
    QTcpSocket* m_socket{nullptr};

    QString m_serial;
    QList<Step> m_steps;
    int m_stepIndex{0};
    bool m_running{false};
    bool m_socketEverConnected{false};
    /// 是否真的收到过 PCM。收到之前的所有断开都当作"设备端还没准备好"，重连。
    bool m_gotPcm{false};
    int m_connectAttempts{0};
    bool m_retryPending{false};
    int m_cleanupStep{0};
};

#endif // SNDCPYSESSION_H
