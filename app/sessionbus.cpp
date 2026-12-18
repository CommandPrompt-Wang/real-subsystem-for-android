// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "sessionbus.h"
#include <QCoreApplication>

#include "scrcpy/scrcpyconnection.h"
#include "scrcpy/scrcpyprotocol.h"
#include "appconfig.h"
#include "imesuppressor.h"
#include "logbus.h"

#include <QDateTime>

namespace {

/// 同一台设备的“断开”提示冷却窗口。
///
/// 一次拔线会在 1~2 秒内从好几处被发现：主连接 socket 关闭、应用扫描失败、
/// 图标导出失败 —— 合并成一条，既不刷屏也不会把提示条互相顶掉。
///
/// 为什么不是"一次性"标志：设备重连之后又断，应当再提示一次。所以冷却靠时间，
/// 并且在连接成功时清零（见 notifyDeviceConnected）。
constexpr qint64 kDeviceLostCooldownMs = 8000;

} // namespace

SessionBus* SessionBus::instance()
{
    // 同 LogBus：函数内 static + new，永不析构。MirrorPage 析构时还会来解信号，
    // 总线必须活得比页面久。
    static auto* bus = new SessionBus();
    return bus;
}

SessionBus::SessionBus(QObject* parent)
    : QObject(parent)
{
    m_keepPhysScreenOff = AppConfig::keepPhysScreenOff;
    m_imeSuppressor = new ImeSuppressor(this);
    connect(this, &SessionBus::deviceConnectedChanged, this, [this](bool connected) {
        m_imeSuppressor->setConnectedSerial(connected && m_connection ? m_connection->serial() : QString());
    });
    if (QCoreApplication::instance())
    {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this,
                [this]() { m_imeSuppressor->restoreNowBlocking(); });
    }
    m_imeSuppressor->setEnabled(AppConfig::preventSoftKeyboard && AppConfig::disableImeOnConnect);
}

void SessionBus::attach(ScrcpyConnection* connection)
{
    if (m_connection == connection)
    {
        return;
    }

    unbindConnection();
    m_connection = connection;
    if (m_connection)
    {
        bindConnection(m_connection);
    }

    emit connectionChanged();
    // attach 时通道可能已经就绪（理论上少见，但重挂时会发生），同步一次状态。
    notifyDeviceConnected();
    emit screenControlChanged(hasScreenControl());

    // 只有**流已经在跑**时才顺手补一次熄屏 —— 理由同 bindConnection() 里那段注释：
    // 编码器没稳定就压屏会把服务端的 ScreenCapture 弄崩。
    if (deviceConnected())
    {
        applyKeepScreenOffIfNeeded();
    }
}

void SessionBus::bindConnection(ScrcpyConnection* connection)
{
    // “设备已连接”= 握手完成、正在收流。中间那几阶段（推 server / 建隧道 / 握手）
    // 都还不算连上，所以只认 Streaming 这一个状态。
    connect(connection, &ScrcpyConnection::stateChanged, this,
            [this](ScrcpyConnection::State state, const QString&) {
                if (state == ScrcpyConnection::State::Pushing)
                {
                    // 新会话开始：上一轮的"已压屏"标记作废。
                    m_keepScreenOffApplied = false;
                }
                notifyDeviceConnected();
            });

    connect(connection, &ScrcpyConnection::controlChannelChanged, this,
            [this](bool ready) { emit screenControlChanged(ready); });

    // ⚠️ “保持熄灭”**只能等视频流起来之后再压屏**，绝不能在控制通道就绪时就发。
    //
    // 控制通道是服务端按 video → audio → control 顺序连的**最后一条**，它比编码器
    // 稳定下来还早。此刻把显示电源一关，ScreenCapture 就拿不到有效 surface、
    // MediaFormat 尺寸非法，服务端直接：
    //
    //     ERROR: Capture/encoding error: java.lang.IllegalArgumentException: null
    //     INFO: Retrying with -m1024...  /  -m800...
    //     ✗ socket 错误：The remote host closed the connection
    //
    // （实测：14:30:39 那一段，整路失败。）
    //
    // streamInfoChanged 是客户端解析到 session 包头时发的，而那个包由服务端在
    // mediaCodec.start() **之后**才写（SurfaceEncoder.streamCapture），所以那时压屏
    // 是安全的 ——“熄屏之后投屏照旧”正是建立在这个顺序上。
    connect(connection, &ScrcpyConnection::streamInfoChanged, this,
            [this](const Scrcpy::SessionInfo&) { applyKeepScreenOffIfNeeded(); });

    // 连接被 teardown 时 finished 会发；这里不 detach —— 对象还活着，只是空闲，
    // HomePage 仍然持有它。可用性靠 hasScreenControl() / screenControlChanged。
    connect(connection, &ScrcpyConnection::finished, this, [this](const QString&) {
        emit deviceConnectedChanged(false);
        m_deviceConnected = false;
        emit screenControlChanged(false);
    });
}

