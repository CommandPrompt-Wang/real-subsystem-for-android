#pragma once

#include <QThread>
#include <QJsonObject>

class PcDiskSession final : public QThread
{
    Q_OBJECT
public:
    PcDiskSession(QString adb, QString serial, QJsonObject nodes, bool writable, QObject* parent, bool reset = false);
    ~PcDiskSession() override;
    const QString serial;
    const QJsonObject nodes;
    const bool writable;
    const bool reset;
    QString failure() const { return m_failure; } // Read after finished().

signals:
    void mounted(const QString& uuid);

private:
    void run() override;
    const QString m_adb;
    QString m_failure;
};
