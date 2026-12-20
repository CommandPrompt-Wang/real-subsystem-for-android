// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MIRRORSESSION_H
#define MIRRORSESSION_H
#include "inputrouter.h"
#include "uhidtouchscreen.h"

#include <QObject>
#include <QIcon>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QThread>
#include <QSet>
#include <QElapsedTimer>

#include "scrcpy/sessioninfo.h"
#include "scrcpy/videodecoder.h"

class AdbCommand;
class MirrorWindow;
class KeymapMapper;
class ScrcpyConnection;
class VideoDecodeWorker;
class QTimer;

// 管理一路投屏的连接、解码器和窗口生命周期。
// H.26x config 包由合并器暂存并前置到媒体包，不单独送入解码器。
class MirrorSession : public QObject
{
    Q_OBJECT

public:
    explicit MirrorSession(QObject* parent = nullptr);
    ~MirrorSession() override;

    /// 新建连接和窗口，收到 session 信息后配置解码器。
    void start(const QString& serial, const Scrcpy::ServerParams& params = {});

    /// 复用已有连接；主屏采集不能重复启动，收尾时也不能停止借用的连接。
    /// 连接或解码器不可用时返回 false，不创建窗口。
    bool attach(ScrcpyConnection* connection);

    /// 主动停止并收尾（关窗口、关解码器、断连接）。重复调用安全。
    void stop();
    void setBackgroundTransition(bool pending, bool minimize = false);
    void finishBackground();

    void setWindowTitleText(const QString& title);
    void setWindowIcon(const QIcon& icon);
    void setTaskbarAppPackage(const QString& package) { m_taskbarAppPackage = package; }
    void setWindowMemoryIdentity(const QString& serial, const QString& windowKey);

    /// 在投屏显示上启动应用；START_APP 等控制通道就绪后发送。
    void setStartApp(const QString& package);
    /// 设置虚拟屏返回探测目标，不发送 START_APP。
    void setVirtualBackTarget(const QString& package);
    /// 设置音频定向采集的目标包名：应用窗口 = 该应用；桌面窗口保持空串（抓全部）。
    void setAudioTargetPackage(const QString& package) { m_audioTargetPackage = package; }

    /// 虚拟屏尚未建立或投主屏时返回 -1。
    int virtualDisplayId() const;

    /// 当前希望虚拟屏达到的像素尺寸（窗口物理内容区/最近一次 resize 目标）。
    QSize displaySizeTarget() const;

    MirrorWindow* mirrorWindow() const;

    /// 包含桌面和应用窗口；常驻连接不计入。
    static int openWindowCount();

    QString serial() const;

    /// 控制物理显示电源，熄屏不影响画面采集；通道未就绪时返回 false。
    bool setDisplayPower(bool on);

    /// 屏幕控制是否可用（控制通道已就绪）。
    bool hasScreenControl() const;

    /// Android 返回键：Down/Up 原样注入，不修改为其他动作。
    void sendBack();

signals:
    /// 逐条过程日志，交给 LogBus 展示。
    void logMessage(const QString& line);

    /// 会话结束（主动停止 / 链路断开 / 出错）。reason 为空表示主动停止。
    void finished(const QString& reason);

    void screenControlChanged(bool available);

    /// 虚拟屏创建完成后才能获得 id 并在该显示上启动 intent。
    void virtualDisplayIdChanged(int displayId);

