// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MDNSDISCOVERY_H
#define MDNSDISCOVERY_H

#include <QList>
#include <QHash>
#include <QString>

/**
 * mDNS/DNS-SD 发现结果的纯逻辑部分。
 *
 * 平台无关：这里不碰网络、不碰 adb，只负责两件事：
 *   · 把 mDNS 实例名（`adb-<serial>-<随机6位>._adb-tls-connect._tcp.local`）
 *     收拾成给人看的序列号；
 *   · 把“连接服务”和“配对服务”按 IP 聚合成一行设备。
 *
 * 真正的浏览/解析在 MdnsBrowser（Windows 系统 DNS-SD）。拆开是为了让
 * 最容易出错的聚合规则能脱离网络和界面直接测。
 */
class MdnsDiscovery
{
public:
    /// Android 无线调试广播的两类服务。
    enum class Kind
    {
        Connect, ///< `_adb-tls-connect._tcp`：adb connect 用的 TLS 端口
        Pairing, ///< `_adb-tls-pairing._tcp`：配对弹窗开启期间才广播
    };

    /// 一条已经解析出地址的服务。
    struct Service
    {
        Kind kind{Kind::Connect};
        QString instanceName; ///< 完整实例名（含服务类型后缀，作为 resolve 的键）
        QString host;         ///< IPv4/IPv6，不带端口，IPv6 不带方括号
        int port{0};
        QString model; ///< TXT 里的 name=ro.product.model；可能为空
    };

    /// 聚合后的一行设备。
    struct Device
    {
        QString name; ///< 展示名：机型优先，回退实例名里的序列号
        QString host;
        int pairPort{-1};    ///< -1 = 没发现配对服务
        int connectPort{-1}; ///< -1 = 没发现连接服务
    };

    /// 从实例名里取出序列号部分；解析不出时回退原始实例名。
    ///
    ///   adb-ZY22BXK-Ab12Cd                          -> ZY22BXK
    ///   adb-R5-8N-x1                                -> R5-8N
    ///   adb-X                                       -> X
    ///   adb-ZY22BXK-Ab12Cd._adb-tls-connect._tcp... -> ZY22BXK
    static QString serialName(const QString& instanceName);
    static bool isAdbMdnsSerial(const QString& serial);
    static QString adbMdnsInstanceKey(const QString& serial);
    static QHash<QString, QString> adbConnectEndpoints(const QString& output);

    /// 按 host 聚合连接/配对服务。
    ///
    /// 名称优先级：连接 TXT model > 配对 TXT model > 连接序列号 > 配对序列号。
    /// 同一 host 出现多条连接服务时取第一条（顺序确定，便于测试）。
    /// 返回值按 name（忽略大小写）、再按 host 排序。
    static QList<Device> groupDevices(const QList<Service>& services);
};

#endif // MDNSDISCOVERY_H
