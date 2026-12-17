// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef THEMECONTROLLER_H
#define THEMECONTROLLER_H

#include <QObject>

#include "ElaTheme.h" // ElaThemeType::ThemeMode / eTheme

#include "appconfig.h" // AppConfig::AppearanceTheme

class QTimer;
class QAbstractNativeEventFilter;

/**
 * 外观的**唯一**入口：跟随系统 / 固定深色 / 固定浅色。
 *
 * ## 为什么需要它
 *
 * Ela 的 `ElaTheme` 不监听系统：它只在有人显式 `setThemeMode()` 时才变。所以 Windows
 * 切深浅色时，只有 DWM 自己画的窗口衬底会变（Mica），Ela 自绘的卡片、文字仍是白天的 ——
 * 就是"半暗半亮"。本类补上那根线：
 *
 *    系统事件 ──┐
 *    设置页三选一 ──┼─→ 解析出"有效模式" ─→ eTheme->setThemeMode() ─→ 整窗重绘 + 图标更新
 *    标题栏按钮 ──┘                                        （ElaAppBar 自己会换 Moon/Sun）
 *
 * ## 三种来源的语义（这是本类的核心规则）
 *
 * | 来源 | 语义 |
 * |------|------|
 * | 系统深浅色变化 | 仅当偏好是 **System** 时生效；固定色时忽略 |
 * | 设置页单选 | 直接设定偏好（System/Dark/Light），保存并立即应用 |
 * | 标题栏月亮/太阳 | ElaWindow 自己调了 `setThemeMode()` → 视为用户**显式选择**当前那一色，偏好固定为 Dark 或 Light（放弃自动跟随） |
 *
 * ## 守卫标志
 *
 * 我们自己调 `setThemeMode()` 时置 `m_applying`，`themeModeChanged` 里据此区分
 * "这是我在应用偏好" 和 "这是别人（标题栏）改的"，否则会自己把自己的偏好改成显式。
 */
class ThemeController : public QObject
{
    Q_OBJECT

public:
    static ThemeController* instance();

    /// 启动时调一次（`eApp->init()` 之后、创建主窗口之前）：
    /// 应用配置里的偏好，并接上系统与 ElaTheme 的信号。
    void initialize();

    /// 当前偏好（不是"当前有效色"）。设置页单选用它回显。
    static AppConfig::AppearanceTheme preference();

    /// 设置页三选一：保存偏好 + 立即应用 + 发 preferenceChanged。
    void setPreference(AppConfig::AppearanceTheme theme);

    /// 主题色（强调色）三选一。customColor 只在 accent == Custom 时使用（#RRGGBB），
    /// 传空表示沿用已保存的自定义色。
    void setAccentPreference(AppConfig::AppearanceAccent accent,
                             const QString& customColor = QString());

    /// 主窗口 show 之后补一次应用。
    ///
    /// 启动时窗口还不存在，DWM 的暗色属性下发不到真实窗口上；实测"系统暗 + 偏好浅"
    /// 会在启动时残留暗色衬底。show 之后再触发一次 themeModeChanged，ElaApplicationPrivate
    /// 就会对已存在的窗口重新下发属性。
    void reapplyAfterShow();

Q_SIGNALS:
    /// 偏好发生变化（设置页 → 标题栏按钮 → 设置页 的同步就靠它）。
    void preferenceChanged(AppConfig::AppearanceTheme theme);

    /// 主题色偏好发生变化（设置页回显用）。
    void accentPreferenceChanged(AppConfig::AppearanceAccent accent);

private:
    explicit ThemeController(QObject* parent = nullptr);

    /// 按当前偏好 + 系统色算出有效模式并应用。
    void applyEffective();

    /// 把主题色偏好写进 eTheme 的 Primary 色板（浅/深两套）。
    void applyAccentColors();

    /// 系统换色（WM_SETTINGCHANGE / WM_DWMCOLORIZATIONCOLORCHANGED）后的
    /// 去抖刷新：只有“跟随系统”才需要重读强调色。
    void scheduleAccentRefresh();

    /// 真正动 eTheme 的地方（唯一一处，带守卫）。
    void setEffectiveMode(ElaThemeType::ThemeMode mode);

    /// 偏好 → 有效模式。System 时读系统色，Unknown 按浅色。
    static ElaThemeType::ThemeMode resolveEffective();

    /// 是不是"我们正在应用偏好"。用来在 themeModeChanged 里区分来源。
    bool m_applying{false};
    bool m_initialized{false};

    /// “跟随系统”时的去抖定时器与 Windows 消息过滤器（只创建一次）。
    QTimer* m_accentRefreshTimer{nullptr};
#ifdef Q_OS_WIN
    QAbstractNativeEventFilter* m_settingFilter{nullptr};
#endif
};

#endif // THEMECONTROLLER_H
