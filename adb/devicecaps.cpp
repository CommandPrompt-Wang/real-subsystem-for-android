// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "androidabi.h"
#include <QCoreApplication>
#include "devicecaps.h"

#include <QRegularExpression>
#include <QStringList>

namespace DeviceCaps {

namespace {

Row makeRow(const QString& name, const QString& ability, Level level)
{
    return Row{name, ability, level};
}

/// "1280x2772" → QSize；解析失败返回无效尺寸。
QSize parseSize(const QString& text)
{
    const QRegularExpression re(QStringLiteral("(\\d{2,5})x(\\d{2,5})"));
    const QRegularExpressionMatch match = re.match(text);
    if (!match.hasMatch())
    {
        return {};
    }
    return QSize(match.captured(1).toInt(), match.captured(2).toInt());
}

/// "renderFrameRate 60.000004" / "60.0" → 60.0；认不出返回 0。
double parseDouble(const QString& text)
{
    static const QRegularExpression re(QStringLiteral("(\\d+(?:\\.\\d+)?)"));
    const QRegularExpressionMatch match = re.match(text);
    return match.hasMatch() ? match.captured(1).toDouble() : 0.0;
}

} // namespace

DeviceCaps::Info parseProbe(const QString& output)
{
    Info info;
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (!line.startsWith(QStringLiteral("CAP_")))
        {
            continue;
        }

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0)
        {
            continue;
        }
        const QString key = line.left(eq);
        const QString value = line.mid(eq + 1).trimmed();

        if (key == QStringLiteral("CAP_SDK"))
        {
            const int sdk = value.toInt();
            if (sdk > 0)
            {
                info.sdk = sdk;
                info.sdkKnown = true;
            }
        }
        else if (key == QStringLiteral("CAP_ABI"))
        {
            info.primaryAbi = value;
        }
        else if (key == QStringLiteral("CAP_SIZE"))
        {
            info.screenSize = parseSize(value);
        }
        else if (key == QStringLiteral("CAP_DENSITY"))
        {
            info.density = value.toInt();
        }
        else if (key == QStringLiteral("CAP_UIA"))
        {
            info.hasUiautomator = (value == QStringLiteral("1"));
        }
        else if (key == QStringLiteral("CAP_UHID"))
        {
            info.hasUhid = (value == QStringLiteral("1"));
        }
        else if (key == QStringLiteral("CAP_RR"))
        {
            info.refreshRate = parseDouble(value);
        }
        else if (key == QStringLiteral("CAP_RRMAX"))
        {
            info.maxRefreshRate = parseDouble(value);
        }
    }
    return info;
}

