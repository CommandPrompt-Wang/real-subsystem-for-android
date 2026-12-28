// SPDX-License-Identifier: Apache-2.0
#include "notificationwatcher.h"
#include "appconfig.h"
#include "logbus.h"
#include "adb/processcleanup.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QStandardPaths>
NotificationWatcher::NotificationWatcher(std::function<QString()> selectedDevice,QObject* parent)
    :QObject(parent),m_selected(std::move(selectedDevice)) {
    m_debounce.setSingleShot(true); m_queryTimeout.setSingleShot(true);
    connect(&m_poll,&QTimer::timeout,this,&NotificationWatcher::refreshDevice);
    connect(&m_debounce,&QTimer::timeout,this,&NotificationWatcher::requestSnapshot);
    connect(&m_queryTimeout,&QTimer::timeout,this,[this]{if(m_query){report(tr("通知查询超时"));m_query->kill();}});
    m_poll.start(1000);
}
NotificationWatcher::~NotificationWatcher(){
    stop();
    if(m_helper){m_helper->disconnect(this);send({{"op","quit"}});m_helper->closeWriteChannel();ProcessCleanup::waitOrStop(*m_helper,500);}
}
void NotificationWatcher::report(const QString& error) {
    if(error==m_lastError)return;
    m_lastError=error;LogBus::instance()->append(tr("通知同步：")+error);
}
void NotificationWatcher::stop() {
    m_debounce.stop();m_queryTimeout.stop();
    delete m_deviceOwner;m_deviceOwner=nullptr;m_nativePending=false;m_shellUnavailable=false;m_clickPending=false;m_labels.clear();
    for(const auto& n:m_snapshot) send({{"op","hide"},{"group",n.package},{"tag",m_serial+"|"+n.key}});
    m_snapshot.clear();m_dump.clear();m_eventBuffer.clear();
    for(QProcess** slot:{&m_query,&m_events}) {
        if(*slot){(*slot)->disconnect(this);ProcessCleanup::stopAsync(*slot);*slot=nullptr;}
    }
    m_serial.clear();m_baseline=true;m_dirty=false;m_lastQuery=0;m_eventRetry=0;m_lastError.clear();
}
void NotificationWatcher::refreshDevice() {
    const QString serial=AppConfig::notificationSync?m_selected():QString();
    if(serial!=m_serial || m_adb!=AppConfig::adbPath){stop();m_serial=serial;m_adb=AppConfig::adbPath;}
    if(m_serial.isEmpty())return;
    if(!m_deviceOwner)m_deviceOwner=new QObject(this);
    if(m_rootMode!=AppConfig::notificationRoot){m_rootMode=AppConfig::notificationRoot;m_shellUnavailable=false;m_lastQuery=0;}
    if(m_filter!=AppConfig::notificationExcludedPackages){m_filter=AppConfig::notificationExcludedPackages;m_dirty=true;m_debounce.start(500);}
    if(!m_helper) {
        const QString exe=QCoreApplication::applicationDirPath()+"/notify/rs4a-notify.exe";
        if(!QFileInfo::exists(exe)){report(tr("缺少通知组件"));return;}
        m_helper=new QProcess(this);
        connect(m_helper,&QProcess::readyReadStandardOutput,this,[this]{
            while(m_helper->canReadLine()){
                const auto reply=QJsonDocument::fromJson(m_helper->readLine()).object();
                if(reply.value("event").toString()=="activated")activate(reply.value("tag").toString(),reply.value("group").toString());
                if(reply.contains("ok")&&!reply.value("ok").toBool())report(tr("Windows 通知展示失败"));
            }
        });
        connect(m_helper,&QProcess::finished,this,[this]{
            report(tr("Windows 通知组件已退出"));m_helper->deleteLater();m_helper=nullptr;
            m_snapshot.clear();m_baseline=true;
        });
        connect(m_helper,&QProcess::readyReadStandardError,this,[this]{m_helper->readAllStandardError();});
        m_helper->start(exe,{});
    }
    if(!m_events) {
        m_events=new QProcess(this);
        connect(m_events,&QProcess::readyReadStandardOutput,this,[this]{
            m_eventBuffer+=m_events->readAllStandardOutput();
            int end;
            while((end=m_eventBuffer.indexOf('\n'))>=0){
                const QByteArray line=m_eventBuffer.left(end);m_eventBuffer.remove(0,end+1);
                const bool ongoing=line.contains("notification_enqueue:") && (line.contains("ONGOING_EVENT")||line.contains("FOREGROUND_SERVICE"));
                if(!ongoing && (line.contains("notification_enqueue:")||line.contains("notification_canceled:")||line.contains("notification_cancel_all:"))){
                    m_dirty=true;if(!m_debounce.isActive())m_debounce.start(500);
                }
            }
            if(m_eventBuffer.size()>65536)m_eventBuffer.clear();
        });
        // Start at the newest record; history is handled by the initial snapshot.
        connect(m_events,&QProcess::readyReadStandardError,this,[this]{m_events->readAllStandardError();});
        m_eventRetry=QDateTime::currentMSecsSinceEpoch()+15000;
        m_events->start(m_adb,{"-s",m_serial,"logcat","-b","events","-T","1","-s","notification_enqueue:I","notification_canceled:I","notification_cancel_all:I"});
    }
    if(m_events->state()==QProcess::NotRunning && QDateTime::currentMSecsSinceEpoch()>=m_eventRetry){
        m_eventRetry=QDateTime::currentMSecsSinceEpoch()+15000;
        report(tr("通知事件流不可用，改用定时快照"));
        m_events->start(m_adb,{"-s",m_serial,"logcat","-b","events","-T","1","-s","notification_enqueue:I","notification_canceled:I","notification_cancel_all:I"});
    }
    const qint64 interval=m_events->state()==QProcess::Running?300000:15000;
    if(QDateTime::currentMSecsSinceEpoch()-m_lastQuery>=interval)requestSnapshot();
}
void NotificationWatcher::requestSnapshot() {
    if(m_serial.isEmpty()||!m_helper||m_helper->state()!=QProcess::Running)return;
    if(m_query||m_nativePending){m_dirty=true;return;}
    m_dirty=false;m_lastQuery=QDateTime::currentMSecsSinceEpoch();
    if(m_shellUnavailable&&!AppConfig::notificationRoot){requestDump();return;}
    m_nativePending=true;
    NotificationDeviceJob::start(m_adb,m_serial,AppConfig::notificationRoot,{{"op","snapshot"}},m_deviceOwner,
        [this](QJsonObject result){
            m_nativePending=false;
            if(!result.value("ok").toBool()){
                if(!AppConfig::notificationRoot)m_shellUnavailable=true;
                requestDump();return;
            }
            if(!result.value("notifications").isArray()){report(tr("通知对象响应无效"));return;}
            QMap<QString,PhoneNotification> next;
            for(const auto value:result.value("notifications").toArray()){
                const auto o=value.toObject();PhoneNotification n;
                n.key=o.value("key").toString();n.package=o.value("package").toString();
                n.title=o.value("title").toString();n.text=o.value("text").toString();
                n.source=o.value("source").toString(n.package);n.clickable=o.value("clickable").toBool();
                if(!n.key.isEmpty()&&!n.package.isEmpty())next.insert(n.key,n);
            }
            acceptSnapshot(next);
        },m_companion);
}
void NotificationWatcher::requestDump() {
    m_dump.clear();
    m_query=new QProcess(this);auto* query=m_query;
    connect(query,&QProcess::readyReadStandardError,this,[query]{query->readAllStandardError();});
    connect(query,&QProcess::readyReadStandardOutput,this,[this,query]{
        m_dump+=query->readAllStandardOutput();
        if(m_dump.size()>8*1024*1024){report(tr("通知快照过大"));query->kill();}
    });
    connect(query,&QProcess::finished,this,[this,query](int code,QProcess::ExitStatus status){
        m_queryTimeout.stop();m_dump+=query->readAllStandardOutput();
        QMap<QString,PhoneNotification> next;
        if(code==0&&status==QProcess::NormalExit&&NotificationSnapshot::parse(QString::fromUtf8(m_dump),&next)){
            enrichSnapshot(next);
        }else report(tr("无法读取通知快照（请检查设备连接及 shell 权限）"));
        m_query=nullptr;query->deleteLater();m_dump.clear();
        if(m_dirty)m_debounce.start(500);
    });
    connect(query,&QProcess::errorOccurred,this,[this,query](QProcess::ProcessError error){
        if(error==QProcess::FailedToStart){m_queryTimeout.stop();m_query=nullptr;query->deleteLater();report(tr("无法启动 ADB 通知查询"));}
    });
    query->start(m_adb,{"-s",m_serial,"shell","dumpsys notification --noredact"});m_queryTimeout.start(15000);
}
void NotificationWatcher::enrichSnapshot(QMap<QString,PhoneNotification> next) {
    QJsonArray packages;QStringList unique;
    for(const auto& n:next)if(!m_labels.contains(n.package)&&!unique.contains(n.package)){unique<<n.package;packages.append(n.package);}
    if(packages.isEmpty()){for(auto& n:next)n.source=m_labels.value(n.package,n.package);acceptSnapshot(next);return;}
    m_nativePending=true;
    NotificationDeviceJob::start(m_adb,m_serial,false,{{"op","labels"},{"packages",packages}},m_deviceOwner,
        [this,next](QJsonObject result)mutable{
            m_nativePending=false;
            const auto labels=result.value("labels").toObject();
            for(auto it=labels.begin();it!=labels.end();++it)m_labels[it.key()]=it.value().toString();
            for(auto& n:next)n.source=m_labels.value(n.package,n.package);
            acceptSnapshot(next);
        });
}
void NotificationWatcher::acceptSnapshot(QMap<QString,PhoneNotification> next) {
    const auto excluded=AppConfig::notificationExcludedPackages.split(',',Qt::SkipEmptyParts);
    for(auto it=next.begin();it!=next.end();)if(excluded.contains(it->package))it=next.erase(it);else ++it;
    applySnapshot(next);m_lastError.clear();
    if(m_dirty)m_debounce.start(500);
}
void NotificationWatcher::activate(const QString& tag,const QString& package) {
    const QString prefix=m_serial+"|";
    if(m_serial.isEmpty()||!tag.startsWith(prefix)||m_clickPending)return;
    const QString key=tag.mid(prefix.size());
    if(!m_snapshot.contains(key)||m_snapshot.value(key).package!=package){report(tr("通知已失效"));return;}
    if(!m_targetResolver){report(tr("通知投屏接口不可用"));return;}
    m_clickPending=true;
    QPointer<QObject> owner=m_deviceOwner;
    const QString serial=m_serial;
    const bool root=AppConfig::notificationRoot;
    NotificationDeviceJob::start(m_adb,serial,root,{{"op","prepareClick"},{"key",key}},m_deviceOwner,
        [this,owner,serial,root,key](QJsonObject prepared){
            if(!owner)return;
            if(!prepared.value("ok").toBool()){
                m_clickPending=false;
                report(prepared.value("kind").toString()=="permission"?tr("通知点击需要 Root 或辅助 APK"):tr("通知点击未完成：")+prepared.value("error").toString());return;
            }
            const QString target=prepared.value("package").toString();
            if(target.isEmpty()){m_clickPending=false;report(tr("通知目标应用不可用"));return;}
            m_targetResolver(serial,target,prepared.value("source").toString(target),owner,
                [this,owner,serial,root,key](int display,const QString& error){
                    if(!owner)return;
                    if(display<0){m_clickPending=false;report(tr("通知投屏未完成：")+error);return;}
                    NotificationDeviceJob::start(m_adb,serial,root,{{"op","click"},{"key",key},{"display",display}},owner,
                        [this](QJsonObject result){
                            m_clickPending=false;
                            if(result.value("ok").toBool()){
                                LogBus::instance()->append(tr("已在投屏中执行手机通知点击"));
                                if(result.contains("warning"))report(result.value("warning").toString());
                                m_dirty=true;m_debounce.start(500);
                            }else{
                                report(result.value("kind").toString()=="gone"?tr("通知已失效"):tr("通知点击未完成：")+result.value("error").toString());
                            }
                        },m_companion);
                });
        },m_companion);
}
bool NotificationWatcher::send(QJsonObject message) {
    if(!m_helper||m_helper->state()!=QProcess::Running)return false;
    return m_helper->write(QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n')>=0;
}
void NotificationWatcher::applySnapshot(const QMap<QString,PhoneNotification>& next) {
    for(auto it=m_snapshot.begin();it!=m_snapshot.end();++it)
        if(!next.contains(it.key()))send({{"op","hide"},{"group",it->package},{"tag",m_serial+"|"+it.key()}});
    for(auto it=next.begin();it!=next.end();++it){
        if(m_snapshot.contains(it.key())&&m_snapshot[it.key()]==it.value())continue;
        QString safe=m_serial;for(auto& ch:safe)if(!ch.isLetterOrNumber()&&ch!='.'&&ch!='-'&&ch!='_')ch='_';
        const QString icon=QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)+"/appicons/"+safe+"/"+it->package+".png";
        QJsonObject msg{{"op","show"},{"group",it->package},{"tag",m_serial+"|"+it.key()},
            {"title",it->title},{"body",it->text},{"source",it->source.isEmpty()?it->package:it->source},{"silent",m_baseline?"true":"false"}};
        if(QFileInfo::exists(icon))msg.insert("icon",icon);
        send(msg);
    }
    m_snapshot=next;m_baseline=false;emit synchronized(next.size());
}
