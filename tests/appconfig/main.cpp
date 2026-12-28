// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  YAML 设置测试
//
//  覆盖三件事：
//    1. 默认值：阻止软键盘弹出默认**开启**，且首次运行就落盘；
//    2. 往返：save() 写出的 YAML 能被 load() 原样读回来；
//    3. 容错：手工编辑的注释/引号/yes|no 能读，坏值退回默认。
//
//  全程走公开 API（settingsFilePath/load/save），不碰内部解析函数 ——
//  测试要证明的是"用户能观察到的行为"，不是实现细节。
//  用 QStandardPaths::setTestModeEnabled(true) 把配置目录指到临时位置，
//  所以不会碰到真实用户的 settings.yml。
// =============================================================================
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>
#include <utility>

#include "appconfig.h"

namespace {

int g_failures = 0;
int g_checks = 0;

/// 同 tests/scrcpy_parser：不让 Qt 把输出转投 OutputDebugString，
/// 否则重定向到文件时什么都看不到。
void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    const bool toErr = (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg);
    QTextStream ts(toErr ? stderr : stdout);
    ts.setEncoding(QStringConverter::Utf8);
    ts << msg << Qt::endl;
}

void check(bool ok, const char* what, int line)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  第 %d 行: %s", line, what);
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

/// 只把全局变量改成与默认值不同 —— 用它验证"读文件覆盖内存"，
/// 所以要保留磁盘上的文件。
void resetGlobals()
{
    AppConfig::gpuRendering = false;
    AppConfig::videoBitRateMbps = 1.0;
    AppConfig::maxFps = 1.0;
    AppConfig::maxSize = 1;
    AppConfig::keepPhysScreenOff = true;
    AppConfig::preventSoftKeyboard = false;
    AppConfig::disableImeOnConnect = true;
    AppConfig::forwardLocalIme = false;
    AppConfig::framePerformanceLog = true;
    AppConfig::activityEventLog = true;
    AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::FullscreenOnly;
    AppConfig::syncWindowCreation = true;
    AppConfig::clipboardSync = false;
    AppConfig::notificationSync = true;
    AppConfig::notificationRoot = true;
    AppConfig::notificationExcludedPackages = QStringLiteral("example.one,example.two");
    AppConfig::appearanceTheme = AppConfig::AppearanceTheme::Light;
    AppConfig::appearanceAccent = AppConfig::AppearanceAccent::Custom;
    AppConfig::appearanceAccentCustom = QStringLiteral("#123456");
    AppConfig::language = AppConfig::Language::Chinese;
    AppConfig::audioBackend = AppConfig::AudioBackend::Scrcpy;
}

/// 连磁盘状态一起清掉：删 YAML。
void clearStorage()
{
    QFile::remove(AppConfig::settingsFilePath());
}

/// 把环境清干净，免得上一段测试的结果"看起来像"这一段的结果。
void resetEnvironment()
{
    clearStorage();
    resetGlobals();
}

void writeSettingsFile(const QByteArray& content)
{
    QFile file(AppConfig::settingsFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        qWarning() << "无法写入测试配置：" << file.errorString();
        return;
    }
    file.write(content);
}

