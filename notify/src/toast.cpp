// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "toast.h"

#include "aumid.h"

namespace {

// Windows SDK TypedEventHandler<ToastNotification*, IInspectable*> delegate ABI:
// IUnknown followed by Invoke (not IInspectable).
class ActivationHandler final : public IUnknown {
public:
    explicit ActivationHandler(std::function<void()> callback):m_callback(std::move(callback)){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        static const IID handler={0xab54de2d,0x97d9,0x5528,{0xb6,0xad,0x10,0x5a,0xfe,0x15,0x65,0x30}};
        static const IID agile={0x94ea2b94,0xe9cc,0x49e0,{0xc0,0xff,0xee,0x64,0xca,0x8f,0x5b,0x90}};
        if(IsEqualIID(iid,IID_IUnknown)||IsEqualIID(iid,handler)||IsEqualIID(iid,agile)){*out=static_cast<IUnknown*>(this);AddRef();return S_OK;}
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&m_refs);}
    ULONG STDMETHODCALLTYPE Release() override{ULONG refs=InterlockedDecrement(&m_refs);if(!refs)delete this;return refs;}
    virtual HRESULT STDMETHODCALLTYPE Invoke(winrt::IToastNotification*,winrt::IInspectableLike*) {
        try{m_callback();return S_OK;}catch(...){return E_FAIL;}
    }
private:
    LONG m_refs=1;std::function<void()> m_callback;
};


constexpr wchar_t kBaseDisplayName[] = L"Real Subsystem for Android";
// AUMID 上限 128 字符（实测/文档），超了 Windows 直接不认。
constexpr size_t kMaxAppUserModelIdLength = 128;
constexpr size_t kMaxDisplayNameLength = 64;
// Windows 对 Tag/Group 的长度上限：实测 Tag 超过 64 报 0x803E0116，Group 超过 64 报 0x803E0209。
constexpr size_t kMaxTagLength = 64;
constexpr size_t kMaxGroupLength = 64;

// XML 1.0 不允许 C0 控制符（保留 \t）和落单代理项。终端类应用的通知正文里会带
// ANSI 控制字符，留着会让 LoadXml 直接报 0x803E0116。
bool xmlAllowed(wchar_t c)
{
    if (c < 0x20) {
        return c == L'\t';
    }
    if (c >= 0xD800 && c <= 0xDFFF) {
        return false;
    }
    return c != 0xFFFE && c != 0xFFFF;
}

// 通知里会显示的文字一律转义：标题来自手机，内容里出现 < & " 很常见。
void appendEscaped(std::wstring* out, const std::wstring& text)
{
    for (const wchar_t c : text) {
        if (!xmlAllowed(c)) {
            continue;
        }
        switch (c) {
        case L'&':
            out->append(L"&amp;");
            break;
        case L'<':
            out->append(L"&lt;");
            break;
        case L'>':
            out->append(L"&gt;");
            break;
        case L'"':
            out->append(L"&quot;");
            break;
        case L'\'':
            out->append(L"&apos;");
            break;
        default:
            out->push_back(c);
            break;
        }
    }
}

