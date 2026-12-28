// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef APPCONFIG_H
#define APPCONFIG_H

#include <QString>
#include <QJsonObject>
#include <array>

// 配置保存在 AppConfigLocation/settings.yml，可手工编辑并在重启后生效。
namespace AppConfig {

/// 默认通过 PATH 查找，也可在设置中指定文件或所在目录。
inline QString adbPath = QStringLiteral("adb.exe");

/// 投屏后端。true = 优先硬件解码 + OpenGL，false = 软件解码 + CPU 绘制。
inline bool gpuRendering = true;

/// 编码受限时保留虚拟屏布局，仅等比缩小视频流。
inline bool preserveDisplayOnEncoderLimit = true;

/// 视频码率上限（Mbps）。
inline double videoBitRateMbps = 8.0;

/// ScreenCapture 最大帧率。0 表示不限制。
inline double maxFps = 30.0;

/// ScreenCapture 捕获画面最长边上限。0 表示不限制。
inline int maxSize = 0;

/// 启动投屏时保持设备物理屏幕熄灭。
inline bool keepPhysScreenOff = false;

/// 应用自己新建窗口（微信小程序、Edge 新窗口）时，自动补一路投屏窗口。
/// 关闭后新窗口留在原窗口里显示。
inline bool syncWindowCreation = true;

/// 使用 UHID 硬件键盘，阻止 Android 弹出软键盘。
inline bool preventSoftKeyboard = true;
/// 更强的阻止策略：设备有活动连接时直接禁用所有 Android 输入法，断开后恢复。
inline bool disableImeOnConnect = false;
inline bool forwardLocalIme = true;
/// 按键映射遇到 Android 可编辑文本框或本机输入法组字时暂停，退出编辑并释放仍按住的映射键后再恢复。
inline bool keymapPauseOnEditing = true;
/// Windows 键透传到投屏目标的时机：关闭 / 仅全屏 / 始终。
enum class WindowsKeyPassthrough
{
    Disabled,
    FullscreenOnly,
    Always
};
inline WindowsKeyPassthrough windowsKeyPassthrough = WindowsKeyPassthrough::Disabled;
inline bool rootShortcutLaunch = false;
// Mouse, pen, touch. -1 disables that source.
inline std::array<int, 3> inputTargets{0, 1, 2};

/// 调试日志：显示帧合成性能（网络收包、解码提交、帧间隔）。
inline bool framePerformanceLog = false;

/// 调试日志：虚拟屏 Activity/任务栈生命周期事件。
inline bool activityEventLog = false;

/// 强制混合所有音频输出，不按应用 UID 过滤。
inline bool forceMixAudio = false;
// Each row is a destination bit mask: Android=1, Windows system output=2.
inline std::array<int, 3> audioRoutes{1, 2, 1};
inline bool syncSystemVolume = true;

/// 调试日志：PC 输入法桥（焦点查询、回包、写文本）。
inline bool imeDebugLog = false;

/// 调试日志：音频管线（采集目标、开关、UID）。
inline bool audioDebugLog = false;

/// 调试日志：设备树变化（USB 插拔、get-state 结果）。
inline bool deviceDebugLog = false;
QString applyDebugOverrides(const QString& names);
void saveDebugSetting(bool& setting, bool enabled);


/// PC 与 Android 设备剪贴板双向共享。
inline bool clipboardSync = true;

/// 手机通知单向同步到 Windows。
inline bool notificationSync = false;
inline bool notificationRoot = false;
inline QString notificationExcludedPackages;

/// 启用手机文件系统挂载。
inline bool mountFilesystem = true;
inline bool filesystemAutoMount = true;

inline QString filesystemPath = QStringLiteral("/sdcard");
inline bool filesystemRoot = false;
inline bool pcStorageDefaultDiskMode = false;
inline QJsonObject pcStorageNodes;
inline bool pcStorageReadOnly = false;
inline bool pcSmb21ReadOnly = false;
inline QString pcSmbAuthMode = QStringLiteral("random");
inline bool pcStorageAutoMount = true;
enum class PcDiskCleanup { Off, EmptyDirectories, All };
inline PcDiskCleanup pcDiskCleanup = PcDiskCleanup::Off;

/// 调试选项：以只读方式挂载手机文件系统。
inline bool filesystemReadOnly = false;
inline bool filesystemNamespaceWrite = true;

/// ElaTheme 不监听系统主题，由 ThemeController 根据此偏好处理系统事件。
enum class AppearanceTheme
{
    System, ///< 跟随 Windows 应用深浅色（默认）
    Dark,   ///< 固定深色
    Light   ///< 固定浅色
};

inline AppearanceTheme appearanceTheme = AppearanceTheme::System;

/// 主题色（强调色）偏好：默认用 Ela 自带的蓝，或跟随 Windows 强调色，或自选。
enum class AppearanceAccent
{
    Default, ///< 应用默认蓝（Ela 主题色）
    System,  ///< 跟随 Windows 强调色
    Custom   ///< 用户自选颜色
};

inline AppearanceAccent appearanceAccent = AppearanceAccent::Default;

/// 自定义主题色，#RRGGBB。仅 appearanceAccent == Custom 时生效。
inline QString appearanceAccentCustom = QStringLiteral("#0067C0");

/// 界面语言偏好：跟随系统 UI 语言，或固定简体中文 / English。修改后需重启生效。
enum class Language
{
    System,  ///< 跟随系统（默认）
    Chinese, ///< 简体中文
    English  ///< English
};

inline Language language = Language::System;

/// Auto 按设备版本选择：Android 11+ 使用 scrcpy，Android 10 使用 sndcpy。
/// Android 9 及以下不支持音频转发；Scrcpy 强制模式只能通过配置文件设置。
enum class AudioBackend
{
    Auto,
    Scrcpy,
    Sndcpy
};

inline AudioBackend audioBackend = AudioBackend::Auto;

/// 应用列表的排序键。
enum class AppSortKey
{
    Name,        ///< 应用名，中文按拼音、数字按自然序
    Package,     ///< 包名（字母序）
    SystemFirst  ///< 系统应用在前，同类内仍按名称
};

inline AppSortKey appSortKey = AppSortKey::Name;

/// 独立于排序键的倒序选项。
inline bool appSortDescending = false;

/// 配置文件的绝对路径（settings.yml）。目录不存在时会创建。
QString settingsFilePath();

/// 读配置。文件不存在时按默认值写出一份。
void load();

/// 写配置。整份重写（QSaveFile 原子替换），失败时静默保留旧文件。
void save();

} // namespace AppConfig

#endif // APPCONFIG_H
