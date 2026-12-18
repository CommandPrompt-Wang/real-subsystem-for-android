// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "scrcpyconnection.h"
#include <QJsonArray>
#include <QJsonDocument>
#include "bandwidth.h"
#include "adbservice.h"
#include "utils.h"
#include "processcleanup.h"
#include "sessionbus.h"

#include "audiostreamparser.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <memory>
#include <utility>

#include "appconfig.h"

#include <QClipboard>
#include <QEventLoop>
#include <QGuiApplication>
#include "execexception.h"
#include "scrcpyprotocol.h"
#include "scrcpystreamparser.h"

using namespace ScrcpyProtocol;

namespace {

/// adb 的报错在 stderr 上，但有些失败只体现在 stdout（例如 push 的部分错误），
/// 所以两个都看一眼。
///
/// 解码统一走 execDecodeOutput()：adb 在 Windows 上输出 UTF-8，不是本机 ANSI，
/// 直接 fromLocal8Bit() 会把中文报错变成乱码。
QString adbMessage(const QByteArray& err, const QByteArray& out)
{
    const QString e = execDecodeOutput(err).trimmed();
    if (!e.isEmpty())
    {
        return e;
    }
    const QString o = execDecodeOutput(out).trimmed();
    return o.isEmpty() ? QCoreApplication::translate("rs4a", "adb 无输出") : o;
}

using TunnelDone = std::function<void(const QString& error, const QString& output)>;

int pendingTunnelRequests = 0;
QEventLoop* tunnelShutdownLoop = nullptr;

void requestTunnel(const QString& serial, bool forward, bool remove,
                   const QString& local, const QString& remote, TunnelDone callback)
{
    ++pendingTunnelRequests;
    const auto done = [callback = std::move(callback)](const QString& error, const QString& output) {
        callback(error, output);
        if (--pendingTunnelRequests == 0 && tunnelShutdownLoop) tunnelShutdownLoop->quit();
    };
    const QString action = remove ? QStringLiteral("killforward:") + local
                                  : QStringLiteral("forward:norebind:") + local + ';' + remote;
    const auto cli = [serial, forward, remove, local, remote, done] {
        auto* command = new AdbCommand(QCoreApplication::instance());
        QObject::connect(command, &AdbCommand::finished, command,
                         [command, done](bool ok, const QString& output, const QString& error) {
            command->deleteLater();
            done(ok ? QString() : (error.isEmpty() ? QCoreApplication::translate("rs4a", "ADB 命令失败") : error), output);
        });
        QStringList args{"-s", serial, forward ? "forward" : "reverse"};
        args << (remove ? "--remove" : "--no-rebind") << local;
        if (!remove) args << remote;
        command->start(args, 3000);
    };
    if (!AdbService::localServerPort()) {
        cli();
        return;
    }
    const auto reply = forward && !remove ? AdbService::Reply::Payload : AdbService::Reply::Status;
    const auto output = std::make_shared<QString>();
    const QStringList requests = forward
        ? QStringList{QStringLiteral("host-serial:") + serial + ':' + action}
        : QStringList{QStringLiteral("host:transport:") + serial, QStringLiteral("reverse:") + action};
    new AdbService(requests, reply,
        [output](QByteArray data) { *output = QString::fromUtf8(data); },
        [done, cli, output](QString error, bool connected) {
            if (!connected) cli();
            else done(error, *output);
        }, QCoreApplication::instance());
}

} // namespace

void ScrcpyConnection::waitForTunnelCleanup()
{
    if (!pendingTunnelRequests) return;
    QEventLoop loop;
    tunnelShutdownLoop = &loop;
    QTimer::singleShot(6500, &loop, &QEventLoop::quit);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    tunnelShutdownLoop = nullptr;
}

ScrcpyConnection::ScrcpyConnection(QObject* parent)
    : QObject(parent)
{
    m_parser = new ScrcpyStreamParser(this);
    connect(SessionBus::instance(), &SessionBus::scrcpyDebugLogsChanged,
            this, &ScrcpyConnection::syncDebugFlags);

    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, [this]() {
        if (!m_clipboardSyncEnabled || !hasControlChannel())
        {
            return;
        }
        const QString text = QGuiApplication::clipboard()->text();
        if (text == m_lastDeviceClipboardText)
        {
            return;
        }
        setDeviceClipboard(text);
    });

    connect(m_parser, &ScrcpyStreamParser::deviceNameParsed, this, [this](const QString& name) {
        m_deviceName = name;
        emit logMessage(QCoreApplication::translate("rs4a", "设备名：%1").arg(name));
    });

    connect(m_parser, &ScrcpyStreamParser::codecParsed, this, [this](quint32 codecId) {
        m_codecId = codecId;
        const QString name = codecName(codecId);
        emit logMessage(QCoreApplication::translate("rs4a", "视频编码：%1（codec id 0x%2）")
                            .arg(name.isEmpty() ? QCoreApplication::translate("rs4a", "未知") : name)
                            .arg(codecId, 8, 16, QLatin1Char('0')));
    });

    connect(m_parser, &ScrcpyStreamParser::sessionParsed, this,
            [this](const QSize& size, bool clientResized) {
                const bool first = m_videoSize.isEmpty();
                m_videoSize = size;
                m_clientResized = clientResized;
                emit logMessage(QCoreApplication::translate("rs4a", "画面尺寸：%1x%2%3")
                                    .arg(size.width())
                                    .arg(size.height())
                                    .arg(clientResized ? QCoreApplication::translate("rs4a", "（由客户端 resize 触发）")
                                                       : QString()));
                setState(State::Streaming,
                         QStringLiteral("%1x%2").arg(size.width()).arg(size.height()));

                // 每次都发 —— 尺寸变化必须能到达渲染层，不能只在首帧通知。
                emit streamInfoChanged(sessionInfo());

                if (first)
                {
                    emit sessionReady(m_deviceName, m_codecId, size);
                }
            });

    connect(m_parser, &ScrcpyStreamParser::frameParsed, this,
            [this](quint64 pts, bool hasPts, bool keyFrame, const QByteArray& data) {
                ++m_frameCount;
                if (!m_firstPacketLogged)
                {
                    m_firstPacketLogged = true;
                    emit logMessage(
                        QCoreApplication::translate("rs4a", "收到首个媒体包：%1 字节，%2%3")
                            .arg(data.size())
                            .arg(keyFrame ? QCoreApplication::translate("rs4a", "关键帧") : QCoreApplication::translate("rs4a", "非关键帧"))
                            .arg(hasPts ? QStringLiteral("，pts=%1").arg(pts)
                                        : QCoreApplication::translate("rs4a", "，编码器配置包")));
                }
                emit frameArrived(pts, hasPts, keyFrame, data);
            });

    connect(m_parser, &ScrcpyStreamParser::fatalError, this, [this](const QString& reason) {
        fail(reason);
    });

    // 音频解析器：只在 audio=true 时会被喂数据。和视频解析器不同 ——
    // 音频出任何问题都**不 fail()**，投屏必须继续。
    m_audioParser = new AudioStreamParser(this);
    connect(m_audioParser, &AudioStreamParser::codecParsed, this, [this](quint32 codecId) {
        if (codecId == ScrcpyProtocol::kCodecRaw)
        {
            emit logMessage(QCoreApplication::translate("rs4a", "音频编码：raw PCM（48000Hz / 立体声 / 16bit）"));
        }
    });
    connect(m_audioParser, &AudioStreamParser::streamDisabled, this, [this]() {
        emit logMessage(QCoreApplication::translate("rs4a", "设备端未提供音频（Android 10 及以下，或采集失败）"));
        emit audioStreamDisabled();
    });
    connect(m_audioParser, &AudioStreamParser::pcmParsed, this, [this](const QByteArray& pcm) {
        // 诊断：这条连接的音频到底有没有"听众"。应用虚拟屏那几路不接
        // audioPcmArrived —— 这里能直接看出它们的 PCM 是被丢掉的。
        if (!m_audioConsumersLogged)
        {
            m_audioConsumersLogged = true;
            emit logMessage(QCoreApplication::translate("rs4a", "音频 PCM 接收者：%1 个")
                                .arg(receivers(SIGNAL(audioPcmArrived(QByteArray)))));
        }
        emit audioPcmArrived(pcm);
    });
    connect(m_audioParser, &AudioStreamParser::fatalError, this, [this](const QString& reason) {
        emit logMessage(QCoreApplication::translate("rs4a", "音频不可用：%1").arg(reason));
        emit audioUnavailable(reason);
    });
}

