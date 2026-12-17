// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef DEVICECAPS_H
#define DEVICECAPS_H

#include <QSize>
#include <QString>
#include <QVector>

/**
 * “功能完整性”抽屉：把设备能力实测结果翻译成给人看的行。
 *
 * ## 为什么单独拆出来
 *
 * 判定全是"SDK 门槛 + 一个探测结果"的纯逻辑，放在 HomePage 里既难测也容易和
 * 界面代码搅在一起。这里只做两件事：
 *
 *   · parseProbe()  —— 把探测命令输出的 CAP_* 标记行解析成 Info；
 *   · evaluate()    —— 把 Info 翻译成 {项目, 能力, 级别} 列表。
 *
 * 两件事都是纯函数，tests/devicecaps 不碰界面、不碰真机。
 *
 * ## 级别
 *
 *   Ok   → ✅（当前设备可用）
 *   Warn → ⚠️（能用，但能力受限，比如声音只能混合输出）
 *   Bad  → ❌（当前设备不可用）
 */
namespace DeviceCaps {

enum class Level {
    Ok,
    Warn,
    Bad,
};

/// 探测得到的原始能力数据。
struct Info {
    bool sdkKnown = false;
    int sdk = -1;
    QString primaryAbi;
    bool filesystemHostAvailable = false;
    bool filesystemMounted = false;
    bool pcStorageHostAvailable = false;
    bool pcSmbForwarding = false;
    bool pcDiskMounted = false;
    bool pcDiskWritable = false;

    QSize screenSize;          // wm size（物理分辨率）
    int density = 0;           // wm density
    bool hasUiautomator = false;
    bool hasUhid = false;
    double refreshRate = 0.0;  // dumpsys display 的 renderFrameRate
    double maxRefreshRate = 0.0;

    /// 来自设置项（不是探测），用于声音 / 分辨率两行的判定。
    bool forceMixAudio = false;
    int maxSize = 0;           // 0 = 不限制
};

struct Row {
    QString name;
    QString ability;
    Level level = Level::Bad;
    /// 该行是否受“设置”控制（界面会把“设置”渲染成可点击链接）。
    bool linkToSettings = false;
};

/// 把探测输出里的 `CAP_*=` 行解析成 Info；缺行/坏值都按"未知"处理。
Info parseProbe(const QString& output);

/// 把 Info 翻译成界面行（顺序固定）。
QVector<Row> evaluate(const Info& info);

} // namespace DeviceCaps

#endif // DEVICECAPS_H
