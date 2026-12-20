// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mirrorsession.h"
#include <QCoreApplication>
#include "virtualdisplaycleanup.h"

#include "mirrorwindow.h"
#include "displayrotation.h"
#include "keymapmapper.h"
#include "appwindowmemory.h"
#include "audiorouter.h"
#include "sessionbus.h"
#include "notify.h"
#include "toast.h"
#include "scrcpy/scrcpyconnection.h"
#include "scrcpy/scrcpyprotocol.h"
#include "scrcpy/videodecoderfactory.h"
#include "videodecodeworker.h"
#include "appconfig.h"
#include "utils.h"

#include <cstdint>
#include <QApplication>
#include <QMetaObject>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QScreen>
#include <QTimer>
#include <QtMath>

using namespace Scrcpy;

namespace {

qint32 qtKeyToAndroid(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return 29 + (key - Qt::Key_A);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return key == Qt::Key_0 ? 7 : 8 + (key - Qt::Key_1);
    }
    switch (key)
    {
    case Qt::Key_Space: return 62;
    case Qt::Key_Backspace: return 67;
    case Qt::Key_Tab: return 61;
    case Qt::Key_Return:
    case Qt::Key_Enter: return 66;
    case Qt::Key_Escape: return 111;
    case Qt::Key_Delete: return 112;
    case Qt::Key_Insert: return 124;
    case Qt::Key_Home: return 122;
    case Qt::Key_End: return 123;
    case Qt::Key_PageUp: return 92;
    case Qt::Key_PageDown: return 93;
    case Qt::Key_Left: return 21;
    case Qt::Key_Right: return 22;
    case Qt::Key_Up: return 19;
    case Qt::Key_Down: return 20;
    case Qt::Key_Shift: return 59;
    case Qt::Key_Control: return 113;
    case Qt::Key_Alt: return 57;
    case Qt::Key_Meta: return 117;
    case Qt::Key_Minus: return 69;
    case Qt::Key_Plus: return 70;
    case Qt::Key_Equal: return 70;
    case Qt::Key_Comma: return 55;
    case Qt::Key_Period: return 56;
    case Qt::Key_Slash: return 76;
    case Qt::Key_Backslash: return 73;
    case Qt::Key_Semicolon: return 74;
    case Qt::Key_Apostrophe: return 75;
    case Qt::Key_BracketLeft: return 71;
    case Qt::Key_BracketRight: return 72;
    case Qt::Key_Back: return 4;
    default: return 0;
    }
}

quint8 qtKeyToHidUsage(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z) return quint8(0x04 + (key - Qt::Key_A));
    if (key >= Qt::Key_1 && key <= Qt::Key_9) return quint8(0x1E + (key - Qt::Key_1));
    if (key == Qt::Key_0) return 0x27;
    switch (key)
    {
    case Qt::Key_Space: return 0x2C;
    case Qt::Key_Backspace: return 0x2A;
    case Qt::Key_Tab: return 0x2B;
    case Qt::Key_Return:
    case Qt::Key_Enter: return 0x28;
    case Qt::Key_Escape: return 0x29;
    case Qt::Key_CapsLock: return 0x39;
    case Qt::Key_Delete: return 0x4C;
    case Qt::Key_Insert: return 0x49;
    case Qt::Key_Home: return 0x4A;
    case Qt::Key_End: return 0x4D;
    case Qt::Key_PageUp: return 0x4B;
    case Qt::Key_PageDown: return 0x4E;
    case Qt::Key_Right: return 0x4F;
    case Qt::Key_Left: return 0x50;
    case Qt::Key_Down: return 0x51;
    case Qt::Key_Up: return 0x52;
    case Qt::Key_Minus: return 0x2D;
    case Qt::Key_Equal: return 0x2E;
    case Qt::Key_BracketLeft: return 0x2F;
    case Qt::Key_BracketRight: return 0x30;
    case Qt::Key_Backslash: return 0x31;
    case Qt::Key_Semicolon: return 0x33;
    case Qt::Key_Apostrophe: return 0x34;
    case Qt::Key_QuoteLeft: return 0x35;
    case Qt::Key_Comma: return 0x36;
    case Qt::Key_Period: return 0x37;
    case Qt::Key_Slash: return 0x38;
    case Qt::Key_F1: return 0x3A;
    case Qt::Key_F2: return 0x3B;
    case Qt::Key_F3: return 0x3C;
    case Qt::Key_F4: return 0x3D;
    case Qt::Key_F5: return 0x3E;
    case Qt::Key_F6: return 0x3F;
    case Qt::Key_F7: return 0x40;
    case Qt::Key_F8: return 0x41;
    case Qt::Key_F9: return 0x42;
    case Qt::Key_F10: return 0x43;
    case Qt::Key_F11: return 0x44;
    case Qt::Key_F12: return 0x45;
    case Qt::Key_Shift: return 0xE1;
    case Qt::Key_Control: return 0xE0;
    case Qt::Key_Alt: return 0xE2;
    case Qt::Key_Meta: return 0xE3;
    default: return 0;
    }
}

qint32 qtMetaState(Qt::KeyboardModifiers modifiers)
{
    qint32 state = 0;
    if (modifiers & Qt::ShiftModifier) state |= 1;
    if (modifiers & Qt::AltModifier) state |= 2;
    if (modifiers & Qt::ControlModifier) state |= 4096;
    if (modifiers & Qt::MetaModifier) state |= 65536;
    return state;
}

} // namespace

MirrorSession::MirrorSession(QObject* parent)
    : QObject(parent)
{
    m_keymapMapper = new KeymapMapper(this);
    connect(m_keymapMapper, &KeymapMapper::touch, this,
            [this](quint8 action, quint64 pointerId, const QPoint& position,
                   const QSize& frameSize, quint16 pressure) {
                if (m_stopping || !m_conn || frameSize.isEmpty())
                {
                    return;
                }
                sendKeymapTouch(action, pointerId, position, frameSize, pressure);
            });
    connect(m_keymapMapper, &KeymapMapper::mouseLockChanged, this,
            [this](bool locked, const QPointF& center, qreal radius, const QSize& frameSize) {
                if (m_window)
                {
                    m_window->setKeymapMouseLock(locked, center, radius, frameSize);
                    syncLocalImeForMouseLock();
                }
            });

    m_resizeTimer = new QTimer(this);
    m_resizeTimer->setSingleShot(true);
    m_resizeTimer->setInterval(50);
    connect(m_resizeTimer, &QTimer::timeout, this, [this]() {
        if (m_stopping || m_params.newDisplay.isEmpty() || !m_conn
            || m_pendingResize.isEmpty())
        {
            return;
        }
        if (!m_conn->resizeVirtualDisplay(m_pendingResize.width(), m_pendingResize.height()))
        {
            emit logMessage(QCoreApplication::translate("rs4a", "同步虚拟屏尺寸失败：%1x%2")
                                .arg(m_pendingResize.width())
                                .arg(m_pendingResize.height()));
            if (m_window) m_window->finishResizeMask();
        }
        else
        {
            m_resizeAwaitingMetadata = true;
        }
    });

    m_rotateTimer = new QTimer(this);
    m_rotateTimer->setSingleShot(true);
    m_rotateTimer->setInterval(3000);
    connect(m_rotateTimer, &QTimer::timeout, this, &MirrorSession::onRotateTimeout);

    m_decodeThread = new QThread(this);
    m_decodeWorker = new VideoDecodeWorker();
    m_decodeWorker->moveToThread(m_decodeThread);

    connect(m_decodeWorker, &VideoDecodeWorker::decoderReady,
            this, &MirrorSession::onDecoderReady);
    connect(m_decodeWorker, &VideoDecodeWorker::frameReady,
            this, &MirrorSession::onFrameReady);
    connect(m_decodeWorker, &VideoDecodeWorker::frameReadyYuv,
            this, &MirrorSession::onFrameReadyYuv);
    connect(m_decodeWorker, &VideoDecodeWorker::streamFrameReady, this,
            [this](quint64 generation, const QSize& size) {
                if (!m_stopping && m_window && m_resizeStreamGeneration != 0
                    && generation == m_resizeStreamGeneration && size == m_resizeVideoSize
                    && !m_resizeTimer->isActive())
                {
                    m_window->finishResizeMask();
                    m_resizeStreamGeneration = 0;
                }
            });
    connect(m_decodeWorker, &VideoDecodeWorker::frameSizeChanged,
            this, &MirrorSession::onFrameSizeChanged);
    connect(m_decodeWorker, &VideoDecodeWorker::decodeFailed,
            this, &MirrorSession::onDecodeFailed);
    connect(m_decodeWorker, &VideoDecodeWorker::pipelineTiming, this,
            [this](qint64 packets, qint64 queued, qint64 decoded) {
                if (AppConfig::framePerformanceLog)
                    emit logMessage((m_conn ? m_conn->profileContext() : QString()) + QStringLiteral("D_FRAME pipeline packets=%1 queueMax=%2ms decodeMax=%3ms")
                        .arg(packets).arg(queued).arg(decoded));
            });
    connect(m_decodeWorker, &VideoDecodeWorker::submitGapMs,
            this, [this](qint64 ms) {
                if (AppConfig::framePerformanceLog)
                {
                    emit logMessage((m_conn ? m_conn->profileContext() : QString()) + QCoreApplication::translate("rs4a", "解码提交间隔：%1 ms").arg(ms));
                }
            });
    connect(m_decodeWorker, &VideoDecodeWorker::decodeSubmitMs,
            this, [this](qint64 ms) {
                if (AppConfig::framePerformanceLog)
                {
                    emit logMessage(QCoreApplication::translate("rs4a", "FFmpeg submit 耗时：%1 ms").arg(ms));
                }
            });
    connect(m_decodeWorker, &VideoDecodeWorker::decodeTakeMs,
            this, [this](qint64 ms) {
                if (AppConfig::framePerformanceLog)
                {
                    emit logMessage(QCoreApplication::translate("rs4a", "FFmpeg takeFrame 耗时：%1 ms").arg(ms));
                }
            });
    connect(m_decodeWorker, &VideoDecodeWorker::frameReadyAvailable,
            this, [this]() {
                if (m_stopping || !m_decodeWorker)
                {
                    return;
                }
                QMetaObject::invokeMethod(m_decodeWorker, "takeLatestFrame",
                                          Qt::QueuedConnection);
            });

    m_decodeThread->start();
    if (AppConfig::framePerformanceLog) {
        auto* heartbeat = new QTimer(this);
        heartbeat->setInterval(10);
        heartbeat->setTimerType(Qt::PreciseTimer);
        connect(heartbeat, &QTimer::timeout, this,
                [this, last = QElapsedTimer(), report = QElapsedTimer(), maxGap = qint64(0)]() mutable {
            if (m_stopping) return;
            if (!last.isValid()) { last.start(); report.start(); return; }
            maxGap = qMax(maxGap, last.restart());
            if (report.elapsed() >= 2000) {
                emit logMessage((m_conn ? m_conn->profileContext() : QString()) + QStringLiteral("D_FRAME GUI heartbeat gapMax=%1ms").arg(maxGap));
                maxGap = 0; report.restart();
            }
        });
        heartbeat->start();
    }
}

