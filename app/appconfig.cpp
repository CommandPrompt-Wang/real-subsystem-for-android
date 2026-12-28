// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "appconfig.h"
#include <QCoreApplication>

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace {

QHash<const bool*, bool> temporaryDebugDefaults;

bool persistentDebugValue(const bool& setting)
{
    return temporaryDebugDefaults.value(&setting, setting);
}

// =============================================================================
//  极简 YAML 子集
// -----------------------------------------------------------------------------
//  settings.yml 只有“两层映射 + 标量”，没必要为此引入一个 YAML 库。这里实现
//  读/写都支持的正是那一小块：
//
//      rendering:          <- 映射（值为空）
//        gpu: true         <- 标量
//      clipboard:
//        sync: yes         <- 布尔也认 yes/no/on/off
//
//  读取时容错优先：认不出的行忽略，坏值退回默认，绝不让配置文件写坏就起不来。
//  写入时只写我们自己的固定结构（见 serializeSettings），不保留注释和顺序 ——
//  文件是程序所有物，手工改的内容会在下次保存时被规范化。
// =============================================================================

constexpr int kTabWidth = 4;

/// 配置文件的版本号。加新键时 +1 —— 老文件没有这个键（读到 0）会被补写一次，
/// 让新加的项出现在文件里，用户才看得到、改得到。
constexpr int kSchemaVersion = 9;

/// 找 key 与 value 之间的冒号：引号外、而且是**第一个**。
/// 键里允许出现冒号（用引号包起来即可），所以不能简单用 indexOf。
int findKeySeparator(const QString& line)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < line.size(); ++i)
    {
        const QChar ch = line.at(i);
        if (inDouble)
        {
            if (ch == QLatin1Char('\\'))
            {
                ++i;
            }
            else if (ch == QLatin1Char('"'))
            {
                inDouble = false;
            }
            continue;
        }
        if (inSingle)
        {
            if (ch == QLatin1Char('\''))
            {
                // YAML 里单引号内的 '' 表示一个单引号
                if (i + 1 < line.size() && line.at(i + 1) == QLatin1Char('\''))
                {
                    ++i;
                }
                else
                {
                    inSingle = false;
                }
            }
            continue;
        }
        if (ch == QLatin1Char('\''))
        {
            inSingle = true;
        }
        else if (ch == QLatin1Char('"'))
        {
            inDouble = true;
        }
        else if (ch == QLatin1Char(':'))
        {
            return i;
        }
    }
    return -1;
}

/// 去掉行尾注释。YAML 规定 `#` 只有在行首或前面是空白时才开始注释，
/// 所以 `a#b` 这种值必须原样保留（局域网地址里偶尔真会有）。
QString stripComment(const QString& line)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < line.size(); ++i)
    {
        const QChar ch = line.at(i);
        if (inDouble)
        {
            if (ch == QLatin1Char('\\'))
            {
                ++i;
            }
            else if (ch == QLatin1Char('"'))
            {
                inDouble = false;
            }
            continue;
        }
        if (inSingle)
        {
            if (ch == QLatin1Char('\''))
            {
                inSingle = false;
            }
            continue;
        }
        if (ch == QLatin1Char('\''))
        {
            inSingle = true;
        }
        else if (ch == QLatin1Char('"'))
        {
            inDouble = true;
        }
        else if (ch == QLatin1Char('#') && (i == 0 || line.at(i - 1).isSpace()))
        {
            return line.left(i);
        }
    }
    return line;
}

QString unquote(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.size() >= 2)
    {
        if (trimmed.startsWith(QLatin1Char('"')) && trimmed.endsWith(QLatin1Char('"')))
        {
            QString inner = trimmed.mid(1, trimmed.size() - 2);
            inner.replace(QLatin1String("\\\""), QLatin1String("\""));
            inner.replace(QLatin1String("\\\\"), QLatin1String("\\"));
            inner.replace(QLatin1String("\\n"), QLatin1String("\n"));
            return inner;
        }
        if (trimmed.startsWith(QLatin1Char('\'')) && trimmed.endsWith(QLatin1Char('\'')))
        {
            QString inner = trimmed.mid(1, trimmed.size() - 2);
            inner.replace(QLatin1String("''"), QLatin1String("'"));
            return inner;
        }
    }
    return trimmed;
}

