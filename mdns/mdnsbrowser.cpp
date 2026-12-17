// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "mdnsbrowser.h"
#include <QCoreApplication>

#include <QHash>
#include <QHostAddress>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QtEndian>

#include <functional>
#include <memory>
#include <utility>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windns.h>
#endif

#ifdef Q_OS_WIN

namespace {

/// Win32 回调线程 → GUI 线程的事件。只放普通 Qt 值类型，跨线程拷贝安全。
struct BrowserEvent
{
    enum class Type
    {
        PtrAdd,
        PtrRemove,
        Refresh,
        Resolved,
        ResolveFailed,
        BrowseError,
    };

    Type type{Type::PtrAdd};
    MdnsDiscovery::Kind kind{MdnsDiscovery::Kind::Connect};
    QString instance;
    MdnsDiscovery::Service service;
    QString message;
    quint64 generation{0};
};

/// DNS 回调与 GUI 之间的桥。本身住 GUI 线程，被 shared_ptr 保活。
struct Bridge : QObject
{
    QPointer<MdnsBrowser> owner;
    quint64 generation{0};
    std::function<void(const BrowserEvent&)> sink;

    void deliver(const BrowserEvent& event)
    {
        if (!owner || event.generation != generation || !sink)
        {
            return;
        }
        sink(event);
    }
};

constexpr wchar_t kConnectQuery[] = L"_adb-tls-connect._tcp.local";
constexpr wchar_t kPairingQuery[] = L"_adb-tls-pairing._tcp.local";

QString normalizeInstance(QString name)
{
    name = name.trimmed();
    while (name.endsWith(QLatin1Char('.')))
    {
        name.chop(1);
    }
    return name;
}

QString keyOf(MdnsDiscovery::Kind kind, const QString& instance)
{
    return QString::number(static_cast<int>(kind)) + QLatin1Char('|') + instance.toLower();
}

QString winErrorText(DWORD status)
{
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, status, 0, reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);

    QString text;
    if (length > 0 && buffer)
    {
        text = QString::fromWCharArray(buffer, static_cast<int>(length)).trimmed();
    }
    if (buffer)
    {
        LocalFree(buffer);
    }
    while (text.endsWith(QLatin1Char('.')))
    {
        text.chop(1);
    }
    if (text.isEmpty())
    {
        return QCoreApplication::translate("rs4a", "错误 %1").arg(status);
    }
    return QStringLiteral("%1（%2）").arg(text).arg(status);
}

/// 优先 IPv4；没有时用 IPv6。IPv6 的 zone 由 Windows 一起给出。
QString hostFromInstance(const DNS_SERVICE_INSTANCE* instance)
{
    if (!instance)
    {
        return {};
    }
    if (instance->ip4Address)
    {
        const quint32 networkOrder = *reinterpret_cast<const quint32*>(instance->ip4Address);
        return QHostAddress(qFromBigEndian<quint32>(networkOrder)).toString();
    }
    if (instance->ip6Address)
    {
        return QHostAddress(instance->ip6Address->IP6Byte).toString();
    }
    return {};
}

/// TXT 里的 name=ro.product.model。
QString txtModel(const DNS_SERVICE_INSTANCE* instance)
{
    if (!instance || !instance->keys || !instance->values)
    {
        return {};
    }
    for (DWORD i = 0; i < instance->dwPropertyCount; ++i)
    {
        if (!instance->keys[i])
        {
            continue;
        }
        if (QString::fromWCharArray(instance->keys[i])
                .compare(QStringLiteral("name"), Qt::CaseInsensitive)
            != 0)
        {
            continue;
        }
        if (!instance->values[i])
        {
            return {};
        }
        return QString::fromWCharArray(instance->values[i]).trimmed();
    }
    return {};
}

/// 一个在途 browse/resolve。地址作为 pQueryContext，保证回调能找回它的 shared_ptr。
struct Op
{
    enum class Type
    {
        Browse,
        Resolve,
    };

    Type type{Type::Browse};
    MdnsDiscovery::Kind kind{MdnsDiscovery::Kind::Connect};
    std::wstring queryName;
    std::wstring instance;
    quint64 generation{0};
    std::shared_ptr<Bridge> bridge;