void MirrorSession::bindConnection(ScrcpyConnection* connection)
{
    m_conn = connection;

    // 借用的连接已由 HomePage 转发日志，避免重复记录。
    if (m_ownsConnection)
    {
        connect(m_conn, &ScrcpyConnection::logMessage, this, &MirrorSession::logMessage);
    }

    connect(m_conn, &ScrcpyConnection::streamInfoChanged, this,
            &MirrorSession::onStreamInfoChanged);
    connect(m_conn, &ScrcpyConnection::sessionReady, this,
            [this](const QString&, quint32, const QSize&) { emit videoSessionReady(); });
    connect(m_conn, &ScrcpyConnection::frameArrived, this, &MirrorSession::onFrameArrived);
    connect(m_conn, &ScrcpyConnection::socketGapMs,
            this, [this](qint64 ms) {
                if (AppConfig::framePerformanceLog)
                {
                    emit logMessage((m_conn ? m_conn->profileContext() : QString()) + QCoreApplication::translate("rs4a", "网络收包间隔：%1 ms").arg(ms));
                }
            });
    connect(m_conn, &ScrcpyConnection::finished, this, &MirrorSession::onConnectionFinished);
    connect(m_conn, &ScrcpyConnection::controlChannelChanged, this,
            &MirrorSession::screenControlChanged);

    // PC 输入法桥：设备端回包（焦点输入框信息 / 写文本结果）。
    connect(m_conn, &ScrcpyConnection::focusInfoArrived, this, &MirrorSession::onFocusInfo);
    connect(m_conn, &ScrcpyConnection::rotationStatusChanged, this, [this](quint8 flags) {
        // bit0：服务端发现主屏处于旋转锁定，已自动解锁本次旋转。
        if (m_stopping || (flags & 0x1) == 0)
        {
            return;
        }
        if (m_window)
        {
            Toast::show(m_window, Toast::Info, QCoreApplication::translate("rs4a", "旋转解锁"),
                        QCoreApplication::translate("rs4a", "已自动解锁，将在下次点击时重新锁定"), 4000);
        }
    });
    const auto onSetTextResult = [this](bool success, const QString& text) {
        if (!success && AppConfig::imeDebugLog)
        {
            emit logMessage(QCoreApplication::translate("rs4a", "[D_IME] 电脑输入法：写文本失败（focus=%1）")
                                .arg(text.isEmpty() ? QCoreApplication::translate("rs4a", "<空>") : text));
        }
    };
    connect(m_conn, &ScrcpyConnection::setTextResult, this, onSetTextResult);

    // 应用虚拟屏会话：自己的 server 没开 UiAutomation（一台设备只能注册一个），
    // 焦点查询/写文本由常驻连接代劳。
    ScrcpyConnection* imeConn = SessionBus::instance()->connection();
    if (imeConn && imeConn != m_conn)
    {
        connect(imeConn, &ScrcpyConnection::focusInfoArrived, this, &MirrorSession::onFocusInfo);
        connect(imeConn, &ScrcpyConnection::setTextResult, this, onSetTextResult);
    }

    // 控制通道就绪后立即注册 UHID，避免第一次按键前软键盘已弹出。
    connect(m_conn, &ScrcpyConnection::controlChannelChanged, this, [this](bool ready) {
        if (ready)
        {
            ensureHardwareKeyboard();
            syncHardwareTouchscreen();
            // 窗口可能先于控制通道打开：通道就绪后补发一次音频开关状态。
            AudioRouter::instance()->refresh();
        }
    });

    // attach 时控制通道可能已就绪，不会再次发送就绪信号。
    if (m_conn->hasControlChannel())
    {
        ensureHardwareKeyboard();
        syncHardwareTouchscreen();
    }
    // 虚拟屏 id 是"能在这块屏上跑任意 intent"的前提，逐层转给页面。
    connect(m_conn, &ScrcpyConnection::virtualDisplayIdChanged, this,
            &MirrorSession::virtualDisplayIdChanged);
    connect(m_conn, &ScrcpyConnection::virtualDisplayEnded, this,
            &MirrorSession::onVirtualDisplayEnded);
    connect(m_conn, &ScrcpyConnection::virtualDisplayIdChanged, this,
            [this](int id) {
                if (m_window) m_window->setBackgroundAvailable(id > 0 && m_ownsConnection);
                applyLifecycleTarget();
                // START_APP 可能在新虚拟屏建立前就收到控制通道就绪信号。
                // 等 display id 到达后重试，避免被服务端忽略而窗口一直是空/桌面。
                applyStartApp();
                syncHardwareTouchscreen();
            });
    // START_APP 必须等控制通道就绪才能发；它比 session 包来得晚，所以两处都要试。
    connect(m_conn, &ScrcpyConnection::controlChannelChanged, this,
            [this](bool ready) {
                if (ready)
                {
                    m_conn->setActivityEventDebug(AppConfig::activityEventLog);
                    applyStartApp();
                    applyLifecycleTarget();
                    ensureHardwareKeyboard();
                    syncHardwareTouchscreen();
                }
            });
}

MirrorSession::~MirrorSession()
{
    teardown();
}

