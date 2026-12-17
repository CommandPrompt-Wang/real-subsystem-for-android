// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "filesystemmount.h"
#include "adb/androidabi.h"

#include "appconfig.h"
#include "bandwidth.h"
#include "logbus.h"
#include "sessionbus.h"
#include "adb/utils.h"
#include "adb/devicestate.h"
#include "taskbus.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUuid>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

QString mountPowerShell()
{
#ifdef Q_OS_WIN
    const QDir payload(QCoreApplication::applicationDirPath() + QStringLiteral("/smb"));
    if (payload.exists(QStringLiteral("mount-session.ps1")) &&
        AndroidAbi::hasAnyPayload(payload, QStringLiteral("rs4a-smb-server")) &&
        payload.exists(QStringLiteral("rs4a-smb-proxy.exe"))) {
        return QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
    }
#endif
    return {};
}

} // namespace

bool FilesystemMount::isAvailable()
{
    return !mountPowerShell().isEmpty();
}

FilesystemMount::FilesystemMount(QObject* parent)
    : QObject(parent)
{
#ifdef Q_OS_WIN
    auto* bus = SessionBus::instance();
    connect(bus, &SessionBus::selectedSerialChanged, this, &FilesystemMount::refresh,
            Qt::QueuedConnection);
    connect(bus, &SessionBus::onlineAdbSerialsChanged, this, &FilesystemMount::refresh,
            Qt::QueuedConnection);
    connect(bus, &SessionBus::shutdownRequested, this, [this]() {
        m_shuttingDown = true;
        refresh();
    });
    connect(&m_poll, &QTimer::timeout, this, &FilesystemMount::pollWorker);
    m_poll.setInterval(250);
#endif
}

FilesystemMount::~FilesystemMount()
{
    requestStop();
#ifdef Q_OS_WIN
    if (m_workerHandle) {
        CloseHandle(m_workerHandle);
    }
#endif
}

void FilesystemMount::refresh()
{
#ifdef Q_OS_WIN
    const auto* bus = SessionBus::instance();
    const QString selected = bus->selectedSerial();
    const QString online = bus->onlineAdbSerials().contains(selected) ? selected : QString();
    if (online != m_onlineSerial || !AppConfig::mountFilesystem ||
        (AppConfig::filesystemAutoMount && !m_autoMount)) {
        m_intent = MountIntent::Automatic;
    }
    m_onlineSerial = online;
    m_autoMount = AppConfig::filesystemAutoMount;
    const bool requested = m_intent == MountIntent::Mount ||
                           (m_intent == MountIntent::Automatic && m_autoMount);
    m_wantedSerial = !m_shuttingDown && AppConfig::mountFilesystem && requested ? online : QString();
    m_wantedOptions = {AppConfig::filesystemPath, AppConfig::filesystemRoot,
                       AppConfig::filesystemReadOnly, AppConfig::filesystemNamespaceWrite};
    if (m_wantedSerial.isEmpty()) {
        m_attemptedSerial.clear();
    }
    if (!m_controlDir.isEmpty() && (m_activeSerial != m_wantedSerial ||
                                  m_activeOptions != m_wantedOptions)) {
        requestStop();
    }
    startIfNeeded();
#endif
    updateButton();
}

void FilesystemMount::toggleMount()
{
#ifdef Q_OS_WIN
    const auto* bus = SessionBus::instance();
    const QString serial = bus->selectedSerial();
    if (m_shuttingDown || !AppConfig::mountFilesystem || !bus->onlineAdbSerials().contains(serial)) {
        return;
    }
    if (!m_controlDir.isEmpty()) {
        if (!m_stopping && m_activeSerial == serial) {
            m_intent = MountIntent::Unmount;
            refresh();
        }
        return;
    }
    m_onlineSerial = serial;
    m_intent = MountIntent::Mount;
    m_attemptedSerial.clear();
    refresh();
#endif
}

void FilesystemMount::updateButton()
{
    QString label = QCoreApplication::translate("rs4a", "挂载");
    bool enabled = false;
#ifdef Q_OS_WIN
    const auto* bus = SessionBus::instance();
    enabled = !m_shuttingDown && AppConfig::mountFilesystem &&
              bus->onlineAdbSerials().contains(bus->selectedSerial());
    if (m_stopping) {
        label = QCoreApplication::translate("rs4a", "正在卸载…");
        enabled = false;
    } else if (m_ready) {
        label = QCoreApplication::translate("rs4a", "卸载卷 %1").arg(m_drive);
    } else if (!m_controlDir.isEmpty()) {
        label = QCoreApplication::translate("rs4a", "取消");
    }
#endif
    emit buttonStateChanged(label, enabled, m_ready ? m_activeSerial : QString());
}