    DNS_SERVICE_BROWSE_REQUEST browseRequest{};
    DNS_SERVICE_RESOLVE_REQUEST resolveRequest{};
    DNS_SERVICE_CANCEL cancel{};
};

QMutex g_registryMutex;
QHash<const void*, std::shared_ptr<Op>> g_registry;

void registerOp(const std::shared_ptr<Op>& op)
{
    QMutexLocker locker(&g_registryMutex);
    g_registry.insert(op.get(), op);
}

std::shared_ptr<Op> lookupOp(const void* context)
{
    QMutexLocker locker(&g_registryMutex);
    return g_registry.value(context);
}

void unregisterOp(const void* context)
{
    QMutexLocker locker(&g_registryMutex);
    g_registry.remove(context);
}

void postEvent(const std::shared_ptr<Bridge>& bridge, BrowserEvent event)
{
    QMetaObject::invokeMethod(
        bridge.get(),
        [bridge, event = std::move(event)]() { bridge->deliver(event); },
        Qt::QueuedConnection);
}

VOID WINAPI browseCallback(DWORD status, PVOID context, PDNS_RECORD records)
{
    const std::shared_ptr<Op> op = lookupOp(context);

    QVector<BrowserEvent> events;
    if (op && status == ERROR_SUCCESS)
    {
        for (PDNS_RECORD record = records; record != nullptr; record = record->pNext)
        {
            BrowserEvent event;
            event.kind = op->kind;
            event.generation = op->generation;

            if (record->wType == DNS_TYPE_PTR && record->Data.PTR.pNameHost)
            {
                event.type = record->dwTtl == 0 ? BrowserEvent::Type::PtrRemove
                                                : BrowserEvent::Type::PtrAdd;
                event.instance =
                    normalizeInstance(QString::fromWCharArray(record->Data.PTR.pNameHost));
                if (!event.instance.isEmpty())
                {
                    events.append(event);
                }
            }
            else if ((record->wType == DNS_TYPE_SRV || record->wType == DNS_TYPE_TEXT)
                     && record->pName && record->dwTtl > 0)
            {
                // Android 重开无线调试时实例名不变、SRV 端口会变；拿到附带的 SRV/TXT
                // 就让 GUI 线程重新 resolve 一次，别把旧端口一直挂在界面上。
                event.type = BrowserEvent::Type::Refresh;
                event.instance = normalizeInstance(QString::fromWCharArray(record->pName));
                if (!event.instance.isEmpty())
                {
                    events.append(event);
                }
            }
        }
    }
    else if (op && status != ERROR_CANCELLED)
    {
        BrowserEvent event;
        event.type = BrowserEvent::Type::BrowseError;
        event.message = QCoreApplication::translate("rs4a", "mDNS 浏览失败：%1").arg(winErrorText(status));
        event.generation = op->generation;
        events.append(event);
    }

    if (records)
    {
        DnsRecordListFree(records, DnsFreeRecordList);
    }

    if (!op)
    {
        return;
    }
    for (BrowserEvent& event : events)
    {
        postEvent(op->bridge, std::move(event));
    }
}

VOID WINAPI resolveCallback(DWORD status, PVOID context, PDNS_SERVICE_INSTANCE instance)
{
    const std::shared_ptr<Op> op = lookupOp(context);

    if (op && status != ERROR_CANCELLED)
    {
        BrowserEvent event;
        event.kind = op->kind;
        event.instance = QString::fromStdWString(op->instance);
        event.generation = op->generation;

        if (status == ERROR_SUCCESS && instance)
        {
            const QString host = hostFromInstance(instance);
            const int port = instance->wPort;
            if (host.isEmpty() || port <= 0)
            {
                event.type = BrowserEvent::Type::ResolveFailed;
                event.message = QCoreApplication::translate("rs4a", "没有可用的地址或端口");
            }
            else
            {
                event.type = BrowserEvent::Type::Resolved;
                event.service.kind = op->kind;
                event.service.instanceName = event.instance;
                event.service.host = host;
                event.service.port = port;
                event.service.model = txtModel(instance);
            }
        }
        else
        {
            event.type = BrowserEvent::Type::ResolveFailed;
            event.message = winErrorText(status);
        }
        postEvent(op->bridge, std::move(event));
    }

    if (instance)
    {
        DnsServiceFreeInstance(instance);
    }
}

} // namespace

