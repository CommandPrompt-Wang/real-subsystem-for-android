// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "pcsmbcredentials.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

namespace PcSmbCredentials {
#ifdef Q_OS_WIN
namespace {
constexpr wchar_t target[] = L"RS4A/ComputerStorageSMB";
}
#endif

Entry load()
{
#ifdef Q_OS_WIN
    PCREDENTIALW credential = nullptr;
    if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &credential)) return {};
    Entry entry{QString::fromWCharArray(credential->UserName),
                QString::fromUtf8(reinterpret_cast<const char*>(credential->CredentialBlob),
                                  credential->CredentialBlobSize)};
    CredFree(credential);
    return entry;
#else
    return {};
#endif
}

bool save(const Entry& entry)
{
#ifdef Q_OS_WIN
    QByteArray password = entry.password.toUtf8();
    if (password.isEmpty() || password.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) return false;
    CREDENTIALW credential{};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<wchar_t*>(target);
    credential.UserName = reinterpret_cast<wchar_t*>(const_cast<ushort*>(entry.username.utf16()));
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(password.data());
    credential.CredentialBlobSize = DWORD(password.size());
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    const bool saved = CredWriteW(&credential, 0);
    SecureZeroMemory(password.data(), size_t(password.size()));
    return saved;
#else
    Q_UNUSED(entry);
    return false;
#endif
}
}
