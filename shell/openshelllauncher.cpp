// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "openshelllauncher.h"
#include <QCoreApplication>

#include "adb/processcleanup.h"
#include "adb/utils.h"
#include "pcpathvars.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {

constexpr int kShellPollIntervalMs = 300;
constexpr int kCleanupRetryMs = 5000;

QString shellEnvResourcePath()
{
#if defined(Q_OS_WIN)
    return QStringLiteral(":/shell/env_win.rc");
#else
    // 其他平台的启动脚本暂未提供。
    return {};
#endif
}

QString resolveAdb(const QString& input)
{
    QString resolved = Utils::resolveAdbExecutable(input);
    if (resolved.isEmpty())
    {
        return {};
    }
    if (!resolved.contains(QLatin1Char('/')) && !resolved.contains(QLatin1Char('\\')))
    {
        const QString found = QStandardPaths::findExecutable(resolved);
        if (!found.isEmpty())
        {
            resolved = found;
        }
    }
    return resolved;
}

#ifdef Q_OS_WIN

QString quoteWindowsArg(const QString& arg)
{
    bool needsQuote = arg.isEmpty();
    for (const QChar ch : arg)
    {
        if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t') || ch == QLatin1Char('"')
            || ch == QLatin1Char('\n') || ch == QLatin1Char('\v'))
        {
            needsQuote = true;
            break;
        }
    }
    if (!needsQuote)
    {
        return arg;
    }

    QString out;
    out.reserve(arg.size() + 2);
    out += QLatin1Char('"');
    int backslashes = 0;
    for (const QChar ch : arg)
    {
        if (ch == QLatin1Char('\\'))
        {
            ++backslashes;
            continue;
        }
        if (ch == QLatin1Char('"'))
        {
            out += QString(backslashes * 2 + 1, QLatin1Char('\\'));
            out += QLatin1Char('"');
            backslashes = 0;
            continue;
        }
        if (backslashes > 0)
        {
            out += QString(backslashes, QLatin1Char('\\'));
            backslashes = 0;
        }
        out += ch;
    }
    if (backslashes > 0)
    {
        out += QString(backslashes * 2, QLatin1Char('\\'));
    }
    out += QLatin1Char('"');
    return out;
}

QString win32ErrorText(DWORD code)
{
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    QString message;
    if (length > 0 && buffer)
    {
        message = QString::fromWCharArray(buffer, static_cast<int>(length)).trimmed();
    }
    if (buffer)
    {
        LocalFree(buffer);
    }
    if (message.isEmpty())
    {
        message = QCoreApplication::translate("rs4a", "Win32 错误");
    }
    return QStringLiteral("%1（%2）").arg(message).arg(code);
}

#endif

} // namespace

OpenShellLauncher::OpenShellLauncher(QObject* parent)
    : QObject(parent)
{
    m_poll.setInterval(kShellPollIntervalMs);
    connect(&m_poll, &QTimer::timeout, this, &OpenShellLauncher::pollShells);

    m_cleanupRetry.setSingleShot(true);
    connect(&m_cleanupRetry, &QTimer::timeout, this, &OpenShellLauncher::startNextCleanup);
}

OpenShellLauncher::~OpenShellLauncher()
{
    if (QProcess* process = m_prep.process)
    {
        m_prep.process = nullptr;
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning)
        {
            process->kill();
            process->waitForFinished(250);
        }
        process->deleteLater();
    }
    for (Shell& shell : m_shells)
    {
#ifdef Q_OS_WIN
        HANDLE handle = static_cast<HANDLE>(shell.processHandle);
        if (handle)
        {
            TerminateProcess(handle, 1);
            WaitForSingleObject(handle, 2000);
            CloseHandle(handle);
        }
#endif
    }
    m_shells.clear();
    if (m_cleanupProcess)
    {
        m_cleanupProcess->disconnect(this);
        if (m_cleanupProcess->state() != QProcess::NotRunning)
        {
            m_cleanupProcess->kill();
            m_cleanupProcess->waitForFinished(250);
        }
        m_cleanupProcess->deleteLater();
        m_cleanupProcess = nullptr;
    }
}

bool OpenShellLauncher::isPreparingForMount(const PcDiskSession* session) const
{
    return m_prep.active && m_prep.mapped && m_prep.mountSession == session;
}

int OpenShellLauncher::mountedShellCountFor(const PcDiskSession* session) const
{
    int count = 0;
    for (const Shell& shell : m_shells)
    {
        if (shell.mapped && shell.mountSession == session)
        {
            ++count;
        }
    }
    return count;
}