class MdnsBrowser::Private
{
public:
    explicit Private(MdnsBrowser* browser)
        : q(browser)
    {
        bridge = std::make_shared<Bridge>();
        bridge->owner = q;
        bridge->sink = [this](const BrowserEvent& event) { handle(event); };
    }

    ~Private()
    {
        stop();
        bridge->owner = nullptr;
        bridge->sink = nullptr;
    }

    bool start(QString* error)
    {
        if (running)
        {
            return true;
        }

        ++generation;
        bridge->generation = generation;
        bridge->owner = q;
        bridge->sink = [this](const BrowserEvent& event) { handle(event); };

        if (!startBrowse(MdnsDiscovery::Kind::Connect, error)
            || !startBrowse(MdnsDiscovery::Kind::Pairing, error))
        {
            stop();
            return false;
        }

        running = true;
        return true;
    }

    void stop()
    {
        running = false;
        ++generation;

        for (const std::shared_ptr<Op>& op : browseOps)
        {
            unregisterOp(op.get());
            DnsServiceBrowseCancel(&op->cancel);
        }
        browseOps.clear();

        for (const PendingResolve& pending : pendingResolves)
        {
            unregisterOp(pending.op.get());
            DnsServiceResolveCancel(&pending.op->cancel);
        }
        pendingResolves.clear();

        known.clear();
        retried.clear();
        resolved.clear();
        bridge->owner = nullptr;
    }

    bool isRunning() const { return running; }

private:
    struct PendingResolve
    {
        std::shared_ptr<Op> op;
        MdnsDiscovery::Kind kind{MdnsDiscovery::Kind::Connect};
        QString instance;
    };

    bool startBrowse(MdnsDiscovery::Kind kind, QString* error)
    {
        auto op = std::make_shared<Op>();
        op->type = Op::Type::Browse;
        op->kind = kind;
        op->generation = generation;
        op->bridge = bridge;
        op->queryName =
            kind == MdnsDiscovery::Kind::Connect ? kConnectQuery : kPairingQuery;

        op->browseRequest.Version = DNS_QUERY_REQUEST_VERSION1;
        op->browseRequest.InterfaceIndex = 0;
        op->browseRequest.QueryName = op->queryName.c_str();
        op->browseRequest.pBrowseCallback = browseCallback;
        op->browseRequest.pQueryContext = op.get();

        registerOp(op);
        const DNS_STATUS status = DnsServiceBrowse(&op->browseRequest, &op->cancel);
        if (status != DNS_REQUEST_PENDING)
        {
            unregisterOp(op.get());
            if (error)
            {
                *error = QCoreApplication::translate("rs4a", "系统 mDNS 浏览启动失败：%1").arg(winErrorText(status));
            }
            return false;
        }

        browseOps.insert(op.get(), op);
        return true;
    }

    void startResolve(MdnsDiscovery::Kind kind, const QString& instance)
    {
        const QString key = keyOf(kind, instance);
        if (!known.contains(key) || pendingResolves.contains(key))
        {
            return;
        }

        auto op = std::make_shared<Op>();
        op->type = Op::Type::Resolve;
        op->kind = kind;
        op->generation = generation;
        op->bridge = bridge;
        op->instance = instance.toStdWString();
        op->queryName = op->instance;

        op->resolveRequest.Version = DNS_QUERY_REQUEST_VERSION1;
        op->resolveRequest.InterfaceIndex = 0;
        op->resolveRequest.QueryName = op->queryName.data();
        op->resolveRequest.pResolveCompletionCallback = resolveCallback;
        op->resolveRequest.pQueryContext = op.get();

        registerOp(op);
        const DNS_STATUS status = DnsServiceResolve(&op->resolveRequest, &op->cancel);
        if (status != DNS_REQUEST_PENDING)
        {
            unregisterOp(op.get());
            return;
        }

        PendingResolve pending;
        pending.op = op;
        pending.kind = kind;
        pending.instance = instance;
        pendingResolves.insert(key, pending);

        QTimer::singleShot(5000, q, [this, key]() { onResolveTimeout(key); });
    }