void MirrorSession::bindWindow()
{
    m_keymapManualPaused = false;
    if (m_window)
    {
        m_window->setKeymapProfileKey(m_taskbarAppPackage.isEmpty()
                                          ? KeymapProfile::desktopTarget()
                                          : m_taskbarAppPackage);
    }
    if (m_window)
    {
        connect(m_window, &MirrorWindow::keymapProfileChanged, this,
                &MirrorSession::reloadKeymapProfile, Qt::UniqueConnection);
        connect(m_window, &MirrorWindow::keymapManualPauseChanged, this, [this](bool paused) {
            m_keymapManualPaused = paused;
            updateKeymapPause();
        });
    }
    reloadKeymapProfile();
    m_inputRouter.setTargets(AppConfig::inputTargets);
    m_inputRouter.output = [this](const InputRouter::Event& e) {
        if (m_stopping || !m_conn || e.size.isEmpty()) return;
        if (AppConfig::framePerformanceLog) ++m_profileInputEvents;
        if (e.target == InputRouter::Pen)
            m_conn->injectPen(e.action, e.tool, e.position, e.size, e.pressure, e.xTilt, e.yTilt, e.buttons);
        else m_conn->injectTouch(e.action, e.id, e.position.x(), e.position.y(),
                                e.size.width(), e.size.height(), e.pressure, e.actionButton, e.buttons);
    };
    connect(SessionBus::instance(), &SessionBus::inputRoutingChanged, this, [this] {
        m_inputRouter.setTargets(AppConfig::inputTargets);
    });
    connect(m_window, &MirrorWindow::inputsReleased, this, [this] {
        m_inputRouter.releaseAll();
        if (m_keymapMapper)
        {
            m_keymapMapper->releaseAll();
        }
        m_forwardedKeys.clear();
        m_forwardedMouseButtons.clear();
        if (m_hardwareKeyboardCreated)
        {
            m_hardwareKeys.clear();
            m_hardwareModifiers = 0;
            sendHardwareKeyboardReport();
        }
    });
    connect(m_window, &MirrorWindow::closed, this, &MirrorSession::onWindowClosed);
    connect(m_window, &MirrorWindow::backgroundRequested, this, &MirrorSession::backgroundRequested);
    connect(m_window, &MirrorWindow::resizedTo, this, &MirrorSession::onWindowResized);
    connect(m_window, &MirrorWindow::mouseInput, this, &MirrorSession::onMouseInput);
    connect(m_window, &MirrorWindow::mouseDeltaInput, this,
            [this](const QPointF& frameDelta, const QSize& frameSize) {
                if (!m_stopping && m_keymapMapper)
                {
                    m_keymapMapper->handleLockedMouseMove(frameDelta, frameSize);
                }
            });
    connect(m_window, &MirrorWindow::penInput, this,
            [this](quint8 action, quint8 tool, QPoint pos, QSize size, quint16 pressure,
                   qint16 xTilt, qint16 yTilt, qint32 buttons) {
        if (m_stopping || !m_conn) return;
        InputRouter::Event e;
        e.action = action; e.tool = tool; e.position = pos; e.size = size; e.pressure = pressure;
        e.xTilt = xTilt; e.yTilt = yTilt; e.buttons = buttons;
        m_inputRouter.route(InputRouter::Pen, e);
        if (action == ScrcpyProtocol::kMotionActionDown)
            QTimer::singleShot(120, this, [this] { requestImeFocus(); });
    });
    connect(m_window, &MirrorWindow::touchInput, this,
            [this](quint8 action, quint64 id, quint16 pressure, QPoint pos, QSize size) {
        if (m_stopping || !m_conn || size.isEmpty()) return;
        InputRouter::Event e;
        e.action = action; e.id = id; e.position = pos; e.size = size; e.pressure = pressure;
        m_inputRouter.route(InputRouter::Touch, e);
        if (action == ScrcpyProtocol::kMotionActionDown)
            QTimer::singleShot(120, this, [this] { requestImeFocus(); });
    });
    connect(m_window, &MirrorWindow::scrollInput, this, &MirrorSession::onScrollInput);
    connect(m_window, &MirrorWindow::keyInput, this, &MirrorSession::onKeyInput);
    connect(m_window, &MirrorWindow::backRequested, this, &MirrorSession::sendBack);
    connect(m_window, &MirrorWindow::rotateRequested, this, [this] {
        if (m_stopping || !m_conn || !m_conn->rotateDevice())
        {
            return;
        }
        const QSize before = m_conn->sessionInfo().videoSize;
        m_rotateBeforeSize = before;
        m_rotatePending = !before.isEmpty();
        if (m_rotatePending)
        {
            m_rotateTimer->start();
        }
    });
    connect(m_window, &MirrorWindow::imeCommit, this, &MirrorSession::onImeCommit);
    connect(m_window, &MirrorWindow::localImeComposingChanged, this, [this](bool composing) {
        m_localImeComposing = composing;
        updateKeymapPause();
    });

    // 点击可能落在子控件上或早于焦点变化，需要在窗口激活时轮询焦点。
    if (!m_imePollTimer)
    {
        m_imePollTimer = new QTimer(this);
        m_imePollTimer->setInterval(700);
        connect(m_imePollTimer, &QTimer::timeout, this, [this]() {
            if (m_window && m_window->isActiveWindow())
            {
                requestImeFocus();
            }
        });
    }
    connect(SessionBus::instance(), &SessionBus::forwardLocalImeChanged, this,
            &MirrorSession::syncLocalIme, Qt::UniqueConnection);
    connect(SessionBus::instance(), &SessionBus::keymapPauseChanged, this,
            &MirrorSession::syncKeymapPause, Qt::UniqueConnection);
    syncLocalIme();
}

void MirrorSession::setWindowTitleText(const QString& title)
{
    m_windowTitle = title;
    if (m_window)
    {
        m_window->setWindowTitle(title);
    }
}

void MirrorSession::setWindowIcon(const QIcon& icon)
{
    m_windowIcon = icon;
    if (m_window)
    {
        m_window->setWindowIcon(icon);
    }
}

void MirrorSession::setWindowMemoryIdentity(const QString& serial,
                                            const QString& windowKey)
{
    m_memorySerial = serial;
    m_memoryWindowKey = windowKey;
}

QString MirrorSession::serial() const
{
    return m_conn ? m_conn->serial() : QString();
}

MirrorWindow* MirrorSession::mirrorWindow() const
{
    // 定义放 .cpp：mirrorsession.h 里 MirrorWindow 只有前置声明，
    // QPointer<MirrorWindow> 要转成裸指针得看到完整类型。
    return m_window;
}

int MirrorSession::virtualDisplayId() const
{
    return m_conn ? m_conn->virtualDisplayId() : -1;
}

QSize MirrorSession::displaySizeTarget() const
{
    if (m_pendingResize.isValid())
    {
        return m_pendingResize;
    }
    if (m_window)
    {
        return m_window->physicalContentSize();
    }
    return {};
}

bool MirrorSession::setDisplayPower(bool on)
{
    return m_conn && m_conn->setDisplayPower(on);
}

bool MirrorSession::hasScreenControl() const
{
    return m_conn && m_conn->hasControlChannel();
}