bool OpenShellLauncher::stopMountedShellsFor(PcDiskSession* session, int* closedCount)
{
    int closed = 0;
    bool all = true;
    for (int i = m_shells.size() - 1; i >= 0; --i)
    {
        const Shell& shell = m_shells.at(i);
        if (!shell.mapped || shell.mountSession != session)
        {
            continue;
        }
        if (closeShellAt(i, true))
        {
            ++closed;
        }
        else
        {
            all = false;
        }
    }
    if (closedCount)
    {
        *closedCount = closed;
    }
    return all;
}

void OpenShellLauncher::cancelPreparation(const QString& reason)
{
    if (!m_prep.active)
    {
        return;
    }
    const QString adb = m_prep.adb;
    const QString serial = m_prep.serial;
    const QString stage = m_prep.stage;
    clearPreparation();
    if (!stage.isEmpty() && !adb.isEmpty() && !serial.isEmpty())
    {
        enqueueCleanup(adb, serial, stage);
    }
    emit preparationCancelled(reason);
}

void OpenShellLauncher::cancelPreparationForMount(const PcDiskSession* session, const QString& reason)
{
    if (isPreparingForMount(session))
    {
        cancelPreparation(reason);
    }
}

void OpenShellLauncher::shutdown()
{
    cancelPreparation(QCoreApplication::translate("rs4a", "程序退出"));
    for (int i = m_shells.size() - 1; i >= 0; --i)
    {
        closeShellAt(i, true);
    }
    m_poll.stop();
}

void OpenShellLauncher::start(const QString& serial, const QString& adb, bool mapped,
                              const QString& volume, const QJsonObject& nodes,
                              PcDiskSession* mountSession)
{
    if (m_prep.active)
    {
        return;
    }

    const QString resolvedAdb = resolveAdb(adb);
    if (resolvedAdb.isEmpty())
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "启动 Shell 失败"), QCoreApplication::translate("rs4a", "adb 可执行文件路径无效。"));
        return;
    }

    if (!mapped)
    {
        Shell shell;
        shell.serial = serial;
        shell.adb = resolvedAdb;
        shell.mapped = false;
        QString error;
        if (!launchConsole(resolvedAdb, {QStringLiteral("-s"), serial, QStringLiteral("shell")},
                           &shell, &error))
        {
            emit launchFailed(QCoreApplication::translate("rs4a", "启动终端窗口失败"), error);
            return;
        }
        m_shells.append(shell);
        m_poll.start();
        emit shellStarted(serial, false, 0);
        return;
    }

    const QList<PcpathVars::Mapping> mappings = PcpathVars::mappingsFromNodes(nodes);
    const PcpathVars::Result vars = PcpathVars::render(volume, mappings);
    if (!vars.ok)
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "无法生成 pcpath 映射"), vars.error);
        return;
    }

    const QString envResource = shellEnvResourcePath();
    if (envResource.isEmpty())
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "准备 Shell 文件失败"),
                          QCoreApplication::translate("rs4a", "当前平台暂未提供 Shell 启动脚本。"));
        return;
    }
    QFile resource(envResource);
    if (!resource.open(QIODevice::ReadOnly))
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "准备 Shell 文件失败"), QCoreApplication::translate("rs4a", "缺少内置 Shell 启动脚本。"));
        return;
    }
    const QByteArray envData = resource.readAll();
    resource.close();

    auto tempDir = std::make_unique<QTemporaryDir>();
    if (!tempDir->isValid())
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "准备 Shell 文件失败"), QCoreApplication::translate("rs4a", "无法创建本地临时目录。"));
        return;
    }

    const QString envLocal = tempDir->filePath(QStringLiteral("env_win.rc"));
    const QString varsLocal = tempDir->filePath(QStringLiteral("pcpath.vars"));

    QFile envFile(envLocal);
    if (!envFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || envFile.write(envData) != envData.size())
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "准备 Shell 文件失败"), QCoreApplication::translate("rs4a", "无法写入 env_win.rc。"));
        return;
    }
    envFile.close();

    const QByteArray varsData = vars.content.toUtf8();
    QFile varsFile(varsLocal);
    if (!varsFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || varsFile.write(varsData) != varsData.size())
    {
        emit launchFailed(QCoreApplication::translate("rs4a", "准备 Shell 文件失败"), QCoreApplication::translate("rs4a", "无法写入 pcpath.vars。"));
        return;
    }
    varsFile.close();

    m_prep = Prep{};
    m_prep.active = true;
    m_prep.mapped = true;
    m_prep.serial = serial;
    m_prep.adb = resolvedAdb;
    m_prep.envLocal = envLocal;
    m_prep.varsLocal = varsLocal;
    m_prep.volume = volume;
    m_prep.nodeCount = mappings.size();
    m_prep.mountSession = mountSession;
    m_prep.tempDir = std::move(tempDir);

    emit busyChanged(true);
    startMkdir();
}