void SessionBus::unbindConnection()
{
    if (!m_connection)
    {
        return;
    }
    disconnect(m_connection, nullptr, this, nullptr);
    m_connection = nullptr;

    // 卸掉连接等于"没有已连接的设备"，状态要跟着回落，
    // 否则 MirrorPage 会在没有连接时仍然以为可以启动。
    emit deviceConnectedChanged(false);
    m_deviceConnected = false;

    // 压屏标记也跟着作废：下一个连接是全新的一轮。
    m_keepScreenOffApplied = false;
}

bool SessionBus::hasScreenControl() const
{
    return m_connection && m_connection->hasControlChannel();
}

bool SessionBus::deviceConnected() const
{
    return m_connection && m_connection->state() == ScrcpyConnection::State::Streaming;
}

void SessionBus::notifyDeviceConnected()
{
    const bool connected = deviceConnected();
    if (connected == m_deviceConnected)
    {
        return;
    }
    m_deviceConnected = connected;

    // 连上了：清掉断开提示的冷却。这样"重连之后又断"还能再提示一次，
    // 不会因为第一次的 8 秒窗口把第二次吞掉。
    if (connected)
    {
        m_lastLostAtMs = 0;
    }
    emit deviceConnectedChanged(connected);
}

void SessionBus::reportDeviceLost(const QString& serial, const QString& reason)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastLostAtMs < kDeviceLostCooldownMs && serial == m_lastLostSerial)
    {
        return;
    }
    m_lastLostAtMs = now;
    m_lastLostSerial = serial;

    QString text;
    if (serial.isEmpty())
    {
        text = reason;
    }
    else if (reason.isEmpty())
    {
        text = serial;
    }
    else
    {
        text = QStringLiteral("%1：%2").arg(serial, reason);
    }

    // 日志也只在去重后写一条：三处同时发现同一件事时，日志页不该出现三行一样的。
    LogBus::instance()->append(LogLevel::Warn,
                               text.isEmpty() ? QCoreApplication::translate("rs4a", "设备已断开")
                                              : QCoreApplication::translate("rs4a", "设备已断开：%1").arg(text));

    emit deviceLost(serial, reason);
}

void SessionBus::setCodecMaxSize(const QString& serial, const QSize& size)
{
    const QString key = serial.trimmed();
    if (key.isEmpty() || !size.isValid())
    {
        return;
    }
    if (m_codecMaxSizes.value(key) == size)
    {
        return;
    }
    m_codecMaxSizes.insert(key, size);
    emit codecMaxSizeChanged(key);
}

QSize SessionBus::codecMaxSize(const QString& serial) const
{
    return m_codecMaxSizes.value(serial.trimmed());
}

void SessionBus::setOnlineAdbSerials(const QStringList& serials)
{
    if (m_onlineAdbSerials == serials) {
        return;
    }
    m_onlineAdbSerials = serials;
    emit onlineAdbSerialsChanged();
}

