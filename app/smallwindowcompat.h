// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SMALLWINDOWCOMPAT_H
#define SMALLWINDOWCOMPAT_H

#include <QString>
#include <QVector>

/// 设备级“小窗适配模式”目标列表。
///
/// 条目按两种方式匹配当前设备：
///   · 设备 ID：Android ID（`settings get secure android_id`），本地保存；
///   · 型号：`制造商,品牌,机型,名称,设备`，空段视为任意值。
///
/// 默认数据库为 AppConfigLocation/small-window-compat.sqlite3。数据库/表首次建立时
/// 写入 WSA 的预设型号；用户删除后不会再次自动补回，只有重建数据库才会重新带上。
namespace SmallWindowCompat {

/// Android WindowConfiguration.WINDOWING_MODE_FREEFORM，用于命中设备的应用启动。
inline constexpr int kFreeformWindowingMode = 5;

enum class Kind
{
    DeviceId,
    Model
};

struct Target
{
    qint64 id{0};
    Kind kind{Kind::Model};
    QString value;
};

struct DeviceInfo
{
    QString androidId;
    QString manufacturer;
    QString brand;
    QString model;
    QString name;
    QString device;

    bool isEmpty() const
    {
        return androidId.trimmed().isEmpty() && manufacturer.trimmed().isEmpty()
               && brand.trimmed().isEmpty() && model.trimmed().isEmpty()
               && name.trimmed().isEmpty() && device.trimmed().isEmpty();
    }
};

QString databasePath();
QString defaultModelPattern();

/// 一次 adb shell 查询 Android ID 与 5 个 ro.product 字段的命令。
QString probeCommand();
DeviceInfo parseProbe(const QString& output);

/// 型号条目的界面提示/示例用的规范化形式。字段顺序：制造商,品牌,机型,名称,设备。
QString modelPatternFor(const DeviceInfo& info);

/// 校验并规范化待保存的值。失败时返回 false，并在 error 中给出可展示原因。
bool normalizeValue(Kind kind, const QString& raw, QString* normalized,
                    QString* error = nullptr);

QVector<Target> listTargets();
bool addTarget(Kind kind, const QString& value);
bool removeTarget(qint64 id);
bool saveTargets(const QVector<Target>& targets);

bool matches(const DeviceInfo& info, const QVector<Target>& targets);
/// 读取当前数据库并判断设备是否匹配。
bool matchesDevice(const DeviceInfo& info);

} // namespace SmallWindowCompat

#endif // SMALLWINDOWCOMPAT_H
