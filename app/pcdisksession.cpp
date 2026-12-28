// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "pcdisksession.h"
#include "adb/androidabi.h"
#include "processcleanup.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QUuid>
#include <utility>

#include "adb/utils.h"

namespace {
QString shellQuote(QString text)
{
    return "'" + text.replace("'", "'\\''") + "'";
}

QString digest(const QString& path)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file))
        return {};
    return QString::fromLatin1(hash.result().toHex());
}

QString diagnostic(QProcess& process)
{
    const auto error = QString::fromUtf8(process.readAllStandardError()).trimmed().left(12000);
    return error.isEmpty() ? process.errorString() : error;
}

/// 设备端 stderr 里的**噪音**行：go-fuse 收到内核发来的、它这一版没实现的 opcode
/// 时只回 ENOSYS，这是正常的向后兼容行为（内核会退回到别的方式）。
///
/// 这类行经常是设备端输出的**最后一行**，如果直接当失败原因展示，用户看到的就是
/// "模拟磁盘：… Unimplemented opcode opcode 2016"，会误以为是它把会话搞挂了。
bool isBenignDeviceLine(const QString& line)
{
    return line.contains(QLatin1String("Unimplemented opcode"));
}
}

PcDiskSession::PcDiskSession(QString adb, QString device, QJsonObject exports, bool writeEnabled, QObject* parent,
                             Action requestedAction, AppConfig::PcDiskCleanup requestedCleanup)
    : QThread(parent), serial(std::move(device)), nodes(std::move(exports)), writable(writeEnabled),
      action(requestedAction), cleanupMode(requestedCleanup), m_adb(std::move(adb))
{
}

PcDiskSession::~PcDiskSession()
{
    requestInterruption();
    wait();
}