/// 需要引号时才加：以特殊字符开头、含 ": " 或 " #"、首尾有空白。
QString quoteIfNeeded(const QString& value)
{
    const bool needsQuote =
        value.isEmpty()
        || value != value.trimmed()
        || value.startsWith(QLatin1Char('#'))
        || value.startsWith(QLatin1Char('"'))
        || value.startsWith(QLatin1Char('\''))
        || value.contains(QLatin1String(": "))
        || value.contains(QLatin1String(" #"))
        || value.endsWith(QLatin1Char(':'));
    if (!needsQuote)
    {
        return value;
    }
    QString escaped = value;
    escaped.replace(QLatin1String("\\"), QLatin1String("\\\\"));
    escaped.replace(QLatin1String("\""), QLatin1String("\\\""));
    escaped.replace(QLatin1String("\n"), QLatin1String("\\n"));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

/// 解析成扁平的 "a/b/c" -> 原始文本 映射。
QHash<QString, QString> parseYaml(const QString& content)
{
    QHash<QString, QString> values;

    // (缩进, 该层的键名)。遇到更小缩进就弹栈，缩进对齐不严也能解析。
    QList<QPair<int, QString>> sections;

    QString text = content;
    if (text.startsWith(QChar(0xFEFF)))
    {
        text.remove(0, 1);
    }

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines)
    {
        QString line = rawLine;
        if (line.endsWith(QLatin1Char('\r')))
        {
            line.chop(1);
        }

        int indent = 0;
        int cursor = 0;
        while (cursor < line.size()
               && (line.at(cursor) == QLatin1Char(' ') || line.at(cursor) == QLatin1Char('\t')))
        {
            indent += (line.at(cursor) == QLatin1Char('\t')) ? kTabWidth : 1;
            ++cursor;
        }

        const QString body = stripComment(line.mid(cursor)).trimmed();
        if (body.isEmpty())
        {
            continue;
        }

        const int separator = findKeySeparator(body);
        if (separator <= 0)
        {
            continue; // 不是 key: value（可能是列表项或坏行），整条跳过
        }

        const QString key = unquote(body.left(separator));
        if (key.isEmpty())
        {
            continue;
        }

        while (!sections.isEmpty() && sections.last().first >= indent)
        {
            sections.removeLast();
        }

        QString path;
        for (const auto& section : sections)
        {
            path += section.second + QLatin1Char('/');
        }

        const QString value = unquote(body.mid(separator + 1));
        if (value.isEmpty())
        {
            sections.append(qMakePair(indent, key)); // 这是下一层的映射名
            continue;
        }
        values.insert(path + key, value);
    }

    return values;
}

bool toBool(const QString& raw, bool fallback)
{
    const QString value = raw.trimmed().toLower();
    if (value == QLatin1String("true") || value == QLatin1String("yes")
        || value == QLatin1String("on") || value == QLatin1String("1"))
    {
        return true;
    }
    if (value == QLatin1String("false") || value == QLatin1String("no")
        || value == QLatin1String("off") || value == QLatin1String("0"))
    {
        return false;
    }
    return fallback;
}

bool boolValue(const QHash<QString, QString>& values, const QString& key, bool fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : toBool(it.value(), fallback);
}

double doubleValue(const QHash<QString, QString>& values, const QString& key, double fallback)
{
    const auto it = values.constFind(key);
    if (it == values.constEnd())
    {
        return fallback;
    }
    bool ok = false;
    const double parsed = it.value().trimmed().toDouble(&ok);
    return ok ? parsed : fallback;
}

int intValue(const QHash<QString, QString>& values, const QString& key, int fallback)
{
    const auto it = values.constFind(key);
    if (it == values.constEnd())
    {
        return fallback;
    }
    bool ok = false;
    const int parsed = it.value().trimmed().toInt(&ok);
    return ok ? parsed : fallback;
}

/// 数字写成 YAML 最朴素的形态：8.0 -> "8"，7.5 -> "7.5"。
QString numberText(double value)
{
    QString text = QString::number(value, 'g', 10);
    if (text == QLatin1String("-0"))
    {
        text = QStringLiteral("0");
    }
    return text;
}

QString boolText(bool value)
{
    return value ? QStringLiteral("true") : QStringLiteral("false");
}

QString windowsKeyPassthroughText(AppConfig::WindowsKeyPassthrough mode)
{
    switch (mode)
    {
    case AppConfig::WindowsKeyPassthrough::FullscreenOnly:
        return QStringLiteral("fullscreen");
    case AppConfig::WindowsKeyPassthrough::Always:
        return QStringLiteral("always");
    case AppConfig::WindowsKeyPassthrough::Disabled:
    default:
        return QStringLiteral("disabled");
    }
}

AppConfig::WindowsKeyPassthrough windowsKeyPassthroughFromText(
    const QString& text, AppConfig::WindowsKeyPassthrough fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("disabled") || value == QLatin1String("off")
        || value == QLatin1String("none"))
    {
        return AppConfig::WindowsKeyPassthrough::Disabled;
    }
    if (value == QLatin1String("fullscreen") || value == QLatin1String("full"))
    {
        return AppConfig::WindowsKeyPassthrough::FullscreenOnly;
    }
    if (value == QLatin1String("always") || value == QLatin1String("on"))
    {
        return AppConfig::WindowsKeyPassthrough::Always;
    }
    return fallback;
}

