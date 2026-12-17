// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "themecontroller.h"

#include "logbus.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QStyleHints>
#include <QTimer>

#include <functional>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

/// 系统主题变化后，延后多少毫秒再"补一刀"。
///
/// 实测：`colorSchemeChanged` 到达时 DWM 还**没有**把 Mica 衬底按新系统色重画完；
/// 此刻立即 setThemeMode（哪怕值没变）会被它随后的重画盖掉，表现就是"内容不变、
/// 外壳还是跟着系统走"。等它画完再补一次，窗口外观才会最终以应用主题为准。
constexpr int kReapplyDelayMs = 350;

/// 收到系统换色广播后，等注册表写完再读强调色。
constexpr int kAccentRefreshDelayMs = 250;

#ifdef Q_OS_WIN
/// 监听系统换色广播，让“跟随系统”的强调色不用重启就跟着变。
///
/// WM_SETTINGCHANGE 的 lParam 是发生变化的设置区名；换强调色/深浅色都发
/// "ImmersiveColorSet"。DWM 换色还会单独发 WM_DWMCOLORIZATIONCOLORCHANGED。
class SettingChangeFilter final : public QAbstractNativeEventFilter
{
public:
    explicit SettingChangeFilter(std::function<void()> onColorsChanged)
        : m_onColorsChanged(std::move(onColorsChanged))
    {
    }

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr*) override
    {
        if (eventType != "windows_generic_MSG" || !message)
        {
            return false;
        }
        const auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_DWMCOLORIZATIONCOLORCHANGED)
        {
            m_onColorsChanged();
        }
        else if (msg->message == WM_SETTINGCHANGE && msg->lParam != 0)
        {
            const auto* area = reinterpret_cast<const wchar_t*>(msg->lParam);
            if (area && wcscmp(area, L"ImmersiveColorSet") == 0)
            {
                m_onColorsChanged();
            }
        }
        return false; // 不吞消息，Qt 自己的深浅色处理还要用
    }

private:
    std::function<void()> m_onColorsChanged;
};
#endif

/// 从 from 往 to 混 amount（0~1，amount 是 to 的占比）。
QColor mixColor(const QColor& from, const QColor& to, qreal amount)
{
    const auto blend = [amount](int a, int b) {
        return qRound(a * (1.0 - amount) + b * amount);
    };
    return QColor(blend(from.red(), to.red()), blend(from.green(), to.green()),
                  blend(from.blue(), to.blue()));
}

/// Windows 的强调色。DWM 的 AccentColor 是 0xAABBGGRR；取不到就退回系统高亮色。
QColor systemAccentColor()
{
#ifdef Q_OS_WIN
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor",
                     RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
    {
        const QColor color(int(value & 0xFF), int((value >> 8) & 0xFF),
                           int((value >> 16) & 0xFF));
        if (color.isValid())
        {
            return color;
        }
    }
    const DWORD highlight = GetSysColor(COLOR_HIGHLIGHT);
    return QColor(GetRValue(highlight), GetGValue(highlight), GetBValue(highlight));
#else
    return ElaThemeColor(ElaThemeType::Light, PrimaryNormal);
#endif
}

} // namespace

ThemeController* ThemeController::instance()
{
    // 同 SessionBus / LogBus：函数内 static + new，永不析构 —— 窗口销毁之后
    // 可能还有别的东西在发主题信号，控制器必须活得比它们久。
    static auto* controller = new ThemeController();
    return controller;
}

ThemeController::ThemeController(QObject* parent)
    : QObject(parent)
{
}

AppConfig::AppearanceTheme ThemeController::preference()
{
    return AppConfig::appearanceTheme;
}

