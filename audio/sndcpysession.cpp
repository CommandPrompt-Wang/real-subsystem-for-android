// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "sndcpysession.h"
#include "bandwidth.h"

#include "appconfig.h"
#include "logbus.h"
#include "processcleanup.h"
#include "utils.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QTcpSocket>
#include <QTimer>
#include <utility>

namespace {

const char kPackage[] = "com.rom1v.sndcpy";
const char kActivity[] = "com.rom1v.sndcpy/.MainActivity";

QString packageName()
{
    return QString::fromLatin1(kPackage);
}

void logLine(const QString& text)
{
    LogBus::instance()->append(text);
}

void logWarn(const QString& text)
{
    LogBus::instance()->append(LogLevel::Warn, text);
}

} // namespace

SndcpySession::SndcpySession(QObject* parent)
    : QObject(parent)
{
    m_cmd = new AdbCommand(this);
    m_cleanup = new AdbCommand(this);

    connect(m_cmd, &AdbCommand::finished, this, &SndcpySession::onStepFinished);

    // 清理链：forward --remove 之后 force-stop。谁先谁后都行，串行只是为了少一个
    // "两条 adb 抢同一个 AdbCommand"的坑。
    connect(m_cleanup, &AdbCommand::finished, this,
            [this](bool, const QString&, const QString&) {
                if (m_cleanupStep == 0 && !m_serial.isEmpty())
                {
                    m_cleanupStep = 1;
                    m_cleanup->start({QStringLiteral("-s"), m_serial, QStringLiteral("shell"),
                                      QStringLiteral("am"), QStringLiteral("force-stop"),
                                      packageName()});
                }
            });
}

SndcpySession::~SndcpySession()
{
    // 退出路径上事件循环已经停了，stop() 里的异步清理没机会执行 —— 这里同步收一次，
    // 否则设备端会一直录着（通知栏挂着、耗电），forward 映射也留到下次。
    // 和 ScrcpyConnection 析构里同步撤 reverse 是同一个理由。
    const QString serial = std::exchange(m_serial, QString());
    m_cleanup->cancel();
    stop();
    if (serial.isEmpty())
    {
        return;
    }

    QProcess proc;
    proc.setProgram(AppConfig::adbPath);

    proc.setArguments({QStringLiteral("-s"), serial, QStringLiteral("shell"),
                       QStringLiteral("am"), QStringLiteral("force-stop"), packageName()});
    proc.start();
    ProcessCleanup::waitOrStop(proc, 3000);

    proc.setArguments({QStringLiteral("-s"), serial, QStringLiteral("forward"),
                       QStringLiteral("--remove"), QStringLiteral("tcp:%1").arg(kPort)});
    proc.start();
    ProcessCleanup::waitOrStop(proc, 3000);
}

QString SndcpySession::apkPath()
{
    const QString deployed = QCoreApplication::applicationDirPath() + QStringLiteral("/sndcpy.apk");
    if (QFile::exists(deployed))
    {
        return deployed;
    }
#ifdef SNDCPY_APK_FALLBACK
    const QString fallback = QString::fromLocal8Bit(SNDCPY_APK_FALLBACK);
    if (QFile::exists(fallback))
    {
        return fallback;
    }
#endif
    return deployed;
}

void SndcpySession::start(const QString& serial)
{
    stop();

    m_serial = serial;
    if (m_serial.isEmpty())
    {
        fail(QCoreApplication::translate("rs4a", "没有可用的设备序列号"));
        return;
    }

    const QString apk = apkPath();
    if (!QFile::exists(apk))
    {
        fail(QCoreApplication::translate("rs4a", "找不到 sndcpy.apk：%1").arg(apk));
        return;
    }

    m_running = true;
    m_socketEverConnected = false;
    m_gotPcm = false;
    m_connectAttempts = 0;
    m_stepIndex = 0;

    const QString adbSerial = m_serial;
    m_steps = {
        // 0) 装没装
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("shell"), QStringLiteral("pm"),
          QStringLiteral("list"), QStringLiteral("packages"), packageName()}},
        // 1) 安装（只在没装时执行，见 onStepFinished）
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("install"), QStringLiteral("-t"),
          QStringLiteral("-r"), QStringLiteral("-g"), apk}},
        // 2) 允许音频捕获（PROJECT_MEDIA 是 MediaProjection 那条）
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("shell"), QStringLiteral("appops"),
          QStringLiteral("set"), packageName(), QStringLiteral("PROJECT_MEDIA"),
          QStringLiteral("allow")}},
        // 3) RECORD_AUDIO 运行时权限：能代授就省掉设备上的一步（失败不算错）
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("shell"), QStringLiteral("pm"),
          QStringLiteral("grant"), packageName(), QStringLiteral("android.permission.RECORD_AUDIO")},
         false},
        // 4) 端口映射
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("forward"),
          QStringLiteral("tcp:%1").arg(kPort), QStringLiteral("localabstract:sndcpy")}},
        // 5) 拉起 Activity（它会申请 MediaProjection 授权）
        {{QStringLiteral("-s"), adbSerial, QStringLiteral("shell"), QStringLiteral("am"),
          QStringLiteral("start"), QStringLiteral("-n"), QString::fromLatin1(kActivity)}},
    };

    logLine(QCoreApplication::translate("rs4a", "声音共享（Android 10）：准备 sndcpy…"));
    runNextStep();
}

