// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef APPICONLOADER_H
#define APPICONLOADER_H

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

class QThread;
class AppIconStream;

// run() 包含阻塞操作，必须在工作线程执行；只返回 QImage，不在此创建 QPixmap。
// 信号携带轮次，由 AppIconLoader 丢弃过期结果。
class AppIconWorker : public QObject
{
    Q_OBJECT

public:
    explicit AppIconWorker(QObject* parent = nullptr);

    /// 可从 GUI 线程调用；工作线程在步骤之间和进程轮询时检查标志。
    void abort();

    /// 永久停用，包括已排队的 run()。
    void shutdown();

public slots:
    void run(quint64 roundId, const QString& serial);

Q_SIGNALS:
    void iconCached(quint64 roundId, const QString& package, const QImage& image);
    void iconReady(quint64 roundId, const QString& package, const QImage& image);
    /// 失败前发出的图标仍然有效。
    void failed(quint64 roundId, const QString& reason);
    /// 成功或失败时均发送，freshCount 为本轮导出的图标数。
    void finished(quint64 roundId, int freshCount, qint64 elapsedMs);

private:
    using StreamListener = std::function<void(AppIconStream&)>;

    /// 读取进程输出并检查取消、超时及旧服务端。
    bool runProcess(const QStringList& args, int timeoutMs, AppIconStream* stream,
                    const StreamListener& onData, QByteArray* stdErr, QString* error);

    void readCache(quint64 roundId);

    /// 缓存失败不影响本轮图标显示。
    bool writeCache(const QString& package, const QByteArray& png);

    /// 按设备序列号隔离缓存，同一包名在不同设备上的图标可能不同。
    static QString cacheRoot(const QString& serial);

    std::atomic_bool m_aborted{false};
    std::atomic_bool m_shutdown{false};

    QString m_cacheDir;
};

// 管理图标加载线程及结果轮次。
class AppIconLoader : public QObject
{
    Q_OBJECT

public:
    explicit AppIconLoader(QObject* parent = nullptr);
    ~AppIconLoader() override;

    /// 中止上一轮并开始新一轮；serial 为空时报失败。
    void reload(const QString& serial);

    /// 作废当前轮次，但不停止线程。
    void cancel();

    /// 停止线程并等待收尾；可重复调用。
    void stop();

Q_SIGNALS:
    void iconCached(const QString& package, const QImage& image);
    void iconReady(const QString& package, const QImage& image);
    void failed(const QString& reason);
    void finished(int freshCount, qint64 elapsedMs);

private:
    QThread* m_thread{nullptr};
    AppIconWorker* m_worker{nullptr};

    quint64 m_round{0};
};

#endif // APPICONLOADER_H
