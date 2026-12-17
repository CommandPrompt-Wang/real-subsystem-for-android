// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "winrt.h"

#include <cstdio>

namespace winrt {

void HString::reset()
{
    if (m_value != nullptr) {
        WindowsDeleteString(m_value);
        m_value = nullptr;
    }
}

HRESULT HString::set(const std::wstring& value)
{
    reset();
    if (value.empty()) {
        return S_OK;
    }
    return WindowsCreateString(value.c_str(), static_cast<UINT32>(value.size()), &m_value);
}

HRESULT getActivationFactory(const wchar_t* className, REFIID iid, void** factory)
{
    *factory = nullptr;
    HString classId;
    const HRESULT hr = classId.set(className);
    if (FAILED(hr)) {
        return hr;
    }
    return RoGetActivationFactory(classId.get(), iid, factory);
}

std::string formatHresult(HRESULT hr)
{
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "0x%08lx",
                  static_cast<unsigned long>(static_cast<unsigned int>(hr)));
    return buffer;
}

std::wstring widen(const std::string& utf8)
{
    if (utf8.empty()) {
        return {};
    }
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring wide(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
    return wide;
}

std::wstring fileUri(const std::wstring& path)
{
    std::wstring uri = L"file:///";
    for (const wchar_t c : path) {
        uri.push_back(c == L'\\' ? L'/' : c);
    }
    return uri;
}

}  // namespace winrt