void PcDiskSession::run()
{
    const bool maintenance = action != Action::Mount;
    const QString payload = QCoreApplication::applicationDirPath() + "/smb/";
    QString client;
    const QString jar = "rs4a-volume.jar";
    const QString jarHash = digest(payload + jar);
    if (jarHash.isEmpty()) {
        m_failure = QCoreApplication::translate("rs4a", "缺少 Android 模拟磁盘组件。");
        return;
    }
    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
    const QString name = "rs4a-disk-" + sessionId;
    const QString stage = "/data/local/tmp/" + name;
    const QString secure = "/data/local/" + name;
    const QString socket = "localabstract:" + name;
    const QByteArray token = (QUuid::createUuid().toRfc4122() + QUuid::createUuid().toRfc4122()).toHex() + '\n';
    const QStringList prefix{"-s", serial};
    QProcess host, device;
    bool staged = false;
    bool forwarded = false;
    QString adbOutput;
    auto adb = [&](const QStringList& args, bool cleanup = false) {
        QProcess proc;
        proc.start(m_adb, prefix + args);
        QElapsedTimer timer;
        timer.start();
        while (proc.state() != QProcess::NotRunning) {
            proc.waitForFinished(100);
            if ((!cleanup && isInterruptionRequested()) || timer.elapsed() > (cleanup ? 1500 : 30000)) {
                ProcessCleanup::stop(proc);
                if (!cleanup && !isInterruptionRequested()) m_failure = QCoreApplication::translate("rs4a", "ADB 操作超时。");
                return false;
            }
        }
        adbOutput = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        const bool ok = proc.error() != QProcess::FailedToStart && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
        if (!ok && !cleanup && !isInterruptionRequested()) m_failure = diagnostic(proc);
        return ok;
    };
    const auto cleanup = qScopeGuard([&] {
        device.closeWriteChannel();
        if (device.state() != QProcess::NotRunning) {
            const bool finished = ProcessCleanup::waitOrStop(device, 12000);
            if (isInterruptionRequested() && (!finished || device.exitStatus() != QProcess::NormalExit || device.exitCode() != 0)) {
                m_failure = finished ? QCoreApplication::translate("rs4a", "模拟磁盘清理失败：") + diagnostic(device)
                                     : QCoreApplication::translate("rs4a", "模拟磁盘清理超时，请检查手机上的残留卷。");
            }
        }
        host.closeWriteChannel();
        if (host.state() != QProcess::NotRunning) ProcessCleanup::waitOrStop(host, 1000);
        if (forwarded) adb({"reverse", "--remove", socket}, true);
        if (staged) adb({"shell", "rm -f " + stage + "/" + jar + " " + stage + "/" + client + "; rmdir " + stage}, true);
    });

    if (!adb({"shell", "getprop ro.product.cpu.abi"})) return;
    client = AndroidAbi::payloadName(QStringLiteral("rs4a-diskclient"), adbOutput);
    const QString clientHash = client.isEmpty() ? QString() : digest(payload + client);
    if (clientHash.isEmpty()) {
        m_failure = QCoreApplication::translate("rs4a", "缺少适用于设备架构 %1 的模拟磁盘组件。").arg(adbOutput);
        return;
    }

    QElapsedTimer timer;
    if (!maintenance) {
        // 端口由这边挑：先读系统的保留段再避开它们，比让子进程自己 bind(0) 稳
        // （Windows 的动态端口段里夹着 Hyper-V/WinNAT 的保留区间）。
        // setProcessEnvironment() 必须在 start() 之前，Qt 是在启动那一刻取环境的。
        const quint16 loopbackPort = Utils::pickLoopbackPort();
        if (loopbackPort != 0) {
            QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
            environment.insert(QStringLiteral("RS4A_LOOPBACK_PORT"), QString::number(loopbackPort));
            host.setProcessEnvironment(environment);
        }
        host.start(payload + "rs4a-diskhost.exe", {writable ? "--nodes-rw" : "--nodes", m_adb, serial, name});
        host.write(token + QJsonDocument(nodes).toJson(QJsonDocument::Compact) + '\n');
        timer.start();
        while (!host.canReadLine() && host.state() != QProcess::NotRunning && timer.elapsed() < 10000 && !isInterruptionRequested())
            host.waitForReadyRead(100);
        const QByteArray greeting = host.readLine().trimmed();
        const quint16 port = greeting.startsWith("READY ") ? greeting.mid(6).toUShort() : 0;
        forwarded = port != 0;
        if (isInterruptionRequested()) return;
        if (!forwarded) {
            m_failure = QCoreApplication::translate("rs4a", "电脑目录服务启动失败。") + diagnostic(host);
            return;
        }
    }
    if (!adb({"shell", "mkdir -m 700 " + stage})) return;
    staged = true;
    if (!adb({"push", payload + client, payload + jar, stage + "/"})) return;

    // Only run verified copies under a directory owned exclusively by root.
    QString command;
    switch (action) {
    case Action::Reset: command = QStringLiteral("--reset"); break;
    case Action::ForceCleanup: command = QStringLiteral("--force-cleanup"); break;
    case Action::Mount:
        command = secure + "/" + client + " " + name;
        if (cleanupMode == AppConfig::PcDiskCleanup::EmptyDirectories) command += QStringLiteral(" --clean-empty");
        else if (cleanupMode == AppConfig::PcDiskCleanup::All) command += QStringLiteral(" --clean-all");
        break;
    }
    const QString bootstrap = QStringLiteral(
        "set -e; umask 077; mkdir %1; cd %1; "
        "trap 'rc=$?; set +e; rm -f %2 %3; rm -rf %1/oat; cd /; rmdir %1; exit $rc' EXIT; trap '' HUP; "
        "cp %4/%2 %2; cp %4/%3 %3; "
        "echo '%5  %2' | sha256sum -c - >/dev/null; echo '%6  %3' | sha256sum -c - >/dev/null; "
        "chmod 500 %2; chmod 400 %3; "
        "CLASSPATH=%1/%3 app_process /system/bin Rs4aVolume %7")
        .arg(secure, client, jar, stage, clientHash, jarHash, command);
    // Keep staging cleanup in the remote shell so it can also run after desktop exit.
    const QString invoke = "trap " + shellQuote("rm -f " + stage + "/" + jar + " " + stage + "/" + client + "; rmdir " + stage)
        + " EXIT; trap '' HUP; SU='su -M'; $SU -c true >/dev/null 2>&1 || SU=su; $SU -c " + shellQuote(bootstrap);
    device.start(m_adb, prefix + QStringList{"shell", "-T", invoke});
    if (!maintenance) device.write(token);
    timer.restart();
    bool ready = false;
    QString lastMessage;
    QString deviceErrors;
    QString residueMessage;
    while (!isInterruptionRequested()) {
        device.waitForReadyRead(200);
        if (isInterruptionRequested()) break;
        while (device.canReadLine()) {
            const QByteArray line = device.readLine().trimmed();
            if ((action == Action::Reset && line == "RESET")
                || (action == Action::ForceCleanup && line == "CLEANED")) ready = true;
            if (line.startsWith("RESIDUE ")) {
                const auto fields = line.split(' ');
                static const QRegularExpression uuidPattern(QStringLiteral("^[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}$"));
                bool foldersOk = false, filesOk = false;
                const qulonglong folders = fields.size() == 4 ? fields.at(2).toULongLong(&foldersOk) : 0;
                const qulonglong files = fields.size() == 4 ? fields.at(3).toULongLong(&filesOk) : 0;
                if (fields.size() == 4 && uuidPattern.match(QString::fromLatin1(fields.at(1))).hasMatch()
                        && foldersOk && filesOk) {
                    residueMessage = QCoreApplication::translate("rs4a", "/storage/%1 被应用写入，包含 %2 个文件夹、%3 个文件或其他条目。请清理，或更换挂载点（不建议）。")
                                         .arg(QString::fromLatin1(fields.at(1))).arg(folders).arg(files);
                }
                continue;
            }
            if (!ready && line.startsWith("READY stub:")) {
                const auto fields = line.split(' ');
                static const QRegularExpression uuidPattern(QStringLiteral("^[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}$"));
                if (fields.size() != 3 || !uuidPattern.match(QString::fromLatin1(fields.at(2))).hasMatch()) {
                    m_failure = QCoreApplication::translate("rs4a", "Android 模拟磁盘组件返回了无效的卷标识。");
                    return;
                }
                ready = true;
                emit mounted(QString::fromLatin1(fields.at(2)));
            } else if (!line.isEmpty() && !isBenignDeviceLine(line)) {
                lastMessage = QString::fromUtf8(line).right(1200);
            }
        }
        const QString stderrText = QString::fromUtf8(device.readAllStandardError()).trimmed();
        if (!stderrText.isEmpty()) {
            QStringList kept;
            for (const QString& line : stderrText.split(QLatin1Char('\n'))) {
                if (!isBenignDeviceLine(line)) kept << line;
            }
            if (!kept.isEmpty()) {
                // Retain the first exception even when cleanup writes later stderr chunks.
                deviceErrors = (deviceErrors + kept.join(QLatin1Char('\n')) + QLatin1Char('\n')).left(12000);
            }
        }
        if (!maintenance) host.waitForFinished(1);
        if (maintenance && device.state() == QProcess::NotRunning && ready &&
            device.exitStatus() == QProcess::NormalExit && device.exitCode() == 0) return;
        if (device.state() == QProcess::NotRunning || (!maintenance && host.state() == QProcess::NotRunning)) {
            // 说清"是谁退出的、怎么退出的"：以前只把最后一行输出当原因，
            // 输出的若是无关噪音，就完全看不出会话为什么断。
            const bool deviceEnded = device.state() == QProcess::NotRunning;
            const QProcess& ended = deviceEnded ? device : host;
            const QString note = QCoreApplication::translate("rs4a", "%1已退出（%2）。")
                                     .arg(deviceEnded ? QCoreApplication::translate("rs4a", "模拟磁盘客户端")
                                                      : QCoreApplication::translate("rs4a", "电脑目录服务"),
                                          ended.exitStatus() == QProcess::NormalExit
                                              ? QCoreApplication::translate("rs4a", "退出码 %1").arg(ended.exitCode())
                                              : QCoreApplication::translate("rs4a", "被强制结束"));
            if (!deviceErrors.isEmpty()) lastMessage = deviceErrors.trimmed();
            m_failure = !residueMessage.isEmpty() ? residueMessage
                        : lastMessage.isEmpty() ? note
                                                : note + QCoreApplication::translate("rs4a", "最后输出：") + lastMessage;
            return;
        }
        if (!ready && timer.elapsed() > 90000) {
            m_failure = QCoreApplication::translate("rs4a", "等待系统挂载超时，请确认手机已解锁并已授予 Root。");
            return;
        }
    }
}
