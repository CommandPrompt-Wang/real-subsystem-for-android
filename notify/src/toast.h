// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  Windows Toast 的发送端
//
//  用 group + tag 而不是“每次都弹一条新的”：
//    * 同 (AUMID, group, tag) 再 Show 一次，Windows 用新内容替换通知中心里的那一条，
//      不会堆叠 —— 手机上同一个会话刷了几条，电脑上始终只有一条最新的；
//    * 手机上那条被划掉时，按 tag 去 History 里删，电脑上跟着消失；
//    * group 用包名，`clear` 能整组清掉。
//
//  每个手机应用一个 AUMID（`RealSubsystem4Android.<包名>`）：Action Center 按
//  AUMID 分组，头部显示 DisplayName（应用名）+ IconUri（应用图标），
//  这样一眼就能看出通知来自哪个 App，而不是全堆在一个“Real Subsystem for Android”下。
//  正文里再补一行 attribution 小字兜底。
// =============================================================================
#pragma once

#include <windows.h>
#include <wrl/client.h>

#include <map>
#include <functional>
#include <string>

#include "winrt.h"

// 字段都是协议里原样传进来的 UTF-8。
struct ToastRequest {
    std::string group;     // 手机包名
    std::string tag;       // 手机通知 key
    std::string title;
    std::string body;
    std::string source;    // 应用名：Action Center 头部 + attribution 小字；空则用包名
    std::string iconPath;  // 应用图标 PNG；存在时既做 AUMID IconUri，也做 appLogoOverride
    // 静默推送：只进通知中心，不弹横幅、不响铃。首次全量同步用它，免得一次刷屏。
    bool silent = false;
};

class ToastNotifier {
public:
    ToastNotifier() = default;
    ~ToastNotifier();
    ToastNotifier(const ToastNotifier&) = delete;
    ToastNotifier& operator=(const ToastNotifier&) = delete;

    // RoInitialize + 备好通知器/工厂，并清掉上次进程留下的残留通知。
    HRESULT initialize(const std::wstring& appUserModelIdPrefix);
    HRESULT show(const ToastRequest& request);
    std::function<void(const std::string&,const std::string&)> activated;
    HRESULT hide(const std::string& group, const std::string& tag);
    void clearGroup(const std::string& group);
    void clearAll();

    // 系统/用户把通知关掉时 Show 会静默失败 —— 让调用方能查出来。
    // 注意：每个手机应用现在是独立的 AUMID，Windows 设置里可以逐个关，
    // 这里报的是“总开关”（base AUMID）的状态。
    HRESULT setting(INT32* value) const;
    size_t liveCount() const { return m_live.size(); }

private:
    struct AppNotifier {
        Microsoft::WRL::ComPtr<winrt::IToastNotifier> notifier;
        std::wstring appUserModelId;
        std::wstring displayName;
        std::wstring iconUri;
    };

    HRESULT appNotifier(const std::string& group, const std::string& source,
                        const std::string& iconPath, AppNotifier** out);
    HRESULT createToast(const ToastRequest& request,
                        Microsoft::WRL::ComPtr<winrt::IToastNotification>* toast);
    HRESULT createXmlDocument(const std::wstring& payload, winrt::IInspectableLike** document);
    std::wstring appUserModelIdFor(const std::string& group) const;
    void removeTagFromHistory(const std::string& group, const std::string& tag);
    void removeGroupFromHistory(const std::string& group);
    void hideLive(const std::string& groupPrefix);
    void clearHistoryForRegisteredApps();

    bool m_roInitialized = false;
    std::wstring m_appUserModelIdPrefix;
    Microsoft::WRL::ComPtr<winrt::IToastNotificationManagerStatics> m_manager;
    Microsoft::WRL::ComPtr<winrt::IToastNotificationFactory> m_toastFactory;
    Microsoft::WRL::ComPtr<winrt::IActivationFactory> m_xmlFactory;
    Microsoft::WRL::ComPtr<winrt::IToastNotifier> m_baseNotifier;
    Microsoft::WRL::ComPtr<winrt::IToastNotificationHistory> m_history;
    std::map<std::string, AppNotifier> m_apps;  // key = 手机包名
    std::map<std::string, Microsoft::WRL::ComPtr<winrt::IToastNotification>> m_live;
};
