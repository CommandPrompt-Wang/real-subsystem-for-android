// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "linkedconnections.h"
#include <QCoreApplication>

#include <QProcess>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

/// 用户在 UAC 弹窗上点取消时，Start-Process 抛出的 Windows 错误码。
constexpr int kUserCancelled = 1223;

/// PowerShell 的 -EncodedCommand 收 UTF-16LE 的 base64。
///
/// 脚本里既有单引号又有中文，直接拼 -Command 要在命令行、PowerShell 字符串、
/// 嵌套提权参数之间逐层转义；走 base64 就只有一层，不必关心引号。
QString encodedCommand(const QString& script)
{
    const QByteArray utf16(reinterpret_cast<const char*>(script.utf16()),
                           script.size() * int(sizeof(char16_t)));
    return QString::fromLatin1(utf16.toBase64());
}

QString setValueScript(bool enabled)
{
    return QStringLiteral("$path = 'HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System'\r\n"
                          "$null = New-ItemProperty -Path $path -Name EnableLinkedConnections "
                          "-Value %1 -PropertyType DWord -Force\r\n")
        .arg(enabled ? 1 : 0);
}

/// 外层脚本不提权，只负责拉起提权的内层脚本并把它在注册表上做的事的退出码带回来。
QString elevateScript(bool enabled)
{
    return QStringLiteral(
               "$inner = '%1'\r\n"
               "$ErrorActionPreference = 'Stop'\r\n"
               "try {\r\n"
               "  $launched = Start-Process -FilePath 'powershell.exe' -Verb RunAs -PassThru -Wait "
               "-WindowStyle Hidden -ArgumentList '-NoProfile','-NonInteractive',"
               "'-ExecutionPolicy','Bypass','-EncodedCommand',$inner\r\n"
               "  exit $launched.ExitCode\r\n"
               "} catch {\r\n"
               "  exit %2\r\n"
               "}\r\n")
        .arg(encodedCommand(setValueScript(enabled)))
        .arg(kUserCancelled);
}

} // namespace

LinkedConnections::LinkedConnections(QObject* parent)
    : QObject(parent)
{
}

bool LinkedConnections::isEnabled()
{
#ifdef Q_OS_WIN
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE,
                     L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System",
                     L"EnableLinkedConnections", RRF_RT_REG_DWORD, nullptr, &value, &size) !=
        ERROR_SUCCESS) {
        return false;
    }
    return value != 0;
#else
    return false;
#endif
}

void LinkedConnections::requestSetEnabled(bool enabled)
{
    if (m_busy) return;
    const QString shell = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
    if (shell.isEmpty()) {
        emit finished(false, false, QCoreApplication::translate("rs4a", "找不到 powershell.exe，无法请求管理员权限。"));
        return;
    }
    if (m_process == nullptr) {
        m_process = new QProcess(this);
        // PowerShell 首次加载模块会往 stderr 写 CLIXML；没人读管道时输出攒满会卡住子进程。
        m_process->setStandardOutputFile(QProcess::nullDevice());
        m_process->setStandardErrorFile(QProcess::nullDevice());
        connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
            if (!m_busy) return;
            finish(false, false, m_process->errorString());
        });
        connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this](int code, QProcess::ExitStatus status) {
                    if (!m_busy) return;
                    if (status != QProcess::NormalExit) {
                        finish(false, false, QCoreApplication::translate("rs4a", "执行脚本的进程被终止了。"));
                        return;
                    }
                    if (code == kUserCancelled) {
                        finish(false, true, QString());
                        return;
                    }
                    if (code != 0) {
                        finish(false, false, QCoreApplication::translate("rs4a", "脚本以退出码 %1 结束。").arg(code));
                        return;
                    }
                    // 以注册表实际值为准：脚本自称成功但值没变，对用户来说仍是失败。
                    if (isEnabled() != m_pendingValue) {
                        finish(false, false, QCoreApplication::translate("rs4a", "系统设置没有发生变化。"));
                        return;
                    }
                    finish(true, false, QString());
                });
    }
    m_busy = true;
    m_pendingValue = enabled;
    m_process->start(shell, {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                             QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                             QStringLiteral("-EncodedCommand"),
                             encodedCommand(elevateScript(enabled))});
}

void LinkedConnections::finish(bool success, bool declined, const QString& error)
{
    m_busy = false;
    emit finished(success, declined, error);
}