ScrcpyConnection::~ScrcpyConnection()
{
    stop();
}

// ---------------------------------------------------------------------------
//  对外接口
// ---------------------------------------------------------------------------

void ScrcpyConnection::start(const QString& serial, const Scrcpy::ServerParams& params)
{
    if (serial.isEmpty())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "未选择设备，无法连接"));
        return;
    }

    // 换设备或重连：先把旧会话停掉。stop() 里会 ++m_generation，
    // 于是旧会话所有在途回调立刻作废。
    if (isActive())
    {
        stop();
    }

    const quint64 gen = ++m_generation;

    m_serial = serial;
    m_params = params;
    m_videoResourcesExhausted = false;
    m_waitingForServerExit = false;
    m_serverOutputBuffer.clear();
    // scid 必须是 31 位非负整数（Options.java:345-351）。它同时充当设备端 abstract
    // socket 名的后缀和服务端的 scid= 参数。
    m_scid = QRandomGenerator::global()->bounded(quint32(1), quint32(0x7FFFFFFF));
    m_tunnelCreated = false;
    m_forward = false;
    m_port = 0;
    // 新会话还没有虚拟屏；上一轮的 id 绝不能留到下一条会话上 ——
    // 拿旧 id 去 `am start --display` 会打到别的屏（甚至已经不存在的屏）。
    m_virtualDisplayId = -1;
    if (m_audioParser)
    {
        m_audioParser->reset();
    }

    emit logMessage(QCoreApplication::translate("rs4a", "开始连接 %1（scid=%2）").arg(serial, scidText()));

    setState(State::Pushing);
    stepPush(gen);
}

void ScrcpyConnection::stop()
{
    if (m_state == State::Idle && !m_socket && !m_controlSocket && !m_audioSocket && !m_serverProc
        && !m_server && !m_tunnelCreated && m_adbProcs.isEmpty())
    {
        return;
    }
    ++m_generation;
    teardown(QString());
}

bool ScrcpyConnection::isActive() const
{
    return m_state != State::Idle;
}

bool ScrcpyConnection::hasControlChannel() const
{
    return m_controlSocket && m_controlSocket->state() == QAbstractSocket::ConnectedState;
}

bool ScrcpyConnection::rotateDevice()
{
    if (!hasControlChannel() || (!m_params.newDisplay.isEmpty() && m_virtualDisplayId < 0)) return false;
    const auto message = ScrcpyProtocol::rotateDeviceMessage();
    if (m_controlSocket->write(message) != message.size()) return false;
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::setDisplayPower(bool on)
{
    if (!hasControlChannel())
    {
        // 不是"静默失败"：屏幕控制依赖控制通道，说不清原因用户只会反复点。
        emit logMessage(QCoreApplication::translate("rs4a", "控制通道未就绪，无法%1屏幕")
                            .arg(on ? QCoreApplication::translate("rs4a", "点亮") : QCoreApplication::translate("rs4a", "熄灭")));
        return false;
    }

    // 线格式见 scrcpyprotocol.h：type 一字节 + on 一字节，**没有长度字段**。
    // 字节拼装在 setDisplayPowerMessage() 里，那是个纯函数，有脱机断言守着。
    const QByteArray msg = ScrcpyProtocol::setDisplayPowerMessage(on);
    const qint64 written = m_controlSocket->write(msg);
    if (written != msg.size())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "屏幕电源指令发送失败"));
        return false;
    }
    // write() 只是进 Qt 的发送缓冲；不 flush 的话小包可能被 Nagle/合并拖住，
    // 表现成"点了亮屏却没反应"。控制通道已开 LowDelay，再显式刷一次更稳。
    m_controlSocket->flush();

    emit logMessage(on ? QCoreApplication::translate("rs4a", "已请求点亮设备屏幕")
                       : QCoreApplication::translate("rs4a", "已请求熄灭设备屏幕（投屏不受影响）"));

    // 记住"显示电源正被我们压着"。SET_DISPLAY_POWER 改的是 SurfaceFlinger 层的全局状态，
    // 服务端被杀时不会自动还原，teardown() 得靠这个标志去补一刀。
    m_displayForcedOff = !on;
    return true;
}

bool ScrcpyConnection::injectKeycode(quint8 action, qint32 keycode,
                                     qint32 repeat, qint32 metaState)
{
    if (!hasControlChannel() || keycode <= 0)
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::injectKeycodeMessage(
        action, keycode, repeat, metaState);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::pressKey(qint32 keycode)
{
    if (!hasControlChannel())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "控制通道未就绪，无法发送按键"));
        return false;
    }

    const QByteArray down = ScrcpyProtocol::injectKeycodeMessage(
        ScrcpyProtocol::kActionDown, keycode);
    if (m_controlSocket->write(down) != down.size())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "按键指令发送失败"));
        return false;
    }
    m_controlSocket->flush();

    // UP 隔 50ms 再发，不能紧跟 DOWN、更不能拖长。
    //
    // 两个方向都有实测教训（build/_keyprobe.ps1）：
    //   DOWN/UP 隔 3 秒 → Android 判成【长按】，拉起电源菜单，屏幕根本不切换；
    //   DOWN/UP 隔 50ms → 与实体键行为一致，mScreenState 稳定地来回翻。
    // 所以照抄 50ms。
    QPointer<QTcpSocket> socket(m_controlSocket);
    QTimer::singleShot(50, this, [socket, keycode] {
        if (!socket)
        {
            return; // 这 50ms 里会话已经拆了
        }
        const QByteArray up = ScrcpyProtocol::injectKeycodeMessage(
            ScrcpyProtocol::kActionUp, keycode);
        socket->write(up);
        socket->flush();
    });

    emit logMessage(keycode == ScrcpyProtocol::kKeycodeWakeup
                        ? QCoreApplication::translate("rs4a", "已发送亮屏键（KEYCODE_WAKEUP）")
                        : keycode == ScrcpyProtocol::kKeycodeSleep
                              ? QCoreApplication::translate("rs4a", "已发送熄屏键（KEYCODE_SLEEP）")
                              : QCoreApplication::translate("rs4a", "已发送按键 %1").arg(keycode));
    return true;
}