// -----------------------------------------------------------------------------
//  1) 全新用户：没有任何配置文件 -> 默认值，且软键盘拦截是开启的
// -----------------------------------------------------------------------------
void testDefaults()
{
    qInfo("[1] 全新用户的默认值");
    resetEnvironment();
    AppConfig::load();

    CHECK(AppConfig::preventSoftKeyboard);
    CHECK(!AppConfig::disableImeOnConnect);
    CHECK(AppConfig::forwardLocalIme);
    CHECK(AppConfig::gpuRendering);
    CHECK(AppConfig::preserveDisplayOnEncoderLimit);
    CHECK(AppConfig::clipboardSync == true);
    CHECK(AppConfig::mountFilesystem);
    CHECK(AppConfig::filesystemAutoMount);
    CHECK(AppConfig::pcStorageNodes.isEmpty());
    CHECK(!AppConfig::pcStorageDefaultDiskMode);
    CHECK(!AppConfig::pcSmb21ReadOnly);
    CHECK(AppConfig::pcSmbAuthMode == QStringLiteral("random"));
    CHECK(AppConfig::pcStorageAutoMount);
    CHECK(AppConfig::pcDiskCleanup == AppConfig::PcDiskCleanup::Off);
    CHECK(!AppConfig::pcStorageReadOnly);
    CHECK(!AppConfig::filesystemReadOnly);
    CHECK(AppConfig::filesystemNamespaceWrite);
    CHECK(AppConfig::keepPhysScreenOff == false);
    CHECK(AppConfig::syncWindowCreation);
    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 8.0));
    CHECK(qFuzzyCompare(AppConfig::maxFps, 30.0));
    CHECK(AppConfig::maxSize == 0);
    CHECK(AppConfig::appSortKey == AppConfig::AppSortKey::Name);
    // 外观默认跟随系统：系统是什么就跟着什么，别把用户锁死在某个固定色里。
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::System);
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::Default);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#0067C0"));
    CHECK(AppConfig::language == AppConfig::Language::System);
    // 声音没有总开关；链路选择默认 auto（按设备 Android 版本决定）。
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Auto);
    CHECK(AppConfig::windowsKeyPassthrough == AppConfig::WindowsKeyPassthrough::Disabled);
    // 首次运行就要落盘：文件是配置项的唯一说明，用户得能看到能改。
    CHECK(QFile::exists(AppConfig::settingsFilePath()));

    // 文件里必须有可读可改的 appearance / audio 段（而不是只活在内存里）。
    QFile saved(AppConfig::settingsFilePath());
    CHECK(saved.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(saved.readAll());
    CHECK(text.contains(QStringLiteral("appearance:")));
    CHECK(text.contains(QStringLiteral("theme: system")));
    CHECK(text.contains(QStringLiteral("accent: default")));
    CHECK(text.contains(QStringLiteral("accentColor:")));
    CHECK(text.contains(QStringLiteral("language: system")));
    CHECK(text.contains(QStringLiteral("audio:")));
    CHECK(text.contains(QStringLiteral("backend: auto")));
    CHECK(text.contains(QStringLiteral("windowsKeyPassthrough: disabled")));
}

