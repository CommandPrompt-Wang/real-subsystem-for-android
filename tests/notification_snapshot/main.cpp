// SPDX-License-Identifier: Apache-2.0
#include "notificationwatcher.h"
#include <QCoreApplication>
#include <cassert>
#include <iostream>
#include <QEventLoop>
#include <QTimer>
#include <QTextStream>
#include "appconfig.h"
#include "logbus.h"
int main(int argc,char** argv){
 QCoreApplication app(argc,argv);
 if(argc>3 && QString::fromLocal8Bit(argv[1])=="-s"){
  const QString serial=QString::fromLocal8Bit(argv[2]);
  const QStringList args=app.arguments();
  if(args.contains("su -c 'id -u'")){std::cout<<"0\n";return 0;}
  if(args.contains("-T")){
   const QString kind=serial=="fake-unknown"?"unknown":serial=="fake-gone"?"gone":"permission";
   std::cout<<"{\"ok\":false,\"kind\":\""<<kind.toStdString()<<"\",\"error\":\"test\"}\n";
  }
  return 0;
 }
 if(argc==3 && (QString::fromLocal8Bit(argv[1])=="--watch" || QString::fromLocal8Bit(argv[1])=="--watch-root")) {
  AppConfig::notificationRoot=QString::fromLocal8Bit(argv[1])=="--watch-root";
  AppConfig::notificationSync=true;AppConfig::adbPath="F:/AndroidStudio/platform-tools/adb.exe";
  app.setApplicationName("rs4a");
  QObject::connect(LogBus::instance(),&LogBus::appended,&app,[](const LogEntry& e){QTextStream(stderr)<<e.text<<Qt::endl;});
  NotificationWatcher watcher([&]{return QString::fromLocal8Bit(argv[2]);});
  QObject::connect(&watcher,&NotificationWatcher::synchronized,&app,[](int count){QTextStream(stdout)<<"SYNC "<<count<<Qt::endl;});
  QTimer::singleShot(25000,&app,&QCoreApplication::quit);
  return app.exec();
 }
 QMap<QString,PhoneNotification> result;
 const QString dump=R"(Current Notification Manager state:
  Notification List:
    NotificationRecord(pkg=example.chat id=1)
      flags=0x10
      key=0|example.chat|1|null|12345
      extras={
        android.title=String (Example)
        android.text=String (Hello (world))
      }
    NotificationRecord(pkg=example.service id=2)
      flags=0x42
      key=0|example.service|2|null|12346
      android.text=String (Ignore me)
  Enqueued Notification List:
    NotificationRecord(pkg=example.queued id=3)
      key=queued
      android.title=String (Not active)
)";
 if(!NotificationSnapshot::parse(dump,&result)||result.size()!=1)return 1;
 auto n=result.first();if(n.package!="example.chat"||n.title!="Example"||n.text!="Hello (world)")return 2;
 if(NotificationSnapshot::parse("Permission Denial: cannot dump",&result)||result.size()!=1)return 3;
 if(!NotificationSnapshot::parse("  Notification List:\n  Enqueued Notification List:\n",&result)||!result.isEmpty())return 4;
 const QString multiline=R"(  Notification List:
    NotificationRecord(pkg=example.chat)
      key=0|example.chat|99|null|111
      flags=0x0
        android.title=String (Title)
        android.bigText=String (Long line
第二行🙂
Last line)
        android.text=String (short)
)";
 if(!NotificationSnapshot::parse(multiline,&result)||result.size()!=1||result.first().text!="Long line\n第二行🙂\nLast line")return 5;
 if(NotificationSnapshot::parse("  Notification List:\n    NotificationRecord(pkg=example.chat)\n      android.text=String (unfinished",&result)||result.size()!=1)return 8;
 for(const QString& serial:{QString("fake-permission"),QString("fake-unknown"),QString("fake-gone")}){
  for(bool root:{false,true}){
   QEventLoop loop;QObject owner;bool finished=false;int apkCalls=0;QJsonObject final;
   NotificationDeviceJob::start(app.applicationFilePath(),serial,root,{{"op","click"},{"key","synthetic"}},&owner,
      [&](QJsonObject r){finished=true;final=r;loop.quit();},
      [&](const QString&,const QJsonObject&,NotificationDeviceJob::Done done){++apkCalls;done({{"ok",true}});});
   QTimer::singleShot(5000,&loop,&QEventLoop::quit);loop.exec();
   if(!finished || apkCalls!=(serial=="fake-permission"?1:0))return 6;
   if(serial=="fake-permission"&&!final.value("ok").toBool())return 7;
  }
 }
 return 0;
}
