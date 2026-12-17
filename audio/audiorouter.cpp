// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "audiorouter.h"
#include <QCoreApplication>
#include "appconfig.h"
#include "audioplayer.h"
#include "audiorouting.h"
#include "sessionbus.h"
#include "scrcpy/scrcpyconnection.h"
#include <QAudioDevice>
#include <QMediaDevices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>

AudioRouter* AudioRouter::instance() { static AudioRouter router; return &router; }
AudioRouter::AudioRouter(QObject* parent) : QObject(parent), m_poll(new QTimer(this)) {
    m_poll->setInterval(2000);
    connect(m_poll, &QTimer::timeout, this, [this] {
        for (auto* conn : m_streams.keys()) if (conn->hasControlChannel()) conn->requestAudioStatus();
    });
    connect(AudioPlayer::instance(), &AudioPlayer::outputsChanged, this, &AudioRouter::refresh);
    connect(AudioPlayer::instance(), &AudioPlayer::outputFailed, this, &AudioRouter::refresh);
    connect(AudioPlayer::instance(), &AudioPlayer::outputStateChanged, this, &AudioRouter::refresh);
    connect(SessionBus::instance(), &SessionBus::connectionChanged, this, [this] {
        if (auto* conn = SessionBus::instance()->connection()) { watch(conn); m_poll->start(); }
        apply();
    });
}
void AudioRouter::watch(ScrcpyConnection* conn) {
    if (!conn || m_streams.contains(conn)) return;
    m_streams.insert(conn, {});
    connect(conn, &ScrcpyConnection::controlChannelChanged, this, [this, conn](bool ready) {
        if (!ready) {
            const auto source = m_streams.value(conn).source;
            if (!source.isEmpty()) AudioPlayer::instance()->discardSource(source);
            m_streams[conn] = {};
        }
        apply();
    });
    connect(conn, &ScrcpyConnection::audioStatusChanged, this, [this, conn](const QJsonObject& status) {
        m_streams[conn].status = status;
        apply();
    });
    connect(conn, &ScrcpyConnection::audioPcmArrived, this, [this, conn](const QByteArray& pcm) {
        const auto key = m_streams.value(conn).source;
        if (!key.isEmpty()) AudioPlayer::instance()->write(key, pcm);
    });
    const auto failed = [this, conn] { m_streams[conn].failed = true; apply(); };
    connect(conn, &ScrcpyConnection::audioStreamDisabled, this, failed);
    connect(conn, &ScrcpyConnection::audioUnavailable, this, failed);
    connect(conn, &QObject::destroyed, this, [this, conn] {
        m_streams.remove(conn);
        for (auto it = m_windows.begin(); it != m_windows.end();)
            if (!it->conn || it->conn == conn) it = m_windows.erase(it); else ++it;
        apply();
    });
}
void AudioRouter::windowOpened(ScrcpyConnection* conn, const QString& package) {
    m_windows.append({conn, package});
    watch(conn); watch(SessionBus::instance()->connection());
    m_poll->start(); apply();
}
void AudioRouter::windowClosed(const QString& package, ScrcpyConnection* conn) {
    for (auto it = m_windows.begin(); it != m_windows.end(); ++it)
        if (it->package == package && (!conn || it->conn == conn)) { m_windows.erase(it); break; }
    apply();
}
void AudioRouter::reset() {
    m_windows.clear(); apply(); m_poll->stop();
    for (auto* conn : m_streams.keys()) conn->disconnect(this);
    m_streams.clear();
    AudioPlayer::instance()->stop();
}
void AudioRouter::refresh() { apply(); }

