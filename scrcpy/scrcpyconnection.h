// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYCONNECTION_H
#define SCRCPYCONNECTION_H

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QElapsedTimer>

#include <functional>

#include "sessioninfo.h"

class QTcpServer;
class QTcpSocket;
class ScrcpyStreamParser;
class AudioStreamParser;

/**
 * 一次 scrcpy 会话的编排：推 server → 建隧道 → 拉起设备端 server → 收流。
 *
 * 这一层只管**连接与取流**，不碰解码和渲染：媒体包通过 frameArrived() 原样交出去，
 * 谁要显示谁去接。
 *
 * 优先在电脑上监听并建立 reverse 映射，由设备连入。reverse 建立失败时，
 * 改用 forward，让 ADB 分配回环端口，启动设备端 server 后由电脑连入。
 * 隧道管理直接使用本机 ADB server 协议，推送 JAR 和启动 server 通过 adb CLI。
 */
class ScrcpyConnection : public QObject
{
    Q_OBJECT

public:
    enum class State
    {
        Idle,        ///< 未连接
        Pushing,     ///< 正在推 server jar
        Tunneling,   ///< 正在建立 ADB 隧道
        Launching,   ///< 正在拉起设备端 server
        Handshaking, ///< socket 已连上，正在读设备名 / codec / 首个 session
        Streaming,   ///< 正在收媒体包
    };
    Q_ENUM(State)

    explicit ScrcpyConnection(QObject* parent = nullptr);
    ~ScrcpyConnection() override;

    /// 对 serial 建立会话。已有会话在跑则先停掉。
    /// serial 为空时只记一条日志，不改变状态。
    ///
    /// params 是设备端 server 的采集/编码参数（码率等）。默认值等于 scrcpy 自己的
    /// 默认值，所以不传参时行为与从前完全一致。
    void start(const QString& serial, const Scrcpy::ServerParams& params = {});

    /// 停止并清理：关 socket、杀设备端 server、删除本会话的映射。重复调用安全。
    /// 在途的异步回调靠 generation 计数作废，绝不会打到新会话上。
    void stop();

    /// 应用退出时，在销毁所有会话后等待在途映射操作和回收请求完成。
    static void waitForTunnelCleanup();

    State state() const { return m_state; }

    /// 会话是否"占着设备"（正在建立或已建立）。UI 据此决定按钮可用性。
    bool isActive() const;

    QString serial() const { return m_serial; }
    QString profileContext() const;


    /// 本会话实际使用的设备端启动参数（码率等），只读。
    ///
    /// “应用”区要为某个应用**另起一路**投虚拟屏的 server（new_display 是启动参数，
    /// 借不了现成的连接）。那一路得沿用用户在“连接到设备”页选的码率，读这里比把
    /// 码率再经 SessionBus 转一手直接：SessionBus 存的是**偏好**，这里是**这条会话
    /// 实际生效的值** —— 两者将来未必相同（比如按设备能力钳制之后）。
    const Scrcpy::ServerParams& params() const { return m_params; }

    /// 当前会话状态的**结构化快照**。
    ///
    /// 这是"会话状态"的唯一权威读法 —— 逐个 getter 拼装的状态在跨层传递时
    /// 很容易漏字段（尤其将来加字段时）。已有的 deviceName()/codecId()/
    /// videoSize() 保留，供只关心单项的调用方少一次构造。
    Scrcpy::SessionInfo sessionInfo() const;

    // ---- 握手产物（未就绪时为空 / 0）----
    QString deviceName() const { return m_deviceName; }
    quint32 codecId() const { return m_codecId; }
    QSize videoSize() const { return m_videoSize; }

    // ---- 收流统计 ----
    quint64 frameCount() const { return m_frameCount; }
    qint64 bytesReceived() const { return m_bytesReceived; }

    // ---- 屏幕控制（控制通道）----

