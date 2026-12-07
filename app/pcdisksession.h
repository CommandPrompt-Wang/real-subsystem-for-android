#pragma once

#include <QThread>
#include <QJsonObject>

class PcDiskSession final : public QThread
{
    Q_OBJECT
public:
    PcDiskSession(QString adb, QString serial, QJsonObject nodes, bool writable, QObject* parent);
    ~PcDiskSession() override;
    const QString serial;
    const QJsonObject nodes;
    const bool writable;
    QString failure() const { return m_failure; } // Read after finished().

signals:
    void mounted();

private:
    void run() override;
    const QString m_adb;
    QString m_failure;
};
