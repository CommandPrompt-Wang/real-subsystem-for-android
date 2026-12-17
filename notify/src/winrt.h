// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  WinRT Toast 接口的最小声明
//
//  为什么手抄而不是 include 头文件：
//    * Windows SDK 自带 winrt/windows.ui.notifications.h，但它开头就
//      include SDK 自己的 um/windows.h，只有 MSVC 前端能编（mingw 直接
//      "No Target Architecture"）；
//    * llvm-mingw 只带了 WinRT 底座（roapi.h / winstring.h / inspectable.h），
//      没有按命名空间拆的那批接口头。
//
//  下面每个接口都按 SDK 头文件原样抄：
//    C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt\
//      windows.ui.notifications.h
//      windows.data.xml.dom.h
//  纯虚函数顺序 == vtable 顺序，前 6 个槽是 IInspectable 的。
//  改这里之前先回 SDK 头文件对一遍：槽位错一个就是访问违例，而且不会有编译错误。
// =============================================================================
#pragma once

#include <windows.h>

#include <eventtoken.h>
#include <inspectable.h>
#include <roapi.h>
#include <winstring.h>

#include <string>

namespace winrt {

// 所有 WinRT 接口共有的 6 个槽。
class IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) = 0;
    virtual ULONG STDMETHODCALLTYPE AddRef() = 0;
    virtual ULONG STDMETHODCALLTYPE Release() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIids(ULONG* count, IID** iids) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING* name) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTrustLevel(INT32* level) = 0;

protected:
    ~IInspectableLike() = default;
};

class IToastNotifier;
class IToastNotification;
class IToastNotificationHistory;

class IActivationFactory : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE ActivateInstance(IInspectableLike** instance) = 0;
};

class IToastNotificationManagerStatics : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE CreateToastNotifier(IToastNotifier** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateToastNotifierWithId(HSTRING applicationId,
                                                                IToastNotifier** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTemplateContent(INT32 type,
                                                         IInspectableLike** result) = 0;
};

class IToastNotificationManagerStatics2 : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE get_History(IToastNotificationHistory** value) = 0;
};

class IToastNotificationFactory : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE CreateToastNotification(IInspectableLike* content,
                                                              IToastNotification** value) = 0;
};

class IToastNotification : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE get_Content(IInspectableLike** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ExpirationTime(IInspectableLike* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ExpirationTime(IInspectableLike** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Dismissed(IInspectableLike* handler,
                                                    EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Dismissed(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Activated(IInspectableLike* handler,
                                                    EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Activated(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_Failed(IInspectableLike* handler,
                                                 EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_Failed(EventRegistrationToken token) = 0;
};

// Tag / Group 在这里，IToastNotification 本身没有这两个属性。
class IToastNotification2 : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE put_Tag(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Tag(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Group(HSTRING value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Group(HSTRING* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_SuppressPopup(unsigned char value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SuppressPopup(unsigned char* value) = 0;
};

class IToastNotifier : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE Show(IToastNotification* notification) = 0;
    virtual HRESULT STDMETHODCALLTYPE Hide(IToastNotification* notification) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Setting(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddToSchedule(IInspectableLike* scheduledToast) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveFromSchedule(IInspectableLike* scheduledToast) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetScheduledToastNotifications(
        IInspectableLike** result) = 0;
};

// 只 Hide 的话条目还留在通知中心，要真删得走 History。
class IToastNotificationHistory : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE RemoveGroup(HSTRING group) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroupWithId(HSTRING group, HSTRING applicationId) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroupedTagWithId(HSTRING tag, HSTRING group,
                                                             HSTRING applicationId) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveGroupedTag(HSTRING tag, HSTRING group) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(HSTRING tag) = 0;
    virtual HRESULT STDMETHODCALLTYPE Clear() = 0;
    virtual HRESULT STDMETHODCALLTYPE ClearWithId(HSTRING applicationId) = 0;
};

class IXmlDocumentIO : public IInspectableLike {
public:
    virtual HRESULT STDMETHODCALLTYPE LoadXml(HSTRING xml) = 0;
    virtual HRESULT STDMETHODCALLTYPE LoadXmlWithSettings(HSTRING xml,
                                                          IInspectableLike* loadSettings) = 0;
    virtual HRESULT STDMETHODCALLTYPE SaveToFileAsync(IInspectableLike* file,
                                                      IInspectableLike** asyncInfo) = 0;
};

// IID 同样取自 SDK 头文件，别手改。
inline const IID kIidActivationFactory{0x00000035, 0x0000, 0x0000,
                                       {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
inline const IID kIidToastManagerStatics{0x50ac103f, 0xd235, 0x4598,
                                         {0xbb, 0xef, 0x98, 0xfe, 0x4d, 0x1a, 0x3a, 0xd4}};
inline const IID kIidToastManagerStatics2{0x7ab93c52, 0x0e48, 0x4750,
                                          {0xba, 0x9d, 0x1a, 0x41, 0x13, 0x98, 0x18, 0x47}};
inline const IID kIidToastNotificationFactory{0x04124b20, 0x82c6, 0x4229,
                                              {0xb1, 0x09, 0xfd, 0x9e, 0xd4, 0x66, 0x2b, 0x53}};
inline const IID kIidToastNotification2{0x9dfb9fd1, 0x143a, 0x490e,
                                        {0x90, 0xbf, 0xb9, 0xfb, 0xa7, 0x13, 0x2d, 0xe7}};
inline const IID kIidToastNotifier{0x75927b93, 0x03f3, 0x41ec,
                                   {0x91, 0xd3, 0x6e, 0x5b, 0xac, 0x1b, 0x38, 0xe7}};
inline const IID kIidToastHistory{0x5caddc63, 0x01d3, 0x4c97,
                                  {0x98, 0x6f, 0x05, 0x33, 0x48, 0x3f, 0xee, 0x14}};
inline const IID kIidXmlDocumentIO{0x6cd0e74e, 0xee65, 0x4489,
                                   {0x9e, 0xbf, 0xca, 0x43, 0xe8, 0x7b, 0xa6, 0x37}};

inline constexpr wchar_t kClassToastManager[] =
    L"Windows.UI.Notifications.ToastNotificationManager";
inline constexpr wchar_t kClassToastNotification[] =
    L"Windows.UI.Notifications.ToastNotification";
inline constexpr wchar_t kClassXmlDocument[] = L"Windows.Data.Xml.Dom.XmlDocument";

// HSTRING 的 RAII 包装。空串保持 nullptr —— WinRT 接受 nullptr 当空串。
class HString {
public:
    HString() = default;
    ~HString() { reset(); }
    HString(const HString&) = delete;
    HString& operator=(const HString&) = delete;

    HRESULT set(const std::wstring& value);
    HSTRING get() const { return m_value; }
    void reset();

private:
    HSTRING m_value = nullptr;
};

// 取“可激活类”的激活工厂。注意工厂要从类名取，不能从某个现成对象上 QI。
HRESULT getActivationFactory(const wchar_t* className, REFIID iid, void** factory);

// 把 HRESULT 写成 "0x80004005" 这种形式，方便对日志。
std::string formatHresult(HRESULT hr);

// UTF-8（协议里传的）→ UTF-16（Win32/WinRT 要的）。
std::wstring widen(const std::string& utf8);

// 本地路径 → Toast 图片 / AUMID IconUri 认的 file:///C:/... 形式。
std::wstring fileUri(const std::wstring& path);

}  // namespace winrt
