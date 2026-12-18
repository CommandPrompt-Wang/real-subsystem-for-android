// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "app/applauncher.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QFile>
#include <QTextStream>
#define CHECK(x) do { if (!(x)) { qCritical("Failed line %d", __LINE__); return 1; } } while (false)
int main(int argc, char** argv) {
 QCoreApplication app(argc,argv);
 if (app.arguments().contains("-s")) {
  const auto command=app.arguments().last();
  QFile calls(qEnvironmentVariable("RS4A_LAUNCH_CALLS")); if (!calls.open(QIODevice::Append)) return 3; calls.write(command.toUtf8()+"\n");
  QTextStream out(stdout);
  if (command=="su -c 'id -u'") out << (qEnvironmentVariable("RS4A_LAUNCH_CASE")=="no-root" ? "2000\n" : "0\n");
  else if (qEnvironmentVariable("RS4A_LAUNCH_CASE")=="unknown") { out << "transport failed\n"; return 1; }
  else if (command.startsWith("su -c")) out << "Starting: Intent\n";
  else out << "Security exception: Permission Denial: not exported\n";
  return 0;
 }
 QTemporaryDir dir;
 const auto path=dir.filePath("calls"); qputenv("RS4A_LAUNCH_CALLS",path.toUtf8());
 AppLaunch::Request request;
 request.adb=app.applicationFilePath(); request.serial="device"; request.display=7;
 request.package="test.app"; request.shortcutId="shortcut"; request.intent={"-n","test.app/.Private","--es","value","a'b; $(touch injected)"};
 CHECK(AppLaunch::command(request).contains("'com.genymobile.scrcpy.LaunchIntent' '7' '-1'"));
 CHECK(AppLaunch::command(request).contains("'a'\\''b; $(touch injected)'"));
 CHECK(!AppLaunch::command(request).contains("--windowingMode"));
 auto freeform = request; freeform.windowingMode = 5;
 CHECK(AppLaunch::command(freeform).contains("'--windowingMode' '5'"));
 CHECK(AppLaunch::command(freeform).contains("'-n' 'test.app/.Private'"));
 for(int mode=0;mode<7;++mode) {
  QFile::remove(path); qputenv("RS4A_LAUNCH_CASE",mode==3?"unknown":mode==6?"no-root":"denied");
  auto trial=request; trial.allowRoot=mode!=0; if(mode==2) trial.shortcutId.clear();
  QEventLoop loop; AppLaunch::Result result{}; bool finished=false;
  int apkCalls=0;
  AppLaunch::Job::CompanionExecutor companion;
  if(mode==4 || mode==5) companion=[&](const auto& forwarded, auto reply) {
   ++apkCalls; if(forwarded.shortcutId!=request.shortcutId) std::abort();
   reply({AppLaunch::Backend::Companion,mode==4?AppLaunch::Outcome::Started:AppLaunch::Outcome::Unavailable,"APK result"});
  };
  AppLaunch::Job::start(trial,&loop,[&](const auto& value){result=value;finished=true;loop.quit();},companion);
  QTimer::singleShot(5000,&loop,&QEventLoop::quit); loop.exec();
  CHECK(finished);
  QFile calls(path); CHECK(calls.open(QIODevice::ReadOnly)); const auto lines=calls.readAll().split('\n');
  if(mode==6) { CHECK(result.backend==AppLaunch::Backend::Root); CHECK(result.outcome==AppLaunch::Outcome::Unavailable); CHECK(lines.size()==3); }
  else if(mode==4) { CHECK(apkCalls==1); CHECK(result.backend==AppLaunch::Backend::Companion); CHECK(result.outcome==AppLaunch::Outcome::Started); CHECK(lines.size()==2); }
  else if(mode==1 || mode==5) { CHECK(result.backend==AppLaunch::Backend::Root); CHECK(result.outcome==AppLaunch::Outcome::Started); CHECK(lines.size()==4); }
  else { CHECK(result.backend==AppLaunch::Backend::Shell); CHECK(lines.size()==2); CHECK(result.outcome!=AppLaunch::Outcome::Started); }
 }
 return 0;
}