void FilesystemMount::requestStop()
{
    if (m_controlDir.isEmpty() || m_stopping) {
        return;
    }
    QFile stop(QDir(m_controlDir).filePath(QStringLiteral("stop")));
    if (stop.open(QIODevice::WriteOnly)) {
        m_stopping = true;
        updateButton();
    } else {
        LogBus::instance()->append(LogLevel::Warn, QCoreApplication::translate("rs4a", "无法通知文件系统挂载进程卸载。"));
    }
}

void FilesystemMount::reportMountFailure(const QString& reason)
{
    LogBus::instance()->append(LogLevel::Warn, QCoreApplication::translate("rs4a", "手机文件系统：%1").arg(reason));
    // 转发的端口绑不上时（Windows 把动态端口段里的保留区间分配出来了），
    // 只写"没有监听"会让人以为是程序写错了 —— 把本机端口问题一起说明。
    const QString portHint = Utils::portExclusionHint(reason);
    if (!portHint.isEmpty())
    {
        LogBus::instance()->append(LogLevel::Warn, portHint);
    }
    QString summary = reason.section(QStringLiteral(" SMB: "), 0, 0).simplified();
    if (Utils::adbDaemonUnavailable(summary))
        summary = QCoreApplication::translate("rs4a", "本机 ADB 服务不可用，请在设置中重启 adb 服务。");
    else if (const auto gone = DeviceState::adbGoneReason(summary); !gone.isEmpty())
        summary = gone + QCoreApplication::translate("rs4a", "，请检查设备连接。");
    emit mountFailed(summary);
    TaskBus::instance()->finish(QStringLiteral("phone-disk"), false, summary);
}

void FilesystemMount::startIfNeeded()
{
#ifdef Q_OS_WIN
    if (!m_controlDir.isEmpty() || m_wantedSerial.isEmpty() ||
        (m_attemptedSerial == m_wantedSerial && m_attemptedOptions == m_wantedOptions)) {
        return;
    }
    m_attemptedSerial = m_wantedSerial;
    m_attemptedOptions = m_wantedOptions;
    const QDir payload(QCoreApplication::applicationDirPath() + QStringLiteral("/smb"));
    const QString script = payload.filePath(QStringLiteral("mount-session.ps1"));
    const QString powershell = mountPowerShell();
    if (powershell.isEmpty()) {
        reportMountFailure(QCoreApplication::translate("rs4a", "文件系统挂载组件未安装。"));
        return;
    }
    const QDir configDir = QFileInfo(AppConfig::settingsFilePath()).dir();
    const QString controlName = QStringLiteral("rs4a-smb-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString controlPath = configDir.filePath(controlName);
    if (!configDir.mkdir(controlName)) {
        reportMountFailure(QCoreApplication::translate("rs4a", "无法创建文件系统挂载会话：%1").arg(controlPath));
        return;
    }
    QString shareName = SessionBus::instance()->selectedDeviceName().simplified();
    shareName.replace(QRegularExpression(QStringLiteral(R"rx([\x00-\x1f"\\/\[\]:|<>+=;,*?$])rx")),
                      QStringLiteral("-"));
    shareName.truncate(80);
    if (!shareName.isEmpty() && shareName.at(shareName.size() - 1).isHighSurrogate()) {
        shareName.chop(1);
    }
    shareName.remove(QRegularExpression(QStringLiteral(R"(^[. ]+|[. ]+$)")));
    if (shareName.isEmpty()) {
        shareName = QStringLiteral("Android");
    }
    QStringList args{
        QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-File"), script,
        QStringLiteral("-Adb"), Utils::resolveAdbExecutable(AppConfig::adbPath),
        QStringLiteral("-Serial"), m_wantedSerial,
        QStringLiteral("-ShareNameBase64"), QString::fromLatin1(shareName.toUtf8().toBase64()),
        QStringLiteral("-ExportRootBase64"), QString::fromLatin1(m_wantedOptions.path.toUtf8().toBase64()),
        QStringLiteral("-OwnerPid"), QString::number(QCoreApplication::applicationPid()),
        QStringLiteral("-ControlDir"), controlPath
    };
    if (m_wantedOptions.readOnly) {
        args.append(QStringLiteral("-ReadOnly"));
    } else if (m_wantedOptions.namespaceWrite) {
        args.append(QStringLiteral("-NamespaceWrite"));
    }
    if (m_wantedOptions.root) {
        args.append(QStringLiteral("-Root"));
    }
    if (m_numericAlias) {
        args.append(QStringLiteral("-NumericAlias"));
    }
    QProcess worker;
    worker.setProgram(powershell);
    worker.setArguments(args);
    worker.setStandardInputFile(QProcess::nullDevice());
    worker.setStandardOutputFile(QProcess::nullDevice());
    worker.setStandardErrorFile(QProcess::nullDevice());
    worker.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* process) {
        process->flags |= CREATE_NO_WINDOW;
    });
    qint64 pid = 0;
    if (!worker.startDetached(&pid)) {
        configDir.rmdir(controlName);
        reportMountFailure(QCoreApplication::translate("rs4a", "无法启动文件系统挂载进程：%1").arg(worker.errorString()));
        return;
    }
    m_numericAlias = !m_numericAlias;
    m_controlDir = controlPath;
    m_activeSerial = m_wantedSerial;
    m_proxyBytes = 0;
    m_activeOptions = m_wantedOptions;
    m_workerHandle = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    LogBus::instance()->append(QCoreApplication::translate("rs4a", "正在挂载手机文件系统…"));
    TaskBus::instance()->start(QStringLiteral("phone-disk"), QCoreApplication::translate("rs4a", "挂载手机文件系统"),
                               QCoreApplication::translate("rs4a", "把手机存储挂成电脑上的盘符…"));
    m_poll.start();
