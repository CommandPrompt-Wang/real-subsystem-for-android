// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SETTINGSPAGE_H
#define SETTINGSPAGE_H

#include "ElaScrollPage.h"
#include "linkedconnections.h"
#include "widgets/drawerrow.h"

#include <QVector>

class ElaDoubleSpinBox;
class ElaToggleSwitch;
class QWidget;
class ElaDrawerArea;
class ElaComboBox;
class ElaPushButton;
class ElaLineEdit;
class ElaRadioButton;
class ElaText;
class QHBoxLayout;
class AdbCommand;
class QProcess;

class SettingsPage : public ElaScrollPage
{
    Q_OBJECT

public:
    explicit SettingsPage(QWidget* parent = nullptr);
    ~SettingsPage() override;
    void syncFilesystemPreferences();

signals:
    void pcStorageNodesChanged();
    void pcSmbCredentialsChanged();
    void filesystemPreferencesChanged();

private:
    /// 条目说明文字：统一 12px + 灰色（与投屏页包名同色），并登记以便主题切换时重刷。
    ElaText* detailText(const QString& text, QWidget* parent = nullptr);

    /// 抽屉里的一行（见 widgets/drawerrow.h）。说明那行一律预留，各行基线才对得上。
    DrawerRow::Row addDrawerRow(ElaDrawerArea* drawer, const QString& title,
                                const QString& description = QString());

    QWidget* m_content{nullptr};
    QVector<ElaText*> m_detailLabels;
    ElaDoubleSpinBox* m_numBitRate{nullptr};
    ElaDoubleSpinBox* m_numMaxFps{nullptr};
    ElaDoubleSpinBox* m_numMaxSize{nullptr};
    ElaToggleSwitch* m_swGpuRendering{nullptr};
    ElaToggleSwitch* m_swPreserveDisplayOnEncoderLimit{nullptr};
    ElaToggleSwitch* m_swPreventSoftKeyboard{nullptr};
    ElaToggleSwitch* m_swKeymapPause{nullptr};
    ElaToggleSwitch* m_swSyncWindowCreation{nullptr};
    ElaDrawerArea* m_drawerDebug{nullptr};
    ElaDrawerArea* m_drawerWindowMemory{nullptr};
    ElaToggleSwitch* m_swFramePerformanceLog{nullptr};
    ElaToggleSwitch* m_swActivityEventLog{nullptr};
    ElaToggleSwitch* m_swImeLog{nullptr};
    ElaToggleSwitch* m_swAudioLog{nullptr};
    ElaToggleSwitch* m_swDeviceLog{nullptr};
    ElaToggleSwitch* m_swClipboardSync{nullptr};
    ElaToggleSwitch* m_swFilesystemAutoMount{nullptr};
    ElaToggleSwitch* m_swFilesystemReadOnly{nullptr};
    ElaToggleSwitch* m_swFilesystemNamespaceWrite{nullptr};
    /// “强制使用 sndcpy”：勾上 = audioBackend::Sndcpy，否则 Auto。
    ElaToggleSwitch* m_swForceSndcpy{nullptr};
    ElaToggleSwitch* m_swForceMixAudio{nullptr};

    /// EnableLinkedConnections：提权终端能不能访问当前用户映射的网络驱动器。
    /// 注册表读写在 LinkedConnections 里，这里只管按钮和状态文案。
    LinkedConnections m_linkedConnections;
    ElaText* m_linkedConnectionsDescription{nullptr};
    ElaPushButton* m_btLinkedConnections{nullptr};
    void updateLinkedConnectionsState();
    QString linkedConnectionsText() const;
    void toggleLinkedConnections();
    ElaComboBox* m_comboWindowMemorySerial{nullptr};
    ElaPushButton* m_btClearWindowMemory{nullptr};
    ElaPushButton* m_btClearAllWindowMemory{nullptr};
    ElaPushButton* m_btRefreshWindowMemory{nullptr};
    ElaDrawerArea* m_drawerAdbServer{nullptr};
    ElaPushButton* m_btRequestAdbRestart{nullptr};
    ElaPushButton* m_btKillAdbServer{nullptr};
    AdbCommand* m_adbRestartCommand{nullptr};
    AdbCommand* m_adbKillCommand{nullptr};
    QProcess* m_adbTaskkill{nullptr};

    ElaDrawerArea* m_drawerAdbPath{nullptr};
    ElaLineEdit* m_editAdbPath{nullptr};
    ElaPushButton* m_btBrowseAdb{nullptr};
    ElaPushButton* m_btTestAdb{nullptr};

    //  ------------------------------------------------------------------
    //   外观（跟随系统 / 深色 / 浅色）
    //  ------------------------------------------------------------------
    //
    // 三个单选由 ThemeController 统一保管：这里只负责"用户点了 → 告诉控制器"，
    // 以及"控制器说偏好变了（标题栏按钮）→ 回显"。真正的 eTheme 切换不在这里做。
    ElaDrawerArea* m_drawerAppearance{nullptr};
    ElaText* m_languageCurrent{nullptr};
    ElaRadioButton* m_radioThemeSystem{nullptr};
    ElaRadioButton* m_radioThemeDark{nullptr};
    ElaRadioButton* m_radioThemeLight{nullptr};
    ElaRadioButton* m_radioAccentDefault{nullptr};
    ElaRadioButton* m_radioAccentSystem{nullptr};
    ElaRadioButton* m_radioAccentCustom{nullptr};
    ElaPushButton* m_btAccentChoose{nullptr};

    /// 三个分区标题（投屏与设备 / 外观 / 数据与诊断）。
    ///
    /// 颜色是 stylesheet 写死的，不会自己跟主题走 —— 由 updateSectionTitleColors()
    /// 在构造与 themeModeChanged 时统一刷新。
    ElaText* m_sectionPicture{nullptr};
    ElaText* m_sectionScreen{nullptr};
    ElaText* m_sectionCompat{nullptr};
    ElaText* m_sectionAppearance{nullptr};    ElaText* m_sectionData{nullptr};
    void updateSectionTitleColors();

    /// 试跑 `adb version` 用的进程。和 m_adbTaskkill 分开：两者可能同时存在，
    /// 而且这个要读 stdout，不能共用一个 QProcess。
    QProcess* m_adbPathProbe{nullptr};

    QStringList m_wirelessSerials;
    bool m_pendingKillAdbServer{false};

    /// 弹“重启 adb 服务”确认框；kill=true 是 taskkill adb.exe，false 是 kill-server。
    ///
    /// 无线连接列表取 SessionBus 里 HomePage 刷新时发布的缓存，确认框不再现场扫设备。
    void showAdbRestartConfirm(bool kill);

    /// 把输入框里的 adb 路径规则化后写回输入框并持久化。返回规则化结果。
    ///
    /// 文件夹会自动补 adb.exe（见 Utils::resolveAdbExecutable）。
    QString commitAdbPath();

    /// 浏览：选 adb.exe 本身（文件对话框只列 adb.exe）。
    ///
    /// 输入框仍然接受文件夹（手输/粘贴），但浏览刻意只给文件 —— 选到别的 exe
    /// 没有任何意义，不如从入口就限死。
    void browseAdbPath();

    /// 测试：按当前输入试跑 `adb version`，通过才写进配置。
    void testAdbPath();
};

#endif // SETTINGSPAGE_H
