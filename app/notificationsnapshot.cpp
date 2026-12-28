// SPDX-License-Identifier: Apache-2.0
#include "notificationwatcher.h"
#include <QRegularExpression>
namespace NotificationSnapshot {
bool parse(const QString& dump, QMap<QString, PhoneNotification>* result) {
    QMap<QString,PhoneNotification> parsed;
    bool active=false, recognized=false;
    PhoneNotification current;
    quint32 flags=0;
    QString pending, pendingKind, bigText;
    const auto finish=[&] {
        if(!bigText.isEmpty())current.text=bigText;
        if (!current.key.isEmpty() && !current.package.isEmpty() && current.package!="android"
            && !(flags & (0x2u|0x40u|0x200u)) && (!current.title.isEmpty() || !current.text.isEmpty()))
            parsed.insert(current.key,current);
        current={}; flags=0;pending.clear();pendingKind.clear();bigText.clear();
    };
    const QRegularExpression pkg(R"(\bpkg=([^\s]+))");
    const QRegularExpression field(R"(^android\.(title|text|bigText)=(?:String|CharSequence|SpannableString|SpannedString) \((.*)\)$)");
    const auto assign=[&](const QString& kind,const QString& value){
        if(kind=="title")current.title=value;
        else if(kind=="bigText")bigText=value;
        else if(kind=="text")current.text=value;
    };
    const QRegularExpression startField(R"(^android\.(title|text|bigText)=(?:String|CharSequence|SpannableString|SpannedString) \((.*)$)");
    for (const QString& line:dump.split('\n')) {
        if (line.trimmed()=="Notification List:") {active=true;recognized=true;continue;}
        if (!active) continue;
        if(!pendingKind.isEmpty()){
            pending+='\n'+line;
            if(line.endsWith(')')){pending.chop(1);assign(pendingKind,pending);pending.clear();pendingKind.clear();}
            continue;
        }
        if (!line.trimmed().isEmpty() && !line.startsWith("    ")) {finish();active=false;continue;}
        const QString value=line.trimmed();
        if (value.startsWith("NotificationRecord(")) {
            finish(); current.package=pkg.match(value).captured(1); continue;
        }
        if (value.startsWith("key=")) current.key=value.mid(4);
        if (value.startsWith("flags=0x")) flags=value.mid(8).toUInt(nullptr,16);
        const auto match=field.match(value);
        if (match.hasMatch()) assign(match.captured(1),match.captured(2));
        else {
            const auto start=startField.match(value);
            if(start.hasMatch()){pendingKind=start.captured(1);pending=start.captured(2);}
        }
    }
    if (!pendingKind.isEmpty()) return false;
    finish();
    if (recognized) *result=parsed;
    return recognized;
}
}