AppConfig::WindowsKeyPassthrough windowsKeyPassthroughValue(
    const QHash<QString, QString>& values, const QString& key,
    AppConfig::WindowsKeyPassthrough fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd()
        ? fallback
        : windowsKeyPassthroughFromText(it.value(), fallback);
}

/// 排序键的 YAML 取值。用固定单词而不是数字：手改文件时一眼能看懂。
QString sortKeyText(AppConfig::AppSortKey key)
{
    switch (key)
    {
    case AppConfig::AppSortKey::Package:
        return QStringLiteral("package");
    case AppConfig::AppSortKey::SystemFirst:
        return QStringLiteral("systemFirst");
    case AppConfig::AppSortKey::Name:
        break;
    }
    return QStringLiteral("name");
}

/// 认不出的键退回"按名称"，不让一个错别字把排序搞成随机顺序。
AppConfig::AppSortKey sortKeyFromText(const QString& text, AppConfig::AppSortKey fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("name"))
    {
        return AppConfig::AppSortKey::Name;
    }
    if (value == QLatin1String("package"))
    {
        return AppConfig::AppSortKey::Package;
    }
    if (value == QLatin1String("systemfirst"))
    {
        return AppConfig::AppSortKey::SystemFirst;
    }
    return fallback;
}

AppConfig::AppSortKey sortKeyValue(const QHash<QString, QString>& values,
                                   const QString& key,
                                   AppConfig::AppSortKey fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : sortKeyFromText(it.value(), fallback);
}

/// 外观偏好的 YAML 取值：system / dark / light（固定单词，手改文件一眼能懂）。
QString appearanceText(AppConfig::AppearanceTheme theme)
{
    switch (theme)
    {
    case AppConfig::AppearanceTheme::Dark:
        return QStringLiteral("dark");
    case AppConfig::AppearanceTheme::Light:
        return QStringLiteral("light");
    case AppConfig::AppearanceTheme::System:
        break;
    }
    return QStringLiteral("system");
}

/// 认不出的值退回"跟随系统" —— 错别字不该把用户锁死在某个固定色里。
AppConfig::AppearanceTheme appearanceFromText(const QString& text,
                                              AppConfig::AppearanceTheme fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("system"))
    {
        return AppConfig::AppearanceTheme::System;
    }
    if (value == QLatin1String("dark"))
    {
        return AppConfig::AppearanceTheme::Dark;
    }
    if (value == QLatin1String("light"))
    {
        return AppConfig::AppearanceTheme::Light;
    }
    return fallback;
}

AppConfig::AppearanceTheme appearanceValue(const QHash<QString, QString>& values,
                                           const QString& key,
                                           AppConfig::AppearanceTheme fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : appearanceFromText(it.value(), fallback);
}

/// 主题色的文本形式：default / system / custom。
QString accentText(AppConfig::AppearanceAccent accent)
{
    switch (accent)
    {
    case AppConfig::AppearanceAccent::System:
        return QStringLiteral("system");
    case AppConfig::AppearanceAccent::Custom:
        return QStringLiteral("custom");
    case AppConfig::AppearanceAccent::Default:
        break;
    }
    return QStringLiteral("default");
}

AppConfig::AppearanceAccent accentFromText(const QString& text,
                                           AppConfig::AppearanceAccent fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("default"))
    {
        return AppConfig::AppearanceAccent::Default;
    }
    if (value == QLatin1String("system"))
    {
        return AppConfig::AppearanceAccent::System;
    }
    if (value == QLatin1String("custom"))
    {
        return AppConfig::AppearanceAccent::Custom;
    }
    return fallback;
}

AppConfig::AppearanceAccent accentValue(const QHash<QString, QString>& values,
                                        const QString& key,
                                        AppConfig::AppearanceAccent fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : accentFromText(it.value(), fallback);
}

/// 自定义主题色只认 #RRGGBB；写坏了退回默认蓝，别让界面拿到无效颜色。
QString accentColorValue(const QHash<QString, QString>& values, const QString& key,
                         const QString& fallback)
{
    const auto it = values.constFind(key);
    if (it == values.constEnd())
    {
        return fallback;
    }
    static const QRegularExpression pattern(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    const QString value = it.value().trimmed();
    return pattern.match(value).hasMatch() ? value.toUpper() : fallback;
}

/// 界面语言的文本形式：system / zh_CN / en。
QString languageText(AppConfig::Language language)
{
    switch (language)
    {
    case AppConfig::Language::Chinese:
        return QStringLiteral("zh_CN");
    case AppConfig::Language::English:
        return QStringLiteral("en");
    case AppConfig::Language::System:
        break;
    }
    return QStringLiteral("system");
}

/// 认不出的语言值退回跟随系统。
AppConfig::Language languageFromText(const QString& text, AppConfig::Language fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("system"))
    {
        return AppConfig::Language::System;
    }
    if (value == QLatin1String("zh_cn") || value == QLatin1String("zh-cn")
        || value == QLatin1String("chinese"))
    {
        return AppConfig::Language::Chinese;
    }
    if (value == QLatin1String("en") || value == QLatin1String("english"))
    {
        return AppConfig::Language::English;
    }
    return fallback;
}

