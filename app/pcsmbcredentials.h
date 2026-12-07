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
