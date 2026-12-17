// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "adb/androidabi.h"
#include <QTemporaryDir>
#include <QFile>
// =============================================================================
//  “功能完整性”能力判定测试
//
//  判定全是"SDK 门槛 + 探测结果"的纯逻辑，误报（把不可用说成可用）比漏报更糟，
//  所以每个边界都要钉住：
//
//    1. 声音：28 ❌ / 29 仅 sndcpy / 30–32 混合 / 33+ 独立 / 强制混合；
//    2. 虚拟屏：29 起支持；
//    3. 输入法桥：26 起、且需要 uiautomator.jar；
//    4. UHID、分辨率、密度、刷新率、摄像头镜像（暂未实现）。
//
//  纯 Qt Core，不碰真机。
// =============================================================================
#include <QDebug>
#include <QString>
#include <QStringConverter>
#include <QTextStream>

#include <cstdio>

#include "devicecaps.h"

namespace {

int g_failures = 0;
int g_checks = 0;

/// 同 tests/devicestate：不让 Qt 把输出转投 OutputDebugString。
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

DeviceCaps::Info baseInfo(int sdk)
{
    DeviceCaps::Info info;
    info.sdkKnown = sdk > 0;
    info.sdk = sdk;
    info.screenSize = QSize(1280, 2772);
    info.density = 520;
    info.hasUiautomator = true;
    info.hasUhid = true;
    info.refreshRate = 60.0;
    return info;
}

QString rowAbility(const QVector<DeviceCaps::Row>& rows, const QString& name)
{
    for (const DeviceCaps::Row& row : rows)
    {
        if (row.name == name)
        {
            return row.ability;
        }
    }
    return QStringLiteral("<missing>");
}

DeviceCaps::Level rowLevel(const QVector<DeviceCaps::Row>& rows, const QString& name)
{
    for (const DeviceCaps::Row& row : rows)
    {
        if (row.name == name)
        {
            return row.level;
        }
    }
    return DeviceCaps::Level::Bad;
}

// -----------------------------------------------------------------------------
//  1) 声音：SDK 边界
// -----------------------------------------------------------------------------
void testSound()
{
    qInfo("[1] 声音");

    CHECK(rowAbility(DeviceCaps::evaluate(baseInfo(28)), QStringLiteral("声音"))
              .contains(QStringLiteral("无法使用")));
    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(28)), QStringLiteral("声音"))
          == DeviceCaps::Level::Bad);

    CHECK(rowAbility(DeviceCaps::evaluate(baseInfo(29)), QStringLiteral("声音"))
              .contains(QStringLiteral("sndcpy")));

    CHECK(rowAbility(DeviceCaps::evaluate(baseInfo(30)), QStringLiteral("声音"))
              .contains(QStringLiteral("混合")));
    CHECK(rowAbility(DeviceCaps::evaluate(baseInfo(32)), QStringLiteral("声音"))
              .contains(QStringLiteral("混合")));

    CHECK(rowAbility(DeviceCaps::evaluate(baseInfo(33)), QStringLiteral("声音"))
              .contains(QStringLiteral("独立控制")));
    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(33)), QStringLiteral("声音"))
          == DeviceCaps::Level::Ok);

    DeviceCaps::Info forced = baseInfo(36);
    forced.forceMixAudio = true;
    CHECK(rowAbility(DeviceCaps::evaluate(forced), QStringLiteral("声音"))
              .contains(QStringLiteral("已强制")));

    // SDK 未知：不能假装独立控制
    DeviceCaps::Info unknown;
    CHECK(rowLevel(DeviceCaps::evaluate(unknown), QStringLiteral("声音"))
          == DeviceCaps::Level::Warn);
}