AppConfig::Language languageValue(const QHash<QString, QString>& values,
                                  const QString& key,
                                  AppConfig::Language fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : languageFromText(it.value(), fallback);
}

/// 音频链路的文本形式：auto / scrcpy / sndcpy。
QString audioBackendText(AppConfig::AudioBackend backend)
{
    switch (backend)
    {
    case AppConfig::AudioBackend::Scrcpy:
        return QStringLiteral("scrcpy");
    case AppConfig::AudioBackend::Sndcpy:
        return QStringLiteral("sndcpy");
    case AppConfig::AudioBackend::Auto:
        break;
    }
    return QStringLiteral("auto");
}

AppConfig::AudioBackend audioBackendFromText(const QString& text, AppConfig::AudioBackend fallback)
{
    const QString value = text.trimmed().toLower();
    if (value == QLatin1String("auto"))
    {
        return AppConfig::AudioBackend::Auto;
    }
    if (value == QLatin1String("scrcpy"))
    {
        return AppConfig::AudioBackend::Scrcpy;
    }
    if (value == QLatin1String("sndcpy"))
    {
        return AppConfig::AudioBackend::Sndcpy;
    }
    return fallback;
}

AppConfig::AudioBackend audioBackendValue(const QHash<QString, QString>& values,
                                          const QString& key,
                                          AppConfig::AudioBackend fallback)
{
    const auto it = values.constFind(key);
    return it == values.constEnd() ? fallback : audioBackendFromText(it.value(), fallback);
}

QString stringValue(const QHash<QString, QString>& values,
                    const QString& key,
                    const QString& fallback)
{
    const auto it = values.constFind(key);
    if (it == values.constEnd() || it.value().trimmed().isEmpty())
    {
        return fallback;
    }
    return it.value().trimmed();
}

