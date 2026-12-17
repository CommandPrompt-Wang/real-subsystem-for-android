// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mdnsdiscovery.h"

#include <QMap>
#include <QRegularExpression>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>

namespace {

/// 同一后缀只去一次；顺序不能反 —— `._tcp` 必须在两个具体类型之后。
void dropSuffix(QString& value, const QString& suffix)
{
    if (value.endsWith(suffix, Qt::CaseInsensitive))
    {
        value.chop(suffix.size());
    }
}

QString withoutServiceSuffix(QString name)
{
    name = name.trimmed();
    while (name.endsWith(QLatin1Char('.')))
    {
        name.chop(1);
    }
    dropSuffix(name, QStringLiteral(".local"));
    dropSuffix(name, QStringLiteral("._adb-tls-connect._tcp"));
    dropSuffix(name, QStringLiteral("._adb-tls-pairing._tcp"));
    dropSuffix(name, QStringLiteral("._tcp"));
    return name;
}

QString serviceName(const MdnsDiscovery::Service& service)
{
    const QString model = service.model.trimmed();
    if (!model.isEmpty())
    {
        return model;
    }
    return MdnsDiscovery::serialName(service.instanceName);
}

struct Accumulator
{
    QString host;
    QString name;
    int nameScore{0};
    int pairPort{-1};
    int connectPort{-1};
    bool hasConnect{false};
};

void considerName(Accumulator& acc, const QString& candidate, int score)
{
    if (score <= acc.nameScore)
    {
        return;
    }
    const QString text = candidate.trimmed();
    if (text.isEmpty())
    {
        return;
    }
    acc.name = text;
    acc.nameScore = score;
}

} // namespace

QString MdnsDiscovery::serialName(const QString& instanceName)
{
    const QString original = instanceName;
    QString name = withoutServiceSuffix(instanceName);

    if (name.startsWith(QStringLiteral("adb-"), Qt::CaseInsensitive))
    {
        name = name.mid(4);
        // 末尾那一段是每次生成的随机串；序列号本身可以带 '-'（如 R5-8N）。
        const qsizetype dash = name.lastIndexOf(QLatin1Char('-'));
        if (dash > 0)
        {
            name = name.left(dash);
        }
    }

    name = name.trimmed();
    return name.isEmpty() ? original : name;
}

bool MdnsDiscovery::isAdbMdnsSerial(const QString& serial)
{
    QString name = serial;
    while (name.endsWith(QLatin1Char('.'))) {
        name.chop(1);
    }
    dropSuffix(name, QStringLiteral(".local"));
    return name.endsWith(QStringLiteral("._adb-tls-connect._tcp"), Qt::CaseInsensitive);
}

QString MdnsDiscovery::adbMdnsInstanceKey(const QString& serial)
{
    return withoutServiceSuffix(serial).toLower();
}

QHash<QString, QString> MdnsDiscovery::adbConnectEndpoints(const QString& output)
{
    static const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const QString type = QStringLiteral("_adb-tls-connect._tcp");
    QHash<QString, QString> endpoints;
    for (const QString& line : output.split(QLatin1Char('\n'))) {
        const auto fields = line.split(whitespace, Qt::SkipEmptyParts);
        if (fields.size() != 3 || fields[1].compare(type, Qt::CaseInsensitive) != 0) {
            continue;
        }
        const QString key = adbMdnsInstanceKey(fields[0]);
        if (endpoints.contains(key) && endpoints.value(key) != fields[2]) {
            // A name resolving to multiple endpoints cannot safely identify a duplicate.
            endpoints[key].clear();
        } else {
            endpoints.insert(key, fields[2]);
        }
    }
    return endpoints;
}

QList<MdnsDiscovery::Device> MdnsDiscovery::groupDevices(const QList<Service>& services)
{
    QMap<QString, Accumulator> byHost;

    // 连接服务先来：它决定展示名里最高优先级的两档（model / 序列号）。
    for (const Service& service : services)
    {
        if (service.kind != Kind::Connect)
        {
            continue;
        }
        const QString key = service.host.toLower();
        Accumulator& acc = byHost[key];
        acc.host = service.host;
        if (!acc.hasConnect)
        {
            acc.hasConnect = true;
            acc.connectPort = service.port > 0 ? service.port : -1;
        }
        considerName(acc, serviceName(service),
                     service.model.trimmed().isEmpty() ? 2 : 4);
    }

    // 配对服务只补缺：配对端口、以及没有连接服务时的名称。
    for (const Service& service : services)
    {
        if (service.kind != Kind::Pairing)
        {
            continue;
        }
        const QString key = service.host.toLower();
        Accumulator& acc = byHost[key];
        acc.host = service.host;
        if (acc.pairPort < 0 && service.port > 0)
        {
            acc.pairPort = service.port;
        }
        considerName(acc, serviceName(service),
                     service.model.trimmed().isEmpty() ? 1 : 3);
    }

    QList<Device> devices;
    devices.reserve(byHost.size());
    for (const Accumulator& acc : byHost)
    {
        Device device;
        device.name = acc.name.isEmpty() ? acc.host : acc.name;
        device.host = acc.host;
        device.pairPort = acc.pairPort;
        device.connectPort = acc.connectPort;
        devices.append(device);
    }

    std::sort(devices.begin(), devices.end(), [](const Device& left, const Device& right) {
        const int byName = left.name.compare(right.name, Qt::CaseInsensitive);
        if (byName != 0)
        {
            return byName < 0;
        }
        return left.host.compare(right.host, Qt::CaseInsensitive) < 0;
    });
    return devices;
}