bool ScrcpyConnection::requestVideoReset()
{
    if (!hasControlChannel())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "控制通道未就绪，无法请求重置视频"));
        return false;
    }

    const QByteArray msg = ScrcpyProtocol::resetVideoMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "重置视频指令发送失败"));
        return false;
    }
    m_controlSocket->flush();

    emit logMessage(QCoreApplication::translate("rs4a", "已请求重置视频编码器"));
    return true;
}

bool ScrcpyConnection::startApp(const QString& package)
{
    if (package.isEmpty())
    {
        return false;
    }
    if (!hasControlChannel())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "控制通道未就绪，无法启动应用：%1").arg(package));
        return false;
    }

    const QByteArray msg = ScrcpyProtocol::startAppMessage(package);
    if (m_controlSocket->write(msg) != msg.size())
    {
        emit logMessage(QCoreApplication::translate("rs4a", "启动应用指令发送失败：%1").arg(package));
        return false;
    }
    m_controlSocket->flush();

    emit logMessage(QCoreApplication::translate("rs4a", "已请服务端启动应用：%1").arg(package));
    return true;
}

bool ScrcpyConnection::setLifecycleTarget(const QString& package)
{
    if (!hasControlChannel())
    {
        return false;
    }

    const QByteArray msg = ScrcpyProtocol::setLifecycleTargetMessage(package);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::setActivityEventDebug(bool enabled)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::setActivityEventDebugMessage(enabled);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::reportActivityState()
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::reportActivityStateMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

void ScrcpyConnection::setClipboardSyncEnabled(bool enabled)
{
    m_clipboardSyncEnabled = enabled;
}

bool ScrcpyConnection::setDeviceClipboard(const QString& text)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::setClipboardMessage(text, false);
    m_lastDeviceClipboardText = text;
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::requestFocusInfo(int displayId)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::getFocusInfoMessage(displayId);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::setText(int displayId, const QString& text)
{
    if (!hasControlChannel() || text.isEmpty())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::setTextMessage(displayId, text);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::setAudioTarget(const QString& package)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::audioTargetMessage(package);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::configureAudio(const QString& package, const QStringList& excluded, bool keepLocal, bool enabled)
{
    if (!hasControlChannel()) return false;
    const auto data = QJsonDocument(QJsonObject{{"include", package}, {"exclude", QJsonArray::fromStringList(excluded)},
                                               {"keep", keepLocal}, {"enabled", enabled}}).toJson(QJsonDocument::Compact);
    QByteArray packet(5, '\0');
    packet[0] = char(33);
    const quint32 length = data.size();
    for (int i = 0; i < 4; ++i) packet[1 + i] = char(length >> (24 - i * 8));
    packet.append(data);
    const bool ok = m_controlSocket->write(packet) == packet.size();
    m_controlSocket->flush();
    return ok;
}
void ScrcpyConnection::requestAudioStatus()
{
    if (hasControlChannel()) { m_controlSocket->write(QByteArray(1, char(34))); m_controlSocket->flush(); }
}

void ScrcpyConnection::syncDebugFlags()
{
    if (!hasControlChannel())
    {
        return;
    }
    const quint8 flags = (AppConfig::imeDebugLog ? 1 : 0) | (AppConfig::audioDebugLog ? 2 : 0);
    const QByteArray msg = ScrcpyProtocol::setDebugMessage(flags);
    if (m_controlSocket->write(msg) == msg.size())
    {
        m_controlSocket->flush();
    }
}

bool ScrcpyConnection::setAudioEnabled(bool enabled)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = enabled ? ScrcpyProtocol::audioEnableMessage()
                                   : ScrcpyProtocol::audioDisableMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::resizeVirtualDisplay(int width, int height)
{
    if (width <= 0 || height <= 0
        || width > 65535 || height > 65535
        || !hasControlChannel())
    {
        return false;
    }

    const QByteArray msg =
        ScrcpyProtocol::resizeDisplayMessage(quint16(width), quint16(height));
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::injectText(const QString& text)
{
    if (text.isEmpty() || !hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::injectTextMessage(text);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::injectPen(quint8 action, quint8 tool, QPoint position, QSize size,
                                 quint16 pressure, qint16 xTilt, qint16 yTilt, qint32 buttons)
{
    if (!hasControlChannel() || size.isEmpty()) return false;
    const auto message = ScrcpyProtocol::injectPenMessage(action, tool, position.x(), position.y(),
        size.width(), size.height(), pressure, xTilt, yTilt, buttons);
    if (m_controlSocket->write(message) != message.size()) return false;
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::injectTouch(quint8 action, quint64 pointerId,
                                   quint32 x, quint32 y,
                                   quint16 screenWidth, quint16 screenHeight,
                                   quint16 pressure, qint32 actionButton, qint32 buttons)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::injectTouchMessage(
        action, pointerId, x, y, screenWidth, screenHeight,
        pressure, actionButton, buttons);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::injectScroll(quint32 x, quint32 y,
                                    quint16 screenWidth, quint16 screenHeight,
                                    float hScroll, float vScroll, qint32 buttons)
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::injectScrollMessage(
        x, y, screenWidth, screenHeight, hScroll, vScroll, buttons);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::openHardwareKeyboard()
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidCreateKeyboardMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::sendHardwareKeyboardReport(const QByteArray& report)
{
    if (!hasControlChannel() || report.isEmpty())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidKeyboardInputMessage(report);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::closeHardwareKeyboard()
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidDestroyKeyboardMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::openHardwareTouchscreen()
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidCreateTouchscreenMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::sendHardwareTouchscreenReport(const QByteArray& report)
{
    if (!hasControlChannel() || report.isEmpty())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidTouchscreenInputMessage(report);
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

bool ScrcpyConnection::closeHardwareTouchscreen()
{
    if (!hasControlChannel())
    {
        return false;
    }
    const QByteArray msg = ScrcpyProtocol::uhidDestroyTouchscreenMessage();
    if (m_controlSocket->write(msg) != msg.size())
    {
        return false;
    }
    m_controlSocket->flush();
    return true;
}

Scrcpy::SessionInfo ScrcpyConnection::sessionInfo() const
{
    Scrcpy::SessionInfo info;
    info.deviceName = m_deviceName;
    info.codecId = m_codecId;
    info.videoSize = m_videoSize;
    info.clientResized = m_clientResized;
    return info;
}
QString ScrcpyConnection::socketName() const
{
    return QString::fromLatin1(kSocketNamePrefix) + scidText();
}

QString ScrcpyConnection::scidText() const
{
    return QString::number(m_scid, 16).rightJustified(8, QLatin1Char('0'));
}

QString ScrcpyConnection::serverJarPath()
{
    const QString deployed =
        QCoreApplication::applicationDirPath() + QStringLiteral("/scrcpy-server-v4.1");
    if (QFile::exists(deployed))
    {
        return deployed;
    }

#ifdef SCRCPY_SERVER_JAR_FALLBACK
    // 兜底：在 IDE 里直接跑尚未部署的构建产物时，用源码树里的 vendored jar。
    const QString fallback = QString::fromLocal8Bit(SCRCPY_SERVER_JAR_FALLBACK);
    if (QFile::exists(fallback))
    {
        return fallback;
    }
#endif

    // 都没有：返回期望位置，让报错能明确告诉用户该把 jar 放哪。
    return deployed;
}

// ---------------------------------------------------------------------------
//  状态与 adb 调用
// ---------------------------------------------------------------------------

void ScrcpyConnection::setState(State state, const QString& detail)
{
    m_state = state;
    emit stateChanged(state, detail);
}

void ScrcpyConnection::fail(const QString& reason)
{
    const QString detail = m_videoResourcesExhausted && !m_params.newDisplay.isEmpty()
        ? QCoreApplication::translate("rs4a", "编码器资源不足，此投屏窗口已关闭。请关闭其他投屏窗口后重试。")
        : reason;
    emit logMessage(detail);
    ++m_generation; // 作废在途回调，避免收尾过程中重复触发失败
    teardown(detail);
}

void ScrcpyConnection::runAdb(const QStringList& args, AdbCallback done)
{
    auto* proc = new QProcess(this);
    m_adbProcs.append(proc);
    proc->setProgram(AppConfig::adbPath);
    proc->setArguments(args);

    // FailedToStart 与 finished 有可能都触发，用共享标志保证 done 只走一次。
    auto fired = std::make_shared<bool>(false);
    auto fire = [this, proc, fired, done](bool ok, const QByteArray& out, const QByteArray& err) {
        if (*fired)
        {
            return;
        }
        *fired = true;
        m_adbProcs.removeAll(proc);
        proc->deleteLater();
        done(ok, out, err);
    };

    connect(proc, &QProcess::errorOccurred, this, [proc, fire](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
        {
            fire(false, QByteArray(), proc->errorString().toLocal8Bit());
        }
    });

    connect(proc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [proc, fire](int code, QProcess::ExitStatus status) {
                const QByteArray out = proc->readAllStandardOutput();
                const QByteArray err = proc->readAllStandardError();
                fire(status == QProcess::NormalExit && code == 0, out, err);
            });

    proc->start();
}

// ---------------------------------------------------------------------------
//  第 1 步：推 server jar
// ---------------------------------------------------------------------------

void ScrcpyConnection::stepPush(quint64 gen)
{
    const QString jar = serverJarPath();
    if (!QFile::exists(jar))
    {
        fail(QCoreApplication::translate("rs4a", "找不到 scrcpy-server jar：%1").arg(QDir::toNativeSeparators(jar)));
        return;
    }

    emit logMessage(QCoreApplication::translate("rs4a", "推送 server 到设备（%1）…").arg(QFileInfo(jar).fileName()));

    runAdb({QStringLiteral("-s"),
            m_serial,
            QStringLiteral("push"),
            jar,
            QString::fromLatin1(kDeviceServerPath)},
           [this, gen](bool ok, const QByteArray& out, const QByteArray& err) {
               if (!alive(gen))
               {
                   return;
               }
               if (!ok)
               {
                   fail(QCoreApplication::translate("rs4a", "推送 scrcpy-server 失败：%1").arg(adbMessage(err, out)));
                   return;
               }
               // scrcpy cleanup unlinks its own jar immediately. Keep the one-shot
               // Intent entry point available for launches after the server starts.
               runAdb({QStringLiteral("-s"), m_serial, QStringLiteral("shell"),
                       QStringLiteral("cp -f /data/local/tmp/scrcpy-server.jar /data/local/tmp/rs4a-launch.jar")},
                      [this, gen](bool copied, const QByteArray& copyOut, const QByteArray& copyErr) {
                          if (!alive(gen)) return;
                          if (!copied) {
                              fail(QCoreApplication::translate("rs4a", "部署应用启动载荷失败：%1").arg(adbMessage(copyErr, copyOut)));
                              return;
                          }
                          emit logMessage(QCoreApplication::translate("rs4a", "server 已在设备上就位"));
                          setState(State::Tunneling);
                          stepTunnel(gen);
                      });
           });
}

// ---------------------------------------------------------------------------
//  第 2 步：保留回环端口后尝试 reverse，失败时使用 forward。
// ---------------------------------------------------------------------------

void ScrcpyConnection::stepTunnel(quint64 gen)
{
    if (!alive(gen)) return;
    if (!listenOnPort(0)) {
        stepForward(gen, m_server->errorString());
        return;
    }
    m_port = m_server->serverPort();
    const auto serial = m_serial;
    const auto endpoint = QStringLiteral("localabstract:") + socketName();
    requestTunnel(serial, false, false, endpoint, QStringLiteral("tcp:%1").arg(m_port),
                  [self = QPointer<ScrcpyConnection>(this), gen, serial, endpoint](const QString& error, const QString&) {
        if (!self || !self->alive(gen)) {
            if (error.isEmpty()) requestTunnel(serial, false, true, endpoint, {}, [](const QString&, const QString&) {});
            return;
        }
        if (!error.isEmpty()) {
            self->stepForward(gen, error);
            return;
        }
        self->m_tunnelCreated = true;
        emit self->logMessage(QCoreApplication::translate("rs4a", "ADB reverse 隧道就绪（本机端口 %1）").arg(self->m_port));
        self->setState(State::Launching);
        self->stepLaunch(gen);
    });
}

void ScrcpyConnection::stepForward(quint64 gen, const QString& reverseError)
{
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    emit logMessage(QCoreApplication::translate("rs4a", "ADB reverse 失败，尝试 forward：%1").arg(reverseError));
    const auto serial = m_serial;
    requestTunnel(serial, true, false, QStringLiteral("tcp:0"), QStringLiteral("localabstract:") + socketName(),
                  [self = QPointer<ScrcpyConnection>(this), gen, serial](const QString& error, const QString& output) {
        const quint16 port = error.isEmpty() ? output.trimmed().toUShort() : 0;
        if (!self || !self->alive(gen)) {
            if (port) requestTunnel(serial, true, true, QStringLiteral("tcp:%1").arg(port), {}, [](const QString&, const QString&) {});
            return;
        }
        if (!port) {
            self->fail(QCoreApplication::translate("rs4a", "ADB forward 建立失败：%1").arg(error.isEmpty() ? QCoreApplication::translate("rs4a", "未返回有效端口") : error));
            return;
        }
        self->m_forward = true;
        self->m_tunnelCreated = true;
        self->m_port = port;
        emit self->logMessage(QCoreApplication::translate("rs4a", "ADB forward 隧道就绪（本机端口 %1）").arg(port));
        self->setState(State::Launching);
        self->stepLaunch(gen);
        self->connectForwardSocket(gen);
        QTimer::singleShot(10000, self, [self, gen] {
            if (self && self->alive(gen) && !self->m_controlSocket)
                self->fail(QCoreApplication::translate("rs4a", "等待 forward 投屏通道超时"));
        });
    });
}

bool ScrcpyConnection::listenOnPort(quint16 port)
{
    auto* server = new QTcpServer(this);
    m_server = server;
    connect(server, &QTcpServer::newConnection, this, &ScrcpyConnection::onNewConnection);
    return server->listen(QHostAddress::LocalHost, port);
}

void ScrcpyConnection::removeTunnel()
{
    if (!m_tunnelCreated) return;
    m_tunnelCreated = false;
    const QString endpoint = m_forward ? QStringLiteral("tcp:%1").arg(m_port)
                                       : QStringLiteral("localabstract:") + socketName();
    requestTunnel(m_serial, m_forward, true, endpoint, {},
                  [self = QPointer<ScrcpyConnection>(this)](const QString& error, const QString&) {
        if (self && !error.isEmpty()) emit self->logMessage(QCoreApplication::translate("rs4a", "回收 ADB 隧道失败：%1").arg(error));
    });
}

// ---------------------------------------------------------------------------
//  第 3 步：拉起设备端 server
// ---------------------------------------------------------------------------

void ScrcpyConnection::stepLaunch(quint64 gen)
{
    // 参数拼法与 app/src/server.c:215-270 完全一致：
    // CLASSPATH= / app_process / 主类 / 版本，以及各 key=value，
    // 全部作为**独立 argv** 交给 adb，由 adb 自己用空格重组成远端命令。
    // 这样 Windows 的引号规则不会掺进来 —— server.c:196-201 明确承认
    // Windows 上的转义不可靠，索性白名单式禁止特殊字符。我们的取值全是
    // 自造的常量与十六进制，天然不含特殊字符。
    //
    // 另外 scrcpy 并不传 send_device_meta / send_frame_meta / send_stream_meta，
    // 它们默认就是 true（Options.java:85-89），我们也照默认走。
    //
    // audio 关掉：最小可用只需要视频流，音频是独立的一条 socket 加另一套解码，
    // 与"画面能不能出来"这条链路无关。control 反过来**必须开着** —— 屏幕电源
    // （以及将来的触摸注入）都走它，代价只是服务端多连一条 socket，
    // onNewConnection() 要 accept 两次。三者都关是不允许的，但 video 没关。
    QStringList args{QStringLiteral("-s"), m_serial, QStringLiteral("shell")};
    // 把系统自带的 uiautomator.jar 也放进 CLASSPATH：设备端 ImeBridge（PC 输入法桥）
    // 需要 UiAutomation 的类。它是系统文件，不需要安装任何东西；缺失时 ImeBridge 只降级。
    args << QStringLiteral("CLASSPATH=%1:/system/framework/uiautomator.jar")
                .arg(QString::fromLatin1(kDeviceServerPath))
         << QStringLiteral("app_process")
         << QStringLiteral("/") // 占位，无用（server.c:251 注释 "unused"）
         << QString::fromLatin1(kServerMainClass) << QString::fromLatin1(kServerVersion)
         << QStringLiteral("scid=%1").arg(scidText()) << QStringLiteral("log_level=info");

    if (m_forward) args << QStringLiteral("tunnel_forward=true");

    // 音频：只在桌面投屏那条连接上开（见 ServerParams::audio）。
    args << (m_params.audio ? QStringLiteral("audio=true") : QStringLiteral("audio=false"));
    if (m_params.imeBridge)
    {
        args << QStringLiteral("ime_bridge=true");
    }
    if (!m_params.audioSource.isEmpty())
    {
        args << QStringLiteral("audio_source=%1").arg(m_params.audioSource);
    }
    if (m_params.audio && m_params.audioSource == "playback")
        args << QStringLiteral("audio_dup=%1").arg(m_params.audioDup ? "true" : "false");
    if (AppConfig::imeDebugLog)
    {
        args << QStringLiteral("d_ime=true");
    }
    if (AppConfig::audioDebugLog)
    {
        args << QStringLiteral("d_audio=true");
    }
    if (m_params.audio)
    {
        // 只请求裸 PCM（AudioRawRecorder）：本机 ffmpeg-min 没有音频解码器，
        // 也不需要它 —— 48000Hz/立体声/16bit 直接丢给 QAudioSink。
        args << QStringLiteral("audio_codec=raw");
    }

    // 采集参数。取值全是数字，天然满足服务端的白名单约束（server.c:196-201）。
    // 仅在与 scrcpy 默认值不同时才传 —— 见 ServerParams::kDefaultVideoBitRate。
    if (m_params.videoBitRate != Scrcpy::ServerParams::kDefaultVideoBitRate)
    {
        args << QStringLiteral("video_bit_rate=%1").arg(m_params.videoBitRate);
    }

    if (m_params.maxSize > 0)
    {
        args << QStringLiteral("max_size=%1").arg(m_params.maxSize);
    }

    if (m_params.maxFps > 0.0)
    {
        args << QStringLiteral("max_fps=%1").arg(QString::number(m_params.maxFps, 'f', 1));
    }

    // “保持物理屏幕熄灭”：让服务端一开始就别去点屏。默认行为是启动时注入一次
    // POWER 把屏点亮、再 sleep(500ms) 专等客户端发来的熄屏消息（Controller.java:231-241），
    // 我们直接从源头省掉这一亮一灭，顺便省掉那 500ms。补发的熄屏由 MirrorSession 起流后做。
    if (!m_params.powerOn)
    {
        args << QStringLiteral("power_on=false");
    }

    // 虚拟显示：投新建的虚拟屏而不是主屏（scrcpy --new-display）。
    //
    // ⚠️ 这是**启动参数**，已经在跑的服务端改不了 —— 每个虚拟屏窗口一路自己的 server。
    // 取值形如 "1080x2340"，只含数字和 x，满足服务端的白名单约束（server.c:196-201）。
    if (!m_params.newDisplay.isEmpty())
    {
        args << QStringLiteral("new_display=%1").arg(m_params.newDisplay);
        if (AppConfig::preserveDisplayOnEncoderLimit)
        {
            args << QStringLiteral("preserve_display_on_encoder_limit=true");
        }
        if (m_params.flexDisplay)
        {
            args << QStringLiteral("flex_display=true");
        }
        if (m_params.launchWindowingMode > 0)
        {
            args << QStringLiteral("launch_windowing_mode=%1").arg(m_params.launchWindowingMode);
        }
        // 虚拟屏的 IME 策略：不传的话系统默认把 IME 放到主屏，应用窗口里点输入框
        // 看不到键盘。应用虚拟屏统一传 local（见 MirrorPage 起会话处）。
        if (!m_params.displayImePolicy.isEmpty())
        {
            args << QStringLiteral("display_ime_policy=%1").arg(m_params.displayImePolicy);
        }
    }

    m_serverProc = new QProcess(this);
    m_serverProc->setProgram(AppConfig::adbPath);
    m_serverProc->setArguments(args);
    // 服务端把日志全打到 stdout（server.c:478 注释），合流后一起读。
    m_serverProc->setProcessChannelMode(QProcess::MergedChannels);

    connect(m_serverProc,
            &QProcess::readyReadStandardOutput,
            this,
            &ScrcpyConnection::onServerOutput);

    connect(m_serverProc,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this,
            [this, gen](int code, QProcess::ExitStatus status) {
                if (!alive(gen))
                {
                    return;
                }
                onServerOutput(); // 把最后残留的日志吐出来
                if (!m_serverOutputBuffer.isEmpty())
                {
                    m_serverOutputBuffer.append('\n');
                    onServerOutput();
                }
                const QString how = (status == QProcess::CrashExit)
                                        ? QCoreApplication::translate("rs4a", "被信号终止")
                                        : QStringLiteral("exit=%1").arg(code);
                fail(QCoreApplication::translate("rs4a", "设备端 server 结束（%1）").arg(how));
            });

    connect(m_serverProc, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError e) {
        if (!alive(gen) || e != QProcess::FailedToStart || !m_serverProc)
        {
            return;
        }
        fail(QCoreApplication::translate("rs4a", "无法启动 adb（%1）：%2")
                 .arg(AppConfig::adbPath, m_serverProc->errorString()));
    });

    emit logMessage(QCoreApplication::translate("rs4a", "启动设备端 server…"));
    m_serverProc->start();
}

// ---------------------------------------------------------------------------
//  第 4 步：accept 并读流
// ---------------------------------------------------------------------------

void ScrcpyConnection::onNewConnection()
{
    if (!m_server)
    {
        return;
    }

    // 服务端按 video → audio → control 的顺序连（DesktopConnection.open 里就照这个
    // 顺序 accept）。音频开没开决定**第 2 个 socket 是谁** —— 认错了等于把 PCM 喂进
    // 控制通道，屏幕上"点了没反应"，而且很难查。
    while (m_server && m_server->hasPendingConnections())
    {
        QTcpSocket* socket = m_server->nextPendingConnection();
        // 两条通道都禁掉 Nagle：视频是小包、控制是 2 字节的即时命令，攒包都会多出延迟。
        // （scrcpy 也对控制 socket 单独设了 TCP_NODELAY，server.c:707-712。）
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        if (!m_socket)
        {
            adoptVideoSocket(socket);
        }
        else if (m_params.audio && !m_audioSocket)
        {
            adoptAudioSocket(socket);
        }
        else if (!m_controlSocket)
        {
            adoptControlSocket(socket);
        }
        else
        {
            // 不该发生：服务端只会连这几条。多出来的直接丢掉，别让它污染状态。
            socket->disconnect(this);
            socket->abort();
            socket->deleteLater();
        }
    }
}

void ScrcpyConnection::connectForwardSocket(quint64 gen)
{
    if (!alive(gen)) return;
    auto* socket = new QTcpSocket(this);
    m_forwardSocket = socket;
    const bool first = !m_socket;

    const auto retry = [this, socket, gen] {
        if (m_forwardSocket != socket || !alive(gen)) return;
        m_forwardSocket = nullptr;
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        QTimer::singleShot(120, this, [this, gen] { connectForwardSocket(gen); });
    };
    const auto adopt = [this, socket, gen, first] {
        if (m_forwardSocket != socket || !alive(gen)) return;
        socket->disconnect(this);
        m_forwardSocket = nullptr;
        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        if (first) {
            m_parser->setExpectDummyByte(true);
            adoptVideoSocket(socket);
        } else if (m_params.audio && !m_audioSocket) {
            adoptAudioSocket(socket);
        } else {
            adoptControlSocket(socket);
            return;
        }
        connectForwardSocket(gen);
    };
    connect(socket, &QTcpSocket::errorOccurred, this, retry);
    connect(socket, &QTcpSocket::disconnected, this, retry);
    if (first) {
        connect(socket, &QTcpSocket::readyRead, this, [socket, adopt, retry] {
            if (socket->peek(1) == QByteArray(1, '\0')) adopt();
            else retry();
        });
        // ADB can accept the local TCP connection before the device socket is ready.
        QTimer::singleShot(1000, socket, retry);
    } else {
        connect(socket, &QTcpSocket::connected, this, adopt);
    }
    socket->connectToHost(QHostAddress::LocalHost, m_port);
}

void ScrcpyConnection::adoptVideoSocket(QTcpSocket* socket)
{
    m_socket = socket;

    connect(m_socket, &QTcpSocket::readyRead, this, &ScrcpyConnection::onSocketReadyRead);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &ScrcpyConnection::onSocketError);
    connect(m_socket, &QTcpSocket::disconnected, this, [this] {
        if (!m_socket)
        {
            return;
        }
        onVideoDisconnected(QCoreApplication::translate("rs4a", "设备端断开了连接"));
    });

    emit logMessage(QCoreApplication::translate("rs4a", "服务端已接入，读取流头…"));
    setState(State::Handshaking);
    onSocketReadyRead(); // 建连时可能已经攒了数据，别等下一次 readyRead
}

void ScrcpyConnection::adoptAudioSocket(QTcpSocket* socket)
{
    m_audioSocket = socket;
    m_audioParser->reset();

    connect(m_audioSocket, &QTcpSocket::readyRead, this, &ScrcpyConnection::onAudioReadyRead);
    connect(m_audioSocket, &QAbstractSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) {
                // 音频是锦上添花：出错只报给上层，绝不 fail() 整条会话。
                emit logMessage(QCoreApplication::translate("rs4a", "音频通道错误：%1")
                                    .arg(m_audioSocket ? m_audioSocket->errorString()
                                                       : QCoreApplication::translate("rs4a", "未知")));
            });
    connect(m_audioSocket, &QTcpSocket::disconnected, this, [this] {
        if (!m_audioSocket)
        {
            return;
        }
        emit logMessage(QCoreApplication::translate("rs4a", "音频通道已断开"));
        m_audioSocket->deleteLater();
        m_audioSocket = nullptr;
    });

    emit logMessage(QCoreApplication::translate("rs4a", "音频通道已接入，等待音频流头…"));
    onAudioReadyRead();
}

void ScrcpyConnection::onAudioReadyRead()
{
    if (!m_audioSocket || !m_audioParser)
    {
        return;
    }
    const QByteArray chunk = m_audioSocket->readAll();
    Bandwidth::addBytes(m_serial, chunk.size());
    m_audioParser->feed(chunk);
}

void ScrcpyConnection::adoptControlSocket(QTcpSocket* socket)
{
    m_controlSocket = socket;
    m_controlReceiveBuffer.clear();

    connect(m_controlSocket, &QTcpSocket::readyRead, this,
            &ScrcpyConnection::onControlReadyRead);
    connect(m_controlSocket, &QTcpSocket::bytesWritten, this, [this](qint64 bytes) {
        Bandwidth::addBytes(m_serial, bytes);
    });

    connect(m_controlSocket, &QTcpSocket::disconnected, this, [this] {
        if (!m_controlSocket)
        {
            return;
        }
        // 视频那条断了才算会话结束；控制通道单独断只意味着"屏幕控制没了"，
        // 画面还在推，所以这里不 fail()，只更新可用性。
        emit logMessage(QCoreApplication::translate("rs4a", "控制通道断开，屏幕控制不可用"));
        m_controlSocket->deleteLater();
        m_controlSocket = nullptr;
        emit controlChannelChanged(false);
    });

    syncDebugFlags();
    emit logMessage(QCoreApplication::translate("rs4a", "控制通道已就绪（屏幕控制可用）"));
    emit controlChannelChanged(true);
}

void ScrcpyConnection::onControlReadyRead()
{
    if (!m_controlSocket)
    {
        return;
    }
    const QByteArray chunk = m_controlSocket->readAll();
    Bandwidth::addBytes(m_serial, chunk.size());
    m_controlReceiveBuffer.append(chunk);
    parseControlMessages();
}

void ScrcpyConnection::parseControlMessages()
{
    for (;;)
    {
        if (m_controlReceiveBuffer.isEmpty())
        {
            return;
        }
        const quint8 type = quint8(m_controlReceiveBuffer.at(0));
        if (type == 6) {
            if (m_controlReceiveBuffer.size() < 5) return;
            quint32 length = 0;
            for (int i = 1; i < 5; ++i) length = (length << 8) | quint8(m_controlReceiveBuffer[i]);
            if (length > 65536) { fail(QCoreApplication::translate("rs4a", "音频状态消息过大")); return; }
            if (m_controlReceiveBuffer.size() < 5 + length) return;
            const auto status = QJsonDocument::fromJson(m_controlReceiveBuffer.mid(5, length)).object();
            m_controlReceiveBuffer.remove(0, 5 + length);
            emit audioStatusChanged(status);
            continue;
        }
        if (type == 0)
        {
            if (m_controlReceiveBuffer.size() < 5)
            {
                return;
            }
            const quint32 length =
                (quint32(quint8(m_controlReceiveBuffer.at(1))) << 24)
                | (quint32(quint8(m_controlReceiveBuffer.at(2))) << 16)
                | (quint32(quint8(m_controlReceiveBuffer.at(3))) << 8)
                | quint32(quint8(m_controlReceiveBuffer.at(4)));
            if (length > 262139
                || m_controlReceiveBuffer.size() < qsizetype(5 + length))
            {
                if (length > 262139)
                {
                    m_controlReceiveBuffer.clear();
                }
                return;
            }
            const QByteArray raw = m_controlReceiveBuffer.mid(5, int(length));
            m_controlReceiveBuffer.remove(0, int(5 + length));
            const QString text = QString::fromUtf8(raw);
            m_lastDeviceClipboardText = text;
            emit deviceClipboardChanged(text);
        }
        else if (type == 1)
        {
            if (m_controlReceiveBuffer.size() < 9)
            {
                return;
            }
            m_controlReceiveBuffer.remove(0, 9);
        }
        else if (type == 2)
        {
            if (m_controlReceiveBuffer.size() < 5)
            {
                return;
            }
            const quint16 id = (quint16(quint8(m_controlReceiveBuffer.at(1))) << 8)
                               | quint16(quint8(m_controlReceiveBuffer.at(2)));
            const quint16 size = (quint16(quint8(m_controlReceiveBuffer.at(3))) << 8)
                                 | quint16(quint8(m_controlReceiveBuffer.at(4)));
            Q_UNUSED(id);
            if (m_controlReceiveBuffer.size() < qsizetype(5 + size))
            {
                return;
            }
            m_controlReceiveBuffer.remove(0, int(5 + size));
        }
        else if (type == 3)
        {
            // [type=3][displayId 4 bytes BE][reason 1 byte]
            if (m_controlReceiveBuffer.size() < 6)
            {
                return;
            }
            const quint32 displayId =
                (quint32(quint8(m_controlReceiveBuffer.at(1))) << 24)
                | (quint32(quint8(m_controlReceiveBuffer.at(2))) << 16)
                | (quint32(quint8(m_controlReceiveBuffer.at(3))) << 8)
                | quint32(quint8(m_controlReceiveBuffer.at(4)));
            const quint8 reason = quint8(m_controlReceiveBuffer.at(5));
            m_controlReceiveBuffer.remove(0, 6);
            emit virtualDisplayEnded(int(displayId), reason);
        }
        else if (type == 4)
        {
            // [type=4][displayId 4][focused 1][editable 1][l,t,r,b 4x4][len 4][utf8]
            // 头部 23 字节 + 长度 4 字节 = 27 字节起步。
            if (m_controlReceiveBuffer.size() < 27)
            {
                return;
            }
            auto be32 = [this](int offset) {
                return (quint32(quint8(m_controlReceiveBuffer.at(offset))) << 24)
                       | (quint32(quint8(m_controlReceiveBuffer.at(offset + 1))) << 16)
                       | (quint32(quint8(m_controlReceiveBuffer.at(offset + 2))) << 8)
                       | quint32(quint8(m_controlReceiveBuffer.at(offset + 3)));
            };
            const quint32 displayId = be32(1);
            // 服务端是**两个独立字节**：byte[5]=focused，byte[6]=editable。
            // （之前误当成 bitmask 读 byte[5]，editable 永远为 0，浮框从不出现。）
            const bool focused = quint8(m_controlReceiveBuffer.at(5)) != 0;
            const bool editable = quint8(m_controlReceiveBuffer.at(6)) != 0;
            const qint32 left = qint32(be32(7));
            const qint32 top = qint32(be32(11));
            const qint32 right = qint32(be32(15));
            const qint32 bottom = qint32(be32(19));
            const quint32 length = be32(23);
            if (length > 262139 || m_controlReceiveBuffer.size() < qsizetype(27 + length))
            {
                if (length > 262139)
                {
                    m_controlReceiveBuffer.clear();
                }
                return;
            }
            const QByteArray raw = m_controlReceiveBuffer.mid(27, int(length));
            m_controlReceiveBuffer.remove(0, int(27 + length));
            if (AppConfig::imeDebugLog && (!m_focusLogTimer.isValid() || m_focusLogTimer.elapsed() > 1500))
            {
                m_focusLogTimer.restart();
                emit logMessage(QCoreApplication::translate("rs4a", "[D_IME] 电脑输入法：回包 display=%1 focused=%2 editable=%3")
                                    .arg(int(displayId))
                                    .arg(focused ? QStringLiteral("1") : QStringLiteral("0"))
                                    .arg(editable ? QStringLiteral("1") : QStringLiteral("0")));
            }
            emit focusInfoArrived(int(displayId), focused, editable,
                                  QRect(left, top, right - left, bottom - top),
                                  QString::fromUtf8(raw));
        }
        else if (type == 5)
        {
            // [type=5][success 1][len 4][utf8]
            if (m_controlReceiveBuffer.size() < 6)
            {
                return;
            }
            const bool success = quint8(m_controlReceiveBuffer.at(1)) != 0;
            const quint32 length =
                (quint32(quint8(m_controlReceiveBuffer.at(2))) << 24)
                | (quint32(quint8(m_controlReceiveBuffer.at(3))) << 16)
                | (quint32(quint8(m_controlReceiveBuffer.at(4))) << 8)
                | quint32(quint8(m_controlReceiveBuffer.at(5)));
            if (length > 262139 || m_controlReceiveBuffer.size() < qsizetype(6 + length))
            {
                if (length > 262139)
                {
                    m_controlReceiveBuffer.clear();
                }
                return;
            }
            const QByteArray raw = m_controlReceiveBuffer.mid(6, int(length));
            m_controlReceiveBuffer.remove(0, int(6 + length));
            emit setTextResult(success, QString::fromUtf8(raw));
        }
        else if (type == 7)
        {
            // [type=7][flags 1]
            if (m_controlReceiveBuffer.size() < 2)
            {
                return;
            }
            const quint8 flags = quint8(m_controlReceiveBuffer.at(1));
            m_controlReceiveBuffer.remove(0, 2);
            emit rotationStatusChanged(flags);
        }
        else
        {
            m_controlReceiveBuffer.remove(0, 1);
        }
    }
}

QString ScrcpyConnection::profileContext() const
{
    return QStringLiteral("[device=%1 session=%2 display=%3 tunnel=%4] ")
        .arg(m_serial, scidText())
        .arg(m_params.newDisplay.isEmpty() ? 0 : m_virtualDisplayId)
        .arg(m_forward ? QStringLiteral("forward") : QStringLiteral("reverse"));
}

void ScrcpyConnection::onSocketReadyRead()
{
    for (;;)
    {
        // 每轮都重新查 m_socket：解析器报致命错误时给出的信号会同步走到 teardown()，
        // 把 socket 置空 —— 那之后不能再碰它。
        if (!m_socket)
        {
            return;
        }
        const QByteArray chunk = m_socket->readAll();
        if (chunk.isEmpty())
        {
            return;
        }
        Bandwidth::addBytes(m_serial, chunk.size());
        if (m_socketTimer.isValid())
        {
            const qint64 gap = m_socketTimer.restart();
            if (AppConfig::framePerformanceLog) m_ioGapMax = qMax(m_ioGapMax, gap);
            if (gap >= 50)
            {
                emit socketGapMs(gap);
            }
        }
        else
        {
            m_socketTimer.start();
        }
        m_bytesReceived += chunk.size();
        QElapsedTimer parseTimer;
        if (AppConfig::framePerformanceLog) parseTimer.start();
        m_parser->feed(chunk);
        if (AppConfig::framePerformanceLog) {
            ++m_ioReads;
            m_ioBytes += chunk.size();
            m_ioChunkMax = qMax(m_ioChunkMax, qint64(chunk.size()));
            m_ioParseMax = qMax(m_ioParseMax, parseTimer.elapsed());
            if (!m_ioProfileTimer.isValid()) m_ioProfileTimer.start();
            if (m_ioProfileTimer.elapsed() >= 2000) {
                emit logMessage(profileContext() + QStringLiteral("D_FRAME receive reads=%1 bytes=%2 chunkMax=%3B gapMax=%4ms parseDispatchMax=%5ms")
                    .arg(m_ioReads).arg(m_ioBytes).arg(m_ioChunkMax).arg(m_ioGapMax).arg(m_ioParseMax));
                m_ioReads = m_ioBytes = m_ioChunkMax = m_ioGapMax = m_ioParseMax = 0;
                m_ioProfileTimer.restart();
            }
        }
    }
}

void ScrcpyConnection::onSocketError()
{
    if (!m_socket)
    {
        return;
    }
    const QString reason = QCoreApplication::translate("rs4a", "socket 错误：%1").arg(m_socket->errorString());
    if (m_socket->error() == QAbstractSocket::RemoteHostClosedError)
    {
        onVideoDisconnected(reason);
        return;
    }
    fail(reason);
}

void ScrcpyConnection::onVideoDisconnected(const QString& reason)
{
    if (m_serverProc && !m_params.newDisplay.isEmpty())
    {
        if (!m_waitingForServerExit)
        {
            m_waitingForServerExit = true;
            const quint64 gen = m_generation;
            QTimer::singleShot(1000, this, [this, gen, reason]() {
                if (alive(gen))
                {
                    onServerOutput();
                    fail(reason);
                }
            });
        }
        return;
    }
    fail(reason);
}

void ScrcpyConnection::onServerOutput()
{
    if (!m_serverProc)
    {
        return;
    }
    m_serverOutputBuffer.append(m_serverProc->readAllStandardOutput());
    int newline = -1;
    while ((newline = m_serverOutputBuffer.indexOf('\n')) >= 0)
    {
        const QString trimmed = execDecodeOutput(m_serverOutputBuffer.left(newline)).trimmed();
        m_serverOutputBuffer.remove(0, newline + 1);
        if (trimmed.isEmpty())
        {
            continue;
        }
        if (!AppConfig::imeDebugLog && trimmed.startsWith(QStringLiteral("[server] INFO: D_IME ")))
        {
            continue;
        }

        // 先把服务端原话放出去，再报我们从中读到的结论 —— 顺序跟人的阅读习惯一致，
        // 否则日志页上会先冒出"虚拟屏 display id = 8"，再冒出产生它的那行 server 日志。
        emit logMessage(QStringLiteral("[server] %1").arg(trimmed));
        if (trimmed.contains(QLatin1String("RS4A_VIDEO_ERROR_INSUFFICIENT_RESOURCES")))
        {
            m_videoResourcesExhausted = true;
        }

        if (m_virtualDisplayId < 0)
        {
            const int id = parseVirtualDisplayId(trimmed);
            if (id > 0)
            {
                m_virtualDisplayId = id;
                emit logMessage(QCoreApplication::translate("rs4a", "虚拟屏已就绪（显示 ID：%1）").arg(id));
                emit virtualDisplayIdChanged(id);
            }
        }
    }
}

// ---------------------------------------------------------------------------
//  收尾
// ---------------------------------------------------------------------------

void ScrcpyConnection::teardown(const QString& reason)
{
    const bool hadSession = (m_state != State::Idle) || m_socket || m_controlSocket
                            || m_serverProc || m_server || m_tunnelCreated || !m_adbProcs.isEmpty();
    if (!hadSession)
    {
        return;
    }

    // 控制通道先于视频通道断开：界面据此更新屏幕控制状态，该信号先于 finished() 触发。
    const bool hadControl = hasControlChannel();

    // 1) socket
    if (m_forwardSocket) {
        m_forwardSocket->disconnect(this);
        m_forwardSocket->abort();
        m_forwardSocket->deleteLater();
        m_forwardSocket = nullptr;
    }
    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }

    // 会话结束前恢复物理屏幕显示电源。
    // SET_DISPLAY_POWER(false) 修改的是 SurfaceFlinger 层的全局显示电源状态，
    // 在强制终止服务端进程时无法自动恢复，因此需要主动补发还原指令。
    if (m_displayForcedOff && m_controlSocket
        && m_controlSocket->state() == QAbstractSocket::ConnectedState)
    {
        const QByteArray restore = ScrcpyProtocol::setDisplayPowerMessage(true);
        if (m_controlSocket->write(restore) == restore.size())
        {
            m_controlSocket->flush();
            emit logMessage(QCoreApplication::translate("rs4a", "正在还原设备物理屏幕电源状态"));
        }
    }
    m_displayForcedOff = false;

    // 虚拟屏 ID 随当前会话生命周期结束而失效（由服务端的 NewDisplayCapture 释放）。
    m_virtualDisplayId = -1;

    if (m_controlSocket)
    {
        m_controlSocket->disconnect(this);
        m_controlSocket->abort();
        m_controlSocket->deleteLater();
        m_controlSocket = nullptr;
    }

    // 音频 socket 与会话同生共死；解析器状态留到下一次 adoptAudioSocket() 再清。
    if (m_audioSocket)
    {
        m_audioSocket->disconnect(this);
        m_audioSocket->abort();
        m_audioSocket->deleteLater();
        m_audioSocket = nullptr;
    }
    if (m_audioParser)
    {
        m_audioParser->reset();
    }

    if (hadControl)
    {
        emit controlChannelChanged(false);
    }

    // 2) 本地监听
    if (m_server)
    {
        m_server->disconnect(this);
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }

    // 3) 设备端 server：杀掉 adb shell，服务端随之退出。
    //    服务端自己也会在 socket 关闭时收尾（Server.java:177-193）。
    if (m_serverProc)
    {
        m_serverProc->disconnect(this);
        ProcessCleanup::stop(*m_serverProc);
        m_serverProc->deleteLater();
        m_serverProc = nullptr;
    }

    // 4) 在途的一次性 adb 命令
    for (QProcess* proc : std::as_const(m_adbProcs))
    {
        proc->disconnect(this);
        ProcessCleanup::stop(*proc);
        proc->deleteLater();
    }
    m_adbProcs.clear();

    // 5) 回收本会话的隧道映射。
    removeTunnel();

    m_parser->reset();
    m_deviceName.clear();
    m_codecId = 0;
    m_videoSize = QSize();
    m_clientResized = false;
    m_frameCount = 0;
    m_bytesReceived = 0;
    m_socketTimer.invalidate();
    m_ioProfileTimer.invalidate();
    m_ioReads = m_ioBytes = m_ioChunkMax = m_ioGapMax = m_ioParseMax = 0;
    m_firstPacketLogged = false;
    m_port = 0;

    m_state = State::Idle;
    emit stateChanged(State::Idle, QString());
    emit finished(reason);
}