void AudioRouter::apply() {
    if (m_applying) return;
    m_applying = true;
    ScrcpyConnection* primary = SessionBus::instance()->connection();
    if (!primary) for (const auto& w : m_windows) if (w.package.isEmpty()) primary = w.conn;
    if (primary) watch(primary);
    const auto primaryStatus = m_streams.value(primary).status;
    // 播放位置以设备端物理媒体输出为准：routeKnown 为假时保留上次已知结果，
    // 不能把"未知"当成"无耳机"而把主屏行切回另一条路由。
    m_routeKnown = primaryStatus.value("routeKnown").toBool();
    if (m_routeKnown) m_headset = primaryStatus.value("headset").toBool();
    struct Source { ScrcpyConnection* conn; QString package; QString key; int mask; };
    QList<Source> sources;
    QStringList packages;
    bool desktop = false;
    for (const auto& w : m_windows) {
        if (!w.conn) continue;
        if (w.package.isEmpty()) desktop = true;
        else if (!packages.contains(w.package)) packages.append(w.package);
    }
    if ((desktop || (AppConfig::forceMixAudio && !m_windows.isEmpty())) && primary) {
        int mask = AudioRouting::mainRoute(AppConfig::audioRoutes, m_headset);
        if (AppConfig::forceMixAudio && !packages.isEmpty()) mask |= AppConfig::audioRoutes[1];
        sources.append({primary, {}, "main", mask});
    }
    if (!AppConfig::forceMixAudio) {
        QSet<QString> used;
        for (const auto& w : m_windows) {
            if (!w.conn || w.package.isEmpty()) continue;
            const int uid = m_streams.value(w.conn).status.value("uid").toInt(-1);
            const QString key = uid > 0 ? QStringLiteral("uid:%1").arg(uid) : "app:" + w.package;
            if (used.contains(key)) continue;
            used.insert(key);
            sources.append({w.conn, w.package, key, AppConfig::audioRoutes[1]});
        }
    }
    const auto output = QMediaDevices::defaultAudioOutput();
    QMap<QByteArray, QSet<QString>> routes;
    for (const auto& source : sources)
        if ((source.mask & 2) && !output.isNull()) routes[output.id()].insert(source.key);
    // sndcpy supplies one legacy global stream, not per-UID sources.
    const bool legacy = primary && !primary->hasNativeAudio() && !m_windows.isEmpty();
    if (legacy) {
        routes.clear();
        int mask = desktop ? AudioRouting::mainRoute(AppConfig::audioRoutes, m_headset) : AppConfig::audioRoutes[1];
        if ((mask & 2) && !output.isNull()) routes[output.id()].insert("legacy");
    }
    AudioPlayer::instance()->configure(routes);
    QMap<ScrcpyConnection*, Source> chosen;
    for (const auto& s : sources) chosen.insert(s.conn, s);
    QStringList notices;
    int enabledCount = 0;
    for (auto it = m_streams.begin(); it != m_streams.end(); ++it) {
        auto* conn = it.key();
        if (!conn || !conn->hasControlChannel()) continue;
        const bool selected = chosen.contains(conn);
        const auto source = chosen.value(conn);
        // 输出重建期间 isOutputReady 会瞬时为假，不能据此把播放位置切回端机。
        const bool pcReady = selected && (source.mask & 2) && !output.isNull()
            && AudioPlayer::instance()->lastError().isEmpty();
        const bool capable = it->status.value("playback").toBool();
        const int uid = it->status.value("uid").toInt(-1);
        const bool keep = !selected || (source.mask & 1) || !pcReady;
        QStringList excluded = selected && source.package.isEmpty() && !AppConfig::forceMixAudio ? packages : QStringList();
        bool enabled = selected && pcReady && !it->failed && uid >= 0 && conn->hasNativeAudio();
        if (!capable && (!source.package.isEmpty() || !excluded.isEmpty() || keep)) enabled = false;
        QString package = selected ? source.package : QString();
        // First request queries UID/capability without taking the playback route.
        if (it->status.isEmpty()) { enabled = false; excluded.clear(); }
        if (!capable && !it->status.isEmpty()) {
            if (!package.isEmpty() && selected) notices << QCoreApplication::translate("rs4a", "部分虚拟屏音频无法按应用采集");
            package.clear(); excluded.clear();
        }
        const QString newSource = enabled ? source.key : QString();
        const float gain = AppConfig::syncSystemVolume ? float(it->status.value("volumeGain").toDouble(1.0)) : 1.f;
        if (it->source != newSource && !it->source.isEmpty()) AudioPlayer::instance()->discardSource(it->source);
        it->source = newSource;
        const QJsonObject config{{"include", package}, {"exclude", QJsonArray::fromStringList(excluded)},
                                 {"keep", keep}, {"enabled", enabled}};
        const auto serialized = QJsonDocument(config).toJson(QJsonDocument::Compact);
        if (it->config != serialized) {
            if (!it->source.isEmpty()) AudioPlayer::instance()->discardSource(it->source);
            conn->configureAudio(package, excluded, keep, enabled);
            it->config = serialized;
        }
        if (enabled) AudioPlayer::instance()->setSourceGain(source.key, gain);
        if (legacy && conn == primary) AudioPlayer::instance()->setSourceGain("legacy", gain);
        if (enabled && AppConfig::syncSystemVolume && !it->status.value("volumeKnown").toBool())
            notices << QCoreApplication::translate("rs4a", "未取得 Android 系统音量，当前按 100% 基准播放");
        if (enabled && AppConfig::syncSystemVolume && it->status.value("volumeEstimated").toBool())
            notices << QCoreApplication::translate("rs4a", "系统音量按索引估算");
        if (enabled) ++enabledCount;
        if (!it->status.value("error").toString().isEmpty()) notices << it->status.value("error").toString();
        if (it->failed && selected && pcReady) notices << QCoreApplication::translate("rs4a", "音频通道不可用，请重新建立投屏会话");
    }
    bool wanted = false;
    for (const auto& source : sources) wanted |= source.mask & 2;
    if (wanted && (output.isNull() || !AudioPlayer::instance()->lastError().isEmpty())) {
        const QString error = AudioPlayer::instance()->lastError();
        notices << (error.isEmpty() ? QCoreApplication::translate("rs4a", "本机输出不可用") : error);
    }
    if (legacy) notices << QCoreApplication::translate("rs4a", "旧版声音通道为全局复制，不能按窗口分离或关闭 Android 本地播放");
    if (AppConfig::forceMixAudio) notices << QCoreApplication::translate("rs4a", "调试：强制混合已启用，窗口音频未分离");
    notices.removeDuplicates();
    QString summary = QCoreApplication::translate("rs4a", "Android 当前输出：%1；%2 路采集。本机输出：%3。")
        .arg(!m_routeKnown ? QCoreApplication::translate("rs4a", "系统管理（状态未知）") : m_headset ? QCoreApplication::translate("rs4a", "耳机") : QCoreApplication::translate("rs4a", "系统默认"))
        .arg(enabledCount).arg(output.isNull() ? QCoreApplication::translate("rs4a", "不可用") : output.description());
    if (!notices.isEmpty()) summary += QLatin1Char('\n') + notices.join(QLatin1Char('\n'));
    if (summary != m_summary) { m_summary = summary; emit stateChanged(); }
    m_applying = false;
}
