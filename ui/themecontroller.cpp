#include "themecontroller.h"

#include "logbus.h"

#include <QGuiApplication>
#include <QStyleHints>
#include <QTimer>

namespace {

/// 系统主题变化后，延后多少毫秒再"补一刀"。
///
/// 实测：`colorSchemeChanged` 到达时 DWM 还**没有**把 Mica 衬底按新系统色重画完；
/// 此刻立即 setThemeMode（哪怕值没变）会被它随后的重画盖掉，表现就是"内容不变、
/// 外壳还是跟着系统走"。等它画完再补一次，窗口外观才会最终以应用主题为准。
constexpr int kReapplyDelayMs = 350;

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

    // 1) 系统深浅色变化。Qt 6.5+ 在 Windows 上会跟着"应用模式"发这个信号。
    if (QStyleHints* hints = QGuiApplication::styleHints())
    {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            if (AppConfig::appearanceTheme != AppConfig::AppearanceTheme::System)
            {
                // 固定色：内容不跟着系统变。
                LogBus::instance()->append(
                    QStringLiteral("外观：固定为%1，内容不跟随系统")
                        .arg(eTheme->getThemeMode() == ElaThemeType::Dark
                                 ? QStringLiteral("深色")
                                 : QStringLiteral("浅色")));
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
            QStringLiteral("外观：标题栏切换为%1，已固定该颜色（退出跟随系统）")
                .arg(chosen == AppConfig::AppearanceTheme::Dark ? QStringLiteral("深色")
                                                                : QStringLiteral("浅色")));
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
