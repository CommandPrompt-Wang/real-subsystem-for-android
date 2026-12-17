// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

// =============================================================================
//  设备断开文本判定测试
//
//  这个判定决定"要不要弹一条‘设备已断开’" —— 误报比漏报更糟，所以正例和负例
//  同等重要，两个方向都要钉住：
//
//    1. adb 那边：device not found / no devices / offline / error: closed；
//    2. 会话那边：设备端断开了连接 / remote host closed / connection reset；
//    3. 负例：adb 自己挂了（daemon）、启动阶段连不上（refused）、超时、取消、
//       找不到 jar —— 这些都**不能**被说成设备断开。
//
//  纯 Qt Core，不碰真机。
// =============================================================================
#include <QDebug>
#include <QString>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>

#include "devicestate.h"
#include "tests/testconfig.h"

namespace {

int g_failures = 0;
int g_checks = 0;

/// 本测试用到的本机私有值，见 testconfig.local / README“测试配置”。
const QStringList kRequiredKeys{
    QStringLiteral("adb_gone_serial"),
    QStringLiteral("adb_gone_tcp_serial"),
};

/// 同 tests/appconfig：不让 Qt 把输出转投 OutputDebugString。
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

/// 断言文本在运行时才拼出来（含 testconfig.local 里的值），不能走字面量宏。
void checkText(bool ok, const QString& what, int line)
{
    ++g_checks;
    if (!ok)
    {
        ++g_failures;
        qWarning("  FAIL  第 %d 行: %s", line, qUtf8Printable(what));
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_HIT(fn, text) check(!(fn)(QStringLiteral(text)).isEmpty(), "命中: " text, __LINE__)
#define CHECK_MISS(fn, text) check((fn)(QStringLiteral(text)).isEmpty(), "不命中: " text, __LINE__)
#define CHECK_HIT_TEXT(fn, text) checkText(!(fn)(text).isEmpty(), QStringLiteral("命中: ") + (text), __LINE__)

// -----------------------------------------------------------------------------
//  1) adb 侧：设备真的不在了
// -----------------------------------------------------------------------------
void testAdbGone()
{
    qInfo("[1] adb 侧正例");

    // 本机实测原文；序列号与无线地址来自 testconfig.local
    const QString serial = testconfig::value(QStringLiteral("adb_gone_serial"));
    const QString tcpSerial = testconfig::value(QStringLiteral("adb_gone_tcp_serial"));

    CHECK_HIT(DeviceState::adbGoneReason, "adb.exe: device 'NOPE0000' not found");
    CHECK_HIT_TEXT(DeviceState::adbGoneReason,
                   QStringLiteral("adb: device '%1' not found\n").arg(serial));
    // TCP 设备的序列号带点和冒号
    CHECK_HIT_TEXT(DeviceState::adbGoneReason,
                   QStringLiteral("adb.exe: device '%1' not found").arg(tcpSerial));
    CHECK_HIT(DeviceState::adbGoneReason, "adb: no devices/emulators found");
    CHECK_HIT(DeviceState::adbGoneReason, "adb.exe: device offline");
    CHECK_HIT(DeviceState::adbGoneReason, "adb.exe: error: closed");
    // adb 在 push 失败时会把几层错误拼在一起
    CHECK_HIT(DeviceState::adbGoneReason,
              "adb: error: failed to get feature set: device 'A1' not found");

    // 原因句要能直接贴进提示条：非空且不夹 adb 前缀
    const QString reason = DeviceState::adbGoneReason(
        QStringLiteral("adb.exe: device 'NOPE0000' not found"));
    CHECK(!reason.contains(QStringLiteral("adb.exe")));
}

// -----------------------------------------------------------------------------
//  2) adb 侧：别的问题，不能误报成断开
// -----------------------------------------------------------------------------
void testAdbNegatives()
{
    qInfo("[2] adb 侧负例");

    CHECK_MISS(DeviceState::adbGoneReason, "failed to start daemon: cannot connect to daemon");
    CHECK_MISS(DeviceState::adbGoneReason, "adb 执行失败（超时）：10 秒内没有结果");
    CHECK_MISS(DeviceState::adbGoneReason, "已取消");
    CHECK_MISS(DeviceState::adbGoneReason, "adb.exe: error: cannot bind listener: Address already in use");
    CHECK_MISS(DeviceState::adbGoneReason, "找不到 scrcpy-server jar：C:/x/scrcpy-server-v4.1");
    // 未授权要用户去设备上点一下，语义不同 —— 不报"断开"
    CHECK_MISS(DeviceState::adbGoneReason,
               "adb.exe: device unauthorized. Please check the confirmation dialog on your device.");
    CHECK_MISS(DeviceState::adbGoneReason, "");
}

// -----------------------------------------------------------------------------
//  3) 会话侧：对端把连接关了
// -----------------------------------------------------------------------------
void testSessionGone()
{
    qInfo("[3] 会话侧正例");

    CHECK_HIT(DeviceState::sessionGoneReason, "设备端断开了连接");
    CHECK_HIT(DeviceState::sessionGoneReason,
              "socket 错误：The remote host closed the connection");
    CHECK_HIT(DeviceState::sessionGoneReason, "socket 错误：Connection reset by peer");
    CHECK_HIT(DeviceState::sessionGoneReason, "socket 错误：远程主机强迫关闭了一个现有的连接");

    CHECK(DeviceState::sessionGoneReason(QStringLiteral("设备端断开了连接"))
          == QStringLiteral("设备端关闭了连接"));
}

// -----------------------------------------------------------------------------
//  4) 会话侧：启动阶段连不上 ≠ 连着的断了
// -----------------------------------------------------------------------------
void testSessionNegatives()
{
    qInfo("[4] 会话侧负例");

    CHECK_MISS(DeviceState::sessionGoneReason, "socket 错误：Connection refused");
    CHECK_MISS(DeviceState::sessionGoneReason, "推送 server 失败：adb 执行失败（非零退出码）");
    CHECK_MISS(DeviceState::sessionGoneReason, "超时（90 秒）");
    CHECK_MISS(DeviceState::sessionGoneReason, "找不到 scrcpy-server jar");
    CHECK_MISS(DeviceState::sessionGoneReason, "");
}

// -----------------------------------------------------------------------------
//  7) 目标设备优先级：活动会话 > 当前选择
// -----------------------------------------------------------------------------
void testTargetSerial()
{
    qInfo("[7] 目标设备优先级");

    // 正在连/正在投的那台最可信
    CHECK(DeviceState::targetSerial(QStringLiteral("A1"), QStringLiteral("B2"))
          == QStringLiteral("A1"));
    // 没有活动会话：用户在下拉框里选的那台
    CHECK(DeviceState::targetSerial(QString(), QStringLiteral("B2")) == QStringLiteral("B2"));
    // 都没有：空（调用方退回 adb devices 取第一台）
    CHECK(DeviceState::targetSerial(QString(), QString()).isEmpty());
    // 脏输入：顺手 trim，别让空白串被当成合法序列号
    CHECK(DeviceState::targetSerial(QStringLiteral("  "), QStringLiteral(" B2 "))
          == QStringLiteral("B2"));
}

// -----------------------------------------------------------------------------
//  8) 设备树监听：get-state 结果判定
// -----------------------------------------------------------------------------
void testDeviceStateGone()
{
    qInfo("[8] get-state 判定");

    // 健康：不报
    CHECK_MISS(DeviceState::deviceStateGoneReason, "device");
    CHECK_MISS(DeviceState::deviceStateGoneReason, "");
    // adb 自身问题：不报
    CHECK_MISS(DeviceState::deviceStateGoneReason, "adb: failed to start daemon: error initializing");
    CHECK_MISS(DeviceState::deviceStateGoneReason, "adb.exe: cannot connect to daemon");
    // 等用户授权 / bootloader：语义不同，不报
    CHECK_MISS(DeviceState::deviceStateGoneReason, "unauthorized");
    CHECK_MISS(DeviceState::deviceStateGoneReason, "bootloader");

    // 明确不可用：给出原因
    CHECK(DeviceState::deviceStateGoneReason(QStringLiteral("offline"))
          == QStringLiteral("设备已离线"));
    CHECK(DeviceState::deviceStateGoneReason(QStringLiteral("unknown"))
          == QStringLiteral("设备状态未知"));
    CHECK(DeviceState::deviceStateGoneReason(QStringLiteral("error: device 'A1' not found"))
          == QStringLiteral("设备已从系统移除"));
    CHECK(DeviceState::deviceStateGoneReason(QStringLiteral("adb.exe: device 'A1' not found"))
          == QStringLiteral("设备已从系统移除"));
}

} // namespace

int main()
{
    qInstallMessageHandler(messageHandler);

    qInfo("设备断开文本判定测试");

    QString configError;
    if (!testconfig::load(&configError) || !testconfig::require(kRequiredKeys, &configError))
    {
        qCritical().noquote() << configError;
        return 2;
    }

    testAdbGone();
    testAdbNegatives();
    testSessionGone();
    testSessionNegatives();
    testTargetSerial();
    testDeviceStateGone();

    qInfo().noquote() << QStringLiteral("%1 项断言，%2 项失败")
                             .arg(g_checks)
                             .arg(g_failures);
    qInfo().noquote() << (g_failures == 0 ? QStringLiteral("RESULT=OK")
                                          : QStringLiteral("RESULT=FAIL"));
    return g_failures == 0 ? 0 : 1;
}