void MirrorSession::start(const QString& serial, const ServerParams& params)
{
    if (serial.isEmpty())
    {
        fail(QCoreApplication::translate("rs4a", "没有可投屏的设备"));
        return;
    }

    if (!hasVideoDecoder())
    {
        fail(QCoreApplication::translate("rs4a", "未找到 FFmpeg 解码库，无法解码画面"));
        return;
    }

    // 参数留给本会话用：powerOn == false 时起流后要补发熄屏（applyKeepScreenOff）。
    m_params = params;
    m_preserveTasks = false;
    m_backgroundTransition = false;
    m_keepScreenOffSent = false;

    m_window = new MirrorWindow(nullptr, AppConfig::gpuRendering);
    ++s_openWindowCount;
    if (!m_taskbarAppPackage.isEmpty())
    {
        const QString error = m_window->setTaskbarAppPackage(m_taskbarAppPackage);
        if (!error.isEmpty()) emit logMessage(error);
    }
    if (!m_windowIcon.isNull())
    {
        m_window->setWindowIcon(m_windowIcon);
    }
    if (m_windowTitle.isEmpty())
    {
        m_windowTitle = QCoreApplication::translate("rs4a", "桌面");
    }
    if (!m_windowTitle.isEmpty())
    {
        m_window->setWindowTitle(m_windowTitle);
    }
    m_window->setFlexDisplay(!m_params.newDisplay.isEmpty());
    if (!m_params.newDisplay.isEmpty())
    {
        const int x = m_params.newDisplay.indexOf(QLatin1Char('x'));
        if (x > 0)
        {
            const int w = m_params.newDisplay.left(x).toInt();
            const int h = m_params.newDisplay.mid(x + 1).section(QLatin1Char('/'), 0, 0).toInt();
            if (w > 0 && h > 0)
            {
                const QSize saved =
                    (!m_memorySerial.isEmpty() && !m_memoryWindowKey.isEmpty())
                        ? AppWindowMemory::load(m_memorySerial, m_memoryWindowKey)
                        : QSize();
                const QSize initialAndroidSize =
                    saved.isValid() ? saved : QSize(w, h);
                const QRect available = QGuiApplication::primaryScreen()
                                            ? QGuiApplication::primaryScreen()->availableGeometry()
                                            : QRect(0, 0, 1280, 800);
                constexpr int kAppBarHeight = 45;
                QSize contentTarget = initialAndroidSize.scaled(
                    QSize(qRound(available.width() * 0.90),
                          qMax(155, qRound(available.height() * 0.90) - kAppBarHeight)),
                    Qt::KeepAspectRatio);
                contentTarget = contentTarget.expandedTo(QSize(320, 155));
                m_window->resize(contentTarget.width(),
                                 contentTarget.height() + kAppBarHeight);
                m_window->move(available.center() - m_window->rect().center());
            }
        }
    }
    m_window->setStatusText(QCoreApplication::translate("rs4a", "正在连接 %1 …").arg(serial));
    bindWindow();
    m_window->show();

    if (m_params.flexDisplay && m_params.newDisplay.contains(QLatin1Char('x')))
    {
        const QSize initialSize = m_window->physicalContentSize();
        if (initialSize.width() > 0 && initialSize.height() > 0)
        {
            const int slash = m_params.newDisplay.indexOf(QLatin1Char('/'));
            const QString density = slash >= 0 ? m_params.newDisplay.mid(slash) : QString();
            m_params.newDisplay = QStringLiteral("%1x%2%3")
                                      .arg(initialSize.width())
                                      .arg(initialSize.height())
                                      .arg(density);
            emit logMessage(QCoreApplication::translate("rs4a", "虚拟屏初始尺寸：%1").arg(m_params.newDisplay));
        }
    }

    m_startAppSent = false;
    m_lifecycleTargetSent = false;

    emit logMessage(QCoreApplication::translate("rs4a", "开始投屏：%1").arg(serial));

    // 这条路径自己建连接（少数派：没有可复用的持久连接时才会走到）。
    m_ownsConnection = true;
    bindConnection(new ScrcpyConnection(this));
    if (!m_audioWindowOpened) {
        m_audioWindowOpened = true;
        AudioRouter::instance()->windowOpened(m_conn, m_audioTargetPackage);
    }
    m_conn->start(serial, m_params);
}

bool MirrorSession::attach(ScrcpyConnection* connection)
{
    if (!connection)
    {
        fail(QCoreApplication::translate("rs4a", "没有可复用的连接"));
        return false;
    }
    if (!hasVideoDecoder())
    {
        fail(QCoreApplication::translate("rs4a", "未找到 FFmpeg 解码库，无法解码画面"));
        return false;
    }

    // 借别人的连接：不持有、收尾时也不能停它（它还担着屏幕控件那条控制通道）。
    m_ownsConnection = false;
    // 只有桌面投屏允许注册 UHID 硬件键盘（见成员注释）。
    m_hardwareKeyboardAllowed = true;
    bindConnection(connection);

    // 复用别人会话的参数：不补发熄屏 —— 那是 HomePage 那条连接的职责
    // （SessionBus::applyKeepScreenOffIfNeeded 会在控制通道就绪时做）。
    m_params = ServerParams{};
    m_params.powerOn = true;
    m_keepScreenOffSent = true;

    m_window = new MirrorWindow(nullptr, AppConfig::gpuRendering);
    ++s_openWindowCount;
    if (!m_windowIcon.isNull())
    {
        m_window->setWindowIcon(m_windowIcon);
    }
    m_window->setFlexDisplay(!m_params.newDisplay.isEmpty());
    m_window->setWindowTitle(m_windowTitle.isEmpty() ? QCoreApplication::translate("rs4a", "桌面") : m_windowTitle);
    m_window->setStatusText(
        QCoreApplication::translate("rs4a", "正在接入 %1 …").arg(connection->serial()));
    bindWindow();
    m_window->show();

    if (!m_audioWindowOpened)
    {
        m_audioWindowOpened = true;
        AudioRouter::instance()->windowOpened(m_conn, m_audioTargetPackage);
    }

    emit logMessage(QCoreApplication::translate("rs4a", "开始投屏：复用已连接的会话（%1）").arg(connection->serial()));

    // 会话复用可能错过初始握手信息和 H.26x 配置参数：请求编码器重置并丢弃重置生效前的裸媒体包。
    m_awaitingCodecConfig = H26xConfigMerger::neededFor(connection->codecId());
    if (!connection->requestVideoReset())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "请求重置视频编码失败，画面可能异常"));
    }

    onStreamInfoChanged(connection->sessionInfo());
    return true;
}

void MirrorSession::onStreamInfoChanged(const SessionInfo& info)
{
    if (m_stopping)
    {
        return;
    }
    
    if (m_window) m_window->setStreamClientResized(info.clientResized);
    checkRotationApplied(info.videoSize);
    ++m_streamGeneration;
    if ((m_resizeAwaitingMetadata || m_resizeStreamGeneration != 0)
        && !m_resizeTimer->isActive())
    {
        m_resizeStreamGeneration = m_streamGeneration;
        m_resizeVideoSize = info.videoSize;
        m_resizeAwaitingMetadata = false;
    }
    QMetaObject::invokeMethod(m_decodeWorker, "configure", Qt::BlockingQueuedConnection,
                              Q_ARG(quint32, info.codecId),
                              Q_ARG(QSize, info.videoSize),
                              Q_ARG(bool, info.clientResized),
                              Q_ARG(bool, m_awaitingCodecConfig),
                              Q_ARG(bool, AppConfig::gpuRendering));


    applyKeepScreenOff();
    applyStartApp();
}

void MirrorSession::setStartApp(const QString& package)
{
    if (m_startAppPackage == package)
    {
        applyStartApp();
        return;
    }
    m_startAppPackage = package;
    m_virtualBackTargetPackage = package;
    m_lifecycleTargetSent = false;
    m_startAppSent = false;
    applyStartApp();
}

void MirrorSession::setVirtualBackTarget(const QString& package)
{
    m_virtualBackTargetPackage = package;
    m_lifecycleTargetSent = false;
    applyLifecycleTarget();
}

void MirrorSession::applyLifecycleTarget()
{
    if (m_stopping || !m_conn
        || m_params.newDisplay.isEmpty()
        || m_virtualBackTargetPackage.isEmpty()
        || m_conn->virtualDisplayId() <= 0)
    {
        return;
    }
    if (m_lifecycleTargetSent)
    {
        return;
    }

    if (AppConfig::activityEventLog)
    {
        emit logMessage(QCoreApplication::translate("rs4a", 
            "[D_ACTIVITY] 设置生命周期目标 display=%1 package=%2")
            .arg(m_conn->virtualDisplayId())
            .arg(m_virtualBackTargetPackage));
    }
    m_conn->setLifecycleTarget(m_virtualBackTargetPackage);
    m_lifecycleTargetSent = true;
}

void MirrorSession::onVirtualDisplayEnded(int displayId, quint8 reason)
{
    if (m_stopping || m_backgroundTransition || m_conn == nullptr)
    {
        return;
    }

    const int currentId = m_conn->virtualDisplayId();
    if (currentId <= 0 || displayId != currentId)
    {
        return;
    }

    const QString detail = reason == 0
        ? QCoreApplication::translate("rs4a", "虚拟屏已移除")
        : QCoreApplication::translate("rs4a", "目标应用已退出虚拟屏");
    if (AppConfig::activityEventLog)
    {
        emit logMessage(QCoreApplication::translate("rs4a", 
            "[D_ACTIVITY] 收到生命周期结束 display=%1 reason=%2")
            .arg(displayId)
            .arg(reason));
    }
    if (reason == 0)
    {
        QTimer::singleShot(1500, this, [this, displayId, detail]() {
            if (!m_stopping && m_conn && m_conn->virtualDisplayId() == displayId)
            {
                emit logMessage(QCoreApplication::translate("rs4a", "%1，关闭投屏窗口").arg(detail));
                stop();
            }
        });
        return;
    }
    emit logMessage(QCoreApplication::translate("rs4a", "%1，关闭投屏窗口").arg(detail));
    stop();
}