QVector<Row> evaluate(const Info& info)
{
    QVector<Row> rows;
    const bool sdkKnown = info.sdkKnown;

    // 1) 声音
    if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "未知（按 Android 11+ 尝试）"), Level::Warn);
    }
    else if (info.forceMixAudio)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "⚠️ 混合输出（已强制）"), Level::Warn);
    }
    else if (info.sdk >= 33)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "✅ 独立控制（按应用采集）"), Level::Ok);
    }
    else if (info.sdk >= 30)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "⚠️ 混合输出（Android 11–12）"), Level::Warn);
    }
    else if (info.sdk == 29)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "⚠️ 仅 sndcpy（Android 10）"), Level::Warn);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "声音"),
                        QCoreApplication::translate("rs4a", "❌ 无法使用（需要 Android 10+）"), Level::Bad);
    }

    // 2) 虚拟屏
    if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "虚拟屏"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else if (info.sdk >= 29)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "虚拟屏"),
                        QCoreApplication::translate("rs4a", "✅ 支持（Android 10+）"), Level::Ok);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "虚拟屏"),
                        QCoreApplication::translate("rs4a", "❌ 不支持（需要 Android 10+）"), Level::Bad);
    }

    // 3) 输入法桥
    if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "输入法桥"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else if (info.sdk < 26)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "输入法桥"),
                        QCoreApplication::translate("rs4a", "❌ 需要 Android 8+"), Level::Bad);
    }
    else if (!info.hasUiautomator)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "输入法桥"),
                        QCoreApplication::translate("rs4a", "❌ 缺少 uiautomator.jar"), Level::Bad);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "输入法桥"),
                        QCoreApplication::translate("rs4a", "✅ 可用"), Level::Ok);
    }

    // 4) 阻止软键盘（UHID）
    if (sdkKnown && info.hasUhid)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "阻止软键盘"),
                        QCoreApplication::translate("rs4a", "✅ 可用（UHID）"), Level::Ok);
    }
    else if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "阻止软键盘"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "阻止软键盘"),
                        QCoreApplication::translate("rs4a", "❌ 内核无 UHID"), Level::Bad);
    }

    // 5) 剪贴板同步
    if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "剪贴板同步"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else if (info.sdk >= 21)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "剪贴板同步"), QCoreApplication::translate("rs4a", "✅ 支持"), Level::Ok);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "剪贴板同步"),
                        QCoreApplication::translate("rs4a", "❌ 需要 Android 5.0+"), Level::Bad);
    }

    // 6) 屏幕控制（电源 / 旋转）
    if (!sdkKnown)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "屏幕控制"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else if (info.sdk >= 21)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "屏幕控制"),
                        QCoreApplication::translate("rs4a", "✅ 支持"), Level::Ok);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "屏幕控制"),
                        QCoreApplication::translate("rs4a", "❌ 需要 Android 5.0+"), Level::Bad);
    }

    // 7) 应用列表与启动（server jar 的 PackageManager，随投屏能力）
    rows << makeRow(QCoreApplication::translate("rs4a", "应用列表与启动"), QCoreApplication::translate("rs4a", "✅ 支持"), Level::Ok);

    // 8) 应用图标（server 端渲染）
    rows << makeRow(QCoreApplication::translate("rs4a", "应用图标"),
                    QCoreApplication::translate("rs4a", "✅ 支持（设备端渲染）"), Level::Ok);

    // 9) 最大分辨率
    if (info.screenSize.isValid())
    {
        QString text = QStringLiteral("%1×%2")
                           .arg(info.screenSize.width())
                           .arg(info.screenSize.height());
        if (info.maxSize > 0)
        {
            // 有上限才提示：界面把“设置”渲染成链接（跳设置页）。
            rows << Row{QCoreApplication::translate("rs4a", "最大分辨率"), text + QCoreApplication::translate("rs4a", "（受设置控制）"),
                        Level::Ok, true};
        }
        else
        {
            // 没有上限就什么都不写（不再出现“不限制/原分辨率”这类多余后缀）。
            rows << makeRow(QCoreApplication::translate("rs4a", "最大分辨率"), text, Level::Ok);
        }
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "最大分辨率"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }

    // 10) 屏幕密度
    if (info.density > 0)
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "屏幕密度"),
                        QStringLiteral("%1 dpi").arg(info.density), Level::Ok);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "屏幕密度"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }

    // 11) 刷新率
    if (info.refreshRate > 0.0)
    {
        QString text = QStringLiteral("%1 Hz").arg(info.refreshRate, 0, 'f',
                                                   (info.refreshRate < 10.0 ? 1 : 0));
        if (info.maxRefreshRate > info.refreshRate + 0.5)
        {
            text += QCoreApplication::translate("rs4a", "（最高 %1 Hz）").arg(info.maxRefreshRate, 0, 'f', 0);
        }
        rows << makeRow(QCoreApplication::translate("rs4a", "刷新率"), text, Level::Ok);
    }
    else
    {
        rows << makeRow(QCoreApplication::translate("rs4a", "刷新率"), QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }

    // 12) 摄像头镜像（本程序未开放）
    rows << makeRow(QCoreApplication::translate("rs4a", "摄像头镜像"),
                    QCoreApplication::translate("rs4a", "⏸️ 暂未实现"), Level::Warn);

    const auto phoneFilesystem = QCoreApplication::translate("rs4a", "手机文件系统挂载");
    if (info.filesystemMounted)
    {
        rows << makeRow(phoneFilesystem, QCoreApplication::translate("rs4a", "✅ 支持（已挂载）"), Level::Ok);
    }
    else if (!info.filesystemHostAvailable)
    {
        rows << makeRow(phoneFilesystem, QCoreApplication::translate("rs4a", "❌ 本机挂载组件不可用"), Level::Bad);
    }
    else if (info.primaryAbi.isEmpty())
    {
        rows << makeRow(phoneFilesystem, QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    }
    else if (!AndroidAbi::payloadSuffix(info.primaryAbi).isEmpty())
    {
        rows << makeRow(phoneFilesystem, QCoreApplication::translate("rs4a", "✅ 支持"), Level::Ok);
    }
    else
    {
        rows << makeRow(phoneFilesystem, QCoreApplication::translate("rs4a", "❌ 不支持此设备架构"), Level::Bad);
    }
    const auto pcFilesystem = QCoreApplication::translate("rs4a", "电脑文件系统挂载");
    if (info.pcDiskMounted)
        rows << makeRow(pcFilesystem, info.pcDiskWritable ? QCoreApplication::translate("rs4a", "✅ 已挂载（读写）")
                                                         : QCoreApplication::translate("rs4a", "✅ 已挂载（只读）"), Level::Ok);
    else if (info.pcSmbForwarding)
        rows << makeRow(pcFilesystem, QCoreApplication::translate("rs4a", "✅ SMB 转发中"), Level::Ok);
    else if (!info.pcStorageHostAvailable)
        rows << makeRow(pcFilesystem, QCoreApplication::translate("rs4a", "❌ 本机共享组件不可用"), Level::Bad);
    else if (info.primaryAbi.isEmpty())
        rows << makeRow(pcFilesystem, QCoreApplication::translate("rs4a", "未知"), Level::Warn);
    else if (!AndroidAbi::payloadSuffix(info.primaryAbi).isEmpty())
        rows << makeRow(pcFilesystem, QCoreApplication::translate("rs4a", "✅ 支持"), Level::Ok);
    else
        rows << makeRow(pcFilesystem, QCoreApplication::translate("rs4a", "❌ 不支持此设备架构"), Level::Bad);
    return rows;
}

} // namespace DeviceCaps