#endif
}

void FilesystemMount::pollWorker()
{
#ifdef Q_OS_WIN
    // Recheck the stop request if a transient local file error prevented delivery.
    if (m_activeSerial != m_wantedSerial || m_activeOptions != m_wantedOptions) {
        requestStop();
    }
    const QDir dir(m_controlDir);
    QFile trafficFile(dir.filePath(QStringLiteral("traffic")));
    if (trafficFile.open(QIODevice::ReadOnly)) {
        const QByteArray data = trafficFile.readAll();
        bool ok = false;
        const quint64 bytes = data.trimmed().toULongLong(&ok);
        if (data.endsWith('\n') && ok && bytes >= m_proxyBytes) {
            Bandwidth::addBytes(m_activeSerial, bytes - m_proxyBytes);
            m_proxyBytes = bytes;
        }
        trafficFile.close();
    }
    QString state;
    QFile stateFile(dir.filePath(QStringLiteral("state")));
    if (stateFile.open(QIODevice::ReadOnly)) {
        state = QString::fromUtf8(stateFile.readAll());
        stateFile.close();
    }
    const bool exited = !m_workerHandle || WaitForSingleObject(m_workerHandle, 0) == WAIT_OBJECT_0;
    if (!exited && !m_ready && !m_stopping && state.startsWith(QStringLiteral("READY "))) {
        m_ready = true;
        m_drive = state.mid(6).trimmed();
        LogBus::instance()->append(LogLevel::Success,
            QCoreApplication::translate("rs4a", "手机文件系统已挂载为 %1").arg(m_drive));
        TaskBus::instance()->finish(QStringLiteral("phone-disk"), true,
                                    QCoreApplication::translate("rs4a", "已挂载为 %1").arg(m_drive));
        updateButton();
        emit mountSucceeded(m_drive, m_activeOptions.root);
    }
    if (!exited) {
        return;
    }
    if (m_workerHandle) {
        CloseHandle(m_workerHandle);
        m_workerHandle = nullptr;
    }
    const QString reason = state.startsWith(QStringLiteral("DONE "))
        ? state.mid(5).trimmed() : QCoreApplication::translate("rs4a", "手机文件系统挂载进程异常退出。");
    if (!m_ready && !m_stopping) {
        reportMountFailure(reason.isEmpty() ? QCoreApplication::translate("rs4a", "进程退出时尚未建立盘符映射。") : reason);
    } else if (!reason.isEmpty()) {
        LogBus::instance()->append(LogLevel::Warn, QCoreApplication::translate("rs4a", "手机文件系统：%1").arg(reason));
    } else if (m_ready) {
        LogBus::instance()->append(QCoreApplication::translate("rs4a", "手机文件系统已卸载。"));
    }
    if (m_stopping) {
        m_attemptedSerial.clear();
    }
    QFile::remove(dir.filePath(QStringLiteral("state")));
    QFile::remove(dir.filePath(QStringLiteral("stop")));
    QFile::remove(dir.filePath(QStringLiteral("traffic")));
    QDir().rmdir(m_controlDir);
    m_controlDir.clear();
    m_activeSerial.clear();
    m_drive.clear();
    m_ready = false;
    m_stopping = false;
    m_poll.stop();
    startIfNeeded();
    updateButton();
#endif
}