    /// 切开 / 点亮设备的**物理显示**。
    ///
    /// 只动显示电源、不动设备休眠状态，所以采集链路照旧：熄屏之后画面仍然在推。
    /// 这正是“保持物理屏幕熄灭”能做到"屏幕黑了但投屏还在"的原因。
    /// （对照：`adb shell input keyevent 223` 会让设备真的睡下去，编码器随之停帧。）
    ///
    /// 返回 false 表示控制通道还没就绪 —— 此时什么都不会发出去。
    bool setDisplayPower(bool on);
    bool rotateDevice();

    /// 注入一次按键（INJECT_KEYCODE：DOWN + UP）。
    ///
    /// 目前只用于 `kKeycodeWakeup` / `kKeycodeSleep` —— 界面上的“亮屏”“熄屏”。
    /// 它们控制的是**逻辑电源态**（也就是投屏画面的亮灭）；物理面板由
    /// “保持物理屏幕熄灭”那个开关经 setDisplayPower() 单独管。
    /// 两者叠加出来的效果（开关开着时"只闪一下、面板保持熄灭"）见 scrcpyprotocol.h。
    ///
    /// ⚠️ DOWN/UP 之间隔 50ms：实测隔 3 秒会被 Android 判成【长按】、根本不切屏，
    /// 隔 50ms 则与实体键行为一致。
    ///
    /// 返回 false 表示控制通道还没就绪。
    bool pressKey(qint32 keycode);
    bool injectKeycode(quint8 action, qint32 keycode,
                       qint32 repeat, qint32 metaState);

    /// 请服务端**重置视频编码器**（发 RESET_VIDEO）。
    ///
    /// 中途挂到一条已经在跑的连接上时必须发一次：编码参数（SPS/PPS）早就过去了，
    /// 只靠后续媒体包解码器会报 "Invalid data found"。重置后服务端会重吐
    /// config + 关键帧。见 scrcpyprotocol.h 里 RESET_VIDEO 那段。
    ///
    /// 返回 false 表示控制通道还没就绪。
    bool requestVideoReset();

    /// 调整新建虚拟屏的像素尺寸（TYPE_RESIZE_DISPLAY）。
    /// 仅用于 flexDisplay 会话；width/height 超过 uint16 会被拒绝。
    bool resizeVirtualDisplay(int width, int height);
    /// 设置设备剪贴板，不自动注入粘贴键（paste=false）。
    bool setDeviceClipboard(const QString& text);

    /// 请求设备端当前焦点输入框的信息（发 GET_FOCUS_INFO）。
    ///
    /// displayId 指定要查哪块屏：桌面窗口传 0，应用窗口传自己的虚拟屏 id。
    /// 服务端只认这块屏，找不到就回空焦点（不会退到主屏）。
    /// 返回 false 表示控制通道还没就绪。
    bool requestFocusInfo(int displayId);

    /// 往设备端指定屏的焦点输入框写文本（发 SET_TEXT）。
    ///
    /// 服务端用 ACTION_SET_TEXT 写入，支持中文等任意 Unicode（不经过 KeyCharacterMap，
    /// 也不碰剪贴板）。回包 TYPE_SET_TEXT_RESULT，见 setTextResult()。
    /// 返回 false 表示控制通道还没就绪。
    bool setText(int displayId, const QString& text);

    /// 打开/关闭设备端音频采集（发 AUDIO_ENABLE / AUDIO_DISABLE）。
    ///
    /// 服务端默认不采集；关闭后设备释放 REMOTE_SUBMIX，声音回到设备本地外放。
    /// 返回 false 表示控制通道还没就绪。
    bool setAudioEnabled(bool enabled);

    /// 设置音频采集的目标应用（发 AUDIO_TARGET，包名；空串 = 所有应用）。
    /// 用于应用窗口：只抓该应用的音频，避免把主屏上别的应用声音一起带过来。
    bool setAudioTarget(const QString& package);
    bool configureAudio(const QString& package, const QStringList& excluded, bool keepLocal, bool enabled);
    void requestAudioStatus();
    bool hasNativeAudio() const { return m_params.audio; }