QString serializeSettings()
{
    QStringList out;
    out << QStringLiteral("# Real Subsystem for Android 设置");
    out << QStringLiteral("# 程序自动维护：下次保存会重排本文件，手工加的注释不会保留。");
    out << QStringLiteral("schemaVersion: %1").arg(kSchemaVersion);
    out << QString();
    out << QStringLiteral("adb:");
    out << QStringLiteral("  # adb 可执行文件路径。只写文件名（如 adb.exe）时走 PATH 查找；");
    out << QStringLiteral("  # 也可以填完整路径，或填它所在的文件夹（会自动补上 adb.exe）。");
    out << QStringLiteral("  executable: ") + quoteIfNeeded(AppConfig::adbPath);
    out << QString();
    out << QStringLiteral("appearance:");
    out << QStringLiteral("  # system = 跟随系统深浅色 / dark = 固定深色 / light = 固定浅色");
    out << QStringLiteral("  theme: ") + appearanceText(AppConfig::appearanceTheme);
    out << QStringLiteral("  # 主题色：default = 应用默认蓝 / system = 跟随 Windows 强调色 / custom = 自定义");
    out << QStringLiteral("  accent: ") + accentText(AppConfig::appearanceAccent);
    out << QStringLiteral("  # 自定义主题色（#RRGGBB，仅 accent = custom 时生效）");
    out << QStringLiteral("  accentColor: ") + quoteIfNeeded(AppConfig::appearanceAccentCustom);
    out << QStringLiteral("  # 界面语言：system = 跟随系统 / zh_CN = 简体中文 / en = English");
    out << QStringLiteral("  language: ") + languageText(AppConfig::language);
    out << QString();
    out << QStringLiteral("audio:");
    out << QStringLiteral("  # 音频链路：auto = 按 Android 版本自动（11+ 用 scrcpy，10 用 sndcpy）");
    out << QStringLiteral("  #          sndcpy = 强制使用 sndcpy（设置页的“强制使用 sndcpy”开关）");
    out << QStringLiteral("  backend: ") + audioBackendText(AppConfig::audioBackend);
    out << QStringLiteral("  # 调试：强制混合所有音频输出（不按应用 UID 过滤）");
    out << QStringLiteral("  forceMix: ") + boolText(AppConfig::forceMixAudio);
    out << QStringLiteral("  # 路由位掩码：1 = Android，2 = 本机，3 = 双端播放");
    out << QStringLiteral("  syncSystemVolume: ") + boolText(AppConfig::syncSystemVolume);
    out << QStringLiteral("  mainRoute: ") + QString::number(AppConfig::audioRoutes[0]);
    out << QStringLiteral("  virtualRoute: ") + QString::number(AppConfig::audioRoutes[1]);
    out << QStringLiteral("  headphoneRoute: ") + QString::number(AppConfig::audioRoutes[2]);
    out << QString();
    out << QStringLiteral("rendering:");
    out << QStringLiteral("  # true = GPU/OpenGL；false = CPU/QPainter（排查渲染问题用）");
    out << QStringLiteral("  gpu: ") + boolText(AppConfig::gpuRendering);
    out << QString();
    out << QStringLiteral("video:");
    out << QStringLiteral("  # 码率上限 Mbps");
    out << QStringLiteral("  bitrateMbps: ") + numberText(AppConfig::videoBitRateMbps);
    out << QStringLiteral("  # 最大帧率，0 = 不限制");
    out << QStringLiteral("  maxFps: ") + numberText(AppConfig::maxFps);
    out << QStringLiteral("  # 画面最长边上限，0 = 不限制");
    out << QStringLiteral("  maxSize: ") + QString::number(AppConfig::maxSize);
    out << QString();
    out << QStringLiteral("screen:");
    out << QStringLiteral("  # 启动投屏时保持设备物理屏幕熄灭");
    out << QStringLiteral("  keepPhysScreenOff: ") + boolText(AppConfig::keepPhysScreenOff);
    out << QStringLiteral("  # 应用自己新建窗口时补一路投屏窗口");
    out << QStringLiteral("  syncWindowCreation: ") + boolText(AppConfig::syncWindowCreation);
    out << QStringLiteral("  preserveDisplayOnEncoderLimit: ") + boolText(AppConfig::preserveDisplayOnEncoderLimit);
    out << QString();
    out << QStringLiteral("keyboard:");
    out << QStringLiteral("  # 把键盘输入标记为 UHID 硬件键盘，Android 不再弹软键盘");
    out << QStringLiteral("  preventSoftKeyboard: ") + boolText(AppConfig::preventSoftKeyboard);
    out << QStringLiteral("  # 更强的阻止策略：有连接时直接禁用 Android 输入法，断开后恢复");
    out << QStringLiteral("  disableImeOnConnect: ") + boolText(AppConfig::disableImeOnConnect);
    out << QStringLiteral("  rootShortcutLaunch: ") + boolText(AppConfig::rootShortcutLaunch);
    out << QStringLiteral("  forwardLocalIme: ") + boolText(AppConfig::forwardLocalIme);
    out << QStringLiteral("  # Android 文本框编辑或本机输入法组字时暂停按键映射");
    out << QStringLiteral("  keymapPauseOnEditing: ") + boolText(AppConfig::keymapPauseOnEditing);
    out << QStringLiteral("  # Windows 键透传：disabled = 禁用 / fullscreen = 仅全屏 / always = 始终");
    out << QStringLiteral("  windowsKeyPassthrough: ")
        + windowsKeyPassthroughText(AppConfig::windowsKeyPassthrough);
    out << QStringLiteral("  inputMouse: ") + QString::number(AppConfig::inputTargets[0]);
    out << QStringLiteral("  inputPen: ") + QString::number(AppConfig::inputTargets[1]);
    out << QStringLiteral("  inputTouch: ") + QString::number(AppConfig::inputTargets[2]);
    out << QString();
    out << QStringLiteral("debug:");
    out << QStringLiteral("  # 日志里显示帧合成性能（收包、解码、帧间隔）");
    out << QStringLiteral("  framePerformanceLog: ") + boolText(persistentDebugValue(AppConfig::framePerformanceLog));
    out << QStringLiteral("  # 日志里显示虚拟屏 Activity/任务栈生命周期事件");
    out << QStringLiteral("  activityEventLog: ") + boolText(persistentDebugValue(AppConfig::activityEventLog));
    out << QStringLiteral("  # 日志里显示 PC 输入法桥（焦点/回包/写文本）");
    out << QStringLiteral("  imeLog: ") + boolText(persistentDebugValue(AppConfig::imeDebugLog));
    out << QStringLiteral("  # 日志里显示音频管线（采集目标/开关/UID）");
    out << QStringLiteral("  audioLog: ") + boolText(persistentDebugValue(AppConfig::audioDebugLog));
    out << QStringLiteral("  # 日志里显示设备树变化与 get-state 结果");
    out << QStringLiteral("  deviceLog: ") + boolText(persistentDebugValue(AppConfig::deviceDebugLog));
    out << QString();
    out << QStringLiteral("notifications:");
    out << QStringLiteral("  root: ") + boolText(AppConfig::notificationRoot);
    out << QStringLiteral("  excludedPackages: ") + quoteIfNeeded(AppConfig::notificationExcludedPackages);
    out << QStringLiteral("  enabled: ") + boolText(AppConfig::notificationSync);
    out << QString();
    out << QStringLiteral("clipboard:");
    out << QStringLiteral("  # PC 与设备剪贴板双向共享");
    out << QStringLiteral("  sync: ") + boolText(AppConfig::clipboardSync);
    out << QString();
    out << QStringLiteral("filesystem:");
    out << QStringLiteral("  # 启用手机文件系统挂载");
    out << QStringLiteral("  mount: ") + boolText(AppConfig::mountFilesystem);
    out << QStringLiteral("  autoMount: ") + boolText(AppConfig::filesystemAutoMount);
    out << QStringLiteral("  path: ") + quoteIfNeeded(AppConfig::filesystemPath);
    out << QStringLiteral("  root: ") + boolText(AppConfig::filesystemRoot);
    out << QStringLiteral("  # 调试：防止意外更改");
    out << QStringLiteral("  readOnly: ") + boolText(AppConfig::filesystemReadOnly);
    out << QStringLiteral("  # 允许创建、删除、改名和修改链接；关闭后只能修改已有文件内容");
    out << QStringLiteral("  namespaceWrite: ") + boolText(AppConfig::filesystemNamespaceWrite);
    out << QStringLiteral("  pcDiskMode: ") + boolText(AppConfig::pcStorageDefaultDiskMode);
    out << QStringLiteral("  pcSmb21ReadOnly: ") + boolText(AppConfig::pcSmb21ReadOnly);
    out << QStringLiteral("  pcSmbAuthMode: ") + AppConfig::pcSmbAuthMode;
    out << QStringLiteral("  pcReadOnly: ") + boolText(AppConfig::pcStorageReadOnly);
    out << QStringLiteral("  pcAutoMount: ") + boolText(AppConfig::pcStorageAutoMount);
    out << QStringLiteral("  # 模拟磁盘挂载点自动清理：off / empty / all（all 会删除文件）");
    out << QStringLiteral("  pcDiskCleanup: ") + (AppConfig::pcDiskCleanup == AppConfig::PcDiskCleanup::All
        ? QStringLiteral("all") : AppConfig::pcDiskCleanup == AppConfig::PcDiskCleanup::EmptyDirectories
        ? QStringLiteral("empty") : QStringLiteral("off"));
    QString nodes = QString::fromUtf8(QJsonDocument(AppConfig::pcStorageNodes).toJson(QJsonDocument::Compact));
    out << QStringLiteral("  pcNodes: '") + nodes.replace("'", "''") + "'";
    out << QString();
    out << QStringLiteral("apps:");
    out << QStringLiteral("  # 应用列表排序键：name（名称，中文按拼音）/ package（包名）/ systemFirst（系统应用在前）");
    out << QStringLiteral("  sortBy: ") + sortKeyText(AppConfig::appSortKey);
    out << QStringLiteral("  # true = 倒序（对应排序菜单里的“递减”）");
    out << QStringLiteral("  sortDescending: ") + boolText(AppConfig::appSortDescending);
    out << QString();

    return out.join(QLatin1Char('\n'));
}

