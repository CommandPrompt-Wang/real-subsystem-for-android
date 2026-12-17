// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef DEVICESTATE_H
#define DEVICESTATE_H

#include <QString>

/**
 * “设备还连着吗”的文本判定。
 *
 * ## 为什么非得靠文本
 *
 * 断开有两种来源，两种都**没有**结构化的错误码可以判：
 *
 *   · adb 命令失败 —— 退出码对所有错误都是 1，真正的原因只在 stderr 原文里
 *     （实测：`adb.exe: device 'NOPE0000' not found`）；
 *   · scrcpy 会话结束 —— `finished(reason)` 给的是我们自己拼的中文句子
 *     （"设备端断开了连接" / "socket 错误：The remote host closed the connection"）。
 *
 * 所以只能按文本认。把这件事单独拆出来（而不是散在几个文件里各写一套子串判断），
 * 是为了：能脱离真机单测（tests/devicestate）、两边文案一致、以及**负例能被钉死** ——
 * 误报一条"设备已断开"比不报更糟。
 *
 * ## 两个函数的边界
 *
 *   · adbGoneReason()     —— 给 **adb 命令输出/错误** 用（扫描、图标导出、推送 jar…）
 *   · sessionGoneReason() —— 给 **scrcpy 会话结束原因** 用（socket 被对端关闭）
 *
 * 返回值是**给人看的一句短原因**，认不出返回空串 —— 调用方据此决定"报断开"还是
 * "走原来那条错误提示"。
 */
namespace DeviceState {

/// adb 命令输出里的“这台设备不在了”；认不出返回空串。
///
/// 认的是这几类（实测/文档确认过的 adb 原文，大小写不敏感）：
///
///     adb.exe: device 'NOPE0000' not found      目标序列号已经不在 adb 列表里
///     adb: no devices/emulators found           adb server 手里一台设备都没有
///     adb.exe: device offline                   设备还在列表里，但传输断了
///     adb.exe: error: closed                    命令跑到一半连接被关掉
///
/// **刻意不认**：`failed to start daemon` / `cannot connect to daemon`（adb 自身挂了，
/// 调用方有专门的处置建议）、`unauthorized`（需要用户在设备上点授权，语义不同）。
QString adbGoneReason(const QString& text);

/// scrcpy 会话结束原因里的“对端把连接关了”；认不出返回空串。
///
/// 认的是：
///
///     设备端断开了连接                           QTcpSocket::disconnected（scrcpyconnection.cpp）
///     socket 错误：The remote host closed the connection
///     socket 错误：Connection reset by peer
///
/// ⚠️ 启动阶段的 `Connection refused`（服务端还没起、端口没开）**不算** —— 那是
/// "连不上"，不是"连着时断了"。调用方还会再加一道"是否已经进入 Streaming"的判断。
QString sessionGoneReason(const QString& text);

/// `adb -s <serial> get-state` 输出/错误里的“这台设备现在不可用”；健康或认不出返回空串。
///
/// 供设备树监听（DeviceWatcher）用：USB 插拔后查一次状态，只有明确不可用才报断开。
///
/// 认的是：
///     device                 → 空串（健康）
///     offline                → "设备已离线"
///     unknown                → "设备状态未知"
///     device 'X' not found   → "设备已从系统移除"
///
/// **刻意不认**：`failed to start daemon` / `cannot connect to daemon`（adb 自身问题）、
/// `unauthorized`（等用户授权，语义不同）、空输出（未知）。
QString deviceStateGoneReason(const QString& text);

/// “这次操作该打给哪台设备”的唯一规则：**活动会话优先，其次当前选择**。
///
/// 为什么要有这个函数（而不是各调用点自己写一串 if）：
///
///   · `ScrcpyConnection::teardown()` **不清 `m_serial`** —— 只看"序列号非空"就会把
///     一次失败会话的旧设备钉死，之后所有 adb 操作都打给它（实测：切到另一台设备后
///     刷新，扫描仍然打给已经拔掉的那台）；
///   · 所以必须先看 `isActive()`（state != Idle）才算"正在用这台"；
///   · 没有活动会话时，用户在下拉框里选的那台（selectedSerial）才是当前设备。
///
/// 两者都为空返回空串，调用方据此决定"还没定设备"（比如退回 `adb devices` 取第一台）。
QString targetSerial(const QString& activeSessionSerial, const QString& selectedSerial);

} // namespace DeviceState

#endif // DEVICESTATE_H
