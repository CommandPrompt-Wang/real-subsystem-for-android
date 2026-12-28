// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QObject>
#include <QMap>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <functional>
#include "notificationdevicejob.h"
struct PhoneNotification {
    QString key, package, title, text, source;
    bool clickable=false;
    bool operator==(const PhoneNotification& o) const { return key==o.key && package==o.package && title==o.title && text==o.text && source==o.source && clickable==o.clickable; }
};
namespace NotificationSnapshot {
// False means no recognizable active-list section: never clear good state on a parse failure.
bool parse(const QString& dump, QMap<QString, PhoneNotification>* result);
}
class NotificationWatcher final : public QObject {
    Q_OBJECT
public:
    explicit NotificationWatcher(std::function<QString()> selectedDevice, QObject* parent=nullptr);
    ~NotificationWatcher() override;
    void setCompanionExecutor(NotificationDeviceJob::Companion companion){m_companion=std::move(companion);m_shellUnavailable=false;}
    using TargetReady=std::function<void(int,const QString&)>;
    using TargetResolver=std::function<void(const QString&,const QString&,const QString&,QObject*,TargetReady)>;
    void setTargetResolver(TargetResolver resolver){m_targetResolver=std::move(resolver);}
    void activate(const QString& tag,const QString& package);
signals:
    void synchronized(int count);
private:
    void refreshDevice();
    void stop();
    void requestSnapshot();
    void requestDump();
    void enrichSnapshot(QMap<QString,PhoneNotification> next);
    void acceptSnapshot(QMap<QString,PhoneNotification> next);
    void applySnapshot(const QMap<QString,PhoneNotification>& next);
    bool send(QJsonObject message);
    void report(const QString& error);
    std::function<QString()> m_selected;
    QString m_serial, m_adb, m_filter;
    QObject* m_deviceOwner=nullptr;
    NotificationDeviceJob::Companion m_companion;
    TargetResolver m_targetResolver;
    bool m_nativePending=false,m_shellUnavailable=false,m_clickPending=false,m_rootMode=false;
    QMap<QString,QString> m_labels;
    QProcess *m_events=nullptr, *m_query=nullptr, *m_helper=nullptr;
    QTimer m_poll, m_debounce, m_queryTimeout;
    QMap<QString, PhoneNotification> m_snapshot;
    QByteArray m_dump, m_eventBuffer;
    bool m_baseline=true, m_dirty=false;
    qint64 m_lastQuery=0, m_eventRetry=0;
    QString m_lastError;
};