// -----------------------------------------------------------------------------
//  2) 虚拟屏 / 输入法桥 / UHID
// -----------------------------------------------------------------------------
void testVirtualDisplayAndIme()
{
    qInfo("[2] 虚拟屏 / 输入法桥 / UHID");

    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(28)), QStringLiteral("虚拟屏"))
          == DeviceCaps::Level::Bad);
    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(29)), QStringLiteral("虚拟屏"))
          == DeviceCaps::Level::Ok);

    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(25)), QStringLiteral("输入法桥"))
          == DeviceCaps::Level::Bad);

    DeviceCaps::Info noUia = baseInfo(36);
    noUia.hasUiautomator = false;
    CHECK(rowLevel(DeviceCaps::evaluate(noUia), QStringLiteral("输入法桥"))
          == DeviceCaps::Level::Bad);
    CHECK(rowAbility(DeviceCaps::evaluate(noUia), QStringLiteral("输入法桥"))
              .contains(QStringLiteral("uiautomator")));

    DeviceCaps::Info noUhid = baseInfo(36);
    noUhid.hasUhid = false;
    CHECK(rowLevel(DeviceCaps::evaluate(noUhid), QStringLiteral("阻止软键盘"))
          == DeviceCaps::Level::Bad);

    CHECK(rowLevel(DeviceCaps::evaluate(baseInfo(36)), QStringLiteral("阻止软键盘"))
          == DeviceCaps::Level::Ok);
}

// -----------------------------------------------------------------------------
//  3) 屏幕参数 / 未实现项
// -----------------------------------------------------------------------------
void testScreenInfo()
{
    qInfo("[3] 屏幕参数");

    DeviceCaps::Info info = baseInfo(36);
    // 没有上限：只写分辨率，不带任何后缀
    const QString plain = rowAbility(DeviceCaps::evaluate(info), QStringLiteral("最大分辨率"));
    CHECK(plain == QStringLiteral("1280×2772"));

    // 有上限：带“受设置控制”，并标记成链接行
    info.maxSize = 1280;
    const QVector<DeviceCaps::Row> limited = DeviceCaps::evaluate(info);
    CHECK(rowAbility(limited, QStringLiteral("最大分辨率"))
              .contains(QStringLiteral("受设置控制")));
    for (const DeviceCaps::Row& row : limited)
    {
        if (row.name == QStringLiteral("最大分辨率"))
        {
            CHECK(row.linkToSettings);
        }
    }

    CHECK(rowAbility(DeviceCaps::evaluate(info), QStringLiteral("屏幕密度"))
              .contains(QStringLiteral("520 dpi")));
    CHECK(rowAbility(DeviceCaps::evaluate(info), QStringLiteral("刷新率"))
              .contains(QStringLiteral("60")));

    CHECK(rowAbility(DeviceCaps::evaluate(info), QStringLiteral("摄像头镜像"))
              .contains(QStringLiteral("暂未实现")));

    const QString phone = QStringLiteral("手机文件系统挂载");
    auto filesystem = DeviceCaps::parseProbe(QStringLiteral("CAP_ABI=arm64-v8a\n"));
    filesystem.filesystemHostAvailable = true;
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), phone) == QStringLiteral("✅ 支持"));
    filesystem.filesystemMounted = true;
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), phone).contains(QStringLiteral("已挂载")));
    filesystem.filesystemMounted = false;
    filesystem.primaryAbi = QStringLiteral("x86_64");
    CHECK(rowLevel(DeviceCaps::evaluate(filesystem), phone) == DeviceCaps::Level::Ok);
    const QString computer = QStringLiteral("电脑文件系统挂载");
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), computer).contains(QStringLiteral("组件不可用")));
    filesystem.pcStorageHostAvailable = true;
    CHECK(rowLevel(DeviceCaps::evaluate(filesystem), computer) == DeviceCaps::Level::Ok);
    for (const auto& abi : {"arm64-v8a", "armeabi-v7a", "x86", "x86_64"}) {
        filesystem.primaryAbi = QLatin1String(abi);
        CHECK(rowLevel(DeviceCaps::evaluate(filesystem), phone) == DeviceCaps::Level::Ok);
        CHECK(rowLevel(DeviceCaps::evaluate(filesystem), computer) == DeviceCaps::Level::Ok);
    }
    filesystem.primaryAbi = QStringLiteral("mips");
    CHECK(rowLevel(DeviceCaps::evaluate(filesystem), phone) == DeviceCaps::Level::Bad);
    CHECK(rowLevel(DeviceCaps::evaluate(filesystem), computer) == DeviceCaps::Level::Bad);
    filesystem.primaryAbi = QStringLiteral("arm64-v8a");
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), computer) == QStringLiteral("✅ 支持"));
    filesystem.pcSmbForwarding = true;
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), computer).contains(QStringLiteral("SMB 转发中")));
    filesystem.pcSmbForwarding = false;
    filesystem.pcDiskMounted = true;
    CHECK(rowAbility(DeviceCaps::evaluate(filesystem), computer)
              .contains(QStringLiteral("已挂载（只读）")));

    // 诊断失败（全空）：不能崩，音量/虚拟屏等给"未知/不可用"
    const QVector<DeviceCaps::Row> empty = DeviceCaps::evaluate(DeviceCaps::Info{});
    CHECK(empty.size() >= 12);
}

