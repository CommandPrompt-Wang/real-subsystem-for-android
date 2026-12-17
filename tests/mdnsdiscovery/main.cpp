// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  mDNS 服务聚合测试
//
//  这里钉住两条最容易出错的规则：
//    1. mDNS 实例名 -> 序列号（adb-<serial>-<随机>，序列号本身可含 '-'）；
//    2. 连接/配对两条服务按 IP 聚合成一行，名称优先级固定。
//
//  纯 Qt Core，不碰网络，不需要真机。
// =============================================================================
#include <QDebug>
#include <QString>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <algorithm>

#include "mdnsdiscovery.h"

namespace {

int g_failures = 0;
int g_checks = 0;

/// 同 tests/devicecaps：不让 Qt 把输出转投 OutputDebugString。
void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    const bool toErr = (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg);
    QTextStream ts(toErr ? stderr : stdout);
    ts.setEncoding(QStringConverter::Utf8);
    ts << msg << Qt::endl;
}

void check(bool ok, const char* what, int line)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  第 %d 行: %s", line, what);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

using Kind = MdnsDiscovery::Kind;

MdnsDiscovery::Service connectService(const QString& instance, const QString& host, int port,
                                      const QString& model = QString())
{
    MdnsDiscovery::Service service;
    service.kind = Kind::Connect;
    service.instanceName = instance;
    service.host = host;
    service.port = port;
    service.model = model;
    return service;
}

MdnsDiscovery::Service pairingService(const QString& instance, const QString& host, int port,
                                      const QString& model = QString())
{
    MdnsDiscovery::Service service;
    service.kind = Kind::Pairing;
    service.instanceName = instance;
    service.host = host;
    service.port = port;
    service.model = model;
    return service;
}

// -----------------------------------------------------------------------------
//  1) 实例名 -> 序列号
// -----------------------------------------------------------------------------
void testSerialName()
{
    qInfo("[1] 实例名 -> 序列号");

    CHECK(MdnsDiscovery::serialName(QStringLiteral("adb-ZY22BXK-Ab12Cd"))
          == QStringLiteral("ZY22BXK"));
    CHECK(MdnsDiscovery::serialName(QStringLiteral("adb-R5-8N-x1"))
          == QStringLiteral("R5-8N"));
    CHECK(MdnsDiscovery::serialName(QStringLiteral("adb-X")) == QStringLiteral("X"));
    CHECK(MdnsDiscovery::serialName(QStringLiteral("adb-")) == QStringLiteral("adb-"));
    CHECK(MdnsDiscovery::serialName(QStringLiteral("Pixel 7")) == QStringLiteral("Pixel 7"));

    CHECK(MdnsDiscovery::serialName(
              QStringLiteral("adb-ZY22BXK-Ab12Cd._adb-tls-connect._tcp.local."))
          == QStringLiteral("ZY22BXK"));
    CHECK(MdnsDiscovery::serialName(
              QStringLiteral("adb-ZY22BXK-Ab12Cd._adb-tls-pairing._tcp.local"))
          == QStringLiteral("ZY22BXK"));
    CHECK(MdnsDiscovery::serialName(
              QStringLiteral("adb-ZY22BXK-Ab12Cd._adb-tls-connect._tcp"))
          == QStringLiteral("ZY22BXK"));
}

// -----------------------------------------------------------------------------
//  2) 连接 + 配对聚合
// -----------------------------------------------------------------------------
void testGrouping()
{
    qInfo("[2] 连接 + 配对聚合");

    const QString host = QStringLiteral("192.0.2.20");
    QList<MdnsDiscovery::Service> services{
        connectService(QStringLiteral("adb-FAKE0002-XyZ"), host, 41234),
        pairingService(QStringLiteral("adb-FAKE0001-AbCdEf"), host, 37123),
    };
    const QList<MdnsDiscovery::Device> devices = MdnsDiscovery::groupDevices(services);
    CHECK(devices.size() == 1);
    if (!devices.isEmpty())
    {
        CHECK(devices.at(0).host == host);
        CHECK(devices.at(0).connectPort == 41234);
        CHECK(devices.at(0).pairPort == 37123);
        CHECK(devices.at(0).name == QStringLiteral("FAKE0002"));
    }

    // 输入顺序反过来，结果不能变。
    std::reverse(services.begin(), services.end());
    const QList<MdnsDiscovery::Device> reversed = MdnsDiscovery::groupDevices(services);
    CHECK(reversed.size() == 1);
    if (!reversed.isEmpty())
    {
        CHECK(reversed.at(0).connectPort == 41234);
        CHECK(reversed.at(0).pairPort == 37123);
        CHECK(reversed.at(0).name == QStringLiteral("FAKE0002"));
    }
}

