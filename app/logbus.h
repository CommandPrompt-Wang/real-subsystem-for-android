// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef LOGBUS_H
#define LOGBUS_H

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

/**
 * 日志级别。具体颜色由展示方决定（见 LogPage::applyTheme），
 * 本层只负责分类，不依赖任何控件或主题。
 */
enum class LogLevel
{
    Info,    ///< 常规过程信息
    Success, ///< 一步做成
    Warn,    ///< 可容忍的异常，流程继续
    Error,   ///< 致命错误，流程终止
};

/// 一条日志。
struct LogEntry
{
    QDateTime time;
    LogLevel level = LogLevel::Info;
    QString text;
    quint64 sequence = 0;
};

/**
 * 全局日志总线。
 *
 * 为什么需要它：日志的**产生方**和**展示方**不在一棵对象树上 ——
 * ScrcpyConnection 由 HomePage 持有，而日志要显示在独立的导航页里，
 * 两者互不可见。用一个单例把两端解耦：谁都能 append，LogPage 只管订阅。
 *
 * 这样还有一个附带好处：日志页不是启动页，切过去之前它一直不可见，
 * 但日志照样在累计 —— 因为攒的是总线，不是某个 widget 的文本。
 *
 * 有条数上限（环形缓冲），展示方可以放心订阅而不必担心无限增长。
 *
 * 线程约定：只在主线程使用。ScrcpyConnection 的信号全部在主线程派发
 * （QProcess / QTcpSocket 都在主线程），所以现在够用；将来若要从工作线程
 * 写日志，得先加锁或改成 signal 投递。
 */
class LogBus : public QObject
{
    Q_OBJECT

public:
    static LogBus* instance();

    /// 追加一条日志。超过上限时丢弃最旧的一条。
    void append(LogLevel level, const QString& text);

    /// 同上的简写，级别为 Info。
    void append(const QString& text);

    const QList<LogEntry>& entries() const { return m_entries; }

    int maxEntries() const { return m_maxEntries; }

    /// 改上限；超出部分立即裁掉。展示方的 trimming 应与此保持一致
    /// （LogPage 直接用 QPlainTextEdit::setMaximumBlockCount()）。
    void setMaxEntries(int count);

    /// 全部日志按行拼成纯文本，供“复制全部”用。
    QString toPlainText() const;

    void clear();
    QString startFileSync(const QString& path);
    void stopFileSync();
    QString syncedFilePath() const { return m_file.isOpen() ? m_file.fileName() : QString(); }

signals:
    void appended(const LogEntry& entry);
    void cleared();
    void fileSyncFailed(const QString& reason);

private:
    explicit LogBus(QObject* parent = nullptr);
    bool writeToFile(const QByteArray& data, quint64 sequence);
    QList<LogEntry> m_entries;
    int m_maxEntries = 500;
    quint64 m_sequence = 0;
    QFile m_file;
    QHash<QString, quint64> m_writtenThrough;
};

/// 级别的可读名，用于纯文本导出与无障碍读屏。
QString logLevelName(LogLevel level);

#endif // LOGBUS_H
