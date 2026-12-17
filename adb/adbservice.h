// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QObject>
#include <QStringList>
#include <functional>

class QTcpSocket;
class QTimer;

class AdbService final : public QObject
{
public:
    enum class Reply { Status, Payload, DeviceSnapshots };
    using Data = std::function<void(QByteArray)>;
    using Done = std::function<void(QString, bool)>;

    AdbService(QStringList requests, Reply reply, Data data, Done done, QObject* parent);
    static quint16 localServerPort();

private:
    void sendNext();
    void receive();
    void finish(QString error = {});

    QTcpSocket* m_socket;
    QTimer* m_timer;
    QStringList m_requests;
    Reply m_reply;
    Data m_data;
    Done m_done;
    QByteArray m_buffer;
    int m_statuses = 0;
    bool m_failed = false;
    bool m_connected = false;
    bool m_finished = false;
};