    /// 服务端编码器已启动并发送首个视频会话信息。
    void videoSessionReady();
    void backgroundRequested();

private:
    void applyLifecycleTarget();
    void onVirtualDisplayEnded(int displayId, quint8 reason);
    void onStreamInfoChanged(const Scrcpy::SessionInfo& info);
    void onFrameArrived(quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data);
    void onFrameReady(const QImage& frame);
    void onFrameReadyYuv(const Scrcpy::VideoFrame& frame);
    void recordFrame(const QSize& size, const QString& renderer);
    void syncInitialFrameSize();
    void onDecoderReady(const QString& decoderName, const QSize& videoSize);
    void onFrameSizeChanged(const QSize& videoSize);
    void checkRotationApplied(const QSize& videoSize);
    void onRotateTimeout();
    void onDecodeFailed(const QString& reason);
    void onConnectionFinished(const QString& reason);
    void onWindowClosed();
    int forwardedMouseButtonMask() const;
    void onMouseInput(int action, int actionButton, int buttons,
                      const QPoint& position, const QSize& frameSize,
                      Qt::MouseButton qtButton, Qt::KeyboardModifiers modifiers);
    void onScrollInput(const QPoint& position, const QSize& frameSize,
                       float hScroll, float vScroll, int buttons,
                       Qt::KeyboardModifiers modifiers);
    void onKeyInput(bool down, int qtKey,
                    Qt::KeyboardModifiers modifiers, const QString& text);
    void reloadKeymapProfile();

    /// PC 输入法桥：设备端焦点输入框信息（GET_FOCUS_INFO 回包）。
    void onFocusInfo(int displayId, bool focused, bool editable,
                     const QRect& bounds, const QString& text);
    /// PC 输入法桥：组字提交，写进设备端焦点输入框。
    void onImeCommit(const QString& text);
    /// 当前配置是否允许本机输入法工作（全局开关开启，且未因鼠标捕获被禁用）。
    bool localImeAllowed() const;
    /// 用户点击镜像窗口后，向设备端查询一次焦点输入框（带节流）。
    void requestImeFocus();
    void syncLocalIme();
    void syncLocalImeForMouseLock();
    void syncKeymapPause();
    void updateKeymapPause();
    /// PC 输入法桥使用的连接：优先常驻连接（它独占设备上的 UiAutomation）。
    ScrcpyConnection* imeConnection() const;

    /// 窗口客户区尺寸变化时同步 flex 虚拟屏。
    void onWindowResized(const QSize& size);
    void ensureHardwareKeyboard();
    void closeHardwareKeyboard();
    void sendHardwareKeyboardReport();
    void syncHardwareTouchscreen();
    void closeHardwareTouchscreen();
    void refreshDisplayRotation();
    void onDisplayRotationProbeFinished(bool ok, const QString& output, const QString& error);
    void applyDisplayRotation(int rotation);
    void sendKeymapTouch(quint8 action, quint64 pointerId, const QPoint& position,
                         const QSize& frameSize, quint16 pressure);

    /// power_on=false 不会关闭已点亮的屏幕，起流后还需发送 SetDisplayPower(false)。
    void applyKeepScreenOff();

    /// 控制通道和虚拟屏就绪后发送 START_APP。
    void applyStartApp();

    void teardown();

    /// 当前打开的投屏窗口数（见 openWindowCount()）。
    static int s_openWindowCount;

    /// 虚拟屏销毁前移除其根任务，避免系统将任务迁回主屏。
    /// MIUI 上 FLAG_ACTIVITY_EXCLUDE_FROM_RECENTS 不足以避免任务出现在最近列表中。

    /// 记一条错误日志并结束会话。
    void fail(const QString& reason);

    /// 把连接的信号接到本会话上（start() 与 attach() 共用）。
    void bindConnection(ScrcpyConnection* connection);
    void bindWindow();
    int inputDisplayId() const;

    ScrcpyConnection* m_conn = nullptr;
    KeymapMapper* m_keymapMapper = nullptr;

    /// 借用的常驻连接仍供屏幕控制使用，收尾时只能断开信号。
    bool m_keymapManualPaused = false;
    bool m_ownsConnection = true;
    bool m_backgroundTransition = false;
    QElapsedTimer m_backgroundMinimizeClock;
    int m_backgroundAnimationTime = 0;
    bool m_preserveTasks = false;

    QPointer<MirrorWindow> m_window;
    QString m_windowTitle;
    QIcon m_windowIcon;
    QString m_taskbarAppPackage;
    QString m_memorySerial;
    QString m_memoryWindowKey;

    /// 本会话的启动参数。powerOn == false 即用户要“保持物理屏幕熄灭”，
    /// 起流后要由 applyKeepScreenOff() 补发一次熄屏。
    Scrcpy::ServerParams m_params;
    /// 本会话是否已经补发过熄屏（发成功就不再重复；用户之后的操作优先）。
    bool m_keepScreenOffSent = false;