// -----------------------------------------------------------------------------
//  2) 往返：save() -> 清空内存 -> load()
// -----------------------------------------------------------------------------
void testRoundTrip()
{
    qInfo("[2] 保存后重新读取");
    resetEnvironment();

    AppConfig::gpuRendering = false;
    AppConfig::preserveDisplayOnEncoderLimit = false;
    AppConfig::videoBitRateMbps = 6.5;
    AppConfig::maxFps = 45.0;
    AppConfig::maxSize = 1440;
    AppConfig::keepPhysScreenOff = true;
    AppConfig::syncWindowCreation = false;
    AppConfig::preventSoftKeyboard = false;
    AppConfig::disableImeOnConnect = true;
    AppConfig::forwardLocalIme = false;
    AppConfig::framePerformanceLog = true;
    AppConfig::activityEventLog = false;
    AppConfig::clipboardSync = false;
    AppConfig::mountFilesystem = false;
    AppConfig::filesystemAutoMount = false;
    const QJsonObject nodes{{QStringLiteral("资料"), QStringLiteral("C:/Joe's # files")},
                            {QStringLiteral("d"), QStringLiteral("D:/")}};
    AppConfig::pcStorageNodes = nodes;
    AppConfig::pcStorageDefaultDiskMode = true;
    AppConfig::pcSmb21ReadOnly = true;
    AppConfig::pcSmbAuthMode = QStringLiteral("fixed");
    AppConfig::pcStorageAutoMount = false;
    AppConfig::pcStorageReadOnly = true;
    AppConfig::filesystemReadOnly = true;
    AppConfig::appSortKey = AppConfig::AppSortKey::SystemFirst;
    AppConfig::appSortDescending = true;
    AppConfig::appearanceTheme = AppConfig::AppearanceTheme::Dark;
    AppConfig::appearanceAccent = AppConfig::AppearanceAccent::System;
    AppConfig::appearanceAccentCustom = QStringLiteral("#12AB34");
    AppConfig::language = AppConfig::Language::English;
    AppConfig::audioBackend = AppConfig::AudioBackend::Sndcpy;
    AppConfig::audioRoutes = {3, 0, 2};
    AppConfig::syncSystemVolume = false;
    AppConfig::rootShortcutLaunch = true;
    AppConfig::windowsKeyPassthrough = AppConfig::WindowsKeyPassthrough::Always;
    AppConfig::adbPath = QStringLiteral("D:/tools/platform-tools/adb.exe");
    AppConfig::save();

    CHECK(QFile::exists(AppConfig::settingsFilePath()));

    AppConfig::notificationSync = false;
    AppConfig::notificationRoot = false;
    AppConfig::notificationExcludedPackages.clear();
    // 把内存改回默认再读，能读回写进去的值才算真往返。
    resetGlobals();
    AppConfig::audioRoutes = {1, 2, 1};
    AppConfig::syncSystemVolume = true;
    AppConfig::forwardLocalIme = true;
    AppConfig::disableImeOnConnect = false;
    AppConfig::mountFilesystem = true;
    AppConfig::filesystemAutoMount = true;
    AppConfig::pcStorageNodes = {};
    AppConfig::pcStorageDefaultDiskMode = false;
    AppConfig::pcSmb21ReadOnly = false;
    AppConfig::pcSmbAuthMode = QStringLiteral("random");
    AppConfig::pcStorageAutoMount = true;
    AppConfig::pcStorageReadOnly = false;
    AppConfig::filesystemReadOnly = false;
    AppConfig::load();

    CHECK(AppConfig::notificationSync);
    CHECK(AppConfig::notificationRoot);
    CHECK(AppConfig::notificationExcludedPackages == QStringLiteral("example.one,example.two"));
    CHECK(AppConfig::gpuRendering == false);
    CHECK(AppConfig::preserveDisplayOnEncoderLimit == false);
    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 6.5));
    CHECK(qFuzzyCompare(AppConfig::maxFps, 45.0));
    CHECK(AppConfig::maxSize == 1440);
    CHECK(AppConfig::keepPhysScreenOff == true);
    CHECK(AppConfig::syncWindowCreation == false);
    CHECK(AppConfig::preventSoftKeyboard == false);
    CHECK(AppConfig::disableImeOnConnect == true);
    CHECK(!AppConfig::forwardLocalIme);
    CHECK(AppConfig::framePerformanceLog == true);
    CHECK(AppConfig::activityEventLog == false);
    CHECK(AppConfig::clipboardSync == false);
    CHECK(!AppConfig::mountFilesystem);
    CHECK(!AppConfig::filesystemAutoMount);
    CHECK(AppConfig::pcStorageNodes == nodes);
    CHECK(AppConfig::pcStorageDefaultDiskMode);
    CHECK(AppConfig::pcSmb21ReadOnly);
    CHECK(AppConfig::pcSmbAuthMode == QStringLiteral("fixed"));
    CHECK(!AppConfig::pcStorageAutoMount);
    CHECK(AppConfig::pcStorageReadOnly);
    CHECK(AppConfig::filesystemReadOnly);
    CHECK(AppConfig::appSortKey == AppConfig::AppSortKey::SystemFirst);
    CHECK(AppConfig::appSortDescending == true);
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::Dark);
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::System);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#12AB34"));
    CHECK(AppConfig::language == AppConfig::Language::English);
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Sndcpy);
    CHECK(!AppConfig::syncSystemVolume);
    CHECK(AppConfig::rootShortcutLaunch);
    CHECK(AppConfig::windowsKeyPassthrough == AppConfig::WindowsKeyPassthrough::Always);
    CHECK(AppConfig::audioRoutes[0] == 3);
    CHECK(AppConfig::audioRoutes[1] == 0);
    CHECK(AppConfig::audioRoutes[2] == 2);
    CHECK(AppConfig::adbPath == QStringLiteral("D:/tools/platform-tools/adb.exe"));
    for (const auto mode : {AppConfig::PcDiskCleanup::Off, AppConfig::PcDiskCleanup::EmptyDirectories,
                            AppConfig::PcDiskCleanup::All}) {
        AppConfig::pcDiskCleanup = mode;
        AppConfig::save();
        AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::Off;
        AppConfig::load();
        CHECK(AppConfig::pcDiskCleanup == mode);
    }
    writeSettingsFile("filesystem:\n  pcDiskCleanup: unknown\n");
    AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::All;
    AppConfig::load();
    CHECK(AppConfig::pcDiskCleanup == AppConfig::PcDiskCleanup::Off);

    for (const auto [text, mode] : {
             std::pair{"disabled", AppConfig::WindowsKeyPassthrough::Disabled},
             std::pair{"fullscreen", AppConfig::WindowsKeyPassthrough::FullscreenOnly},
             std::pair{"always", AppConfig::WindowsKeyPassthrough::Always}}) {
        writeSettingsFile(QByteArray("keyboard:\n  windowsKeyPassthrough: ") + text + "\n");
        AppConfig::load();
        CHECK(AppConfig::windowsKeyPassthrough == mode);
    }
    writeSettingsFile("keyboard:\n  windowsKeyPassthrough: typo\n");
    AppConfig::load();
    CHECK(AppConfig::windowsKeyPassthrough == AppConfig::WindowsKeyPassthrough::Disabled);
}