void MirrorSession::applyStartApp()
{
    if (m_startAppSent || m_startAppPackage.isEmpty() || !m_conn)
    {
        return;
    }
    if (!m_params.newDisplay.isEmpty() && m_conn->virtualDisplayId() <= 0)
    {
        // 虚拟屏尚未建好：等 virtualDisplayIdChanged() 再发。
        return;
    }
    if (!m_conn->hasControlChannel())
    {
        // 控制通道是服务端最后连的一条，可能还没接上 —— 留着下一次机会再试。
        return;
    }

    // 失败就留着标志位等重试；成功就不再重复。
    m_startAppSent = m_conn->startApp(m_startAppPackage);
}

void MirrorSession::applyKeepScreenOff()
{
    if (m_keepScreenOffSent || m_params.powerOn || !m_conn)
    {
        return;
    }
    if (!m_conn->hasControlChannel())
    {
        // 控制通道还没接上（服务端是后连它的）：留着下一次 session 包再试。
        return;
    }

    // 失败则留着标志位，等下次机会重试；成功就不再重复 —— 用户随后的显式操作优先。
    m_keepScreenOffSent = m_conn->setDisplayPower(false);
}

void MirrorSession::onFrameArrived(quint64 pts, bool hasPts, bool keyFrame,
                                   const QByteArray& data)
{
    if (m_stopping || !m_decodeWorker)
    {
        return;
    }
    if (AppConfig::framePerformanceLog) {
        if (hasPts) {
            if (!m_packetProfileClock.isValid()) m_packetProfileClock.start();
            const auto arrival = m_packetProfileClock.elapsed();
            if (m_profilePts >= 0 && qint64(pts) >= m_profilePts) {
                const auto ptsGap = qint64(pts) - m_profilePts;
                const auto arrivalGap = arrival - m_profileArrival;
                m_ptsGapMax = qMax(m_ptsGapMax, ptsGap);
                m_arrivalGapMax = qMax(m_arrivalGapMax, arrivalGap);
                m_transitDrift += arrivalGap * 1000 - ptsGap;
                m_transitMin = qMin(m_transitMin, m_transitDrift);
                m_transitMax = qMax(m_transitMax, m_transitDrift);
            }
            m_profilePts = qint64(pts); m_profileArrival = arrival;
            if (arrival - m_profileReport >= 2000) {
                emit logMessage((m_conn ? m_conn->profileContext() : QString()) + QStringLiteral("D_FRAME source ptsGapMax=%1ms arrivalGapMax=%2ms transitDrift=%3ms driftRange=%4ms inputEvents=%5")
                    .arg(m_ptsGapMax / 1000.0, 0, 'f', 1).arg(m_arrivalGapMax)
                    .arg(m_transitDrift / 1000.0, 0, 'f', 1).arg((m_transitMax - m_transitMin) / 1000.0, 0, 'f', 1).arg(m_profileInputEvents));
                m_profileReport = arrival;
                m_ptsGapMax = m_arrivalGapMax = m_transitDrift = m_transitMin = m_transitMax = 0;
                m_profileInputEvents = 0;
            }
        }
        QElapsedTimer timer;
        timer.start();
        const auto queuedAt = timer.msecsSinceReference();
        auto* worker = m_decodeWorker;
        QMetaObject::invokeMethod(worker, [worker, pts, hasPts, keyFrame, data, queuedAt] {
            worker->submitTimed(pts, hasPts, keyFrame, data, queuedAt);
        }, Qt::QueuedConnection);
        return;
    }
    QMetaObject::invokeMethod(m_decodeWorker, "submit", Qt::QueuedConnection,
                              Q_ARG(quint64, pts),
                              Q_ARG(bool, hasPts),
                              Q_ARG(bool, keyFrame),
                              Q_ARG(QByteArray, data));
}

void MirrorSession::onFrameReady(const QImage& frame)
{
    if (m_stopping)
    {
        return;
    }

    recordFrame(frame.size(), QStringLiteral("CPU"));
    if (m_window)
    {
        m_window->presentFrame(frame);
        syncInitialFrameSize();
    }
}

void MirrorSession::onFrameReadyYuv(const Scrcpy::VideoFrame& frame)
{
    if (m_stopping)
    {
        return;
    }

    recordFrame(frame.size, QStringLiteral("GPU"));
    if (m_window)
    {
        m_window->presentFrameYuv(frame);
        syncInitialFrameSize();
    }
}

void MirrorSession::recordFrame(const QSize& size, const QString& renderer)
{
    ++m_framesDecoded;
    if (m_frameGapTimer.isValid())
    {
        const qint64 gapMs = m_frameGapTimer.restart();
        if (AppConfig::framePerformanceLog && gapMs >= 50)
        {
            emit logMessage(QCoreApplication::translate("rs4a", "帧间隔：%1 ms（%2）").arg(gapMs).arg(renderer));
        }
    }
    else
    {
        m_frameGapTimer.start();
    }
    if (!m_firstFrameLogged)
    {
        m_firstFrameLogged = true;
        emit logMessage(QCoreApplication::translate("rs4a", "首帧已解码：%1x%2")
                            .arg(size.width())
                            .arg(size.height()));
    }
}

void MirrorSession::syncInitialFrameSize()
{
    if (m_window && m_framesDecoded == 1)
    {
        m_ignoreNextInitialResizeSave = true;
        onWindowResized(m_window->physicalContentSize());
    }
}

void MirrorSession::onDecoderReady(const QString& decoderName, const QSize& videoSize)
{
    if (m_stopping)
    {
        return;
    }
    emit logMessage(QCoreApplication::translate("rs4a", "解码器已就绪：%1 / %2x%3")
                        .arg(decoderName)
                        .arg(videoSize.width())
                        .arg(videoSize.height()));
}

void MirrorSession::onFrameSizeChanged(const QSize& videoSize)
{
    if (m_stopping)
    {
        return;
    }
    emit logMessage(QCoreApplication::translate("rs4a", "画面尺寸变化：%1x%2")
                        .arg(videoSize.width())
                        .arg(videoSize.height()));
    checkRotationApplied(videoSize);
    if (m_params.newDisplay.isEmpty() && m_keymapMapper && m_keymapMapper->isActive())
    {
        QTimer::singleShot(80, this, [this] {
            if (!m_stopping)
            {
                refreshDisplayRotation();
            }
        });
    }
}

void MirrorSession::checkRotationApplied(const QSize& videoSize)
{
    if (!m_rotatePending || m_rotateBeforeSize.isEmpty() || videoSize.isEmpty())
    {
        return;
    }
    const auto landscape = [](const QSize& s) { return s.width() > s.height(); };
    if (landscape(videoSize) != landscape(m_rotateBeforeSize))
    {
        m_rotatePending = false;
        m_rotateTimer->stop();
    }
}

void MirrorSession::onRotateTimeout()
{
    if (m_stopping || !m_rotatePending)
    {
        return;
    }
    if (m_conn)
    {
        checkRotationApplied(m_conn->sessionInfo().videoSize);
    }
    if (!m_rotatePending)
    {
        return;
    }
    m_rotatePending = false;
    if (m_window)
    {
        notifyError(m_window, QCoreApplication::translate("rs4a", "旋转无响应"),
                    QCoreApplication::translate("rs4a", "旋转请求发出，但应用似乎未响应。应用可能不支持旋转。"));
    }
}

void MirrorSession::onDecodeFailed(const QString& reason)
{
    if (!m_stopping)
    {
        fail(reason);
    }
}

void MirrorSession::onConnectionFinished(const QString& reason)
{
    if (m_stopping)
    {
        return;
    }

    if (reason.isEmpty())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "投屏已停止（收到 %1 帧）").arg(m_framesDecoded));
    }
    else
    {
        emit logMessage(QCoreApplication::translate("rs4a", "投屏结束：%1（收到 %2 帧）")
                            .arg(reason)
                            .arg(m_framesDecoded));
    }

    m_stopping = true;
    if (m_window)
    {
        m_window->close();
    }
    m_stopping = false;

    teardown();
    emit finished(reason);
}

void MirrorSession::onWindowClosed()
{
    // 用户关掉窗口 = 主动结束投屏。
    if (m_stopping)
    {
        return;
    }
    emit logMessage(QCoreApplication::translate("rs4a", "窗口已关闭，结束投屏"));
    stop();
}

