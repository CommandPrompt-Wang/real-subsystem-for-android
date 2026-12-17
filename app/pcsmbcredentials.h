// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#pragma once

#include <QString>

namespace PcSmbCredentials {
struct Entry {
    QString username;
    QString password;
};

Entry load();
bool save(const Entry& entry);
}
