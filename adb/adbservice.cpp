// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "adbservice.h"
#include <QCoreApplication>

#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <utility>

quint16 AdbService::localServerPort()
{
    const auto isLoopback = [](const QString& host) {
        return host.isEmpty() || host == "localhost" || host == "127.0.0.1";
    };
    const auto socket = qEnvironmentVariable("ADB_SERVER_SOCKET");
    if (!socket.isEmpty()) {
        if (!socket.startsWith("tcp:")) return 0;
        const auto parts = socket.mid(4).split(':');
        if (parts.size() > 2 || (parts.size() == 2 && !isLoopback(parts.first()))) return 0;
        return parts.last().toUShort();
    }
    if (!isLoopback(qEnvironmentVariable("ANDROID_ADB_SERVER_ADDRESS"))) return 0;
    const auto port = qEnvironmentVariable("ANDROID_ADB_SERVER_PORT");
    return port.isEmpty() ? 5037 : port.toUShort();
}

AdbService::AdbService(QStringList requests, Reply reply, Data data, Done done, QObject* parent)
    : QObject(parent), m_socket(new QTcpSocket(this)), m_timer(new QTimer(this)),
      m_requests(std::move(requests)), m_reply(reply), m_data(std::move(data)),
      m_done(std::move(done))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, [this] {
        finish(QCoreApplication::translate("rs4a", "ADB server 响应超时"));
    });
    connect(m_socket, &QTcpSocket::connected, this, [this] {
        m_connected = true;
        sendNext();
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &AdbService::receive);
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        if (error != QAbstractSocket::RemoteHostClosedError) finish(m_socket->errorString());
    });
    connect(m_socket, &QTcpSocket::disconnected, this, [this] {
        finish(QCoreApplication::translate("rs4a", "ADB server 连接已关闭"));
    });
    const quint16 port = localServerPort();
    QTimer::singleShot(0, this, [this, port] {
        m_timer->start(3000);
        m_socket->connectToHost(QHostAddress::LocalHost, port);
    });
}

void AdbService::sendNext()
{
    const QByteArray command = m_requests.takeFirst().toUtf8();
    if (command.isEmpty() || command.size() > 0xffff) {
        finish(QCoreApplication::translate("rs4a", "ADB 请求长度无效"));
        return;
    }
    // A forwarding mutation has both the service status and the operation status.
    m_statuses = m_requests.isEmpty() && m_reply != Reply::DeviceSnapshots ? 2 : 1;
    m_socket->write(QByteArray::number(command.size(), 16).rightJustified(4, '0') + command);
}

void AdbService::receive()
{
    m_buffer += m_socket->readAll();
    while (!m_finished && m_buffer.size() >= 4) {
        const QByteArray prefix = m_buffer.left(4);
        if (m_statuses && !m_failed) {
            if (prefix == "FAIL") {
                m_failed = true;
                m_buffer.remove(0, 4);
                continue;
            }
            if (prefix != "OKAY") {
                finish(QCoreApplication::translate("rs4a", "ADB server 返回无效状态"));
                return;
            }
            m_buffer.remove(0, 4);
            if (--m_statuses == 0 && !m_requests.isEmpty()) {
                sendNext();
            } else if (m_statuses == 0 && m_reply == Reply::Status) {
                finish();
            } else if (m_statuses == 0 && m_reply == Reply::DeviceSnapshots) {
                m_timer->stop();
            }
            continue;
        }

        if (!std::all_of(prefix.cbegin(), prefix.cend(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        })) {
            finish(QCoreApplication::translate("rs4a", "ADB server 返回无效长度"));
            return;
        }
        const int size = prefix.toInt(nullptr, 16);
        if (m_buffer.size() < size + 4) return;
        QByteArray payload = m_buffer.mid(4, size);
        m_buffer.remove(0, size + 4);
        if (m_failed) {
            const auto reason = QString::fromUtf8(payload);
            finish(reason.isEmpty() ? QCoreApplication::translate("rs4a", "ADB server 拒绝请求") : reason);
        } else {
            if (m_data) m_data(std::move(payload));
            if (m_reply != Reply::DeviceSnapshots) finish();
        }
    }
}

void AdbService::finish(QString error)
{
    if (m_finished) return;
    m_finished = true;
    m_timer->stop();
    m_socket->abort();
    if (m_done) m_done(std::move(error), m_connected);
    deleteLater();
}