std::wstring buildToastXml(const ToastRequest& request, const std::wstring& source)
{
    std::wstring xml = L"<toast><visual><binding template=\"ToastGeneric\">";
    if (!request.title.empty()) {
        xml.append(L"<text>");
        appendEscaped(&xml, winrt::widen(request.title));
        xml.append(L"</text>");
    }
    if (!request.body.empty()) {
        xml.append(L"<text>");
        appendEscaped(&xml, winrt::widen(request.body));
        xml.append(L"</text>");
    }
    // 来源兜底：万一某版系统没在头部显示 AUMID 的 DisplayName，这里还有一行小字。
    if (!source.empty()) {
        xml.append(L"<text placement=\"attribution\">");
        appendEscaped(&xml, source);
        xml.append(L"</text>");
    }
    if (!request.iconPath.empty()) {
        const std::wstring iconPath = winrt::widen(request.iconPath);
        if (GetFileAttributesW(iconPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            xml.append(L"<image placement=\"appLogoOverride\" hint-crop=\"circle\" src=\"");
            appendEscaped(&xml, winrt::fileUri(iconPath));
            xml.append(L"\"/>");
        }
    }
    xml.append(L"</binding></visual>");
    // silent="true" 静音；配合 IToastNotification2::put_SuppressPopup 才是“完全不打扰”。
    if (request.silent) {
        xml.append(L"<audio silent=\"true\"/>");
    }
    xml.append(L"</toast>");
    return xml;
}

std::string liveKey(const std::string& group, const std::string& tag)
{
    return group + '\n' + tag;
}

// 超长就换成稳定短哈希：同一条通知每次算出来都一样，"更新覆盖 / 撤回"照样对得上。
std::wstring shortenIfNeeded(const std::wstring& value, size_t limit)
{
    if (value.size() <= limit) {
        return value;
    }
    unsigned long long hash = 1469598103934665603ULL;  // FNV-1a 64
    for (const wchar_t c : value) {
        hash ^= static_cast<unsigned long long>(c);
        hash *= 1099511628211ULL;
    }
    wchar_t buffer[17] = {};
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%016llx", hash);
    return buffer;
}

std::wstring winrtTag(const std::string& utf8)
{
    return shortenIfNeeded(winrt::widen(utf8), kMaxTagLength);
}

std::wstring winrtGroup(const std::string& utf8)
{
    return shortenIfNeeded(winrt::widen(utf8), kMaxGroupLength);
}

}  // namespace

ToastNotifier::~ToastNotifier()
{
    clearAll();
    // 顺序要紧：所有 WinRT 对象必须先 Release，再 RoUninitialize。
    // 反过来（析构体里 Uninitialize、成员随后才 Release）就是访问违例 —— 实测会崩。
    m_live.clear();
    m_apps.clear();
    m_history.Reset();
    m_baseNotifier.Reset();
    m_xmlFactory.Reset();
    m_toastFactory.Reset();
    m_manager.Reset();
    if (m_roInitialized) {
        RoUninitialize();
    }
}

