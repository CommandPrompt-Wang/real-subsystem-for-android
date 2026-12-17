// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef MDNSBROWSER_H
#define MDNSBROWSER_H

#include <QObject>

#include <memory>

#include "mdnsdiscovery.h"

class QString;

/**
 * 基于系统 DNS-SD 的 mDNS 浏览器。
 *
 * Windows 上走 `DnsServiceBrowse` / `DnsServiceResolve`（dnsapi.dll）：
 * 由系统 DNS Client 服务执行 mDNS，不经过 adb，也不依赖 Bonjour/Avahi 安装。
 * 同时浏览两类服务：
 *   · `_adb-tls-connect._tcp`  —— adb connect 的 TLS 端口
 *   · `_adb-tls-pairing._tcp`  —— 配对弹窗开启期间的配对端口
 *
 * 生命周期：start() 后持续接收 found/lost，直到 stop()/析构。
 * 所有信号都在 GUI 线程发出；Win32 回调线程只负责复制数据并投递。
 */
class MdnsBrowser : public QObject
{
    Q_OBJECT

public:
    explicit MdnsBrowser(QObject* parent = nullptr);
    ~MdnsBrowser() override;

    /// 同步启动两个浏览。失败返回 false，error 可直接展示给用户。
    /// 重复调用 start() 在运行中时直接返回 true。
    bool start(QString* error = nullptr);

    /// 停止并取消所有在途 browse/resolve；不会再发 found/lost。
    void stop();

    bool isRunning() const;

signals:
    void serviceFound(const MdnsDiscovery::Service& service);
    void serviceLost(const MdnsDiscovery::Kind kind, const QString& instanceName);

    /// 运行期错误（DNS Client 不可用、浏览句柄异常等）。发出后浏览器已停止。
    void failed(const QString& message);

private:
    class Private;
    std::unique_ptr<Private> d;
};

#endif // MDNSBROWSER_H
