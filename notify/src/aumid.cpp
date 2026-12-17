// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "aumid.h"

namespace {

constexpr wchar_t kAppUserModelIdRoot[] = L"Software\\Classes\\AppUserModelId\\";
constexpr wchar_t kAppUserModelIdRootKey[] = L"Software\\Classes\\AppUserModelId";
constexpr DWORD kKeyRead = 0x20019;  // KEY_READ

HRESULT setString(HKEY key, const wchar_t* name, const std::wstring& value)
{
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG result = RegSetValueExW(key, name, 0, REG_SZ,
                                       reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    return HRESULT_FROM_WIN32(result);
}

}  // namespace

HRESULT registerAppUserModelId(const std::wstring& appUserModelId, const std::wstring& displayName,
                               const std::wstring& iconUri)
{
    const std::wstring path = std::wstring(kAppUserModelIdRoot) + appUserModelId;
    HKEY key = nullptr;
    DWORD disposition = 0;
    const LONG opened = RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr,
                                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &key,
                                        &disposition);
    if (opened != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(opened);
    }
    HRESULT hr = setString(key, L"DisplayName", displayName);
    if (SUCCEEDED(hr) && !iconUri.empty()) {
        hr = setString(key, L"IconUri", iconUri);
    }
    RegCloseKey(key);
    return hr;
}

std::vector<std::wstring> listAppUserModelIds(const std::wstring& prefix)
{
    std::vector<std::wstring> ids;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppUserModelIdRootKey, 0, kKeyRead, &root) !=
        ERROR_SUCCESS) {
        return ids;
    }
    wchar_t name[256];
    for (DWORD index = 0;; ++index) {
        DWORD length = sizeof(name) / sizeof(name[0]);
        const LONG result =
            RegEnumKeyExW(root, index, name, &length, nullptr, nullptr, nullptr, nullptr);
        if (result == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (result != ERROR_SUCCESS) {
            continue;
        }
        const std::wstring id(name, length);
        if (id.rfind(prefix, 0) == 0) {
            ids.push_back(id);
        }
    }
    RegCloseKey(root);
    return ids;
}
