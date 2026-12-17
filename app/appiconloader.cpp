// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "appiconloader.h"
#include <QCoreApplication>

#include "appconfig.h"
#include "appiconstream.h"
#include "processcleanup.h"
#include "scrcpy/scrcpyconnection.h"
#include "scrcpy/scrcpyprotocol.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

namespace {

constexpr int kPushTimeoutMs = 30000;
constexpr int kExportTimeoutMs = 90000;
constexpr int kPollSliceMs = 50;
constexpr int kStartTimeoutMs = 5000;

// 独立路径避免其他 list 进程删除 jar，或与投屏会话并发 push 时互相覆盖。
constexpr char kDeviceIconServerPath[] = "/data/local/tmp/scrcpy-server-icons.jar";

// adb 错误通常位于输出末尾。
QString tailOf(const QByteArray& bytes)
{
    QString text = QString::fromUtf8(bytes).trimmed();
    if (text.isEmpty())
    {
        return {};
    }
    constexpr int kMaxChars = 300;
    if (text.size() > kMaxChars)
    {
        text = QStringLiteral("…") + text.right(kMaxChars);
    }
    return text;
}

QString failureDetail(const QByteArray& stdErr, const QByteArray& stdOut)
{
    const QString fromErr = tailOf(stdErr);
    return fromErr.isEmpty() ? tailOf(stdOut) : fromErr;
}

} // namespace

AppIconWorker::AppIconWorker(QObject* parent)
    : QObject(parent)
{
}

void AppIconWorker::abort()
{
    m_aborted.store(true);
}

void AppIconWorker::shutdown()
{
    m_shutdown.store(true);
    m_aborted.store(true);
}

bool AppIconWorker::runProcess(const QStringList& args, int timeoutMs,
                               AppIconStream* stream, const StreamListener& onData,
                               QByteArray* stdErr, QString* error)
{
    error->clear();
    if (stdErr)
    {
        stdErr->clear();
    }

    QProcess proc;
    proc.setProgram(AppConfig::adbPath);
    proc.setArguments(args);
    proc.start();
    if (!proc.waitForStarted(kStartTimeoutMs))
    {
        ProcessCleanup::stop(proc);
        *error = QCoreApplication::translate("rs4a", "无法启动 adb（%1），检查设置页里的 adb 路径")
                     .arg(AppConfig::adbPath);
        return false;
    }

    QByteArray captured;
    const auto consumeOutput = [&](const QByteArray& chunk) {
        if (chunk.isEmpty())
        {
            return;
        }
        if (stream)
        {
            stream->feed(chunk);
            if (onData)
            {
                onData(*stream);
            }
        }
        else
        {
            captured += chunk;
        }
    };
    QElapsedTimer watch;
    watch.start();

    for (;;)
    {
        // 及时读取两个管道以避免阻塞，同时检查取消和超时。
        proc.waitForReadyRead(kPollSliceMs);
        consumeOutput(proc.readAllStandardOutput());
        const QByteArray errChunk = proc.readAllStandardError();
        if (stdErr && !errChunk.isEmpty())
        {
            stdErr->append(errChunk);
        }

        if (m_aborted.load() || m_shutdown.load())
        {
            ProcessCleanup::stop(proc, 2000);
            *error = QCoreApplication::translate("rs4a", "已取消");
            return false;
        }

        // 旧服务端报告未知选项后会等待 socket，须提前终止。
        if (stream && stream->sawUnknownOption())
        {
            ProcessCleanup::stop(proc, 2000);
            *error = QCoreApplication::translate("rs4a", "服务端 jar 不支持 app_icons（旧版本），"
                                    "请用仓库里重新构建并部署的 scrcpy-server-v4.1");
            return false;
        }

        if (proc.state() == QProcess::NotRunning)
        {
            break;
        }

        if (watch.elapsed() > timeoutMs)
        {
            ProcessCleanup::stop(proc, 2000);
            *error = QCoreApplication::translate("rs4a", "超时（%1 秒）").arg(timeoutMs / 1000);
            return false;
        }
    }

    // 退出时仍可能有未读取的输出。
    consumeOutput(proc.readAllStandardOutput());
    const QByteArray errRest = proc.readAllStandardError();
    if (stdErr && !errRest.isEmpty())
    {
        stdErr->append(errRest);
    }

    if (proc.exitStatus() != QProcess::NormalExit)
    {
        *error = QCoreApplication::translate("rs4a", "adb 被异常终止");
        return false;
    }

    if (proc.exitCode() != 0)
    {
        const QString detail = failureDetail(stdErr ? *stdErr : QByteArray(), captured);
        *error = detail.isEmpty()
                     ? QCoreApplication::translate("rs4a", "adb 退出码 %1").arg(proc.exitCode())
                     : QCoreApplication::translate("rs4a", "adb 退出码 %1：%2").arg(proc.exitCode()).arg(detail);
        return false;
    }

    return true;
}