void SessionBus::setSelectedSerial(const QString& serial, const QString& deviceName)
{
    // 去掉首尾空白：下拉框里取到的东西不该把空格带进来（否则比较永远不等）。
    const QString trimmed = serial.trimmed();
    m_selectedDeviceName = trimmed.isEmpty() ? QString() : deviceName;
    if (trimmed == m_selectedSerial)
    {
        return; // 刷新会反复发布同一个值，去重后下游才不会每次都重建列表
    }
    m_selectedSerial = trimmed;
    emit selectedSerialChanged(trimmed);
}

bool SessionBus::setDisplayPower(bool on)
{
    if (!m_connection)
    {
        return false;
    }
    return m_connection->setDisplayPower(on);
}

bool SessionBus::wakeDevice()
{
    return m_connection && m_connection->pressKey(ScrcpyProtocol::kKeycodeWakeup);
}

bool SessionBus::sleepDevice()
{
    return m_connection && m_connection->pressKey(ScrcpyProtocol::kKeycodeSleep);
}

bool SessionBus::hasActiveSession() const
{
    return m_connection && m_connection->isActive();
}

void SessionBus::requestConnect()
{
    emit connectRequested();
}

void SessionBus::requestShutdown()
{
    if (m_imeSuppressor)
    {
        m_imeSuppressor->restoreNowBlocking();
    }
    emit shutdownRequested();
}

void SessionBus::notifyScrcpyDebugLogsChanged()
{
    emit scrcpyDebugLogsChanged();
}

void SessionBus::notifyForwardLocalImeChanged()
{
    emit forwardLocalImeChanged();
}

void SessionBus::notifyKeymapPauseChanged()
{
    emit keymapPauseChanged();
}

void SessionBus::notifySmallWindowCompatChanged()
{
    emit smallWindowCompatChanged();
}

void SessionBus::setPreventSoftKeyboard(bool on)
{
    AppConfig::preventSoftKeyboard = on;
    AppConfig::save();
    if (m_imeSuppressor)
    {
        m_imeSuppressor->setEnabled(on && AppConfig::disableImeOnConnect);
    }
}

void SessionBus::setDisableImeOnConnect(bool on)
{
    AppConfig::disableImeOnConnect = on;
    AppConfig::save();
    if (m_imeSuppressor)
    {
        m_imeSuppressor->setEnabled(AppConfig::preventSoftKeyboard && on);
    }
}

void SessionBus::setKeepPhysScreenOff(bool on)
{
    if (m_keepPhysScreenOff == on)
    {
        return;
    }

    m_keepPhysScreenOff = on;
    AppConfig::keepPhysScreenOff = on;
    AppConfig::save();
    emit keepPhysScreenOffChanged(on);

    // 已连接时立刻见效 —— 这个开关管的就是**物理面板**。
    //
    //   开 → setDisplayPower(false)：面板立刻灭，并在服务端置上 keepDisplayPowerOff
    //        （Controller.java:863）。此后每次“亮屏”（KEYCODE_WAKEUP）都只会让面板
    //        闪一下、投屏照常有画面 —— 这正是"保持物理屏熄灭"要的效果。
    //   关 → setDisplayPower(true)：清掉那个标志，面板恢复跟随逻辑态一起亮灭。
    //
    // 两个方向都是**能兑现的动作**：false 真的关得掉面板（SurfaceControl 那条路），
    // true 真的能清掉标志（同一行 863）。所以照实发，不做空头承诺。
    //
    // 另外这个偏好还会被 HomePage / MirrorSession 读去填 `power_on=`，
    // 让下一次会话从一开始就不点屏（见 applyKeepScreenOffIfNeeded）。
    if (hasScreenControl())
    {
        setDisplayPower(!on);
    }
}

void SessionBus::applyKeepScreenOffIfNeeded()
{
    // 已经压过一轮就不再重复：streamInfoChanged **每次** session 包都会发
    //（旋转、改尺寸都会再来一次），没有这个标记就会反复发熄屏。
    if (!m_keepPhysScreenOff || m_keepScreenOffApplied || !hasScreenControl())
    {
        return;
    }
    // 失败则留着标记，等下一次 session 包再试。
    m_keepScreenOffApplied = setDisplayPower(false);
}