// -----------------------------------------------------------------------------
//  2c) 音频链路：backend 能读回，认不出的退回 auto
// -----------------------------------------------------------------------------
void testAudioBackend()
{
    qInfo("[2c] 音频链路");

    resetEnvironment();
    writeSettingsFile(QByteArray("audio:\n  backend: sndcpy\n"));
    AppConfig::load();
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Sndcpy);

    writeSettingsFile(QByteArray("audio:\n  backend: scrcpy\n"));
    AppConfig::load();
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Scrcpy);

    // 错别字不能让用户卡死在某条链路上 —— 退回 auto。
    writeSettingsFile(QByteArray("audio:\n  backend: magic\n"));
    AppConfig::load();
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Auto);

    // 老配置（含已经删掉的 forward 键）没有 backend：默认 auto。
    resetEnvironment();
    writeSettingsFile(QByteArray("audio:\n  forward: false\n"));
    AppConfig::load();
    CHECK(AppConfig::audioBackend == AppConfig::AudioBackend::Auto);
}

// -----------------------------------------------------------------------------
//  2d) 外观偏好：三个值都能读回，认不出的退回"跟随系统"
// -----------------------------------------------------------------------------
void testAppearanceTheme()
{
    qInfo("[2b] 外观偏好");

    resetEnvironment();
    writeSettingsFile(QByteArray("appearance:\n  theme: light\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::Light);

    writeSettingsFile(QByteArray("appearance:\n  theme: DARK\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::Dark);

    writeSettingsFile(QByteArray("appearance:\n  theme: system\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::System);

    // 错别字不能让用户卡在某个固定色里 —— 退回跟随系统。
    writeSettingsFile(QByteArray("appearance:\n  theme: purple\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::System);

    // 老配置（没有这个键）同样退回跟随系统。
    resetEnvironment();
    writeSettingsFile(QByteArray("video:\n  bitrateMbps: 9\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceTheme == AppConfig::AppearanceTheme::System);
}

// -----------------------------------------------------------------------------
//  2d) 主题色：三个值都能读回，色值只认 #RRGGBB，写坏了退回默认蓝
// -----------------------------------------------------------------------------
void testAppearanceAccent()
{
    qInfo("[2d] 主题色偏好");

    resetEnvironment();
    writeSettingsFile(QByteArray("appearance:\n  accent: system\n  accentColor: \"#12ab34\"\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::System);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#12AB34"));

    writeSettingsFile(QByteArray("appearance:\n  accent: CUSTOM\n  accentColor: \"#0F6CBD\"\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::Custom);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#0F6CBD"));

    // 错别字 + 坏色值：都退回默认（默认蓝），别让无效颜色进主题。
    writeSettingsFile(QByteArray("appearance:\n  accent: purple\n  accentColor: \"#zzzzzz\"\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::Default);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#0067C0"));

    // 老配置没有这两个键：同样退回默认。
    resetEnvironment();
    writeSettingsFile(QByteArray("appearance:\n  theme: light\n"));
    AppConfig::load();
    CHECK(AppConfig::appearanceAccent == AppConfig::AppearanceAccent::Default);
    CHECK(AppConfig::appearanceAccentCustom == QStringLiteral("#0067C0"));
}

// -----------------------------------------------------------------------------
//  2e) 界面语言：system / zh_CN / en 都能读回，认不出的退回跟随系统
// -----------------------------------------------------------------------------
void testLanguage()
{
    qInfo("[2e] 界面语言");

    resetEnvironment();
    writeSettingsFile(QByteArray("appearance:\n  language: zh_CN\n"));
    AppConfig::load();
    CHECK(AppConfig::language == AppConfig::Language::Chinese);

    writeSettingsFile(QByteArray("appearance:\n  language: en\n"));
    AppConfig::load();
    CHECK(AppConfig::language == AppConfig::Language::English);

    writeSettingsFile(QByteArray("appearance:\n  language: system\n"));
    AppConfig::load();
    CHECK(AppConfig::language == AppConfig::Language::System);

    writeSettingsFile(QByteArray("appearance:\n  language: klingon\n"));
    AppConfig::load();
    CHECK(AppConfig::language == AppConfig::Language::System);

    // 老配置没有这个键：默认跟随系统。
    resetEnvironment();
    writeSettingsFile(QByteArray("appearance:\n  theme: dark\n"));
    AppConfig::load();
    CHECK(AppConfig::language == AppConfig::Language::System);
}

// -----------------------------------------------------------------------------
//  3) 手工编辑：注释、引号、yes/no、缺键 -> 缺键退回默认
// -----------------------------------------------------------------------------
void testHandEditedFile()
{
    qInfo("[3] 手工编辑的 YAML");
    resetEnvironment();

    writeSettingsFile(QByteArray(
        "# 手工编辑\n"
        "adb:\n"
        "  executable: D:\\tools\\platform-tools\\adb.exe\n"
        "rendering:\n"
        "  gpu: no            # 关掉 GPU\n"
        "video:\n"
        "  bitrateMbps: 12\n"
        "keyboard:\n"
        "  preventSoftKeyboard: yes\n"
        "clipboard:\n"
        "  sync: 'off'\n"
        "apps:\n"
        "  sortBy: package\n"
        "  sortDescending: yes\n"));

    AppConfig::load();

    CHECK(AppConfig::gpuRendering == false);
    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 12.0));
    CHECK(AppConfig::preventSoftKeyboard == true);
    CHECK(AppConfig::clipboardSync == false);
    CHECK(AppConfig::appSortKey == AppConfig::AppSortKey::Package);
    CHECK(AppConfig::appSortDescending == true);
    CHECK(AppConfig::adbPath == QStringLiteral("D:\\tools\\platform-tools\\adb.exe"));

    // 老文件（这里没有 schemaVersion）读完要补写一次，新增的键才会出现在文件里。
    {
        QFile file(AppConfig::settingsFilePath());
        CHECK(file.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(file.readAll());
        CHECK(text.contains(QStringLiteral("schemaVersion:")));
        CHECK(text.contains(QStringLiteral("executable:")));
    }
    // 文件里没有的键退回默认值，而不是留着上一轮设置的脏值。
    CHECK(qFuzzyCompare(AppConfig::maxFps, 30.0));
    CHECK(AppConfig::maxSize == 0);
    CHECK(AppConfig::activityEventLog == false);
    // 老配置没有这个键：默认开启，新功能不必让每个人先去设置里点一下。
    CHECK(AppConfig::syncWindowCreation);
}

// -----------------------------------------------------------------------------
//  4) 坏值：认不出来的值不崩，退回默认
// -----------------------------------------------------------------------------
void testMalformedValues()
{
    qInfo("[4] 坏值退回默认");
    resetEnvironment();

    writeSettingsFile(QByteArray(
        "video:\n"
        "  bitrateMbps: 不是数字\n"
        "  maxFps:\n"
        "keyboard:\n"
        "  preventSoftKeyboard: 也许\n"
        "apps:\n"
        "  sortBy: 随便写的\n"
        "adb:\n"
        "  executable:\n"));

    AppConfig::load();

    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 8.0));
    CHECK(qFuzzyCompare(AppConfig::maxFps, 30.0));
    CHECK(AppConfig::preventSoftKeyboard);
    // 认不出的排序键退回"按名称"，而不是让列表顺序变成随机的。
    CHECK(AppConfig::appSortKey == AppConfig::AppSortKey::Name);
    // 空的 adb 路径等于"没说"，退回默认的裸文件名（走 PATH）。
    CHECK(AppConfig::adbPath == QStringLiteral("adb.exe"));
}

// -----------------------------------------------------------------------------
//  5) 文件优先：手改的 YAML 覆盖内存里的旧值，且不存在的键退回默认
// -----------------------------------------------------------------------------
void testFileIsSourceOfTruth()
{
    qInfo("[5] 文件是唯一事实来源");
    resetEnvironment();

    writeSettingsFile(QByteArray("video:\n  bitrateMbps: 9\n"));
    AppConfig::load();
    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 9.0));

    // 再改一次文件，重新读必须跟着变（而不是把第一次的值留在内存里）。
    writeSettingsFile(QByteArray("video:\n  bitrateMbps: 3\n  maxFps: 24\n"));
    AppConfig::load();
    CHECK(qFuzzyCompare(AppConfig::videoBitRateMbps, 3.0));
    CHECK(qFuzzyCompare(AppConfig::maxFps, 24.0));
    // 这次文件里没有 maxSize：退回默认 0，而不是留着上一轮的脏值。
    CHECK(AppConfig::maxSize == 0);
}

void testTemporaryDebugFlags()
{
    resetEnvironment();
    AppConfig::load();
    CHECK(!AppConfig::applyDebugOverrides(QStringLiteral("D_AUDIO,invalid")).isEmpty());
    CHECK(!AppConfig::audioDebugLog);
    CHECK(AppConfig::applyDebugOverrides(QStringLiteral("D_IME,D_DEVICE")).isEmpty());
    CHECK(AppConfig::imeDebugLog && AppConfig::deviceDebugLog);
    AppConfig::save();
    AppConfig::load();
    CHECK(!AppConfig::imeDebugLog && !AppConfig::deviceDebugLog);
    AppConfig::applyDebugOverrides(QStringLiteral("D_IME,D_DEVICE"));
    AppConfig::saveDebugSetting(AppConfig::imeDebugLog, true);
    AppConfig::load();
    CHECK(AppConfig::imeDebugLog && !AppConfig::deviceDebugLog);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    qInstallMessageHandler(messageHandler);

    // 把 QStandardPaths 指到临时目录，绝不碰真实用户配置。
    QStandardPaths::setTestModeEnabled(true);
    qInfo() << "配置目录:" << QFileInfo(AppConfig::settingsFilePath()).absolutePath();

    testDefaults();
    testRoundTrip();
    testAppearanceTheme();
    testAppearanceAccent();
    testLanguage();
    testAudioBackend();
    testHandEditedFile();
    testMalformedValues();
    testFileIsSourceOfTruth();
    testTemporaryDebugFlags();

    qInfo().noquote() << QStringLiteral("%1 项断言，%2 项失败")
                             .arg(g_checks)
                             .arg(g_failures);
    qInfo().noquote() << (g_failures == 0 ? QStringLiteral("RESULT=OK")
                                          : QStringLiteral("RESULT=FAIL"));
    return g_failures == 0 ? 0 : 1;
}