void AppIconWorker::run(quint64 roundId, const QString& serial)
{
    m_aborted.store(false);
    if (m_shutdown.load())
    {
        return;
    }

    QElapsedTimer timer;
    timer.start();

    m_cacheDir = serial.isEmpty() ? QString() : cacheRoot(serial);
    if (!m_cacheDir.isEmpty())
    {
        QDir().mkpath(m_cacheDir);
    }

    auto finishWith = [this, roundId, &timer](int fresh, const QString& reason) {
        if (!reason.isEmpty())
        {
            Q_EMIT failed(roundId, reason);
        }
        Q_EMIT finished(roundId, fresh, timer.elapsed());
    };

    readCache(roundId);
    if (m_aborted.load() || m_shutdown.load())
    {
        finishWith(0, QString());
        return;
    }

    if (serial.isEmpty())
    {
        finishWith(0, QCoreApplication::translate("rs4a", "没有可用的设备序列号"));
        return;
    }

    const QString jar = ScrcpyConnection::serverJarPath();
    if (!QFile::exists(jar))
    {
        finishWith(0, QCoreApplication::translate("rs4a", "找不到 scrcpy-server jar：%1")
                          .arg(QDir::toNativeSeparators(jar)));
        return;
    }

    QByteArray stdErr;
    QString error;

    // list 模式可能删除自身的 jar，因此每轮都需要重新推送。
    if (!runProcess({QStringLiteral("-s"), serial, QStringLiteral("push"), jar,
                     QString::fromLatin1(kDeviceIconServerPath)},
                    kPushTimeoutMs, nullptr, nullptr, &stdErr, &error))
    {
        finishWith(0, QCoreApplication::translate("rs4a", "推送 server 失败：%1").arg(error));
        return;
    }

    AppIconStream stream;
    int fresh = 0;

    const StreamListener onIcons = [this, roundId, &fresh](AppIconStream& source) {
        const QList<AppIconStream::Icon> batch = source.takeIcons();
        for (const AppIconStream::Icon& icon : batch)
        {
            if (m_aborted.load() || m_shutdown.load())
            {
                return;
            }

            QImage image;
            if (!image.loadFromData(icon.png))
            {
                continue; // 流解析器只验证 PNG 签名。
            }

            writeCache(icon.package, icon.png);
            ++fresh;
            Q_EMIT iconReady(roundId, icon.package, image);
        }
    };

    const QStringList exportArgs{
        QStringLiteral("-s"), serial, QStringLiteral("shell"),
        QStringLiteral("CLASSPATH=%1").arg(QString::fromLatin1(kDeviceIconServerPath)),
        QStringLiteral("app_process"), QStringLiteral("/"),
        QString::fromLatin1(ScrcpyProtocol::kServerMainClass),
        QString::fromLatin1(ScrcpyProtocol::kServerVersion),
        QStringLiteral("app_icons=true"),
        // 其他进程可能仍在使用此 jar。
        QStringLiteral("cleanup=false")};

    if (!runProcess(exportArgs, kExportTimeoutMs, &stream, onIcons, &stdErr, &error))
    {
        finishWith(fresh, QCoreApplication::translate("rs4a", "导出图标失败：%1").arg(error));
        return;
    }

    if (stream.declaredCount() < 0)
    {
        // 缺少 APP_ICONS_END 表示服务端未正常完成导出。
        finishWith(fresh, QCoreApplication::translate("rs4a", "服务端没有报告导出结果（可能中途退出）"));
        return;
    }

    finishWith(fresh, QString());
}

