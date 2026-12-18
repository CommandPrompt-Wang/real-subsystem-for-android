// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "smallwindowcompat.h"

#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what)
{
    if (!condition)
    {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

void removeDatabase()
{
    const QString path = SmallWindowCompat::databasePath();
    QFile::remove(path);
    QFile::remove(path + QStringLiteral("-wal"));
    QFile::remove(path + QStringLiteral("-shm"));
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    removeDatabase();

    const SmallWindowCompat::DeviceInfo wsa{
        QStringLiteral("43780935de56aec6"),
        QStringLiteral("Microsoft Corporation"),
        QStringLiteral("Windows"),
        QStringLiteral("Subsystem for Android(TM)"),
        QStringLiteral("windows_x86_64"),
        QStringLiteral("windows_x86_64"),
    };

    // 数据库首次建立时带 WSA 预设型号。
    const QVector<SmallWindowCompat::Target> seeded = SmallWindowCompat::listTargets();
    check(seeded.size() == 1, "fresh database has one seeded target");
    check(seeded.size() == 1 && seeded.first().kind == SmallWindowCompat::Kind::Model,
          "seeded target is a model rule");
    check(seeded.size() == 1
              && seeded.first().value
                     == QStringLiteral("Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64,windows_x86_64"),
          "seeded target is the WSA preset model");
    check(SmallWindowCompat::matchesDevice(wsa), "WSA matches seeded model");
    check(SmallWindowCompat::modelPatternFor(wsa) == SmallWindowCompat::defaultModelPattern(),
          "current WSA pattern equals preset");
    check(SmallWindowCompat::defaultModelPattern()
              == QStringLiteral("Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64,windows_x86_64"),
          "default model pattern exact text");

    // 省略最后一个字段的 4 段型号同样合法。
    QString normalized;
    QString error;
    check(SmallWindowCompat::normalizeValue(
              SmallWindowCompat::Kind::Model,
              QStringLiteral("Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64"),
              &normalized, &error),
          "4-field model pattern is valid");
    check(normalized == QStringLiteral("Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64"),
          "4-field pattern keeps exact commas");
    check(SmallWindowCompat::matches(
              wsa, {SmallWindowCompat::Target{0, SmallWindowCompat::Kind::Model, normalized}}),
          "4-field model pattern matches WSA by empty trailing field");

    // 某段留空匹配任意值；全部留空非法；超过 5 段非法。
    check(SmallWindowCompat::matches(
              wsa, {SmallWindowCompat::Target{0, SmallWindowCompat::Kind::Model,
                                              QStringLiteral(",Windows,,windows_x86_64,")}}),
          "empty segments act as wildcards");
    check(!SmallWindowCompat::matches(
              wsa, {SmallWindowCompat::Target{0, SmallWindowCompat::Kind::Model,
                                              QStringLiteral("Other Manufacturer,Windows")}}),
          "wrong manufacturer does not match");
    check(!SmallWindowCompat::normalizeValue(SmallWindowCompat::Kind::Model,
                                             QStringLiteral(",,,, "), &normalized, &error),
          "all-empty segments are rejected");
    check(!SmallWindowCompat::normalizeValue(SmallWindowCompat::Kind::Model,
                                             QStringLiteral("a,b,c,d,e,f"), &normalized, &error),
          "more than five segments are rejected");
    check(SmallWindowCompat::normalizeValue(SmallWindowCompat::Kind::Model,
                                            QStringLiteral(" Microsoft Corporation , Windows "),
                                            &normalized, &error)
              && normalized == QStringLiteral("Microsoft Corporation,Windows"),
          "segments are trimmed and joined without spaces after commas");

    // 设备 ID 按 Android ID 匹配，不区分大小写。
    check(SmallWindowCompat::addTarget(SmallWindowCompat::Kind::DeviceId,
                                       QStringLiteral("43780935de56aec6")),
          "add device id target");
    check(SmallWindowCompat::matchesDevice(wsa), "device id matches");
    SmallWindowCompat::DeviceInfo upper = wsa;
    upper.androidId = QStringLiteral("43780935DE56AEC6");
    check(SmallWindowCompat::matchesDevice(upper), "device id match is case-insensitive");
    SmallWindowCompat::DeviceInfo other = wsa;
    other.androidId = QStringLiteral("0000000000000000");
    other.manufacturer = QStringLiteral("Other");
    other.brand = QStringLiteral("Other");
    other.model = QStringLiteral("Other");
    other.name = QStringLiteral("Other");
    other.device = QStringLiteral("Other");
    check(!SmallWindowCompat::matchesDevice(other), "different device does not match");

    // 删除用户条目后不自动补回；数据库文件重建时才重新带预设。
    check(SmallWindowCompat::saveTargets({}), "delete all targets");
    check(SmallWindowCompat::listTargets().isEmpty(), "empty list persists after save");
    check(SmallWindowCompat::listTargets().isEmpty(), "empty list does not reseed on reopen");
    removeDatabase();
    const QVector<SmallWindowCompat::Target> rebuilt = SmallWindowCompat::listTargets();
    check(rebuilt.size() == 1 && rebuilt.first().value == SmallWindowCompat::defaultModelPattern(),
          "rebuilt database seeds preset again");

    // 单条增删接口。
    check(SmallWindowCompat::addTarget(SmallWindowCompat::Kind::Model,
                                       QStringLiteral("a,b,c,d,e")),
          "add model target");
    check(SmallWindowCompat::listTargets().size() == 2, "list after add");
    const qint64 addedId = SmallWindowCompat::listTargets().last().id;
    check(SmallWindowCompat::removeTarget(addedId), "remove target");
    check(SmallWindowCompat::listTargets().size() == 1, "list after remove");

    // 设备信息探针解析。
    const QString probe = QStringLiteral(
        "ANDROID_ID=43780935de56aec6\n"
        "MANUFACTURER=Microsoft Corporation\n"
        "BRAND=Windows\n"
        "MODEL=Subsystem for Android(TM)\n"
        "NAME=windows_x86_64\n"
        "DEVICE=windows_x86_64\n");
    const SmallWindowCompat::DeviceInfo parsed = SmallWindowCompat::parseProbe(probe);
    check(parsed.androidId == wsa.androidId && parsed.manufacturer == wsa.manufacturer
              && parsed.brand == wsa.brand && parsed.model == wsa.model
              && parsed.name == wsa.name && parsed.device == wsa.device,
          "parseProbe decodes all six fields");
    check(SmallWindowCompat::parseProbe(QString()).isEmpty(), "empty probe yields empty info");

    removeDatabase();
    if (failures > 0)
    {
        std::printf("FAILURES=%d\n", failures);
        return 1;
    }
    std::printf("RESULT=OK\n");
    return 0;
}