void SndcpySession::runNextStep()
{
    if (!m_running)
    {
        return;
    }
    if (m_stepIndex >= m_steps.size())
    {
        connectSocket();
        return;
    }
    m_cmd->start(m_steps.at(m_stepIndex).args);
}

void SndcpySession::onStepFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (!m_running)
    {
        return;
    }

    const bool required = m_stepIndex < m_steps.size() ? m_steps.at(m_stepIndex).required : true;
    if (!ok && required)
    {
        fail(QCoreApplication::translate("rs4a", "sndcpy 第 %1 步失败：%2").arg(m_stepIndex + 1).arg(errorMessage));
        return;
    }
    if (!ok)
    {
        logWarn(QCoreApplication::translate("rs4a", "sndcpy 第 %1 步失败（可忽略）：%2")
                    .arg(m_stepIndex + 1)
                    .arg(errorMessage));
    }

    if (m_stepIndex == 0)
    {
        // 输出形如 "package:com.rom1v.sndcpy"；没装时什么都没有。
        const bool installed = output.contains(QStringLiteral("package:") + packageName());
        m_stepIndex = installed ? 2 : 1;
        runNextStep();
        return;
    }

    if (m_stepIndex == 1 && !output.contains(QStringLiteral("Success")))
    {
        // adb install 失败时退出码也可能是 0，只能看输出。
        fail(QCoreApplication::translate("rs4a", "安装 sndcpy.apk 失败：%1").arg(output.trimmed()));
        return;
    }

    ++m_stepIndex;
    runNextStep();
}

void SndcpySession::connectSocket()
{
    if (!m_running)
    {
        return;
    }

    logLine(QCoreApplication::translate("rs4a", "声音共享（Android 10）：连接 sndcpy，"
                           "请在设备上允许“录制或投放”"));

    startConnectAttempt();
}

void SndcpySession::startConnectAttempt()
{
    if (!m_running || m_gotPcm)
    {
        return;
    }

    if (!m_socket)
    {
        m_socket = new QTcpSocket(this);
        connect(m_socket, &QTcpSocket::connected, this, [this]() {
            m_socketEverConnected = true;
            m_retryPending = false;
            logLine(QCoreApplication::translate("rs4a", "声音共享（Android 10）：sndcpy 已连上"));
        });
        connect(m_socket, &QTcpSocket::readyRead, this, [this]() {
            if (!m_socket)
            {
                return;
            }
            const QByteArray pcm = m_socket->readAll();
            Bandwidth::addBytes(m_serial, pcm.size());
            if (!pcm.isEmpty())
            {
                if (!m_gotPcm)
                {
                    m_gotPcm = true;
                    logLine(QCoreApplication::translate("rs4a", "声音共享（Android 10）：收到音频数据"));
                }
                Q_EMIT pcmArrived(pcm);
            }
        });
        connect(m_socket, &QTcpSocket::errorOccurred, this,
                [this](QAbstractSocket::SocketError) { onLinkLost(); });
        connect(m_socket, &QTcpSocket::disconnected, this, [this]() { onLinkLost(); });
    }

    ++m_connectAttempts;
    m_socket->abort();
    m_socket->connectToHost(QHostAddress::LocalHost, kPort);
}

void SndcpySession::onLinkLost()
{
    if (!m_running)
    {
        return;
    }

    if (m_gotPcm)
    {
        // 真通过之后又断开：只记一条，不再重连（用户可能刚把授权撤了）。
        logWarn(QCoreApplication::translate("rs4a", "sndcpy 连接中断：%1")
                    .arg(m_socket ? m_socket->errorString() : QString()));
        return;
    }

    // 还没收到任何 PCM 就断开：设备端 RecordService 常常是"先接上、再失败退出"
    // （授权没给、录制起不来），过一会儿点了授权又会重新起来。所以继续重试。
    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_socketEverConnected = false;
    scheduleRetry();
}

void SndcpySession::scheduleRetry()
{
    if (!m_running || m_retryPending)
    {
        return;
    }

    constexpr int kMaxAttempts = 60;   // 1 秒一次，最多等 1 分钟
    if (m_connectAttempts >= kMaxAttempts)
    {
        fail(QCoreApplication::translate("rs4a", "等待设备授权超时（%1 秒）").arg(kMaxAttempts));
        return;
    }

    m_retryPending = true;
    QTimer::singleShot(1000, this, [this]() {
        m_retryPending = false;
        startConnectAttempt();
    });
}

void SndcpySession::stop()
{
    m_running = false;
    m_stepIndex = 0;
    m_cmd->cancel();

    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }

    if (!m_serial.isEmpty())
    {
        // 清理是尽力而为：forward 先撤，再杀掉设备端的录制服务。
        m_cleanupStep = 0;
        m_cleanup->start({QStringLiteral("-s"), m_serial, QStringLiteral("forward"),
                          QStringLiteral("--remove"), QStringLiteral("tcp:%1").arg(kPort)});
    }
}

void SndcpySession::fail(const QString& reason)
{
    m_running = false;
    if (m_cmd)
    {
        m_cmd->cancel();
    }
    logWarn(QCoreApplication::translate("rs4a", "声音共享不可用（Android 10）：%1").arg(reason));
    Q_EMIT failed(reason);

    // 失败也要把残留（forward / 设备端进程）收掉。
    if (!m_serial.isEmpty())
    {
        m_cleanupStep = 0;
        m_cleanup->start({QStringLiteral("-s"), m_serial, QStringLiteral("forward"),
                          QStringLiteral("--remove"), QStringLiteral("tcp:%1").arg(kPort)});
    }
}
