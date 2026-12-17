// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "logbus.h"
#include <QCoreApplication>

#include <QDir>
#include <QFileInfo>

namespace {

QString plainLine(const LogEntry& entry)
{
    return QStringLiteral("[%1] %2\n")
        .arg(entry.time.toString(QStringLiteral("HH:mm:ss")), entry.text);
}

// 说明：这里刻意不用 Q_GLOBAL_STATIC —— 它要求构造函数可见，就得把 LogBus 的
// 构造函数开成 public，破坏"只能通过 instance() 取"的约束。
// 改用 Ela 自己的写法（见 ElaSingletonMacro.h 的 Q_SINGLETON_CREATE_CPP）：
// 函数内 static 持有 new 出来的对象，永不析构。
//
// 永不析构在这里是**必要**的而非偷懒：LogPage 的析构函数会回过头来操作总线
// （断开信号），一旦总线先于窗口被销毁，那次访问就是悬垂指针。
// 反正进程退出时操作系统会回收这块内存。

} // namespace

LogBus* LogBus::instance()
{
    static auto* bus = new LogBus();
    return bus;
}

LogBus::LogBus(QObject* parent)
    : QObject(parent)
{
}

void LogBus::append(const QString& text)
{
    append(LogLevel::Info, text);
}

void LogBus::append(LogLevel level, const QString& text)
{
    LogEntry entry;
    entry.time = QDateTime::currentDateTime();
    entry.level = level;
    entry.text = text;
    entry.sequence = ++m_sequence;

    m_entries.append(entry);
    while (m_entries.size() > m_maxEntries)
    {
        m_entries.removeFirst();
    }

    QString failure;
    if (m_file.isOpen() && !writeToFile(plainLine(entry).toUtf8(), entry.sequence))
    {
        failure = m_file.errorString();
        stopFileSync();
    }
    emit appended(entry);
    if (!failure.isEmpty())
    {
        emit fileSyncFailed(failure);
    }
}

void LogBus::setMaxEntries(int count)
{
    m_maxEntries = qMax(1, count);
    while (m_entries.size() > m_maxEntries)
    {
        m_entries.removeFirst();
    }
}

QString LogBus::toPlainText() const
{
    QString out;
    for (const LogEntry& e : m_entries)
    {
        out += plainLine(e);
    }
    return out;
}

void LogBus::clear()
{
    m_entries.clear();
    emit cleared();
}

QString LogBus::startFileSync(const QString& path)
{
    if (path.trimmed().isEmpty())
    {
        return QCoreApplication::translate("rs4a", "请选择日志文件。");
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    const QString target = canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
    if (syncedFilePath() == target)
    {
        return {};
    }
    stopFileSync();
    m_file.setFileName(target);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        return m_file.errorString();
    }
    QByteArray pending;
    quint64 through = m_writtenThrough.value(target);
    for (const auto& entry : m_entries)
    {
        if (entry.sequence > through)
        {
            pending += plainLine(entry).toUtf8();
            through = entry.sequence;
        }
    }
    if (!pending.isEmpty() && !writeToFile(pending, through))
    {
        const QString reason = m_file.errorString();
        stopFileSync();
        return reason;
    }
    return {};
}

void LogBus::stopFileSync()
{
    m_file.close();
}

bool LogBus::writeToFile(const QByteArray& data, quint64 sequence)
{
    if (m_file.write(data) != data.size() || !m_file.flush())
    {
        return false;
    }
    m_writtenThrough.insert(m_file.fileName(), sequence);
    return true;
}

QString logLevelName(LogLevel level)
{
    switch (level)
    {
    case LogLevel::Info:
        return QCoreApplication::translate("rs4a", "信息");
    case LogLevel::Success:
        return QCoreApplication::translate("rs4a", "完成");
    case LogLevel::Warn:
        return QCoreApplication::translate("rs4a", "警告");
    case LogLevel::Error:
        return QCoreApplication::translate("rs4a", "错误");
    }
    return QCoreApplication::translate("rs4a", "信息");
}