// -----------------------------------------------------------------------------
//  3) 单边服务
// -----------------------------------------------------------------------------
void testMissingPorts()
{
    qInfo("[3] 只有连接 / 只有配对");

    const auto connectOnly = MdnsDiscovery::groupDevices(
        {connectService(QStringLiteral("adb-A-111111"), QStringLiteral("10.0.0.2"), 40000)});
    CHECK(connectOnly.size() == 1);
    CHECK(connectOnly.at(0).pairPort == -1);
    CHECK(connectOnly.at(0).connectPort == 40000);

    const auto pairingOnly = MdnsDiscovery::groupDevices(
        {pairingService(QStringLiteral("adb-B-222222"), QStringLiteral("10.0.0.3"), 41000)});
    CHECK(pairingOnly.size() == 1);
    CHECK(pairingOnly.at(0).pairPort == 41000);
    CHECK(pairingOnly.at(0).connectPort == -1);
}

// -----------------------------------------------------------------------------
//  4) 名称优先级
// -----------------------------------------------------------------------------
void testNamePriority()
{
    qInfo("[4] 名称优先级");

    const QString host = QStringLiteral("10.0.0.4");
    const QString connectInstance = QStringLiteral("adb-CONNECT-abcdef");
    const QString pairingInstance = QStringLiteral("adb-PAIRING-123456");

    // 连接 TXT model 最高。
    auto devices = MdnsDiscovery::groupDevices(
        {connectService(connectInstance, host, 1, QStringLiteral("Pixel 7")),
         pairingService(pairingInstance, host, 2, QStringLiteral("Phone X"))});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).name == QStringLiteral("Pixel 7"));

    // 连接没有 model、配对有 model：配对的 model 胜出。
    devices = MdnsDiscovery::groupDevices(
        {connectService(connectInstance, host, 1),
         pairingService(pairingInstance, host, 2, QStringLiteral("Phone X"))});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).name == QStringLiteral("Phone X"));

    // 两边都没有 model：连接序列号胜出。
    devices = MdnsDiscovery::groupDevices(
        {connectService(connectInstance, host, 1), pairingService(pairingInstance, host, 2)});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).name == QStringLiteral("CONNECT"));

    // 只有配对、没有 model：配对序列号兜底。
    devices = MdnsDiscovery::groupDevices({pairingService(pairingInstance, host, 2)});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).name == QStringLiteral("PAIRING"));
}

// -----------------------------------------------------------------------------
//  5) 同一 host 多条连接：端口取第一条
// -----------------------------------------------------------------------------
void testDuplicateConnect()
{
    qInfo("[5] 同一 host 多条连接");

    const QString host = QStringLiteral("10.0.0.5");
    const auto devices = MdnsDiscovery::groupDevices(
        {connectService(QStringLiteral("adb-A-111111"), host, 11111),
         connectService(QStringLiteral("adb-B-222222"), host, 22222)});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).connectPort == 11111);
}