void applyDefaults()
{
    AppConfig::adbPath = QStringLiteral("adb.exe");
    AppConfig::appearanceTheme = AppConfig::AppearanceTheme::System;
    AppConfig::appearanceAccent = AppConfig::AppearanceAccent::Default;
    AppConfig::appearanceAccentCustom = QStringLiteral("#0067C0");
    AppConfig::language = AppConfig::Language::System;
    AppConfig::audioBackend = AppConfig::AudioBackend::Auto;
    AppConfig::gpuRendering = true;
    AppConfig::preserveDisplayOnEncoderLimit = true;
    AppConfig::videoBitRateMbps = 8.0;
    AppConfig::maxFps = 30.0;
    AppConfig::maxSize = 0;
    AppConfig::keepPhysScreenOff = false;
    AppConfig::syncWindowCreation = true;
    AppConfig::preventSoftKeyboard = true;
    AppConfig::disableImeOnConnect = false;
    AppConfig::forwardLocalIme = true;
    AppConfig::keymapPauseOnEditing = true;
    AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::Disabled;
    AppConfig::rootShortcutLaunch = false;
    AppConfig::inputTargets = {0, 1, 2};
    AppConfig::framePerformanceLog = false;
    AppConfig::activityEventLog = false;
    AppConfig::forceMixAudio = false;
    AppConfig::audioRoutes = {1, 2, 1};
    AppConfig::syncSystemVolume = true;
    AppConfig::imeDebugLog = false;
    AppConfig::audioDebugLog = false;
    AppConfig::deviceDebugLog = false;
    AppConfig::clipboardSync = true;
    AppConfig::notificationSync = false;
    AppConfig::notificationRoot = false;
    AppConfig::notificationExcludedPackages.clear();
    AppConfig::mountFilesystem = true;
    AppConfig::filesystemAutoMount = true;
    AppConfig::pcStorageDefaultDiskMode = false;
    AppConfig::pcStorageNodes = {};
    AppConfig::pcStorageReadOnly = false;
    AppConfig::pcSmb21ReadOnly = false;
    AppConfig::pcSmbAuthMode = QStringLiteral("random");
    AppConfig::pcStorageAutoMount = true;
    AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::Off;
    AppConfig::filesystemPath = QStringLiteral("/sdcard");
    AppConfig::filesystemRoot = false;
    AppConfig::filesystemReadOnly = false;
    AppConfig::filesystemNamespaceWrite = true;
    AppConfig::appSortKey = AppConfig::AppSortKey::Name;
    AppConfig::appSortDescending = false;
}