    /// 启用计算机剪贴板变化自动同步到设备。
    /// 通常只在桌面持久连接上开启，虚拟屏会复用设备剪贴板全局状态。
    void setClipboardSyncEnabled(bool enabled);

    bool injectText(const QString& text);
    bool injectTouch(quint8 action, quint64 pointerId,
                     quint32 x, quint32 y,
                     quint16 screenWidth, quint16 screenHeight,
                     quint16 pressure, qint32 actionButton, qint32 buttons);
    bool injectPen(quint8 action, quint8 tool, QPoint position, QSize size,
                   quint16 pressure, qint16 xTilt, qint16 yTilt, qint32 buttons);
    bool injectScroll(quint32 x, quint32 y,
                      quint16 screenWidth, quint16 screenHeight,
                      float hScroll, float vScroll, qint32 buttons);
    bool openHardwareKeyboard();
    bool sendHardwareKeyboardReport(const QByteArray& report);
    bool closeHardwareKeyboard();
    bool openHardwareTouchscreen();
    bool sendHardwareTouchscreenReport(const QByteArray& report);
    bool closeHardwareTouchscreen();

    /// 请服务端在**它正在投的那个显示**上启动一个应用（发 START_APP，包名）。
    ///
    /// 这是"在虚拟屏里开应用"的第二步：第一步是用 `ServerParams::newDisplay`
    /// 起一个投虚拟屏的 server（那是启动参数，改不了已经在跑的会话），
    /// 连上之后再发这条消息把应用拉起来。
    ///
    /// 返回 false 表示包名为空或控制通道还没就绪。
    bool startApp(const QString& package);
    /// 设置虚拟屏生命周期监听目标。设备端据此检测目标应用退出。
    bool setLifecycleTarget(const QString& package);
    /// 控制设备端 Activity/任务栈生命周期调试日志。
    bool setActivityEventDebug(bool enabled);
    /// 立即让设备端枚举一次虚拟屏任务栈并输出 D_ACTIVITY_EVENT 快照。
    bool reportActivityState();

    /// 本会话新建的虚拟屏的 **display id**；还没建好 / 本来就是主屏时返回 -1。
    ///
    /// 拿到了它才能做 START_APP 做不到的事 —— 在**这块指定的屏**上跑任意 intent：
    ///
    ///     adb shell am start --display <id> -a <任意 action> -d <任意 data>
    ///
    /// “应用设置”“扫一扫”这些都要靠它（START_APP 只认应用包名，只会拉起应用自己的
    /// 入口 Activity）。id 的来源见 Utils::parseVirtualDisplayId()。
    int virtualDisplayId() const { return m_virtualDisplayId; }

    /// 控制通道是否已就绪（可以发控制消息）。UI 据此决定屏幕控制按钮的可用性。
    bool hasControlChannel() const;

    /// 设备端 jar 在**本机**的路径：exe 旁优先，源码树里的 vendored jar 兜底。
    static QString serverJarPath();

signals:
    void stateChanged(ScrcpyConnection::State state, const QString& detail);

    /// 人类可读的过程日志，逐条对应界面上该显示的消息。
    void logMessage(const QString& line);

    /// 握手完成、首帧尺寸已知 —— 到这一步才算"真的连上了"。
    /// 只发一次，供"连接成功"这类一次性语义使用。
    void sessionReady(const QString& deviceName, quint32 codecId, const QSize& videoSize);

    /// 会话信息变化 —— **每次** session 包都会发（含首个）。画面尺寸在会话中途
    /// 会因旋转 / resize 改变，渲染层必须每次都能收到，只靠 sessionReady 会漏掉。
    void streamInfoChanged(const Scrcpy::SessionInfo& info);

    /// 一个媒体包。pts 在 config 包上无意义，由 hasPts 标记。
    void frameArrived(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data);

    /// 会话结束（主动断开 / 链路断开 / 失败）。reason 为空表示用户主动断开。
    void finished(const QString& reason);