// -----------------------------------------------------------------------------
//  6) 多设备排序 / 同名不同 host
// -----------------------------------------------------------------------------
void testSorting()
{
    qInfo("[6] 多设备排序");

    auto devices = MdnsDiscovery::groupDevices(
        {connectService(QStringLiteral("adb-Z-111111"), QStringLiteral("10.0.0.9"), 1,
                        QStringLiteral("Zeta")),
         connectService(QStringLiteral("adb-A-222222"), QStringLiteral("10.0.0.8"), 1,
                        QStringLiteral("alpha")),
         connectService(QStringLiteral("adb-M-333333"), QStringLiteral("10.0.0.7"), 1)});
    CHECK(devices.size() == 3);
    CHECK(devices.at(0).name == QStringLiteral("alpha"));
    CHECK(devices.at(1).name == QStringLiteral("M"));
    CHECK(devices.at(2).name == QStringLiteral("Zeta"));

    // 同名不同 host：两个都要保留，按 host 稳定排序。
    devices = MdnsDiscovery::groupDevices(
        {connectService(QStringLiteral("adb-Same-111111"), QStringLiteral("10.0.0.9"), 1),
         connectService(QStringLiteral("adb-Same-222222"), QStringLiteral("10.0.0.8"), 2)});
    CHECK(devices.size() == 2);
    CHECK(devices.at(0).host == QStringLiteral("10.0.0.8"));
    CHECK(devices.at(1).host == QStringLiteral("10.0.0.9"));

    // 空输入。
    CHECK(MdnsDiscovery::groupDevices({}).isEmpty());
}

// -----------------------------------------------------------------------------
//  7) IPv6 host 原样保留
// -----------------------------------------------------------------------------
void testIpv6Host()
{
    qInfo("[7] IPv6 host");

    const auto devices = MdnsDiscovery::groupDevices(
        {connectService(QStringLiteral("adb-A-111111"), QStringLiteral("fe80::1"), 12345),
         pairingService(QStringLiteral("adb-A-111111"), QStringLiteral("fe80::1"), 23456)});
    CHECK(devices.size() == 1);
    CHECK(devices.at(0).host == QStringLiteral("fe80::1"));
    CHECK(devices.at(0).pairPort == 23456);
    CHECK(devices.at(0).connectPort == 12345);
}

void testAdbConnectEndpoints()
{
    const QString alias = QStringLiteral("adb-FAKE0003-rXpTct._adb-tls-connect._tcp.local.");
    const QString key = MdnsDiscovery::adbMdnsInstanceKey(alias);
    const auto endpoints = MdnsDiscovery::adbConnectEndpoints(
        QStringLiteral("List of discovered mdns services\r\n"
                       "adb-FAKE0003-rXpTct\t_adb-tls-connect._tcp\t192.0.2.10:45391\r\n"
                       "adb-FAKE0003-other\t_adb-tls-pairing._tcp\t192.0.2.10:37357\r\n"
                       "adb-same-model-other\t_adb-tls-connect._tcp\t[fe80::1]:42000\r\n"));
    CHECK(MdnsDiscovery::isAdbMdnsSerial(alias));
    CHECK(!MdnsDiscovery::isAdbMdnsSerial(QStringLiteral("FAKE0003")));
    CHECK(endpoints.size() == 2);
    CHECK(endpoints.value(key) == QStringLiteral("192.0.2.10:45391"));
    CHECK(endpoints.value(QStringLiteral("adb-same-model-other")) == QStringLiteral("[fe80::1]:42000"));
    CHECK(MdnsDiscovery::adbConnectEndpoints(
        QStringLiteral("adb-A _adb-tls-connect._tcp 10.0.0.1:40000\n"
                       "adb-A _adb-tls-connect._tcp 10.0.0.2:40000\n"))
              .value(QStringLiteral("adb-a")).isEmpty());
}

} // namespace

int main()
{
    qInstallMessageHandler(messageHandler);

    qInfo("MdnsDiscovery 测试");

    testSerialName();
    testGrouping();
    testMissingPorts();
    testNamePriority();
    testDuplicateConnect();
    testSorting();
    testIpv6Host();
    testAdbConnectEndpoints();

    qInfo("检查 %d 项，失败 %d 项", g_checks, g_failures);
    std::printf("RESULT=%s\n", g_failures == 0 ? "OK" : "FAIL");
    return g_failures == 0 ? 0 : 1;
}