void applyValues(const QHash<QString, QString>& values)
{
    AppConfig::adbPath =
        stringValue(values, QStringLiteral("adb/executable"), QStringLiteral("adb.exe"));
    AppConfig::appearanceTheme =
        appearanceValue(values, QStringLiteral("appearance/theme"),
                        AppConfig::AppearanceTheme::System);
    AppConfig::appearanceAccent =
        accentValue(values, QStringLiteral("appearance/accent"),
                    AppConfig::AppearanceAccent::Default);
    AppConfig::appearanceAccentCustom =
        accentColorValue(values, QStringLiteral("appearance/accentColor"),
                         QStringLiteral("#0067C0"));
    AppConfig::language =
        languageValue(values, QStringLiteral("appearance/language"),
                      AppConfig::Language::System);
    AppConfig::audioBackend =
        audioBackendValue(values, QStringLiteral("audio/backend"),
                          AppConfig::AudioBackend::Auto);
    AppConfig::gpuRendering =
        boolValue(values, QStringLiteral("rendering/gpu"), true);
    AppConfig::videoBitRateMbps =
        doubleValue(values, QStringLiteral("video/bitrateMbps"), 8.0);
    AppConfig::maxFps =
        doubleValue(values, QStringLiteral("video/maxFps"), 30.0);
    AppConfig::maxSize =
        intValue(values, QStringLiteral("video/maxSize"), 0);
    AppConfig::keepPhysScreenOff =
        boolValue(values, QStringLiteral("screen/keepPhysScreenOff"), false);
    AppConfig::preserveDisplayOnEncoderLimit =
        boolValue(values, QStringLiteral("screen/preserveDisplayOnEncoderLimit"), true);
    AppConfig::syncWindowCreation =
        boolValue(values, QStringLiteral("screen/syncWindowCreation"), true);
    AppConfig::preventSoftKeyboard =
        boolValue(values, QStringLiteral("keyboard/preventSoftKeyboard"), true);
    AppConfig::disableImeOnConnect =
        boolValue(values, QStringLiteral("keyboard/disableImeOnConnect"), false);
    AppConfig::rootShortcutLaunch = boolValue(values, QStringLiteral("keyboard/rootShortcutLaunch"), false);
    AppConfig::forwardLocalIme = boolValue(values, QStringLiteral("keyboard/forwardLocalIme"), true);
    AppConfig::keymapPauseOnEditing =
        boolValue(values, QStringLiteral("keyboard/keymapPauseOnEditing"), true);
    AppConfig::windowsKeyPassthrough = windowsKeyPassthroughValue(
        values, QStringLiteral("keyboard/windowsKeyPassthrough"),
        AppConfig::WindowsKeyPassthrough::Disabled);
    for (int i = 0; i < 3; ++i) {
        const QString key = QStringLiteral("keyboard/") + QStringList{"inputMouse", "inputPen", "inputTouch"}[i];
        const int target = intValue(values, key, i);
        AppConfig::inputTargets[i] = target >= -1 && target < 3 ? target : i;
    }
    AppConfig::framePerformanceLog =
        boolValue(values, QStringLiteral("debug/framePerformanceLog"), false);
    AppConfig::activityEventLog =
        boolValue(values, QStringLiteral("debug/activityEventLog"), false);
    const std::array<int, 3> audioDefaults{1, 2, 1};
    for (int i = 0; i < 3; ++i) {
        const auto key = QStringLiteral("audio/") + QStringList{"mainRoute", "virtualRoute", "headphoneRoute"}[i];
        const int mask = intValue(values, key, audioDefaults[i]);
        AppConfig::audioRoutes[i] = mask >= 0 && mask < 4 ? mask : audioDefaults[i];
    }
    AppConfig::syncSystemVolume = boolValue(values, QStringLiteral("audio/syncSystemVolume"), true);
    AppConfig::forceMixAudio =
        boolValue(values, QStringLiteral("audio/forceMix"), false);
    AppConfig::imeDebugLog =
        boolValue(values, QStringLiteral("debug/imeLog"), false);
    AppConfig::audioDebugLog =
        boolValue(values, QStringLiteral("debug/audioLog"), false);
    AppConfig::deviceDebugLog =
        boolValue(values, QStringLiteral("debug/deviceLog"), false);
    AppConfig::notificationExcludedPackages = values.value(QStringLiteral("notifications/excludedPackages"));
    AppConfig::notificationRoot = boolValue(values, QStringLiteral("notifications/root"), false);
    AppConfig::notificationSync = boolValue(values, QStringLiteral("notifications/enabled"), false);
    AppConfig::clipboardSync =
        boolValue(values, QStringLiteral("clipboard/sync"), true);
    AppConfig::mountFilesystem =
        boolValue(values, QStringLiteral("filesystem/mount"), true);
    AppConfig::filesystemAutoMount =
        boolValue(values, QStringLiteral("filesystem/autoMount"), true);
    AppConfig::filesystemPath =
        stringValue(values, QStringLiteral("filesystem/path"), QStringLiteral("/sdcard"));
    AppConfig::filesystemRoot =
        boolValue(values, QStringLiteral("filesystem/root"), false);
    AppConfig::filesystemReadOnly =
        boolValue(values, QStringLiteral("filesystem/readOnly"), false);
    AppConfig::filesystemNamespaceWrite =
        boolValue(values, QStringLiteral("filesystem/namespaceWrite"), true);
    AppConfig::pcStorageDefaultDiskMode = boolValue(values, QStringLiteral("filesystem/pcDiskMode"), false);
    const QString smbAuthMode = values.value(QStringLiteral("filesystem/pcSmbAuthMode"));
    if (smbAuthMode == "windows" || smbAuthMode == "fixed") AppConfig::pcSmbAuthMode = smbAuthMode;
    AppConfig::pcSmb21ReadOnly = boolValue(values, QStringLiteral("filesystem/pcSmb21ReadOnly"), false);
    AppConfig::pcStorageReadOnly = boolValue(values, QStringLiteral("filesystem/pcReadOnly"), false);
    AppConfig::pcStorageAutoMount = boolValue(values, QStringLiteral("filesystem/pcAutoMount"), true);
    const QString diskCleanup = values.value(QStringLiteral("filesystem/pcDiskCleanup"));
    if (diskCleanup == QStringLiteral("empty")) AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::EmptyDirectories;
    else if (diskCleanup == QStringLiteral("all")) AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::All;
    AppConfig::pcStorageNodes = QJsonDocument::fromJson(values.value(QStringLiteral("filesystem/pcNodes")).toUtf8()).object();
    AppConfig::appSortKey =
        sortKeyValue(values, QStringLiteral("apps/sortBy"), AppConfig::AppSortKey::Name);
    AppConfig::appSortDescending =
        boolValue(values, QStringLiteral("apps/sortDescending"), false);
}
} // namespace

