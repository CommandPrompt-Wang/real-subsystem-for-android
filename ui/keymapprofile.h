// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef KEYMAPPROFILE_H
#define KEYMAPPROFILE_H

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

/// 编辑器的单位元数据：位置/半径仍以归一化值参与运行时绘制，
/// 这里额外保存用户选择的单位与原始数值（负数坐标表示从右/下边缘计算）。
struct KeymapMetric
{
    enum class Unit
    {
        Percent,
        Pixel
    };

    Unit unit = Unit::Percent;
    double value = 0.0;
    bool explicitValue = false;
};

namespace KeymapKeys {
enum Modifier : unsigned
{
    ModCtrl = 1,
    ModAlt = 2,
    ModShift = 4,
    ModWin = 8
};

/// Qt 键盘码 → 与 WSA-Next 配置 JSON 一致的按键名；无法命名返回空串。
QString nameForQtKey(int key);
/// 统一按键/组合键写法（WSA 名称：Ctrl+Q、Shift+1、LButton、XButton1、WheelUp）。
QString canonical(const QString& name);
/// 把当前按住的修饰键和主键组合成规范写法。
QString withModifiers(const QString& keyName, Qt::KeyboardModifiers modifiers);
unsigned modifierMask(Qt::KeyboardModifiers modifiers);
/// Qt 鼠标按键 → WSA 名称（LButton/RButton/MButton/XButton1/XButton2）。
QString mouseButtonName(Qt::MouseButton button);
/// 滚轮方向 → WheelUp/Down/Left/Right；无有效滚动时为空。
QString wheelName(int angleX, int angleY);
bool matches(const QString& bound, const QString& pressed);
}

/// 摇杆方向键的按下位置位于中心外这一比例的小圈上，避免从正中心起笔。
inline constexpr double kJoystickStartFraction = 0.12;

/// RSA 私有扩展：视角控件的鼠标滚轮行为。
enum class LookWheelMode
{
    None,
    LookUpDown,
    Zoom
};

/// RSA 扩展的组合手势元数据：底层仍是普通控件（WSA-Next 可直接读取），
/// 仅用该字段标明多个控件属于同一次组合手势。
struct KeymapGestureMeta
{
    /// 目前为 "pinch"（双指内/外滑动，由两个同 key 的 swipe 组成）。
    QString kind;
    /// 同一组合内所有控件共享的标识。
    QString group;
    /// 组合内的手指序号（双指为 0 / 1）。
    int finger = -1;

    bool isValid() const
    {
        return !kind.isEmpty() && !group.isEmpty() && finger >= 0;
    }
    bool sameGroup(const KeymapGestureMeta& other) const
    {
        return isValid() && other.isValid() && kind == other.kind && group == other.group;
    }
};

/// 单个映射控件。坐标与半径沿用 WSA-Next 的归一化约定：
/// x/y/toX/toY 为画面宽高的 0..1 比例，radius 为画面高度的比例。
struct KeymapControl
{
    enum class Type
    {
        Tap,
        Swipe,
        Joystick,
        Look
    };

    Type type = Type::Tap;
    double x = 0.5;
    double y = 0.5;
    double toX = 0.5;
    double toY = 0.5;
    /// 点按：0 = 按住期间保持按下，>0 = 按下后定时抬起；滑动：滑动持续时间。
    int duration = 0;
    double radius = 0.14;
    double sensitivity = 1.0;
    /// 视角控件：鼠标滚轮用于视角上/下或双指缩放；其余类型忽略。
    LookWheelMode lookWheelMode = LookWheelMode::None;
    /// RSA 私有“开火键”：鼠标未被捕获时不捕获该控件的触发键。
    bool fireKey = false;
    /// RSA 私有“解除鼠标锁定”：触发时进入解除锁定状态并释放光标，同时照常执行控件自身动作。
    bool unlockMouse = false;
    /// 叠加提示与该控件自身的透明度，0.01..1.0。
    double opacity = 1.0;
    bool showHint = true;
    KeymapMetric xMetric;
    KeymapMetric yMetric;
    KeymapMetric toXMetric;
    KeymapMetric toYMetric;
    KeymapMetric radiusMetric;
    QString key;
    QStringList keys;
    /// 组合手势元数据；普通控件为空。序列化为可选 rs4aGesture 字段。
    KeymapGestureMeta gesture;
    /// 未建模的 WSA 字段原样保留，保存时写回。
    QJsonObject extraFields;