void MirrorSession::sendBack()
{
    if (m_stopping || !m_conn)
    {
        return;
    }
    if (AppConfig::activityEventLog)
    {
        emit logMessage(QCoreApplication::translate("rs4a", 
            "[D_ACTIVITY] 点击返回 display=%1，正在查询任务状态")
            .arg(m_conn->virtualDisplayId()));
    }
    m_conn->reportActivityState();
    if (!AppConfig::preventSoftKeyboard)
    {
        closeHardwareKeyboard();
    }
    m_conn->injectKeycode(ScrcpyProtocol::kActionDown,
                          ScrcpyProtocol::kKeycodeBack, 0, 0);
    QTimer::singleShot(50, this, [this]() {
        if (!m_stopping && m_conn)
        {
            m_conn->injectKeycode(ScrcpyProtocol::kActionUp,
                                  ScrcpyProtocol::kKeycodeBack, 0, 0);
            if (AppConfig::activityEventLog)
            {
                emit logMessage(QCoreApplication::translate("rs4a", 
                    "[D_ACTIVITY] 返回键 UP 已发送，等待设备状态同步"));
            }
            m_conn->reportActivityState();
        }
    });

}


void MirrorSession::reloadKeymapProfile()
{
    if (!m_keymapMapper)
    {
        return;
    }
    KeymapProfile profile;
    if (m_window)
    {
        const QString key = m_taskbarAppPackage.isEmpty()
            ? KeymapProfile::desktopTarget()
            : m_taskbarAppPackage;
        profile = KeymapProfile::loadForTarget(key);
    }
    m_keymapMapper->setProfile(profile);
    updateKeymapPause();
    syncHardwareTouchscreen();
}

int MirrorSession::forwardedMouseButtonMask() const
{
    Qt::MouseButtons held = Qt::NoButton;
    for (int button : m_forwardedMouseButtons)
    {
        held |= static_cast<Qt::MouseButton>(button);
    }
    int mask = 0;
    if (held & Qt::LeftButton) mask |= ScrcpyProtocol::kMotionButtonPrimary;
    if (held & Qt::RightButton) mask |= ScrcpyProtocol::kMotionButtonSecondary;
    if (held & Qt::MiddleButton) mask |= ScrcpyProtocol::kMotionButtonTertiary;
    if (held & Qt::BackButton) mask |= ScrcpyProtocol::kMotionButtonBack;
    if (held & Qt::ForwardButton) mask |= ScrcpyProtocol::kMotionButtonForward;
    return mask;
}

void MirrorSession::onMouseInput(int action, int actionButton, int buttons,
                                 const QPoint& position, const QSize& frameSize,
                                 Qt::MouseButton qtButton, Qt::KeyboardModifiers modifiers)
{
    if (m_stopping || !m_conn || frameSize.isEmpty())
    {
        return;
    }
    const bool isDown = action == ScrcpyProtocol::kMotionActionDown;
    const bool isUp = action == ScrcpyProtocol::kMotionActionUp;
    const bool isMove = action == ScrcpyProtocol::kMotionActionMove;
    const bool isHover = action == ScrcpyProtocol::kMotionActionHoverMove;
    if (isDown || isUp)
    {
        // 对齐 WSA-Next 的 Through/mouseTaken：
        // 1. 松开时总是先让映射器抬起它自己的触点（即使对应按下其实透传给了 Android）；
        // 2. 用 passedDown（这里按物理鼠标键记录）决定松开归谁：按下曾透传给 Android 的键，
        //    无论映射此刻是否认领，都必须把松开交还给 Android，避免 Android 侧按键卡住；
        // 3. 按下被映射消费或从未透传的键，松开不会发给 Android。
        const bool taken = m_keymapMapper
            && m_keymapMapper->handleMouseButton(isDown, qtButton, modifiers, frameSize);
        const int buttonKey = static_cast<int>(qtButton);
        if (isDown)
        {
            if (taken)
            {
                return;
            }
            if (qtButton != Qt::NoButton)
            {
                if (m_forwardedMouseButtons.contains(buttonKey))
                {
                    return;
                }
                m_forwardedMouseButtons.insert(buttonKey);
            }
        }
        else
        {
            const bool passedDown = qtButton != Qt::NoButton
                && m_forwardedMouseButtons.remove(buttonKey);
            if (!passedDown)
            {
                return;
            }
        }
        buttons = forwardedMouseButtonMask();
    }
    else if (isMove || isHover)
    {
        if (m_keymapMapper
            && m_keymapMapper->handleMouseMove(QPointF(position), frameSize))
        {
            return;
        }
        const int mask = forwardedMouseButtonMask();
        if (isMove && mask == 0)
        {
            // 只有被映射消费的鼠标按键处于按下状态：不要把它泄漏成普通拖动。
            return;
        }
        buttons = isMove ? mask : 0;
    }
    const bool down = isDown || isMove || buttons != 0;
    InputRouter::Event e;
    e.action = action; e.id = ScrcpyProtocol::kPointerIdMouse; e.position = position; e.size = frameSize;
    e.pressure = down ? 0xffff : 0; e.actionButton = actionButton; e.buttons = buttons;
    m_inputRouter.route(InputRouter::Mouse, e);
    if (down)
    {
        // 点进输入框后，系统焦点可能还要一两帧才落到 EditText 上，稍微等一下再查。
        QTimer::singleShot(120, this, [this]() { requestImeFocus(); });
    }
}

bool MirrorSession::localImeAllowed() const
{
    if (!AppConfig::forwardLocalIme)
    {
        return false;
    }
    return !(m_keymapMapper && m_keymapMapper->isMouseLocked()
             && m_keymapMapper->profile().disableImeOnMouseLock);
}

void MirrorSession::syncLocalIme()
{
    if (m_stopping || !m_window)
    {
        return;
    }
    const bool localIme = localImeAllowed();
    m_window->setLocalImeEnabled(localIme);
    m_imeEditable = false;
    if (!localIme)
    {
        m_localImeComposing = false;
    }
    m_window->setImeFocusRect(QRect());
    m_lastImeQuery.invalidate();
    syncKeymapPause();
}

void MirrorSession::syncLocalImeForMouseLock()
{
    if (m_stopping || !m_window || !m_keymapMapper
        || !m_keymapMapper->profile().disableImeOnMouseLock)
    {
        return;
    }
    const bool localIme = localImeAllowed();
    m_window->setLocalImeEnabled(localIme);
    if (!localIme)
    {
        m_window->setImeFocusRect(QRect());
    }
    m_lastImeQuery.invalidate();
    syncKeymapPause();
}

void MirrorSession::syncKeymapPause()
{
    if (m_stopping || !m_window)
    {
        return;
    }
    if (localImeAllowed() || AppConfig::keymapPauseOnEditing)
    {
        m_imePollTimer->start();
        if (m_window->isActiveWindow())
        {
            requestImeFocus();
        }
    }
    else
    {
        m_imePollTimer->stop();
        m_imeEditable = false;
        m_window->setImeFocusRect(QRect());
    }
    updateKeymapPause();
}

void MirrorSession::updateKeymapPause()
{
    if (!m_keymapMapper)
    {
        return;
    }
    const bool paused = m_keymapManualPaused || (AppConfig::keymapPauseOnEditing
        && (m_imeEditable || m_localImeComposing));
    m_keymapMapper->setPaused(paused);
}

void MirrorSession::requestImeFocus()
{
    ScrcpyConnection* conn = imeConnection();
    if (m_stopping
        || (!localImeAllowed() && !AppConfig::keymapPauseOnEditing)
        || !conn || !conn->hasControlChannel())
    {
        return;
    }
    if (m_lastImeQuery.isValid() && m_lastImeQuery.elapsed() < 250)
    {
        return;
    }
    m_lastImeQuery.restart();
    conn->requestFocusInfo(inputDisplayId());
}

int MirrorSession::inputDisplayId() const
{
    return m_conn && m_conn->virtualDisplayId() >= 0 ? m_conn->virtualDisplayId() : 0;
}

ScrcpyConnection* MirrorSession::imeConnection() const
{
    // 常驻连接独占设备上的 UiAutomation（一台设备只能注册一个），因此焦点查询和写文本
    // 都走它；没有常驻连接（极端情况）才退回本会话自己的连接。
    ScrcpyConnection* conn = SessionBus::instance()->connection();
    return conn ? conn : m_conn;
}