QString AppConfig::settingsFilePath()
{
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!dir.isEmpty())
    {
        QDir().mkpath(dir);
    }
    return QDir(dir).filePath(QStringLiteral("settings.yml"));
}

void AppConfig::load()
{
    temporaryDebugDefaults.clear();
    applyDefaults();

    QFile file(settingsFilePath());
    if (file.exists())
    {
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            const QHash<QString, QString> values =
                parseYaml(QString::fromUtf8(file.readAll()));
            file.close();
            applyValues(values);

            // 文件是老版本（没有 schemaVersion 或版本偏低）时补写一次：
            // 值已经按上面的默认值补齐了，重写只是让新增的键在文件里露出来。
            const int version =
                intValue(values, QStringLiteral("schemaVersion"), 0);
            if (version < kSchemaVersion)
            {
                save();
            }
            return;
        }
        // 读不动（权限/被占用）：用默认值跑起来，比因为配置文件起不来强。
        return;
    }

    // 第一次运行：把默认值写成一份文件。文件本身就是"配置存在哪、有哪些项"的
    // 唯一说明，用户想手改得有东西可改。
    save();
}

QString AppConfig::applyDebugOverrides(const QString& names)
{
    const QHash<QString, bool*> options{
        {QStringLiteral("D_FRAME_PERFORMANCE"), &framePerformanceLog},
        {QStringLiteral("D_ACTIVITY_EVENT"), &activityEventLog},
        {QStringLiteral("D_IME"), &imeDebugLog},
        {QStringLiteral("D_AUDIO"), &audioDebugLog},
        {QStringLiteral("D_DEVICE"), &deviceDebugLog},
    };
    QList<bool*> requested;
    for (const auto& name : names.split(QLatin1Char(','))) {
        auto* option = options.value(name.trimmed());
        if (!option) {
            return QCoreApplication::translate("rs4a", "无效的调试日志选项“%1”").arg(name);
        }
        requested.append(option);
    }
    for (auto* option : requested) {
        if (!temporaryDebugDefaults.contains(option)) {
            temporaryDebugDefaults.insert(option, *option);
        }
        *option = true;
    }
    return {};
}

void AppConfig::saveDebugSetting(bool& setting, bool enabled)
{
    temporaryDebugDefaults.remove(&setting);
    setting = enabled;
    save();
}

void AppConfig::save()
{
    const QString path = settingsFilePath();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        return;
    }
    const QByteArray payload = serializeSettings().toUtf8();
    file.write(payload);
    file.commit();
}
