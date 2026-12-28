// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang
#pragma once
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QUuid>
#include <functional>
#include "adb/processcleanup.h"

// A request runs with the explicitly selected shell/root-shell identity. Only a
// definite pre-dispatch permission/unavailable result may fall through to APK.
class NotificationDeviceJob final : public QObject {
public:
    using Done=std::function<void(QJsonObject)>;
    using Companion=std::function<void(const QString&,const QJsonObject&,Done)>;
    static void start(QString adb,QString serial,bool root,QJsonObject request,QObject* owner,Done done,Companion companion={}) {
        auto* job=new NotificationDeviceJob(std::move(adb),std::move(serial),root,std::move(request),owner,std::move(done),std::move(companion));
        job->prepare();
    }
    ~NotificationDeviceJob() override {
        if(m_process->state()!=QProcess::NotRunning){m_process->disconnect(this);ProcessCleanup::stopAsync(m_process);}
        // The remote outer trap removes staging, and the root trap removes its
        // private copy. Also clean staging if the owner cancels during upload.
        auto* cleanup=new QProcess(QCoreApplication::instance());
        QObject::connect(cleanup,&QProcess::finished,cleanup,&QObject::deleteLater);
        QObject::connect(cleanup,&QProcess::errorOccurred,cleanup,[cleanup](QProcess::ProcessError e){if(e==QProcess::FailedToStart)cleanup->deleteLater();});
        cleanup->start(m_adb,{"-s",m_serial,"shell","rm -rf "+quote(m_stage)});
        QTimer::singleShot(2000,cleanup,[cleanup]{if(cleanup->state()!=QProcess::NotRunning)ProcessCleanup::stopAsync(cleanup);});
    }
private:
    static QString quote(QString s){return "'"+s.replace("'","'\\''")+"'";}
    static QJsonObject failure(QString kind,QString error){return {{"ok",false},{"kind",kind},{"error",error}};}
    NotificationDeviceJob(QString adb,QString serial,bool root,QJsonObject request,QObject* owner,Done done,Companion companion)
        :QObject(owner),m_adb(std::move(adb)),m_serial(std::move(serial)),m_root(root),m_request(std::move(request)),m_done(std::move(done)),m_companion(std::move(companion)) {
        const QString name="rs4a-notification-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_stage="/data/local/tmp/"+name;m_secure="/data/local/"+name;
        m_process=new QProcess(this);m_timer.setSingleShot(true);
        connect(&m_timer,&QTimer::timeout,this,[this]{finish(failure(m_running?"unknown":"unavailable","Notification operation timed out"));});
        connect(m_process,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e){if(e==QProcess::FailedToStart)finish(failure("unavailable","Cannot start ADB"));});
        connect(m_process,&QProcess::readyReadStandardOutput,this,[this]{m_output+=m_process->readAllStandardOutput();if(m_output.size()>8*1024*1024)finish(failure("unknown","Notification response too large"));});
        connect(m_process,&QProcess::readyReadStandardError,this,[this]{m_process->readAllStandardError();});
        connect(m_process,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status){
            if(m_finished)return;
            m_timer.stop();m_output+=m_process->readAllStandardOutput();
            if(code!=0||status!=QProcess::NormalExit){finish(failure(m_running?"unknown":"unavailable","Device notification helper failed"));return;}
            if(m_step==0){m_step=1;run({"push",m_payload,m_stage+"/payload.jar"});return;}
            if(m_step==1){
                if(m_root){m_step=2;run({"shell","su -c 'id -u'"});}
                else launch();
                return;
            }
            if(m_step==2){
                if(m_output.trimmed()!="0"){finish(failure("permission","Root was not granted"));return;}
                launch();return;
            }
            const auto doc=QJsonDocument::fromJson(m_output);
            if(!doc.isObject()||!doc.object().contains("ok")){finish(failure("unknown","Invalid notification helper reply"));return;}
            finish(doc.object());
        });
    }
    void prepare(){
        m_payload=QCoreApplication::applicationDirPath()+"/smb/rs4a-volume.jar";
        QFile f(m_payload);if(!f.open(QIODevice::ReadOnly)){finish(failure("unavailable","Notification payload missing"));return;}
        m_hash=QString::fromLatin1(QCryptographicHash::hash(f.readAll(),QCryptographicHash::Sha256).toHex());
        run({"shell","mkdir -m 700 "+quote(m_stage)});
    }
    void run(const QStringList& args){m_output.clear();m_timer.start(20000);m_process->start(m_adb,QStringList{"-s",m_serial}+args);}
    void launch(){
        m_step=3;m_running=true;
        const QString verify="echo "+quote(m_hash+"  payload.jar")+" | sha256sum -c - >/dev/null; ";
        QString command;
        if(m_root){
            const QString privileged="set -e; umask 077; mkdir "+quote(m_secure)+"; cd "+quote(m_secure)+"; trap "+quote("rc=$?; cd /; rm -rf "+quote(m_secure)+"; exit $rc")+" EXIT; cp "+quote(m_stage+"/payload.jar")+" payload.jar; "+verify+"chmod 400 payload.jar; CLASSPATH="+quote(m_secure+"/payload.jar")+" app_process /system/bin Rs4aNotifications";
            command="su -c "+quote(privileged);
        }else command="cd "+quote(m_stage)+"; "+verify+"CLASSPATH="+quote(m_stage+"/payload.jar")+" app_process /system/bin Rs4aNotifications";
        command="set -e; trap "+quote("rc=$?; rm -rf "+quote(m_stage)+"; exit $rc")+" EXIT; "+command;
        run({"shell","-T",command});m_process->write(QJsonDocument(m_request).toJson(QJsonDocument::Compact)+'\n');m_process->closeWriteChannel();
    }
    void finish(QJsonObject result){
        if(m_finished)return;m_finished=true;m_timer.stop();
        const QString kind=result.value("kind").toString();
        auto done=std::move(m_done);
        if(!result.value("ok").toBool()&&(kind=="permission"||kind=="unavailable")&&m_companion){
            QPointer<QObject> owner=parent();
            m_companion(m_serial,m_request,[owner,done=std::move(done)](QJsonObject r){if(owner)done(r);});
        }else done(result);
        deleteLater();
    }
    QString m_adb,m_serial,m_payload,m_hash,m_stage,m_secure;
    bool m_root=false,m_running=false,m_finished=false;
    int m_step=0;QByteArray m_output;
    QJsonObject m_request;Done m_done;Companion m_companion;
    QProcess* m_process=nullptr;QTimer m_timer;
};