void MirrorSession::onFocusInfo(int displayId, bool focused, bool editable,
                                const QRect& bounds, const QString& text)
{
    Q_UNUSED(text);
    if (m_stopping)
    {
        return;
    }
    // 常驻连接能看到所有显示器，只接受当前窗口的焦点。
    if (displayId != inputDisplayId())
    {
        m_imeEditable = false;
        if (m_window)
        {
            m_window->setImeFocusRect(QRect());
        }
        updateKeymapPause();
        return;
    }
    const bool wasEditable = m_imeEditable;
    const bool localIme = localImeAllowed();
    m_imeEditable = focused && editable;
    if (m_window)
    {
        m_window->setImeFocusRect(localIme && m_imeEditable ? bounds : QRect());
    }
    if (localIme && m_imeEditable && !wasEditable && AppConfig::imeDebugLog)
    {
        emit logMessage(QCoreApplication::translate("rs4a", "[D_IME] 电脑输入法：已浮出输入框 %1x%2 @ %3,%4（display %5）")
                            .arg(bounds.width()).arg(bounds.height())
                            .arg(bounds.x()).arg(bounds.y()).arg(displayId));
    }
    updateKeymapPause();
}

void MirrorSession::onImeCommit(const QString& text)
{
    ScrcpyConnection* conn = imeConnection();
    if (m_stopping || !localImeAllowed() || !conn || !m_imeEditable || text.isEmpty())
    {
        return;
    }
    conn->setText(inputDisplayId(), text);
}

void MirrorSession::onScrollInput(const QPoint& position, const QSize& frameSize,
                                  float hScroll, float vScroll, int buttons,
                                  Qt::KeyboardModifiers modifiers)
{
    if (m_stopping || !m_conn || frameSize.isEmpty())
    {
        return;
    }
    if (m_keymapMapper
        && m_keymapMapper->handleMouseWheel(hScroll, vScroll, modifiers, frameSize))
    {
        return;
    }
    if (!m_inputRouter.canScroll())
    {
        return;
    }
    m_conn->injectScroll(quint32(position.x()), quint32(position.y()),
                         quint16(frameSize.width()), quint16(frameSize.height()),
                         hScroll, vScroll, buttons);
}

void MirrorSession::onKeyInput(bool down, int qtKey,
                               Qt::KeyboardModifiers modifiers, const QString& text)
{
    if (m_stopping || !m_conn)
    {
        return;
    }
    // WSA-Next Through 的 passedDown 语义：先让映射器处理松开以抬起触点，
    // 再按“按下时是否透传给 Android”决定松开去向；转给 Android 的按下一定收到对应松开。
    const QSize frameSize = m_window ? m_window->inputFrameSize() : QSize();
    const bool taken = m_keymapMapper
        && m_keymapMapper->handleKey(down, qtKey, modifiers, frameSize);
    if (down)
    {
        if (taken)
        {
            return;
        }
        m_forwardedKeys.insert(qtKey);
    }
    else if (!m_forwardedKeys.remove(qtKey))
    {
        return;
    }
    const quint8 usage = qtKeyToHidUsage(qtKey);
    const auto modifierBit = [](quint8 hidUsage) -> quint8 {
        switch (hidUsage)
        {
        case 0xE0: case 0xE4: return 0x01; // Ctrl
        case 0xE1: case 0xE5: return 0x02; // Shift
        case 0xE2: case 0xE6: return 0x04; // Alt
        case 0xE3: case 0xE7: return 0x08; // Win/Meta
        default: return 0;
        }
    };
    const quint8 bit = modifierBit(usage);
    if (AppConfig::preventSoftKeyboard && m_hardwareKeyboardAllowed)
    {
        ensureHardwareKeyboard();
        if (bit)
        {
            if (down)
            {
                m_hardwareModifiers |= bit;
            }
            else
            {
                m_hardwareModifiers &= ~bit;
            }
        }
        else if (usage >= 0x04 && usage <= 0x65)
        {
            if (down)
            {
                m_hardwareKeys.insert(usage);
            }
            else
            {
                m_hardwareKeys.remove(usage);
            }
        }
        sendHardwareKeyboardReport();
        return;
    }
    const qint32 androidKey = qtKeyToAndroid(qtKey);
    if (down && androidKey == 0 && !text.isEmpty())
    {
        m_conn->injectText(text);
        return;
    }
    if (androidKey > 0)
    {
        m_conn->injectKeycode(down ? ScrcpyProtocol::kActionDown
                                   : ScrcpyProtocol::kActionUp,
                              androidKey, 0, qtMetaState(modifiers));
    }
}

void MirrorSession::ensureHardwareKeyboard()
{
    if (!m_conn || !m_hardwareKeyboardAllowed)
    {
        return;
    }
    if (!AppConfig::preventSoftKeyboard)
    {
        closeHardwareKeyboard();
        return;
    }
    if (m_hardwareKeyboardCreated)
    {
        return;
    }
    if (m_conn->openHardwareKeyboard())
    {
        m_hardwareKeyboardCreated = true;
        emit logMessage(QCoreApplication::translate("rs4a", "已注册 UHID 硬件键盘（阻止软键盘弹出）"));
        sendHardwareKeyboardReport();
    }
    else
    {
        emit logMessage(QCoreApplication::translate("rs4a", "注册 UHID 硬件键盘失败，软键盘可能仍会弹出"));
    }
}

void MirrorSession::closeHardwareKeyboard()
{
    if (!m_conn || !m_hardwareKeyboardCreated)
    {
        return;
    }
    m_conn->closeHardwareKeyboard();
    m_hardwareKeyboardCreated = false;
    m_hardwareKeys.clear();
    m_hardwareModifiers = 0;
}

void MirrorSession::sendHardwareKeyboardReport()
{
    if (!m_conn || !m_hardwareKeyboardCreated)
    {
        return;
    }
    QByteArray report(8, 0);
    report[0] = char(m_hardwareModifiers);
    int index = 2;
    for (quint8 usage : m_hardwareKeys)
    {
        if (usage >= 0xE0 && usage <= 0xE7)
        {
            continue;
        }
        if (index >= 8)
        {
            break;
        }
        report[index++] = char(usage);
    }
    m_conn->sendHardwareKeyboardReport(report);
}

void MirrorSession::syncHardwareTouchscreen()
{
    if (!m_conn)
    {
        return;
    }
    const bool mainDisplay = m_params.newDisplay.isEmpty();
    const bool displayReady = mainDisplay || m_conn->virtualDisplayId() > 0;
    const bool wanted = m_keymapMapper && m_keymapMapper->isActive()
        && m_conn->hasControlChannel() && displayReady;
    if (mainDisplay && !m_touchscreenRotationTimer)
    {
        m_touchscreenRotationTimer = new QTimer(this);
        m_touchscreenRotationTimer->setInterval(1000);
        connect(m_touchscreenRotationTimer, &QTimer::timeout,
                this, &MirrorSession::refreshDisplayRotation);
    }
    if (!wanted)
    {
        if (m_touchscreenRotationTimer)
        {
            m_touchscreenRotationTimer->stop();
        }
        if (m_hardwareTouchscreenCreated)
        {
            closeHardwareTouchscreen();
        }
        return;
    }
    if (mainDisplay)
    {
        m_touchscreenRotationTimer->start();
        if (m_uhidDisplayRotation < 0)
        {
            // 还不知道主屏旋转时先不注册 UHID，映射触摸会走 SDK 注入（与当前画面方向一致）。
            refreshDisplayRotation();
            return;
        }
        applyDisplayRotation(m_uhidDisplayRotation);
    }
    else
    {
        if (m_touchscreenRotationTimer)
        {
            m_touchscreenRotationTimer->stop();
        }
        applyDisplayRotation(0);
    }
    if (!m_hardwareTouchscreenCreated)
    {
        m_uhidTouchscreen.releaseAll();
        if (m_conn->openHardwareTouchscreen())
        {
            m_hardwareTouchscreenCreated = true;
            emit logMessage(QCoreApplication::translate("rs4a", "已注册 UHID 触摸屏（按键映射）"));
        }
        else
        {
            emit logMessage(QCoreApplication::translate("rs4a", "注册 UHID 触摸屏失败，映射触摸改用 scrcpy 注入"));
        }
    }
}

void MirrorSession::refreshDisplayRotation()
{
    if (m_stopping || !m_conn || !m_params.newDisplay.isEmpty())
    {
        return;
    }
    if (!m_touchscreenRotationCommand)
    {
        m_touchscreenRotationCommand = new AdbCommand(this);
        connect(m_touchscreenRotationCommand, &AdbCommand::finished, this,
                &MirrorSession::onDisplayRotationProbeFinished);
    }
    if (m_touchscreenRotationCommand->isRunning())
    {
        return;
    }
    m_touchscreenRotationCommand->start(
        {QStringLiteral("-s"), m_conn->serial(), QStringLiteral("shell"),
         QStringLiteral("dumpsys window displays")},
        2500);
}