void AppIconWorker::readCache(quint64 roundId)
{
    if (m_cacheDir.isEmpty())
    {
        return;
    }

    QDir dir(m_cacheDir);
    if (!dir.exists())
    {
        return;
    }

    const QFileInfoList files =
        dir.entryInfoList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    for (const QFileInfo& info : files)
    {
        if (m_aborted.load() || m_shutdown.load())
        {
            return;
        }

        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly))
        {
            continue;
        }
        const QByteArray png = file.readAll();
        file.close();

        QImage image;
        if (!image.loadFromData(png))
        {
            QFile::remove(info.absoluteFilePath());
            continue;
        }

        // 包名可能包含多个点，不能使用 baseName()。
        Q_EMIT iconCached(roundId, info.completeBaseName(), image);
    }
}

bool AppIconWorker::writeCache(const QString& package, const QByteArray& png)
{
    if (m_cacheDir.isEmpty() || package.isEmpty())
    {
        return false;
    }

    const QString path = QDir(m_cacheDir).filePath(package + QStringLiteral(".png"));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    if (file.write(png) != png.size())
    {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString AppIconWorker::cacheRoot(const QString& serial)
{
    // TCP 设备序列号可能包含非法文件名字符。
    QString safe;
    safe.reserve(serial.size());
    for (const QChar ch : serial)
    {
        const bool keep = ch.isLetterOrNumber() || ch == QLatin1Char('.')
                          || ch == QLatin1Char('-') || ch == QLatin1Char('_');
        safe.append(keep ? ch : QLatin1Char('_'));
    }

    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty() || safe.isEmpty())
    {
        return {};
    }
    return QDir(base).filePath(QStringLiteral("appicons/%1").arg(safe));
}

AppIconLoader::AppIconLoader(QObject* parent)
    : QObject(parent)
{
    m_thread = new QThread(this);
    m_thread->setObjectName(QStringLiteral("appIcons"));

    m_worker = new AppIconWorker;
    m_worker->moveToThread(m_thread);

    // 丢弃已排队的旧轮次结果，避免刷新或切换设备后串图。
    connect(m_worker, &AppIconWorker::iconCached, this,
            [this](quint64 round, const QString& package, const QImage& image) {
                if (round == m_round)
                {
                    Q_EMIT iconCached(package, image);
                }
            });
    connect(m_worker, &AppIconWorker::iconReady, this,
            [this](quint64 round, const QString& package, const QImage& image) {
                if (round == m_round)
                {
                    Q_EMIT iconReady(package, image);
                }
            });
    connect(m_worker, &AppIconWorker::failed, this,
            [this](quint64 round, const QString& reason) {
                if (round == m_round)
                {
                    Q_EMIT failed(reason);
                }
            });
    connect(m_worker, &AppIconWorker::finished, this,
            [this](quint64 round, int fresh, qint64 elapsedMs) {
                if (round == m_round)
                {
                    Q_EMIT finished(fresh, elapsedMs);
                }
            });

    m_thread->start();
}

AppIconLoader::~AppIconLoader()
{
    stop();

    delete m_worker;
    m_worker = nullptr;
}

void AppIconLoader::reload(const QString& serial)
{
    if (!m_worker)
    {
        return;
    }

    ++m_round;
    m_worker->abort();
    QMetaObject::invokeMethod(m_worker, "run", Qt::QueuedConnection,
                              Q_ARG(quint64, m_round), Q_ARG(QString, serial));
}

void AppIconLoader::cancel()
{
    if (!m_worker)
    {
        return;
    }

    // abort 无法撤销已经入队的信号，递增轮次使它们失效。
    ++m_round;
    m_worker->abort();
}

void AppIconLoader::stop()
{
    if (!m_worker)
    {
        return;
    }

    m_worker->shutdown();
    if (m_thread)
    {
        m_thread->quit();
        if (!m_thread->wait(3000))
        {
            m_thread->terminate();
            m_thread->wait(1000);
        }
    }
}