HRESULT ToastNotifier::initialize(const std::wstring& appUserModelIdPrefix)
{
    m_appUserModelIdPrefix = appUserModelIdPrefix;

    const HRESULT ro = RoInitialize(RO_INIT_MULTITHREADED);
    if (FAILED(ro) && ro != RPC_E_CHANGED_MODE) {
        return ro;
    }
    m_roInitialized = SUCCEEDED(ro);

    // 注册失败不致命：可能已经有别人注册过同名 AUMID。
    registerAppUserModelId(m_appUserModelIdPrefix, kBaseDisplayName, std::wstring());

    HRESULT hr = winrt::getActivationFactory(winrt::kClassToastManager,
                                             winrt::kIidToastManagerStatics,
                                             reinterpret_cast<void**>(m_manager.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    winrt::HString baseId;
    if (FAILED(hr = baseId.set(m_appUserModelIdPrefix))) {
        return hr;
    }
    hr = m_manager->CreateToastNotifierWithId(baseId.get(), m_baseNotifier.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }

    Microsoft::WRL::ComPtr<winrt::IToastNotificationManagerStatics2> statics2;
    hr = m_manager->QueryInterface(winrt::kIidToastManagerStatics2,
                                   reinterpret_cast<void**>(statics2.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    hr = statics2->get_History(m_history.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }

    // ToastNotification 是“可激活类”，工厂要从类名拿，不能从上面的 statics 上 QI。
    hr = winrt::getActivationFactory(winrt::kClassToastNotification,
                                     winrt::kIidToastNotificationFactory,
                                     reinterpret_cast<void**>(m_toastFactory.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    hr = winrt::getActivationFactory(winrt::kClassXmlDocument, winrt::kIidActivationFactory,
                                     reinterpret_cast<void**>(m_xmlFactory.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }

    // 上个进程没走正常退出（崩溃/被杀）时，通知中心会留下孤儿条目：
    // 每个手机应用一个 AUMID，所以按注册表里我们那一组 id 逐个清。
    clearHistoryForRegisteredApps();
    return S_OK;
}

HRESULT ToastNotifier::show(const ToastRequest& request)
{
    AppNotifier* app = nullptr;
    HRESULT hr = appNotifier(request.group, request.source, request.iconPath, &app);
    if (FAILED(hr)) {
        return hr;
    }

    Microsoft::WRL::ComPtr<winrt::IToastNotification> toast;
    hr = createToast(request, &toast);
    if (FAILED(hr)) {
        return hr;
    }

    const std::string key = liveKey(request.group, request.tag);
    m_live.erase(key);  // 旧对象随之作废：同 key 的条目已经被这次 Show 覆盖

    hr = app->notifier->Show(toast.Get());
    if (FAILED(hr)) {
        return hr;
    }
    m_live.emplace(key, toast);
    return S_OK;
}

HRESULT ToastNotifier::hide(const std::string& group, const std::string& tag)
{
    const std::string key = liveKey(group, tag);
    if (const auto it = m_live.find(key); it != m_live.end()) {
        if (const auto app = m_apps.find(group); app != m_apps.end()) {
            app->second.notifier->Hide(it->second.Get());
        }
        m_live.erase(it);
    }
    // 只 Hide 只是收起横幅，通知中心里的条目要靠 History 删。
    removeTagFromHistory(group, tag);
    return S_OK;
}

void ToastNotifier::clearGroup(const std::string& group)
{
    hideLive(group);
    removeGroupFromHistory(group);
}

void ToastNotifier::clearAll()
{
    hideLive(std::string());
    for (const auto& [group, app] : m_apps) {
        (void)group;
        if (m_history == nullptr) {
            break;
        }
        winrt::HString appId;
        if (SUCCEEDED(appId.set(app.appUserModelId))) {
            m_history->ClearWithId(appId.get());
        }
    }
}

HRESULT ToastNotifier::setting(INT32* value) const
{
    if (m_baseNotifier == nullptr) {
        return E_UNEXPECTED;
    }
    return m_baseNotifier->get_Setting(value);
}

std::wstring ToastNotifier::appUserModelIdFor(const std::string& group) const
{
    if (group.empty()) {
        return m_appUserModelIdPrefix;
    }
    return shortenIfNeeded(m_appUserModelIdPrefix + L"." + winrt::widen(group),
                           kMaxAppUserModelIdLength);
}

HRESULT ToastNotifier::appNotifier(const std::string& group, const std::string& source,
                                  const std::string& iconPath, AppNotifier** out)
{
    std::wstring displayName;
    if (!source.empty()) {
        displayName = winrt::widen(source);
    } else if (!group.empty()) {
        displayName = winrt::widen(group);
    } else {
        displayName = kBaseDisplayName;
    }
    displayName = shortenIfNeeded(displayName, kMaxDisplayNameLength);

    std::wstring iconUri;
    if (!iconPath.empty()) {
        const std::wstring path = winrt::widen(iconPath);
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            iconUri = winrt::fileUri(path);
        }
    }

    const auto existing = m_apps.find(group);
    if (existing != m_apps.end()) {
        AppNotifier& app = existing->second;
        // 名字/图标后来才拿到（比如 Qt 侧刚生成好 PNG）：补注册一次即可，通知器不用重建。
        if (app.displayName != displayName || app.iconUri != iconUri) {
            app.displayName = displayName;
            app.iconUri = iconUri;
            registerAppUserModelId(app.appUserModelId, displayName, iconUri);
        }
        *out = &app;
        return S_OK;
    }

    AppNotifier app;
    app.appUserModelId = appUserModelIdFor(group);
    app.displayName = displayName;
    app.iconUri = iconUri;
    registerAppUserModelId(app.appUserModelId, displayName, iconUri);

    winrt::HString appId;
    HRESULT hr = appId.set(app.appUserModelId);
    if (FAILED(hr)) {
        return hr;
    }
    hr = m_manager->CreateToastNotifierWithId(appId.get(), app.notifier.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    const auto inserted = m_apps.emplace(group, std::move(app));
    *out = &inserted.first->second;
    return S_OK;
}

HRESULT ToastNotifier::createToast(const ToastRequest& request,
                                   Microsoft::WRL::ComPtr<winrt::IToastNotification>* toast)
{
    const auto app = m_apps.find(request.group);
    const std::wstring source = app == m_apps.end() ? std::wstring() : app->second.displayName;

    Microsoft::WRL::ComPtr<winrt::IInspectableLike> document;
    HRESULT hr = createXmlDocument(buildToastXml(request, source), document.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    hr = m_toastFactory->CreateToastNotification(document.Get(), toast->GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }

    if (activated) {
        const auto callback=activated;
        const auto group=request.group, tag=request.tag;
        auto* handler=new ActivationHandler([callback,group,tag]{callback(group,tag);});
        EventRegistrationToken registration{};
        hr=(*toast)->add_Activated(reinterpret_cast<winrt::IInspectableLike*>(handler),&registration);
        handler->Release();
        if(FAILED(hr))return hr;
    }

    // Tag/Group 在 IToastNotification2 上（IToastNotification 本身没有）。
    Microsoft::WRL::ComPtr<winrt::IToastNotification2> toast2;
    hr = (*toast)->QueryInterface(winrt::kIidToastNotification2,
                                  reinterpret_cast<void**>(toast2.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    if (!request.tag.empty()) {
        winrt::HString tag;
        if (FAILED(hr = tag.set(winrtTag(request.tag)))) {
            return hr;
        }
        if (FAILED(hr = toast2->put_Tag(tag.get()))) {
            return hr;
        }
    }
    if (!request.group.empty()) {
        winrt::HString group;
        if (FAILED(hr = group.set(winrtGroup(request.group)))) {
            return hr;
        }
        if (FAILED(hr = toast2->put_Group(group.get()))) {
            return hr;
        }
    }
    // 静默推送：条目照进通知中心，但不弹横幅、不打断用户。
    if (request.silent && FAILED(hr = toast2->put_SuppressPopup(1))) {
        return hr;
    }
    return hr;
}

HRESULT ToastNotifier::createXmlDocument(const std::wstring& payload,
                                        winrt::IInspectableLike** document)
{
    *document = nullptr;
    Microsoft::WRL::ComPtr<winrt::IInspectableLike> instance;
    HRESULT hr = m_xmlFactory->ActivateInstance(instance.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    Microsoft::WRL::ComPtr<winrt::IXmlDocumentIO> io;
    hr = instance->QueryInterface(winrt::kIidXmlDocumentIO,
                                  reinterpret_cast<void**>(io.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    winrt::HString xml;
    if (FAILED(hr = xml.set(payload))) {
        return hr;
    }
    if (FAILED(hr = io->LoadXml(xml.get()))) {
        return hr;
    }
    *document = instance.Detach();
    return S_OK;
}

void ToastNotifier::removeTagFromHistory(const std::string& group, const std::string& tag)
{
    if (m_history == nullptr) {
        return;
    }
    winrt::HString tagString;
    winrt::HString groupString;
    winrt::HString appId;
    if (FAILED(tagString.set(winrtTag(tag))) || FAILED(groupString.set(winrtGroup(group))) ||
        FAILED(appId.set(appUserModelIdFor(group)))) {
        return;
    }
    m_history->RemoveGroupedTagWithId(tagString.get(), groupString.get(), appId.get());
}

void ToastNotifier::removeGroupFromHistory(const std::string& group)
{
    if (m_history == nullptr) {
        return;
    }
    winrt::HString groupString;
    winrt::HString appId;
    if (FAILED(groupString.set(winrtGroup(group))) ||
        FAILED(appId.set(appUserModelIdFor(group)))) {
        return;
    }
    m_history->RemoveGroupWithId(groupString.get(), appId.get());
}

void ToastNotifier::hideLive(const std::string& groupPrefix)
{
    const std::string prefix =
        groupPrefix.empty() ? std::string() : liveKey(groupPrefix, std::string());
    for (auto it = m_live.begin(); it != m_live.end();) {
        if (it->first.compare(0, prefix.size(), prefix) != 0) {
            ++it;
            continue;
        }
        const std::string group = it->first.substr(0, it->first.find('\n'));
        if (const auto app = m_apps.find(group); app != m_apps.end()) {
            app->second.notifier->Hide(it->second.Get());
        }
        it = m_live.erase(it);
    }
}

void ToastNotifier::clearHistoryForRegisteredApps()
{
    if (m_history == nullptr) {
        return;
    }
    for (const std::wstring& id : listAppUserModelIds(m_appUserModelIdPrefix)) {
        winrt::HString appId;
        if (SUCCEEDED(appId.set(id))) {
            m_history->ClearWithId(appId.get());
        }
    }
}