void ThemeController::initialize()
{
    if (m_initialized)
    {
        return;
    }
    m_initialized = true;

#ifdef Q_OS_WIN
    // 只换强调色、不换深浅色时不会触发 colorSchemeChanged，只能靠系统广播。
    if (!m_settingFilter)
    {
        m_settingFilter = new SettingChangeFilter([this] { scheduleAccentRefresh(); });
        if (QCoreApplication* app = QCoreApplication::instance())
        {
            app->installNativeEventFilter(m_settingFilter);
        }
    }
#endif

    // 1) 系统深浅色变化。Qt 6.5+ 在 Windows 上会跟着"应用模式"发这个信号。
    if (QStyleHints* hints = QGuiApplication::styleHints())
    {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            if (AppConfig::appearanceTheme != AppConfig::AppearanceTheme::System)
            {
                // 固定色：内容不跟着系统变。
                LogBus::instance()->append(
                    QCoreApplication::translate("rs4a", "外观：固定为%1，内容不跟随系统")
                        .arg(eTheme->getThemeMode() == ElaThemeType::Dark
                                 ? QCoreApplication::translate("rs4a", "深色")
                                 : QCoreApplication::translate("rs4a", "浅色")));
            }

            // 内容：跟随系统时立即换；固定色时这里等于"原样再发一次"，无视觉变化。
            applyEffective();

            // 窗口外观（Mica 衬底 / DWM 暗色属性）：系统事件先到、DWM 后重画，
            // 必须等它画完再补一次，否则会出现"内容浅、外壳暗"（实测）。
            QTimer::singleShot(kReapplyDelayMs, this, [this] { applyEffective(); });
        });
    }

    // 2) 主题被别人改了 —— 目前只有标题栏那颗月亮/太阳（ElaWindowPrivate::onThemeReadyChange）。
    //    那是用户的操作，视为他显式选定了这一色：固定下来、保存、通知设置页回显。
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode mode) {
        if (m_applying)
        {
            return; // 自己应用的，不是用户选择
        }

        const AppConfig::AppearanceTheme chosen =
            mode == ElaThemeType::Dark ? AppConfig::AppearanceTheme::Dark
                                       : AppConfig::AppearanceTheme::Light;
        if (chosen == AppConfig::appearanceTheme)
        {
            return;
        }

        AppConfig::appearanceTheme = chosen;
        AppConfig::save();
        LogBus::instance()->append(
            QCoreApplication::translate("rs4a", "外观：标题栏切换为%1，已固定该颜色（退出跟随系统）")
                .arg(chosen == AppConfig::AppearanceTheme::Dark ? QCoreApplication::translate("rs4a", "深色")
                                                                : QCoreApplication::translate("rs4a", "浅色")));
        Q_EMIT preferenceChanged(chosen);
    });

    // 3) 启动即应用：必须在创建主窗口之前，否则第一帧会闪一下错误主题。
    applyEffective();
}

void ThemeController::setPreference(AppConfig::AppearanceTheme theme)
{
    const bool changed = (theme != AppConfig::appearanceTheme);
    if (changed)
    {
        AppConfig::appearanceTheme = theme;
        AppConfig::save();
    }

    // 即使值没变也应用一次：调用方（设置页）可能刚被重建，或者系统色在期间变过。
    applyEffective();

    if (changed)
    {
        Q_EMIT preferenceChanged(theme);
    }
}

void ThemeController::setAccentPreference(AppConfig::AppearanceAccent accent,
                                          const QString& customColor)
{
    const bool changed = (accent != AppConfig::appearanceAccent);
    AppConfig::appearanceAccent = accent;
    if (accent == AppConfig::AppearanceAccent::Custom && !customColor.isEmpty())
    {
        AppConfig::appearanceAccentCustom = customColor.toUpper();
    }
    AppConfig::save();

    // 色板是全局的：改完再让当前模式"重放"一次，所有 Ela 控件才会重绘。
    setEffectiveMode(eTheme->getThemeMode());

    if (changed || (accent == AppConfig::AppearanceAccent::Custom && !customColor.isEmpty()))
    {
        Q_EMIT accentPreferenceChanged(accent);
    }
}

void ThemeController::scheduleAccentRefresh()
{
    if (AppConfig::appearanceAccent != AppConfig::AppearanceAccent::System)
    {
        return;
    }
    if (!m_accentRefreshTimer)
    {
        m_accentRefreshTimer = new QTimer(this);
        m_accentRefreshTimer->setSingleShot(true);
        m_accentRefreshTimer->setInterval(kAccentRefreshDelayMs);
        connect(m_accentRefreshTimer, &QTimer::timeout, this, [this] {
            applyAccentColors();
            setEffectiveMode(eTheme->getThemeMode());
            LogBus::instance()->append(QCoreApplication::translate("rs4a", "外观：系统强调色变化，已重新应用"));
        });
    }
    // 一次换色会连发多条广播（还可能跟着深浅色事件），去抖成一次读取。
    m_accentRefreshTimer->start();
}

