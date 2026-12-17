// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QMap>
class ScrcpyConnection;
class QTimer;

class AudioRouter : public QObject {
    Q_OBJECT
public:
    static AudioRouter* instance();
    void windowOpened(ScrcpyConnection* conn, const QString& package);
    void windowClosed(const QString& package, ScrcpyConnection* conn = nullptr);
    void reset();
    void refresh();
    int openWindows() const { return m_windows.size(); }
    QString statusText() const { return m_summary; }
    bool headsetActive() const { return m_headset; }
    bool routeKnown() const { return m_routeKnown; }
signals:
    void logMessage(const QString& line);
    void stateChanged();
private:
    explicit AudioRouter(QObject* parent = nullptr);
    void watch(ScrcpyConnection* conn);
    void apply();
    struct Window { QPointer<ScrcpyConnection> conn; QString package; };
    struct Stream {
        QJsonObject status;
        QByteArray config;
        QString source;
        bool failed = false;
    };
    QList<Window> m_windows;
    QMap<ScrcpyConnection*, Stream> m_streams;
    QTimer* m_poll;
    QString m_summary;
    bool m_headset = false, m_routeKnown = false, m_applying = false;
};