    /// 控制通道就绪状态变化（建立 / 断开）。
    ///
    /// 单独给一个信号而不是让 UI 去轮询 hasControlChannel()：控制通道是在 accept
    /// 视频连接**之后**才连上来的（服务端按 video → audio → control 顺序连），
    /// 所以它天然比 finished 早不了 —— 界面要跟着它开关按钮，就得有人通知。
    void controlChannelChanged(bool ready);
    void socketGapMs(qint64 ms);

    /// 设备端**显式禁用**了音频（codec id = 0）：Android 10 及以下、或采集失败。
    /// 只是"这次没有声音"，视频照常 —— 不要当失败处理。
    void audioStreamDisabled();

    /// 设备端音频配置错误（codec id = 1），或给了一个本项目不解码的编码。
    void audioUnavailable(const QString& reason);

    /// 一段裸 PCM（48000Hz / 立体声 / 16-bit LE），直接交给 AudioPlayer。
    void audioPcmArrived(const QByteArray& pcm);
    void audioStatusChanged(const QJsonObject& status);
    /// Android 剪贴板变化同步到计算机。
    void deviceClipboardChanged(const QString& text);
    /// 焦点输入框信息回包（GET_FOCUS_INFO 的响应）。
    /// focused/editable 为 false 时 bounds 无意义。
    void focusInfoArrived(int displayId, bool focused, bool editable,
                          const QRect& bounds, const QString& text);
    /// 写文本结果回包（SET_TEXT 的响应）。
    void setTextResult(bool success, const QString& text);
    /// 虚拟屏已移除或目标应用已退出。主机收到后应立即收尾对应窗口。
    void virtualDisplayEnded(int displayId, quint8 reason);
    /// 主屏旋转结果：bit0 = 旋转锁定已自动解锁。
    void rotationStatusChanged(quint8 flags);

    /// 服务端报出了新建虚拟屏的 display id（见 virtualDisplayId()）。
    ///
    /// 比 controlChannelChanged 还晚一点点：服务端要先连上 video socket、开出编码器，
    /// 才会去建虚拟屏、打那行日志。所以"拿到 id 之后要在这块屏上干点什么"必须挂这里，
    /// 不能挂在连上那一刻。
    ///
    /// 只在拿到**有效的** id 时发一次（一台会话一个虚拟屏，不会来回变）。
    void virtualDisplayIdChanged(int displayId);

private:
    using AdbCallback = std::function<void(bool ok, const QByteArray& out, const QByteArray& err)>;

    void syncDebugFlags();
    /// 跑一条一次性 adb 命令。
    ///
    /// 允许同时存在多条在途命令（收尾时要用 `reverse --remove`，而紧接着的新会话
    /// 已经在跑 push 了）。回调至多触发一次 —— FailedToStart 与 finished 都可能来，
    /// 用共享标志去重。
    void runAdb(const QStringList& args, AdbCallback done);

    void setState(State state, const QString& detail = QString());

    /// 记录致命错误并收尾。
    void fail(const QString& reason);

    void stepPush(quint64 gen);
    void stepTunnel(quint64 gen);
    void stepForward(quint64 gen, const QString& reverseError);
    void connectForwardSocket(quint64 gen);
    void stepLaunch(quint64 gen);

    /// 只在指定端口成功 listen 时返回 true。
    bool listenOnPort(quint16 port);

    /// 回滚 reverse 映射，完成后调用 then（可为空）。调用即视为映射已不存在。
    void removeTunnel();

    void onNewConnection();
    void onSocketReadyRead();
    void onSocketError();
    void onVideoDisconnected(const QString& reason);
    void onServerOutput();

    /// 认领服务端连进来的第一个 socket —— 视频流。之后开始读流头。
    void adoptVideoSocket(QTcpSocket* socket);

    /// 认领第二个 socket —— 控制通道（control=true 时服务端才会连）。
    void adoptControlSocket(QTcpSocket* socket);

    /// 认领音频 socket（m_params.audio 为真时，服务端在 video 之后连它）。
    void adoptAudioSocket(QTcpSocket* socket);
    void onAudioReadyRead();
    void onControlReadyRead();
    void parseControlMessages();