    /// 要在本会话所投的显示上启动的应用包名（虚拟屏那条路用），空表示不启动。
    QString m_startAppPackage;
    /// 任意 intent 虚拟屏的返回探测目标包名。
    QString m_virtualBackTargetPackage;
    /// 是否已经发过 START_APP。与熄屏同理：发失败就留着，下次机会重试。
    bool m_startAppSent = false;
    /// 生命周期目标已交给设备端监听器；display id/控制通道就绪时只设置一次。
    bool m_lifecycleTargetSent = false;

    /// attach 时旧 config 已经过期，需等待 RESET_VIDEO 后的新 SPS/PPS。
    bool m_awaitingCodecConfig = false;

    QThread* m_decodeThread = nullptr;
    VideoDecodeWorker* m_decodeWorker = nullptr;
    QTimer* m_resizeTimer = nullptr;
    QTimer* m_rotateTimer = nullptr;
    bool m_rotatePending = false;
    QSize m_rotateBeforeSize;
    QSize m_pendingResize;
    bool m_resizeAwaitingMetadata = false;
    quint64 m_streamGeneration = 0;
    quint64 m_resizeStreamGeneration = 0;
    QSize m_resizeVideoSize;
    /// 首帧同步尺寸只是编码协商后的校准，不是用户可见窗口尺寸，
    /// 因此不能覆盖 SQLite 中的用户窗口记忆。
    bool m_ignoreNextInitialResizeSave = false;
    bool m_hardwareKeyboardCreated = false;
    bool m_hardwareTouchscreenCreated = false;
    UhidTouchscreen m_uhidTouchscreen;
    /// 主屏 UHID 触摸屏当前使用的显示旋转（0..3），-1 表示尚未查到。
    int m_uhidDisplayRotation = -1;
    QTimer* m_touchscreenRotationTimer = nullptr;
    AdbCommand* m_touchscreenRotationCommand = nullptr;
    /// 仅桌面投屏注册 UHID 键盘；否则整机级键盘会压住虚拟屏的输入法。
    bool m_hardwareKeyboardAllowed = false;
    quint8 m_hardwareModifiers = 0;
    QSet<quint8> m_hardwareKeys;
    /// 已转发给 Android 的按下键；松开只在对应按下也转发过时才放行，保证 down/up 成对。
    QSet<int> m_forwardedKeys;
    QSet<int> m_forwardedMouseButtons;

    quint64 m_framesDecoded = 0;
    bool m_firstFrameLogged = false;
    QElapsedTimer m_frameGapTimer;
    QElapsedTimer m_packetProfileClock;
    qint64 m_profilePts = -1, m_profileArrival = 0, m_profileReport = 0;
    qint64 m_ptsGapMax = 0, m_arrivalGapMax = 0, m_transitDrift = 0;
    qint64 m_transitMin = 0, m_transitMax = 0;
    qint64 m_profileInputEvents = 0;

    /// PC 输入法桥：设备端最后一个焦点输入框是否可编辑（不可编辑时不转发提交）。
    bool m_imeEditable = false;
    /// 本机输入法是否正在组字（preedit 非空）。
    bool m_localImeComposing = false;
    /// 输入框查询节流（点击很频繁，别每条都发）。
    QElapsedTimer m_lastImeQuery;
    /// 焦点轮询：窗口激活时定时查一次设备焦点，保证"点没点中输入框"都能浮出本地输入框。
    QTimer* m_imePollTimer{nullptr};
    /// 本会话是否已向 AudioRouter 登记过窗口（teardown 时配平）。
    bool m_audioWindowOpened = false;
    /// 音频定向采集的目标包名：应用窗口 = 该应用；桌面窗口 = 空（抓全部）。
    QString m_audioTargetPackage;

    /// 防止连接结束和窗口关闭回调在收尾期间重入。
    bool m_stopping = false;
    InputRouter m_inputRouter;
};

#endif // MIRRORSESSION_H