// -----------------------------------------------------------------------------
//  4) parseProbe
// -----------------------------------------------------------------------------
void testParseProbe()
{
    qInfo("[4] parseProbe");

    const QString full = QStringLiteral(
        "CAP_SDK=36\n"
        "CAP_SIZE=1280x2772\n"
        "CAP_DENSITY=520\n"
        "CAP_UIA=1\n"
        "CAP_UHID=1\n"
        "CAP_RR=renderFrameRate 60.000004\n");
    const DeviceCaps::Info info = DeviceCaps::parseProbe(full);
    CHECK(info.sdkKnown && info.sdk == 36);
    CHECK(info.screenSize == QSize(1280, 2772));
    CHECK(info.density == 520);
    CHECK(info.hasUiautomator);
    CHECK(info.hasUhid);
    CHECK(qAbs(info.refreshRate - 60.000004) < 0.01);

    // 缺行 / 垃圾行：只解析认得的，其余保持默认
    const DeviceCaps::Info partial =
        DeviceCaps::parseProbe(QStringLiteral("random\nCAP_SDK=29\nCAP_UIA=0\n"));
    CHECK(partial.sdkKnown && partial.sdk == 29);
    CHECK(!partial.hasUiautomator);
    CHECK(partial.screenSize.isValid() == false);

    const DeviceCaps::Info none = DeviceCaps::parseProbe(QString());
    CHECK(!none.sdkKnown && none.sdk == -1);
}

} // namespace

int main()
{
    qInstallMessageHandler(messageHandler);

    qInfo("设备能力判定测试");
    testSound();
    testVirtualDisplayAndIme();
    testScreenInfo();
    testParseProbe();
    CHECK(AndroidAbi::payloadName("server", "arm64-v8a") == "server-arm64");
    CHECK(AndroidAbi::payloadName("server", "armeabi-v7a") == "server-arm");
    CHECK(AndroidAbi::payloadName("server", "x86") == "server-x86");
    CHECK(AndroidAbi::payloadName("server", " x86_64\n") == "server-x86_64");
    CHECK(AndroidAbi::payloadName("server", "").isEmpty());
    CHECK(AndroidAbi::payloadName("server", "../../arm64").isEmpty());
    QTemporaryDir payloads;
    CHECK(!AndroidAbi::hasAnyPayload(QDir(payloads.path()), "server"));
    QFile fixture(payloads.filePath("server-x86"));
    CHECK(fixture.open(QIODevice::WriteOnly));
    fixture.close();
    CHECK(AndroidAbi::hasAnyPayload(QDir(payloads.path()), "server"));


    qInfo().noquote() << QStringLiteral("%1 项断言，%2 项失败")
                             .arg(g_checks)
                             .arg(g_failures);
    qInfo().noquote() << (g_failures == 0 ? QStringLiteral("RESULT=OK")
                                          : QStringLiteral("RESULT=FAIL"));
    return g_failures == 0 ? 0 : 1;
}