void MirrorSession::onDisplayRotationProbeFinished(bool ok, const QString& output,
                                                   const QString& error)
{
    Q_UNUSED(error);
    if (m_stopping || !m_conn || !m_params.newDisplay.isEmpty() || !ok)
    {
        return;
    }
    const int rotation = parseDisplayRotation(output);
    if (rotation < 0)
    {
        return;
    }
    applyDisplayRotation(rotation);
    syncHardwareTouchscreen();
}

void MirrorSession::applyDisplayRotation(int rotation)
{
    rotation = qBound(0, rotation, 3);
    if (m_uhidDisplayRotation == rotation)
    {
        m_uhidTouchscreen.setDisplayRotation(rotation);
        return;
    }
    if (m_hardwareTouchscreenCreated && m_conn && m_uhidTouchscreen.hasActiveContacts())
    {
        const QByteArray report = m_uhidTouchscreen.releaseAll();
        if (!report.isEmpty())
        {
            m_conn->sendHardwareTouchscreenReport(report);
        }
    }
    m_uhidDisplayRotation = rotation;
    m_uhidTouchscreen.setDisplayRotation(rotation);
}

void MirrorSession::closeHardwareTouchscreen()
{
    const QByteArray report = m_uhidTouchscreen.releaseAll();
    if (m_conn && m_hardwareTouchscreenCreated)
    {
        if (!report.isEmpty())
        {
            m_conn->sendHardwareTouchscreenReport(report);
        }
        m_conn->closeHardwareTouchscreen();
    }
    m_hardwareTouchscreenCreated = false;
}

void MirrorSession::sendKeymapTouch(quint8 action, quint64 pointerId, const QPoint& position,
                                    const QSize& frameSize, quint16 pressure)
{
    if (!m_conn || frameSize.isEmpty())
    {
        return;
    }
    if (m_hardwareTouchscreenCreated)
    {
        const QByteArray report = m_uhidTouchscreen.update(action, pointerId, position, frameSize);
        if (!report.isEmpty())
        {
            if (m_conn->sendHardwareTouchscreenReport(report))
            {
                return;
            }
            m_hardwareTouchscreenCreated = false;
            m_uhidTouchscreen.releaseAll();
        }
    }
    m_conn->injectTouch(action, pointerId, quint32(qMax(0, position.x())),
                        quint32(qMax(0, position.y())),
                        quint16(frameSize.width()), quint16(frameSize.height()),
                        pressure, 0, 0);
}

void MirrorSession::onWindowResized(const QSize& size)
{
    if (m_stopping || m_params.newDisplay.isEmpty() || !m_conn)
    {
        return;
    }
    if (size.width() <= 0 || size.height() <= 0)
    {
        return;
    }

    if (!m_memorySerial.isEmpty() && !m_memoryWindowKey.isEmpty())
    {
        if (m_ignoreNextInitialResizeSave)
        {
            m_ignoreNextInitialResizeSave = false;
        }
        else
        {
            AppWindowMemory::save(m_memorySerial, m_memoryWindowKey, size);
        }
    }

    m_pendingResize = size;
    m_resizeAwaitingMetadata = false;
    m_resizeStreamGeneration = 0;
    if (m_resizeTimer)
    {
        m_resizeTimer->start();
    }
}

void MirrorSession::stop()
{
    if (m_stopping)
    {
        return;
    }
    teardown();
    emit finished(QString());
}

int MirrorSession::s_openWindowCount = 0;

int MirrorSession::openWindowCount()
{
    return s_openWindowCount;
}

void MirrorSession::teardown()
{
    if (m_stopping)
    {
        return;
    }
    if (m_window) m_window->releaseTouches();
    m_inputRouter.releaseAll();
    if (m_keymapMapper)
    {
        m_keymapMapper->releaseAll();
    }
    m_stopping = true;

    if (m_audioWindowOpened)
    {
        m_audioWindowOpened = false;
        AudioRouter::instance()->windowClosed(m_audioTargetPackage, m_conn);
    }

    if (m_imePollTimer)
    {
        m_imePollTimer->stop();
    }
    if (m_touchscreenRotationTimer)
    {
        m_touchscreenRotationTimer->stop();
    }
    if (m_touchscreenRotationCommand)
    {
        m_touchscreenRotationCommand->cancel();
    }
    m_uhidDisplayRotation = -1;
    if (m_rotateTimer)
    {
        m_rotateTimer->stop();
    }
    m_rotatePending = false;

    // 顺序要紧：先断连接（不再有帧进来），再关解码器，最后销毁窗口
    // （窗口析构会触发 closed()，那里靠 m_stopping 挡住重入）。
    if (m_conn)
    {
        closeHardwareTouchscreen();
        closeHardwareKeyboard();
        if (m_ownsConnection)
        {
            if (!m_preserveTasks && !m_params.newDisplay.isEmpty() && m_conn->virtualDisplayId() > 0) {
                m_conn->disconnect(this);
                auto* connection = m_conn;
                VirtualDisplayCleanup::start(connection, AppConfig::adbPath, connection->serial(),
                    connection->virtualDisplayId(), [connection] { connection->stop(); });
            } else {
                m_conn->stop();
            }
        }
        else
        {
            // 借用的连接仍供屏幕控制使用，不能停止。
            m_conn->disconnect(this);
        }
        m_conn = nullptr;
    }

    if (m_decodeWorker)
    {
        QCoreApplication::removePostedEvents(m_decodeWorker, QEvent::MetaCall);
        QMetaObject::invokeMethod(m_decodeWorker, "stop", Qt::BlockingQueuedConnection);
    }
    if (m_decodeThread)
    {
        m_decodeThread->quit();
        m_decodeThread->wait();
    }
    if (m_decodeWorker)
    {
        // 此时解码线程已停止且 stop() 已完成。worker 不再被线程使用；
        // deleteLater() 可能因该线程已退出而永久排队，保留陈旧指针也会让
        // 重复 teardown()/析构再次访问已失效对象。
        delete m_decodeWorker;
        m_decodeWorker = nullptr;
    }
    m_decodeThread = nullptr;
    m_keepScreenOffSent = false;

    if (m_window)
    {
        // 可能从窗口 closeEvent 同步调用到此处，必须延迟销毁以避免 use-after-free。
        m_window->hide();
        m_window->deleteLater();
        m_window = nullptr;
        if (s_openWindowCount > 0)
        {
            --s_openWindowCount;
        }
    }

    m_stopping = false;
}

void MirrorSession::fail(const QString& reason)
{
    const QString text = reason.isEmpty() ? QCoreApplication::translate("rs4a", "未知错误") : reason;
    emit logMessage(QCoreApplication::translate("rs4a", "投屏失败：%1").arg(text));

    const bool wasStopping = m_stopping;
    teardown();
    if (!wasStopping)
    {
        emit finished(text);
    }
}

void MirrorSession::setBackgroundTransition(bool pending, bool minimize)
{
    m_backgroundTransition = pending;
    if (pending) {
        if (m_window) m_window->releaseTouches();
        m_inputRouter.releaseAll();
        m_forwardedKeys.clear();
        m_forwardedMouseButtons.clear();
        m_hardwareKeys.clear();
        m_hardwareModifiers = 0;
        sendHardwareKeyboardReport();
    }
    if (m_window) {
        if (pending && minimize) {
            m_backgroundMinimizeClock.start();
            m_backgroundAnimationTime = m_window->minimizeForBackground();
        } else if (!pending && m_backgroundMinimizeClock.isValid()) {
            m_backgroundMinimizeClock.invalidate();
            m_window->showNormal();
            m_window->raise();
            m_window->activateWindow();
        }
        m_window->setProperty("rsaBackgroundBusy", pending);
        m_window->setEnabled(!pending);
    }
}

void MirrorSession::finishBackground()
{
    // The device operation already verified that all owned tasks left this display.
    m_preserveTasks = true;
    const int remaining = m_backgroundMinimizeClock.isValid()
        ? qMax(0, m_backgroundAnimationTime - int(m_backgroundMinimizeClock.elapsed())) : 0;
    QTimer::singleShot(remaining, this, [this] { stop(); });
}