    /// 设备端 abstract socket 名：scrcpy_%08x。
    QString socketName() const;
    /// scid 的 %08x 形式，同时也是服务端参数 scid= 的取值。
    QString scidText() const;


    /// 异步回调是否仍然属于当前会话。
    bool alive(quint64 generation) const { return generation == m_generation; }

    /// 统一的清理出口。clean 时只是空转，不重复发 finished()。
    void teardown(const QString& reason);

    // ---- 会话参数 ----
    quint64 m_generation = 0;
    State m_state = State::Idle;
    QString m_serial;
    quint32 m_scid = 0;
    quint16 m_port = 0;
    bool m_tunnelCreated = false;
    bool m_forward = false;
    QTcpSocket* m_forwardSocket = nullptr;

    /// 本会话的采集/编码参数，由 start() 传入，stepLaunch() 拿来拼命令行。
    Scrcpy::ServerParams m_params;

    // ---- 握手产物 ----
    QString m_deviceName;
    quint32 m_codecId = 0;
    QSize m_videoSize;
    /// 最近一次尺寸变更是否由客户端 resize 触发（session header 的 R 位）。
    /// 由 streamInfoChanged() 携带出去，所以必须留下来，不能只当局部变量用。
    bool m_clientResized = false;
    bool m_videoResourcesExhausted = false;
    bool m_waitingForServerExit = false;
    QByteArray m_serverOutputBuffer;

    /// 服务端新建的虚拟屏 display id（从它那行 "New display: … (id=N)" 日志里抠的）。
    /// -1 = 还没拿到 / 本会话投的是主屏。见 Utils::parseVirtualDisplayId()。
    int m_virtualDisplayId = -1;

    // ---- 收流统计 ----
    quint64 m_frameCount = 0;
    qint64 m_bytesReceived = 0;
    bool m_firstPacketLogged = false;
    QElapsedTimer m_socketTimer;
    QElapsedTimer m_ioProfileTimer;
    qint64 m_ioReads = 0, m_ioBytes = 0, m_ioChunkMax = 0, m_ioGapMax = 0, m_ioParseMax = 0;


    // ---- 对象 ----
    QTcpServer* m_server = nullptr;
    QTcpSocket* m_socket = nullptr;
    /// 控制通道。control=false 或尚未接上时为 nullptr。
    QTcpSocket* m_controlSocket = nullptr;

    /// 音频通道。audio=false 或尚未接上时为 nullptr。
    QTcpSocket* m_audioSocket = nullptr;

    /// 音频流解析器（codec id + 12B 包头 + PCM 负载）。
    /// 只在 audio=true 时才会被喂数据。
    AudioStreamParser* m_audioParser = nullptr;

    /// 是否已经打印过"这条连接的 PCM 有几个接收者"（诊断用，只打印一次）。
    bool m_audioConsumersLogged = false;
    QByteArray m_controlReceiveBuffer;
    /// 焦点回包日志限流（诊断用）
    QElapsedTimer m_focusLogTimer;
    bool m_clipboardSyncEnabled = false;
    QString m_lastDeviceClipboardText;

    /// 显示电源是否正被我们压着（发过 setDisplayPower(false) 且还没发回 true）。
    ///
    /// SET_DISPLAY_POWER(false) 改的是 SurfaceFlinger 层的**全局**状态，服务端进程被杀时
    /// 不会自动恢复。留着灭屏的话，下一次会话的 ScreenCapture 会拿不到有效 surface、
    /// 报 java.lang.IllegalArgumentException 而整路失败。teardown() 靠这个标志补发还原。
    bool m_displayForcedOff = false;
    ScrcpyStreamParser* m_parser = nullptr;
    QList<QProcess*> m_adbProcs;      ///< 在途的一次性 adb 命令
    QProcess* m_serverProc = nullptr; ///< 设备端 server 本体（adb shell 长期存活）
};

#endif // SCRCPYCONNECTION_H