void ThemeController::applyAccentColors()
{
    // Ela 的默认强调色（与 ElaThemePrivate 的初值一致），Default 时原样写回。
    static const QColor lightDefault(0x00, 0x67, 0xC0);
    static const QColor lightHoverDefault(0x19, 0x75, 0xC5);
    static const QColor lightPressDefault(0x31, 0x83, 0xCA);
    static const QColor darkDefault(0x4C, 0xC2, 0xFF);
    static const QColor darkHoverDefault(0x47, 0xB1, 0xE8);
    static const QColor darkPressDefault(0x42, 0xA1, 0xD2);

    QColor light = lightDefault;
    QColor lightHover = lightHoverDefault;
    QColor lightPress = lightPressDefault;
    QColor dark = darkDefault;
    QColor darkHover = darkHoverDefault;
    QColor darkPress = darkPressDefault;

    if (AppConfig::appearanceAccent != AppConfig::AppearanceAccent::Default)
    {
        const QColor base = AppConfig::appearanceAccent == AppConfig::AppearanceAccent::System
            ? systemAccentColor()
            : QColor::fromString(AppConfig::appearanceAccentCustom);
        if (base.isValid())
        {
            // 与 Ela 默认色板同方向：浅色下交互态往白里走，深色下先提亮再往黑里走。
            light = base;
            lightHover = mixColor(base, Qt::white, 0.10);
            lightPress = mixColor(base, Qt::white, 0.20);
            dark = mixColor(base, Qt::white, 0.35);
            darkHover = mixColor(dark, Qt::black, 0.08);
            darkPress = mixColor(dark, Qt::black, 0.16);
        }
    }

    eTheme->setThemeColor(ElaThemeType::Light, ElaThemeType::PrimaryNormal, light);
    eTheme->setThemeColor(ElaThemeType::Light, ElaThemeType::PrimaryHover, lightHover);
    eTheme->setThemeColor(ElaThemeType::Light, ElaThemeType::PrimaryPress, lightPress);
    eTheme->setThemeColor(ElaThemeType::Dark, ElaThemeType::PrimaryNormal, dark);
    eTheme->setThemeColor(ElaThemeType::Dark, ElaThemeType::PrimaryHover, darkHover);
    eTheme->setThemeColor(ElaThemeType::Dark, ElaThemeType::PrimaryPress, darkPress);
}

void ThemeController::applyEffective()
{
    setEffectiveMode(resolveEffective());
}

ElaThemeType::ThemeMode ThemeController::resolveEffective()
{
    switch (AppConfig::appearanceTheme)
    {
    case AppConfig::AppearanceTheme::Dark:
        return ElaThemeType::Dark;
    case AppConfig::AppearanceTheme::Light:
        return ElaThemeType::Light;
    case AppConfig::AppearanceTheme::System:
        break;
    }

    // 跟随系统：Qt 6.5+ 的 colorScheme 直接反映 Windows 的"应用模式"。
    // Unknown（少数平台/环境）按浅色处理，别把用户丢进一个不确定的状态。
    const QStyleHints* hints = QGuiApplication::styleHints();
    const bool dark = hints && hints->colorScheme() == Qt::ColorScheme::Dark;
    return dark ? ElaThemeType::Dark : ElaThemeType::Light;
}

void ThemeController::setEffectiveMode(ElaThemeType::ThemeMode mode)
{
    applyAccentColors();
    // 已经是这个颜色也照样发一次：ElaApplicationPrivate 要靠这次信号重新下发
    // 窗口的暗色属性与 Mica 衬底（幂等，成本很低）。
    const bool wasApplying = m_applying;
    m_applying = true;
    eTheme->setThemeMode(mode);
    m_applying = wasApplying;
}

void ThemeController::reapplyAfterShow()
{
    QTimer::singleShot(0, this, [this] { applyEffective(); });
}