void OpenShellLauncher::startMkdir()
{
    m_prep.step = PrepStep::Mkdir;
    m_prep.stage = QStringLiteral("/data/local/tmp/rs4a-shell-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString command = QStringLiteral("mkdir -m 700 ") + Utils::shellQuote(m_prep.stage);
    startPrepProcess({QStringLiteral("-s"), m_prep.serial, QStringLiteral("shell"), command});
}

void OpenShellLauncher::startPush()
{
    m_prep.step = PrepStep::Push;
    startPrepProcess({QStringLiteral("-s"), m_prep.serial, QStringLiteral("push"),
                      m_prep.envLocal, m_prep.varsLocal, m_prep.stage + QLatin1Char('/')});
}

void OpenShellLauncher::startPrepProcess(const QStringList& args)
{
    auto* process = new QProcess(this);
    m_prep.process = process;

    const PrepStep step = m_prep.step;
    const QString title = step == PrepStep::Mkdir ? QCoreApplication::translate("rs4a", "创建临时目录失败")
                                                   : QCoreApplication::translate("rs4a", "上传 Shell 文件失败");

    connect(process, &QProcess::finished, this,
            [this, process, title, step](int exitCode, QProcess::ExitStatus status) {
        if (process != m_prep.process)
        {
            return;
        }
        const QString err = QString::fromUtf8(process->readAllStandardError()).trimmed();
        const QString out = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        m_prep.process = nullptr;
        process->deleteLater();
        if (status != QProcess::NormalExit || exitCode != 0)
        {
            const QString detail = !err.isEmpty() ? err
                                   : !out.isEmpty() ? out
                                                    : QCoreApplication::translate("rs4a", "退出码 %1").arg(exitCode);
            failPreparation(title, detail);
            return;
        }
        if (step == PrepStep::Mkdir)
        {
            startPush();
        }
        else if (step == PrepStep::Push)
        {
            completeMappedLaunch();
        }
    });
    connect(process, &QProcess::errorOccurred, this,
            [this, process, title](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || process != m_prep.process)
        {
            return;
        }
        const QString detail = process->errorString();
        m_prep.process = nullptr;
        process->deleteLater();
        failPreparation(title, detail);
    });

    process->setProgram(m_prep.adb);
    process->setArguments(args);
    process->start();
}

void OpenShellLauncher::completeMappedLaunch()
{
    Shell shell;
    const QStringList args{
        QStringLiteral("-s"), m_prep.serial, QStringLiteral("shell"), QStringLiteral("-t"),
        QStringLiteral("env"),
        QStringLiteral("RS4A_PCPATH_VARS=") + m_prep.stage + QStringLiteral("/pcpath.vars"),
        QStringLiteral("ENV=") + m_prep.stage + QStringLiteral("/env_win.rc"),
        QStringLiteral("/system/bin/sh"), QStringLiteral("-i")
    };
    QString error;
    if (!launchConsole(m_prep.adb, args, &shell, &error))
    {
        failPreparation(QCoreApplication::translate("rs4a", "启动终端窗口失败"), error);
        return;
    }

    shell.serial = m_prep.serial;
    shell.adb = m_prep.adb;
    shell.stage = m_prep.stage;
    shell.mapped = true;
    shell.mountSession = m_prep.mountSession;

    const QString serial = m_prep.serial;
    const int nodeCount = m_prep.nodeCount;
    m_shells.append(shell);
    m_poll.start();
    clearPreparation();
    emit shellStarted(serial, true, nodeCount);
}

void OpenShellLauncher::failPreparation(const QString& title, const QString& message)
{
    if (!m_prep.active)
    {
        return;
    }
    const QString adb = m_prep.adb;
    const QString serial = m_prep.serial;
    const QString stage = m_prep.stage;
    clearPreparation();
    if (!stage.isEmpty() && !adb.isEmpty() && !serial.isEmpty())
    {
        enqueueCleanup(adb, serial, stage);
    }
    emit launchFailed(title, message);
}

void OpenShellLauncher::clearPreparation()
{
    const bool wasActive = m_prep.active;
    if (QProcess* process = m_prep.process)
    {
        m_prep.process = nullptr;
        process->disconnect(this);
        if (process->state() != QProcess::NotRunning)
        {
            ProcessCleanup::stopAsync(process);
        }
        else
        {
            process->deleteLater();
        }
    }
    m_prep = Prep{};
    if (wasActive)
    {
        emit busyChanged(false);
    }
}