    /// 画布拖动/缩放处理后，把归一化坐标写回显式单位元数据（保留负数的右/下基准）。
    void syncMetricsFromNormalized(double frameWidth, double frameHeight);
    static QString typeName(Type type);
    static bool typeFromName(const QString& name, Type* type);
    static QString displayName(Type type);
    QString keySummary() const;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, KeymapControl* out);
};

/// 窗口/目标与配置的绑定；启用状态属于窗口，不属于配置内容。
struct KeymapBinding
{
    QString target;
    QString profileKey;
    bool enabled = false;
};

/// 解除鼠标锁定的方式：按住期间释放光标，或按一下在锁定/释放之间切换。
enum class FreeCursorMode
{
    Hold,
    Toggle
};

/// 按键布局内容；名称与内容存于 SQLite，JSON 仅用于导入/导出。
struct KeymapProfile
{
    QString package;
    QString toggle = QStringLiteral("F12");
    /// 解除鼠标锁定：默认不绑定；可用键盘、鼠标按键或组合键。
    QString freeCursor;
    FreeCursorMode freeCursorMode = FreeCursorMode::Hold;
    /// RSA 私有扩展：鼠标视角锁定（捕获）期间禁用本机输入法。
    bool disableImeOnMouseLock = false;
    /// 运行时由窗口绑定解析出的生效状态，不写入配置内容；默认关闭。
    bool enabled = false;
    bool hints = true;
    QList<KeymapControl> controls;
    /// 暂不支持编辑的控件类型（skill/padLeft 等）及未知字段保留原样。
    QJsonArray preservedControls;
    QJsonObject extraFields;

    QJsonObject toJson() const;
    static KeymapProfile fromJson(const QJsonObject& obj);

    /// JSON 导入/导出首选目录；配置的权威存储是 SQLite。
    static QString directoryPath();
    static QString databasePath();
    static QStringList profileNames();
    static bool exists(const QString& profileKey);
    static bool remove(const QString& profileKey);
    static bool clearAll();

    static KeymapProfile load(const QString& profileKey);
    static KeymapProfile loadFromFile(const QString& path);
    bool saveToFile(const QString& path) const;
    bool save(const QString& profileKey) const;

    /// 桌面投屏目标的特殊名称（不是有效 Android 包名，不会与真实应用冲突）。
    static QString desktopTarget();
    /// 空目标或 DESKTOP（任意大小写）归一为桌面目标 DESKTOP。
    static QString normalizeTarget(const QString& targetKey);
    static KeymapBinding bindingForTarget(const QString& targetKey);
    /// 窗口/应用目标当前选用的配置名；没有显式绑定或配置已不存在时回退为目标名本身。
    static QString profileKeyForTarget(const QString& targetKey);
    /// 记录目标选用的配置（立即写入 SQLite）；保留该窗口原有的启用状态。
    static bool assignProfileToTarget(const QString& targetKey, const QString& profileKey);
    /// 立即启用/禁用某个窗口的映射，不修改配置内容；没有已保存配置时启用失败。
    static bool setTargetEnabled(const QString& targetKey, bool enabled);
    /// 按目标加载配置内容，并把该窗口的启用状态解析到 profile.enabled。
    static KeymapProfile loadForTarget(const QString& targetKey);
};

#endif // KEYMAPPROFILE_H
