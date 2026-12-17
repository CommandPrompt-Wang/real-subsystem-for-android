// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "execexception.h"
#include <QCoreApplication>

#include <QStringConverter>

ExecException::ExecException(ExecError error,
                            QString program,
                            QString detail,
                            int exitCode,
                            QString stderrText)
    : m_error(error)
    , m_program(std::move(program))
    , m_detail(std::move(detail))
    , m_stderrText(std::move(stderrText))
    , m_exitCode(exitCode)
{
    QString text = QCoreApplication::translate("rs4a", "%1 执行失败（%2）").arg(m_program, execErrorLabel(m_error));
    if (!m_detail.isEmpty())
    {
        text += QStringLiteral("：%1").arg(m_detail);
    }
    // stderr 原样附上 —— adb 的具体原因基本都在这里，转述反而丢信息。
    const QString trimmed = m_stderrText.trimmed();
    if (!trimmed.isEmpty())
    {
        text += QStringLiteral("；stderr: %1").arg(trimmed);
    }
    m_utf8 = text.toUtf8();
}

QString ExecException::message() const
{
    return QString::fromUtf8(m_utf8);
}

const char* ExecException::what() const noexcept
{
    return m_utf8.constData();
}

QString execErrorLabel(ExecError error)
{
    switch (error)
    {
    case ExecError::FailedToStart:
        return QCoreApplication::translate("rs4a", "启动失败");
    case ExecError::Timeout:
        return QCoreApplication::translate("rs4a", "超时");
    case ExecError::CrashExit:
        return QCoreApplication::translate("rs4a", "异常终止");
    case ExecError::NonZeroExit:
        return QCoreApplication::translate("rs4a", "非零退出码");
    case ExecError::Rejected:
        return QCoreApplication::translate("rs4a", "命令报告失败");
    }
    return QCoreApplication::translate("rs4a", "未知错误");
}

QString execDecodeOutput(const QByteArray& raw)
{
    // 严格解 UTF-8。decoder 记下非法字节，hasError() 才为真 ——
    // 默认的 QString::fromUtf8() 会把非法字节悄悄换成 U+FFFD 而不报错，
    // 那就没法区分"本来就是 UTF-8"和"是 ANSI 被硬当 UTF-8 解"。
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString utf8 = decoder.decode(raw);
    if (decoder.hasError())
    {
        return QString::fromLocal8Bit(raw);
    }
    return utf8;
}