bool OpenShellLauncher::launchConsole(const QString& adb, const QStringList& args,
                                      Shell* shell, QString* error)
{
#ifdef Q_OS_WIN
    const QString nativeExe = QDir::toNativeSeparators(adb);
    QString commandLine = quoteWindowsArg(nativeExe);
    for (const QString& arg : args)
    {
        commandLine += QLatin1Char(' ') + quoteWindowsArg(arg);
    }

    std::wstring application = nativeExe.toStdWString();
    std::wstring command = commandLine.toStdWString();

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(application.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NEW_CONSOLE, nullptr, nullptr, &startup, &info))
    {
        *error = QCoreApplication::translate("rs4a", "无法启动“%1”：%2").arg(nativeExe, win32ErrorText(GetLastError()));
        return false;
    }
    CloseHandle(info.hThread);
    shell->processHandle = info.hProcess;
    return true;
#else
    Q_UNUSED(adb);
    Q_UNUSED(args);
    Q_UNUSED(shell);
    *error = QCoreApplication::translate("rs4a", "当前平台不支持独立 Windows 控制台。");
    return false;
#endif
}

void OpenShellLauncher::pollShells()
{
    for (int i = m_shells.size() - 1; i >= 0; --i)
    {
        closeShellAt(i, false);
    }
    if (m_shells.isEmpty())
    {
        m_poll.stop();
    }
}

bool OpenShellLauncher::closeShellAt(int index, bool terminate)
{
    if (index < 0 || index >= m_shells.size())
    {
        return false;
    }
    const Shell ended = m_shells.at(index);
#ifdef Q_OS_WIN
    HANDLE handle = static_cast<HANDLE>(ended.processHandle);
    if (handle)
    {
        bool exited = WaitForSingleObject(handle, 0) == WAIT_OBJECT_0;
        if (!exited && terminate)
        {
            TerminateProcess(handle, 1);
            exited = WaitForSingleObject(handle, 5000) == WAIT_OBJECT_0;
        }
        if (!exited)
        {
            return false;
        }
        CloseHandle(handle);
    }
#else
    Q_UNUSED(terminate);
#endif
    m_shells.removeAt(index);
    if (!ended.stage.isEmpty())
    {
        enqueueCleanup(ended.adb, ended.serial, ended.stage);
    }
    if (m_shells.isEmpty())
    {
        m_poll.stop();
    }
    return true;
}

void OpenShellLauncher::enqueueCleanup(const QString& adb, const QString& serial, const QString& stage)
{
    if (adb.isEmpty() || serial.isEmpty() || stage.isEmpty())
    {
        return;
    }
    for (const CleanupJob& job : m_cleanupJobs)
    {
        if (job.adb == adb && job.serial == serial && job.stage == stage)
        {
            return;
        }
    }
    m_cleanupJobs.append({adb, serial, stage});
    startNextCleanup();
}

void OpenShellLauncher::startNextCleanup()
{
    if (m_cleanupProcess || m_cleanupJobs.isEmpty())
    {
        return;
    }
    const CleanupJob job = m_cleanupJobs.first();
    auto* process = new QProcess(this);
    m_cleanupProcess = process;

    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        finishCleanupProcess(process, status == QProcess::NormalExit && exitCode == 0);
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
        {
            finishCleanupProcess(process, false);
        }
    });

    const QString command = QStringLiteral("rm -f %1 %2; rmdir %3 2>/dev/null || true")
                                .arg(Utils::shellQuote(job.stage + QStringLiteral("/env_win.rc")),
                                     Utils::shellQuote(job.stage + QStringLiteral("/pcpath.vars")),
                                     Utils::shellQuote(job.stage));
    process->setProgram(job.adb);
    process->setArguments({QStringLiteral("-s"), job.serial, QStringLiteral("shell"), command});
    process->start();
}

void OpenShellLauncher::finishCleanupProcess(QProcess* process, bool ok)
{
    if (process != m_cleanupProcess)
    {
        return;
    }
    m_cleanupProcess = nullptr;
    process->deleteLater();
    if (ok)
    {
        if (!m_cleanupJobs.isEmpty())
        {
            m_cleanupJobs.removeFirst();
        }
        QTimer::singleShot(0, this, &OpenShellLauncher::startNextCleanup);
    }
    else
    {
        // 设备暂时断开时允许延后清理，等它回来再试。
        m_cleanupRetry.start(kCleanupRetryMs);
    }
}