    void onResolveTimeout(const QString& key)
    {
        auto it = pendingResolves.find(key);
        if (it == pendingResolves.end())
        {
            return;
        }

        const PendingResolve pending = it.value();
        pendingResolves.erase(it);
        unregisterOp(pending.op.get());
        DnsServiceResolveCancel(&pending.op->cancel);

        if (!known.contains(key) || retried.contains(key))
        {
            return;
        }
        retried.insert(key);

        const MdnsDiscovery::Kind kind = pending.kind;
        const QString instance = pending.instance;
        QTimer::singleShot(1000, q, [this, kind, instance]() {
            if (known.contains(keyOf(kind, instance)))
            {
                startResolve(kind, instance);
            }
        });
    }

    void handle(const BrowserEvent& event)
    {
        if (event.generation != generation)
        {
            return;
        }

        switch (event.type)
        {
        case BrowserEvent::Type::PtrAdd:
        {
            const QString key = keyOf(event.kind, event.instance);
            if (known.contains(key))
            {
                return;
            }
            known.insert(key);
            retried.remove(key);
            startResolve(event.kind, event.instance);
            break;
        }
        case BrowserEvent::Type::PtrRemove:
        {
            const QString key = keyOf(event.kind, event.instance);
            known.remove(key);
            retried.remove(key);

            auto pending = pendingResolves.find(key);
            if (pending != pendingResolves.end())
            {
                unregisterOp(pending->op.get());
                DnsServiceResolveCancel(&pending->op->cancel);
                pendingResolves.erase(pending);
            }

            if (resolved.contains(key))
            {
                resolved.remove(key);
                Q_EMIT q->serviceLost(event.kind, event.instance);
            }
            break;
        }
        case BrowserEvent::Type::Refresh:
        {
            const QString key = keyOf(event.kind, event.instance);
            if (!known.contains(key) || pendingResolves.contains(key))
            {
                return;
            }
            retried.remove(key);
            startResolve(event.kind, event.instance);
            break;
        }
        case BrowserEvent::Type::Resolved:
        {
            const QString key = keyOf(event.kind, event.instance);
            auto pending = pendingResolves.find(key);
            if (pending != pendingResolves.end())
            {
                unregisterOp(pending->op.get());
                pendingResolves.erase(pending);
            }
            retried.remove(key);
            if (!known.contains(key))
            {
                return;
            }
            resolved.insert(key, event.service);
            Q_EMIT q->serviceFound(event.service);
            break;
        }
        case BrowserEvent::Type::ResolveFailed:
        {
            const QString key = keyOf(event.kind, event.instance);
            auto pending = pendingResolves.find(key);
            if (pending != pendingResolves.end())
            {
                unregisterOp(pending->op.get());
                pendingResolves.erase(pending);
            }
            if (!known.contains(key) || retried.contains(key))
            {
                return;
            }
            retried.insert(key);
            const MdnsDiscovery::Kind kind = event.kind;
            const QString instance = event.instance;
            QTimer::singleShot(1000, q, [this, kind, instance]() {
                if (known.contains(keyOf(kind, instance)))
                {
                    startResolve(kind, instance);
                }
            });
            break;
        }
        case BrowserEvent::Type::BrowseError:
            Q_EMIT q->failed(event.message);
            stop();
            break;
        }
    }

    MdnsBrowser* q{nullptr};
    std::shared_ptr<Bridge> bridge;

    quint64 generation{0};
    bool running{false};

    QHash<const void*, std::shared_ptr<Op>> browseOps;
    QHash<QString, PendingResolve> pendingResolves;
    QSet<QString> known;
    QSet<QString> retried;
    QHash<QString, MdnsDiscovery::Service> resolved;
};

#else

class MdnsBrowser::Private
{
public:
    explicit Private(MdnsBrowser*) {}

    bool start(QString* error)
    {
        if (error)
        {
            *error = QCoreApplication::translate("rs4a", 
                "当前平台尚未接入 mDNS 发现（Windows 10+ 使用系统 DNS-SD）");
        }
        return false;
    }
    void stop() {}
    bool isRunning() const { return false; }
};

#endif // Q_OS_WIN

MdnsBrowser::MdnsBrowser(QObject* parent)
    : QObject(parent)
    , d(std::make_unique<Private>(this))
{
}

MdnsBrowser::~MdnsBrowser() = default;

bool MdnsBrowser::start(QString* error)
{
    return d->start(error);
}

void MdnsBrowser::stop()
{
    d->stop();
}

bool MdnsBrowser::isRunning() const
{
    return d->isRunning();
}
