// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "utils.h"
#include <QCoreApplication>
#include "processcleanup.h"

#include <QFont>
#include <QFontMetrics>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>
#include <climits>
#include <optional>
#include <random>

#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "ElaPushButton.h"
#include "ElaTheme.h"
#include "ElaWidgetToolsDef.h"
#include "appconfig.h"

namespace {

constexpr qreal kHoverMix = 0.10;
constexpr qreal kPressMix = 0.18;

/// 端口保留段的处置办法。清单和"该怎么办"分开写：清单在几处复用，
/// 只有需要给出动作时才带上这一段。
QString portRemedyText()
{
    return QCoreApplication::translate("rs4a", 
        "管理员 PowerShell 里执行 net stop winnat，等几秒再 net start winnat 即可释放这些端口；"
        "仍然失败就重启一次电脑。");
}

// 线性混色：t = 0 返回 color 本身，t = 1 返回 toward。
//
// Ela 自身的 Primary 三档就是按这两个比例混出来的 —— 实测吻合到每通道 ≤4/255：
//   Light  #0067C0 --10% 往白混--> #1A76C6   (Ela 实际 #1975C5)
//          #0067C0 --18% 往白混--> #2E82CB   (Ela 实际 #3183CA)
//   Dark   #4CC2FF --10% 往黑混--> #44AFE6   (Ela 实际 #47B1E8)
//          #4CC2FF --18% 往黑混--> #3E9FD1   (Ela 实际 #42A1D2)
QColor mix(const QColor& color, const QColor& toward, qreal t)
{
    return QColor::fromRgbF(color.redF() + (toward.redF() - color.redF()) * t,
                            color.greenF() + (toward.greenF() - color.greenF()) * t,
                            color.blueF() + (toward.blueF() - color.blueF()) * t,
                            color.alphaF());
}

// W3C 相对亮度。用感知系数而非 HSL 的 lightness，才是"看着够不够亮"的判据。
qreal luminance(const QColor& color)
{
    return 0.2126 * color.redF() + 0.7152 * color.greenF() + 0.0722 * color.blueF();
}

// 按亮度挑黑字或白字。以 0.5 为界对 Ela 自己的两个强调色都成立：
//   #0067C0 -> 0.34 -> 白字（Ela 用白）    #4CC2FF -> 0.68 -> 黑字（Ela 用黑）
QColor autoTextColor(const QColor& baseColor)
{
    return luminance(baseColor) > 0.5 ? QColor(Qt::black) : QColor(Qt::white);
}

/// 把一次已结束的 adb 调用判定成失败原因；成功返回 nullopt。
///
/// timedOut 由调用方给：超时是我们自己 kill 的，进程侧看起来就是"被异常终止"，
/// 光看 exitStatus 分不出"超时"和"真崩了"。
std::optional<ExecException> adbFailure(int exitCode,
                                       QProcess::ExitStatus status,
                                       const QString& err,
                                       bool timedOut)
{
    if (timedOut)
    {
        return ExecException(ExecError::Timeout,
                             AppConfig::adbPath,
                             QCoreApplication::translate("rs4a", "超过超时时间仍未结束，已终止"));
    }
    // 先判 exitStatus 再判 exitCode：被信号打死时 exitCode 是垃圾值，没有意义。
    if (status != QProcess::NormalExit)
    {
        return ExecException(ExecError::CrashExit,
                             AppConfig::adbPath,
                             QCoreApplication::translate("rs4a", "进程被异常终止"),
                             exitCode,
                             err);
    }
    if (exitCode != 0)
    {
        return ExecException(ExecError::NonZeroExit,
                             AppConfig::adbPath,
                             QCoreApplication::translate("rs4a", "退出码 %1").arg(exitCode),
                             exitCode,
                             err);
    }
    return std::nullopt;
}

} // namespace

Utils::Utils() {}

void Utils::setBtnHighlightedColor(ElaPushButton* btn)
{
    if (btn)
    {
        btn->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, PrimaryNormal));
        btn->setLightHoverColor  (ElaThemeColor(ElaThemeType::Light, PrimaryHover));
        btn->setLightPressColor  (ElaThemeColor(ElaThemeType::Light, PrimaryPress));
        btn->setLightTextColor   (ElaThemeColor(ElaThemeType::Light, BasicTextInvert));
        btn->setDarkDefaultColor (ElaThemeColor(ElaThemeType::Dark,  PrimaryNormal));
        btn->setDarkHoverColor   (ElaThemeColor(ElaThemeType::Dark,  PrimaryHover));
        btn->setDarkPressColor   (ElaThemeColor(ElaThemeType::Dark,  PrimaryPress));
        btn->setDarkTextColor    (ElaThemeColor(ElaThemeType::Dark,  BasicTextInvert));
    }
}

void Utils::setBtnCustomColor(ElaPushButton* btn, const QColor& baseColor)
{
    setBtnCustomColor(btn, baseColor, QColor());
}

void Utils::setBtnCustomColor(ElaPushButton* btn, const QColor& baseColor, const QColor& textColor)
{
    if (!btn || !baseColor.isValid())
    {
        return;
    }

    const QColor text = textColor.isValid() ? textColor : autoTextColor(baseColor);

    // Light 组往白里混、Dark 组往黑里混 —— 对应 Ela 在两种主题下
    // hover / press 的方向差异（亮主题越交互越亮，暗主题越交互越暗）。
    // 注意 default 色两组用同一个基色，只有交互态分方向。
    btn->setLightDefaultColor(baseColor);
    btn->setLightHoverColor(mix(baseColor, Qt::white, kHoverMix));
    btn->setLightPressColor(mix(baseColor, Qt::white, kPressMix));
    btn->setLightTextColor(text);
    btn->setDarkDefaultColor(baseColor);
    btn->setDarkHoverColor(mix(baseColor, Qt::black, kHoverMix));
    btn->setDarkPressColor(mix(baseColor, Qt::black, kPressMix));
    btn->setDarkTextColor(text);
}

QStringList Utils::parseAdbDevices(const QString& output)
{
    const QStringList lines = output.split(QLatin1Char('\n'));

    QStringList serials;
    serials.reserve(lines.size());

    for (int i = 0; i < lines.size(); ++i)
    {
        const QString line = lines.at(i).trimmed();

        // 第 0 行固定是表头 "List of devices attached"
        if (i == 0 || line.isEmpty())
        {
            continue;
        }
        // daemon 冷启动时 adb 会在表头之前插两行 "* daemon ..." 消息，
        // 于是表头被顶到第 2、3 行 —— 光"跳过第一行"会把
        // "* daemon started successfully" 和 "List of devices attached"
        // 的 "List" 当成序列号。这两类一并忽略。
        if (line.startsWith(QLatin1Char('*')) || line.startsWith(QLatin1String("List of devices attached")))
        {
            continue;
        }

        // 每行取第一个空白分隔的成分 —— 序列号，其后是 device / offline / unauthorized
        int end = 0;
        while (end < line.size() && !line.at(end).isSpace())
        {
            ++end;
        }
        const QString serial = line.left(end);
        if (!serial.isEmpty())
        {
            serials.append(serial);
        }
    }

    return serials;
}

QString Utils::connectFailureReason(const QString& output)
{
    if (output.contains(QLatin1String("connected to"), Qt::CaseInsensitive))
    {
        return {};
    }
    return output.isEmpty() ? QCoreApplication::translate("rs4a", "adb connect 没有建立连接，也没有任何输出")
                            : QCoreApplication::translate("rs4a", "adb connect 失败：%1").arg(output);
}

bool Utils::disconnectWasNoop(const QString& errorOutput)
{
    // adb 的原文：error: no such device '127.0.0.1:1'
    //
    // 这条对 USB 设备是**必然**出现的：adb disconnect 只认 TCP 目标，参数里没有冒号时
    // 它会自作主张补上默认端口 5555，拿 "r58m1234abcd" 去找 "r58m1234abcd:5555"，
    // 自然找不到。而 USB 设备本来就没有"断开"这一说，所以"删完它还在"是正常现象，
    // 不该当成失败弹给用户。
    return errorOutput.contains(QLatin1String("no such device"), Qt::CaseInsensitive);
}

QString Utils::resolveAdbExecutable(const QString& input)
{
    QString path = input.trimmed();

    // 资源管理器“复制为路径”会带一对双引号，直接拿去当文件名必然找不到。
    if (path.size() >= 2 && path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"')))
    {
        path = path.mid(1, path.size() - 2).trimmed();
    }
    if (path.isEmpty())
    {
        return QString();
    }

    // 统一成 '/'（QProcess 两种都吃，但后续判断/拼接只认一种），顺手去掉 "./" ".."。
    path = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (path.isEmpty() || path == QLatin1String("."))
    {
        return QString();
    }

    // 裸文件名（不含分隔符、也不是绝对路径）保持原样：用户说的可能就是 PATH 里的
    // adb.exe。这里若擅自 absoluteFilePath()，反而会变成"当前目录下的 adb.exe"。
    const bool bare = !path.contains(QLatin1Char('/'));
    if (bare)
    {
        return path;
    }

    const QString absolute = QFileInfo(path).absoluteFilePath();

    // 填的是文件夹就补上 adb.exe —— isDir() 会跟随符号链接/重分析点，不用另判。
    if (QFileInfo(absolute).isDir())
    {
        return QDir::toNativeSeparators(QDir(absolute).filePath(QStringLiteral("adb.exe")));
    }
    return QDir::toNativeSeparators(absolute);
}

QString Utils::adbFailureHint(const QString& errorOutput)
{
    const QString text = errorOutput.toLower();
    const bool logDenied = text.contains(QLatin1String("cannot open"))
                           && text.contains(QLatin1String("adb.log"));

    if (!adbDaemonUnavailable(errorOutput) && !logDenied)
    {
        return QString();
    }

    if (logDenied)
    {
        return QCoreApplication::translate("rs4a", 
            "adb 守护进程启动失败：无法写入日志文件 adb.log（目录无权限或被占用）。"
            "建议：重启 adb 服务（设置 → 数据与诊断）；仍失败则更换 adb.exe（设置 → 指定 adb）。");
    }
    const QString generic = QCoreApplication::translate("rs4a", 
        "adb 守护进程无响应（可能已经卡死，或被另一个 adb 版本占着 5037 端口）。"
        "建议：重启 adb 服务（设置 → 数据与诊断）；仍失败则更换 adb.exe（设置 → 指定 adb）。");
    const QString ports = excludedPortsHint();
    return ports.isEmpty() ? generic
                           : generic + QStringLiteral("\n\n") + ports + QLatin1Char('\n')
                                 + adbPortRealityCheck();
}

int Utils::probeLoopbackBinds(int attempts)
{
#ifdef Q_OS_WIN
    if (attempts <= 0)
    {
        attempts = 16;
    }
    // WSAStartup 是引用计数式的：每次都调、从不 WSACleanup 会让计数一路上涨。
    // Qt 自己早就初始化过 winsock，这里只需要确保一次。
    static const bool winsockReady = []() {
        WSADATA data;
        return ::WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    if (!winsockReady)
    {
        return 0;
    }
    int failures = 0;
    for (int i = 0; i < attempts; ++i)
    {
        const SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socket == INVALID_SOCKET)
        {
            ++failures;
            continue;
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (::bind(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0)
        {
            ++failures;
        }
        ::closesocket(socket);
    }
    return failures;
#else
    Q_UNUSED(attempts);
    return 0;
#endif
}

QString Utils::portExclusionHint(const QString& errorOutput)
{
    const QString text = errorOutput.toLower();
    const bool denied = text.contains(QLatin1String("forbidden by its access permissions"))
                        || text.contains(QStringLiteral("以一种访问权限不允许的方式"))
                        || text.contains(QLatin1String("wsaeacces"))
                        || text.contains(QStringLiteral("10013"));
    if (!denied)
    {
        return QString();
    }
    const QString ports = excludedPortsHint();
    if (ports.isEmpty())
    {
        return QCoreApplication::translate("rs4a", "系统拒绝了这个进程的本地端口（WSAEACCES/10013），"
                              "但本机没有查到系统保留端口段 —— 更可能是防火墙或安全软件拦的。");
    }
    return QCoreApplication::translate("rs4a", "系统拒绝了这个进程的本地端口（WSAEACCES/10013）。\n") + ports
           + QLatin1Char('\n') + portRemedyText();
}

QString Utils::formatPortRanges(const QList<QPair<quint16, quint16>>& ranges)
{
    QStringList items;
    items.reserve(ranges.size());
    for (const auto& range : ranges)
    {
        items << (range.first == range.second
                      ? QString::number(range.first)
                      : QStringLiteral("%1-%2").arg(range.first).arg(range.second));
    }
    // 一行 6 项：25 段也就 5 行，日志里读得下去。
    constexpr int kPerLine = 6;
    QStringList lines;
    for (int i = 0; i < items.size(); i += kPerLine)
    {
        lines << items.mid(i, kPerLine).join(QStringLiteral(", "));
    }
    return lines.join(QLatin1Char('\n'));
}

QString Utils::excludedPortsHint()
{
    const auto ranges = excludedTcpPortRanges();
    if (ranges.isEmpty())
    {
        return QString();
    }
    QString text = QCoreApplication::translate("rs4a", 
                       "这可能是 Hyper-V 的保留端口造成的，当前 Hyper-V 的保留端口是：\n%1")
                       .arg(formatPortRanges(ranges));
    constexpr int kProbeAttempts = 16;
    const int failures = probeLoopbackBinds(kProbeAttempts);
    if (failures >= kProbeAttempts / 4)
    {
        text += QCoreApplication::translate("rs4a", "\n（刚才连着试了 %1 次本地绑定，其中 %2 次被系统拒绝）")
                    .arg(kProbeAttempts)
                    .arg(failures);
    }
    return text;
}

QString Utils::adbPortRealityCheck()
{
    // 这句必须跟着清单一起出现：清单是"我们自己的服务已经避开了"，
    // 但 adb 用的是系统动态端口，我们替它改不了 —— 不说清楚，
    // 用户会以为清单列出来就等于 adb 也没事了。
    return QCoreApplication::translate("rs4a", 
               "rs4a 无法改变 adb 的端口分配行为（adb 每次连接都要向系统申请临时端口），"
               "所以 adb 仍可能被这些保留段打到：遇到连不上时请重试一次；持续失败就按下面处理。\n%1")
        .arg(portRemedyText());
}

QString Utils::loopbackPortHint()
{
    constexpr int kProbeAttempts = 16;
    const int failures = probeLoopbackBinds(kProbeAttempts);
    // 偶发一两次是正常的（端口段里本来就有零星的保留块），成片失败才值得报。
    if (failures < kProbeAttempts / 4)
    {
        return QString();
    }
    const QString intro =
        QCoreApplication::translate("rs4a", "本机端口分配异常：连续 %1 次本地绑定里有 %2 次被系统拒绝（WSAEACCES/10013），"
                       "adb 和电脑文件系统转发会因此随机失败。")
            .arg(kProbeAttempts)
            .arg(failures);
    const QString ports = excludedPortsHint();
    return ports.isEmpty() ? intro + QLatin1Char('\n') + portRemedyText()
                           : intro + QLatin1Char('\n') + ports + QLatin1Char('\n') + portRemedyText();
}

QList<QPair<quint16, quint16>> Utils::parseExcludedPortRanges(const QString& output)
{
    QList<QPair<quint16, quint16>> ranges;
    static const QRegularExpression row(QStringLiteral("^\\s*(\\d{1,5})\\s+(\\d{1,5})(?:\\s|$)"));
    for (const QString& line : output.split(QLatin1Char('\n')))
    {
        const auto match = row.match(line);
        if (!match.hasMatch())
        {
            continue;
        }
        bool startOk = false;
        bool endOk = false;
        const uint start = match.captured(1).toUInt(&startOk);
        const uint end = match.captured(2).toUInt(&endOk);
        if (startOk && endOk && start <= end && end <= 65535)
        {
            ranges.append(qMakePair(static_cast<quint16>(start), static_cast<quint16>(end)));
        }
    }
    return ranges;
}

QList<QPair<quint16, quint16>> Utils::excludedTcpPortRanges()
{
#ifdef Q_OS_WIN
    QProcess process;
    process.start(QStringLiteral("netsh"),
                  {QStringLiteral("int"), QStringLiteral("ipv4"), QStringLiteral("show"),
                   QStringLiteral("excludedportrange"), QStringLiteral("protocol=tcp")});
    if (!process.waitForFinished(4000))
    {
        process.kill();
        return {};
    }
    // 没有保留段时 netsh 的退出码并不稳定，所以不看退出码，只看输出能不能解析出东西。
    return parseExcludedPortRanges(QString::fromLocal8Bit(process.readAllStandardOutput()));
#else
    return {};
#endif
}

QString Utils::excludedPortSummary()
{
    const auto ranges = excludedTcpPortRanges();
    if (ranges.isEmpty())
    {
        return QString();
    }
    // 括号里给完整清单，而不是"从 80 到 64677"这种跨度 —— 要排查时能直接对照。
    return QCoreApplication::translate("rs4a", 
               "检测到 %1 段系统保留端口（%2），rs4a 自己的服务（电脑目录服务、SMB 转发）"
               "已经避开它们。\n%3")
        .arg(ranges.size())
        .arg(formatPortRanges(ranges))
        .arg(adbPortRealityCheck());
}

quint16 Utils::pickLoopbackPort()
{
#ifdef Q_OS_WIN
    // 保留段是服务启动时写进去的，短时间内不会变；一分钟内复用上一次的查询结果，
    // 免得每次挂载都去起一个 netsh 进程。
    static QList<QPair<quint16, quint16>> cachedRanges;
    static QElapsedTimer cacheStamp;
    if (!cacheStamp.isValid() || cacheStamp.elapsed() > 60000)
    {
        cachedRanges = excludedTcpPortRanges();
        cacheStamp.start();
    }

    // 端口段正处在失败"爆发期"时，**更不能**交回系统分配：系统分配的游标会卡在
    // 保留段里连续被拒（实测 bind(0) 连续 100 次全失败），而显式绑定一个保留段
    // 之外的端口在同一时刻是 100% 成功的（实测 32000-34999 共 200 次全过）。
    // 所以这里只按清单 + 真绑一次来判断，不看探测结果。

    // 挑的窗口刻意避开两片区域：
    //   · 49152 以上是 Windows 的动态端口段，Hyper-V/WinNAT 的保留段全在里面；
    //   · 1024 以下要管理员权限。
    // 24000–39999 这段几乎不会被系统或常见软件占用，撞上了还有真绑一次的验证兜着。
    static std::mt19937 engine{std::random_device{}()};
    std::uniform_int_distribution<int> pick(24000, 39999);
    for (int attempt = 0; attempt < 24; ++attempt)
    {
        const quint16 port = static_cast<quint16>(pick(engine));
        bool excluded = false;
        for (const auto& range : cachedRanges)
        {
            if (port >= range.first && port <= range.second)
            {
                excluded = true;
                break;
            }
        }
        if (excluded)
        {
            continue;
        }
        // 真绑一次确认没被占：绑完立刻放开，子进程马上就会接手。
        const SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (socket == INVALID_SOCKET)
        {
            continue;
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(port);
        const bool bound = ::bind(socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;
        ::closesocket(socket);
        if (bound)
        {
            return port;
        }
    }
#endif
    return 0;
}

bool Utils::adbDaemonUnavailable(const QString& errorOutput)
{
    const QString text = errorOutput.toLower();
    return text.contains(QLatin1String("failed to start daemon"))
           || text.contains(QLatin1String("cannot connect to daemon"))
           || text.contains(QLatin1String("could not read ok from adb server"))
           || text.contains(QLatin1String("failed to check server version"));
}

// ---------------------------------------------------------------------------
//  桌面应用列表
// ---------------------------------------------------------------------------

namespace {

/// scrcpy 服务端 buildAppListMessage() 里的列宽，写死 30。
///
/// 名字被填充到这一列，之后空一格才是包名 —— 所以包名固定从下标 34 开始
/// （1 个前导空格 + "* "/"- " 2 个 + 30 列 + 1 个空格）。
constexpr int kAppListNameColumn = 30;
constexpr int kAppListPkgOffset = 3 + kAppListNameColumn + 1; // = 34

/// 包名允许的字符。[A-Za-z0-9_.]
bool looksLikePackage(const QString& s)
{
    if (s.isEmpty())
    {
        return false;
    }
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9_.]*$"));
    return re.match(s).hasMatch();
}

/// 活动名。比包名多一种合法形态：**以 '.' 开头**表示"相对本包"，
/// 例如 `com.android.calendar/.AllInOneActivity` 里的 `.AllInOneActivity`。
///
/// ⚠️ 曾经这里直接复用 looksLikePackage()，于是所有相对形式的入口都被判为非法丢掉了 ——
/// 44 个桌面入口最后只剩 9 个全限定名的。这两个校验必须分开。
bool looksLikeActivity(const QString& s)
{
    QString t = s;
    if (t.startsWith(QLatin1Char('.')))
    {
        t.remove(0, 1);
    }
    return looksLikePackage(t);
}

} // namespace

QList<DeviceApp> Utils::parseScrcpyAppList(const QString& output)
{
    QList<DeviceApp> apps;

    bool inList = false;
    for (const QString& line : output.split(QLatin1Char('\n')))
    {
        if (!inList)
        {
            // 服务端把整段列表作为**一次** Ln.i 调用发出来，所以只有首行带日志前缀
            // （"INFO: List of apps:"），后面的应用行都是裸的。这里先定位标题行。
            if (line.contains(QLatin1String("List of apps:")))
            {
                inList = true;
            }
            continue;
        }

        // 行首 " * " / " - " 是服务端的系统/第三方标记。
        const bool isEntry = line.startsWith(QLatin1String(" * "))
                             || line.startsWith(QLatin1String(" - "));
        if (isEntry)
        {
            DeviceApp app;
            app.isSystem = line.at(1) == QLatin1Char('*');
            app.name = line.mid(3, kAppListNameColumn).trimmed();
            if (line.length() > kAppListPkgOffset)
            {
                app.package = line.mid(kAppListPkgOffset).trimmed();
            }
            if (!app.name.isEmpty())
            {
                apps.append(app);
            }
            continue;
        }

        // 名字超过 30 列时服务端会换行，包名单独占一行（前面 34 个空格）。
        // 归并到上一条还没有包名的那一项。
        const QString t = line.trimmed();
        if (!apps.isEmpty() && apps.last().package.isEmpty() && looksLikePackage(t))
        {
            apps.last().package = t;
        }
    }

    // 包名缺失的条目没法用（既不能显示也不能启动），丢掉。
    for (int i = apps.size() - 1; i >= 0; --i)
    {
        if (apps.at(i).package.isEmpty())
        {
            apps.removeAt(i);
        }
    }
    return apps;
}

QHash<QString, QString> Utils::parseLaunchableActivities(const QString& output)
{
    QHash<QString, QString> byPackage;

    for (const QString& raw : output.split(QLatin1Char('\n')))
    {
        // 目标行是 "    com.pkg/.SomeActivity"（缩进 **正好** 4 空格）。
        // 同一缩进的还有一行 priority=0 preferredOrder=0 ...，靠"含 '/' 且左侧像包名"
        // 把它排除掉 —— 只按缩进分不出来。
        if (!raw.startsWith(QLatin1String("    ")) || raw.startsWith(QLatin1String("     ")))
        {
            continue;
        }

        const QString t = raw.trimmed();
        const int slash = t.indexOf(QLatin1Char('/'));
        if (slash <= 0 || slash == t.length() - 1)
        {
            continue;
        }

        const QString pkg = t.left(slash);
        const QString act = t.mid(slash + 1);
        if (!looksLikePackage(pkg) || !looksLikeActivity(act))
        {
            continue;
        }

        // 理论上一个包可能有多个 LAUNCHER activity；query-activities 按优先级排序，
        // 取**第一个**（即默认入口），后到的同包条目不覆盖。
        if (!byPackage.contains(pkg))
        {
            byPackage.insert(pkg, t);
        }
    }

    return byPackage;
}

bool Utils::virtualDisplayPackageActive(const QString& output,
                                        const QString& package,
                                        int displayId)
{
    const QString dump = output.trimmed();
    const QString target = package.trimmed();
    if (dump.isEmpty() || target.isEmpty())
    {
        return true;
    }

    const QString displayHeader = QStringLiteral("Display #%1").arg(displayId);
    const bool hasDisplaySection = dump.contains(displayHeader, Qt::CaseSensitive);
    const bool recognizable =
        hasDisplaySection
        || dump.contains(QStringLiteral("ACTIVITY MANAGER ACTIVITIES"), Qt::CaseInsensitive)
        || dump.contains(QStringLiteral("ActivityTaskSupervisor"), Qt::CaseInsensitive)
        || dump.contains(QStringLiteral("topResumedActivity"), Qt::CaseSensitive)
        || dump.contains(QStringLiteral("Display #"), Qt::CaseSensitive);
    if (!recognizable)
    {
        return true;
    }

    QString section = dump;
    if (hasDisplaySection)
    {
        const qsizetype start = dump.indexOf(displayHeader);
        qsizetype end = dump.size();
        const QRegularExpression nextDisplay(
            QStringLiteral("(?m)^\\s*Display #\\d+ \\(activities"));
        const QRegularExpressionMatch next = nextDisplay.match(dump, start + displayHeader.size());
        if (next.hasMatch())
        {
            end = next.capturedStart();
        }
        section = dump.mid(start, end - start);
    }

    // Package text also appears in inactive History/Task records.
    // For root exit, only resumed/focused activity fields count as still active.
    const QStringList activeMarkers{
        QStringLiteral("topResumedActivity"),
        QStringLiteral("ResumedActivity"),
        QStringLiteral("Resumed:"),
        QStringLiteral("mFocusedApp"),
        QStringLiteral("mCurrentFocus"),
        QStringLiteral("mFocusedWindow"),
        QStringLiteral("mTopFullscreenOpaqueWindowState"),
    };

    for (const QString& marker : activeMarkers)
    {
        for (const QString& rawLine : section.split(QLatin1Char('\n')))
        {
            const QString line = rawLine.trimmed();
            if (line.contains(marker, Qt::CaseSensitive)
                && line.contains(target, Qt::CaseSensitive))
            {
                return true;
            }
        }
    }

    const QStringList lines = section.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i)
    {
        const QString packageLine = lines.at(i).trimmed();
        if (!packageLine.startsWith(QStringLiteral("packageName="))
            || !packageLine.contains(target, Qt::CaseSensitive))
        {
            continue;
        }
        for (int j = i + 1; j < qMin(lines.size(), i + 30); ++j)
        {
            const QString stateLine = lines.at(j).trimmed();
            if (stateLine.startsWith(QStringLiteral("state="))
                || stateLine.contains(QStringLiteral("nowVisible=true"),
                                     Qt::CaseSensitive))
            {
                if (stateLine.contains(QStringLiteral("RESUMED"), Qt::CaseSensitive)
                    || stateLine.contains(QStringLiteral("nowVisible=true"),
                                          Qt::CaseSensitive))
                {
                    return true;
                }
            }
        }
    }

    // If this dump contains an explicit display section but no target active marker,
    // treat the target as exited. This avoids false negatives from inactive History.
    if (hasDisplaySection)
    {
        return false;
    }

    // Some Android builds omit Display # from a limited dump; only react to package
    // absence in a recognizable limited activity dump.
    return section.contains(target, Qt::CaseSensitive);
}

QSize Utils::parseWmSize(const QString& output)
{
    // 两种行，都带 "size: "：
    //     Physical size: 1080x2340
    //     Override size: 720x1560
    static const QRegularExpression re(
        QStringLiteral("^\\s*(Physical|Override)\\s+size:\\s*(\\d+)x(\\d+)\\s*$"));

    QSize physical;
    QSize overridden;

    for (const QString& raw : output.split(QLatin1Char('\n')))
    {
        const QRegularExpressionMatch m = re.match(raw);
        if (!m.hasMatch())
        {
            continue;
        }

        // 0 或负数不是尺寸，是"这行没长成我以为的样子"—— 宁可返回空让调用方报错，
        // 也不要拿 0x0 去 --new-display，那会得到一个建不起来的虚拟屏。
        const int w = m.captured(2).toInt();
        const int h = m.captured(3).toInt();
        if (w <= 0 || h <= 0)
        {
            continue;
        }

        if (m.captured(1) == QLatin1String("Override"))
        {
            overridden = QSize(w, h);
        }
        else
        {
            physical = QSize(w, h);
        }
    }

    return overridden.isValid() ? overridden : physical;
}

int Utils::findRootTaskForPackage(const QString& output, const QString& package, int displayId)
{
    // 标签随版本变：A10/A11 是 "Stack id="，A12 起是 "RootTask id="。
    // 只认后者的话，A10/A11 上永远找不到任务，“启动”就会退化成新开一个实例。
    static const QRegularExpression rootRe(
        QStringLiteral("^[ \\t]*(?:RootTask|Stack) id=(\\d+).*displayId=(\\d+)"));
    // task 行形如：`  taskId=1255: com.tencent.mobileqq/com.tencent.mobileqq.activity.SplashActivity ...`
    // 只框包名部分，不关心后面是哪个 Activity（同一个根任务里可能有多个 task）。
    static const QRegularExpression taskRe(
        QStringLiteral("^[ \\t]*taskId=\\d+:\\s*([^/\\s]+)/"));

    int currentRoot = 0;
    int currentDisplay = -1;
    int fallback = 0;
    bool currentIsHome = false;

    for (const QString& raw : output.split(QLatin1Char('\n')))
    {
        const QRegularExpressionMatch root = rootRe.match(raw);
        if (root.hasMatch())
        {
            currentRoot = root.captured(1).toInt();
            currentDisplay = root.captured(2).toInt();
            currentIsHome = false;
            continue;
        }

        if (currentRoot <= 0 || currentDisplay != displayId)
        {
            continue;
        }

        // 根任务的 configuration 行里带 mActivityType；桌面（home）任务不搬：
        // 把 launcher 从主屏挪走不会得到"应用窗口"，只会让主屏没有桌面。
        if (raw.contains(QLatin1String("mActivityType=home")))
        {
            currentIsHome = true;
            continue;
        }
        if (currentIsHome)
        {
            continue;
        }

        const QRegularExpressionMatch task = taskRe.match(raw);
        if (!task.hasMatch() || task.captured(1) != package)
        {
            continue;
        }

        // 可见的那个优先：同一应用可能有“看得见的任务”和“后台的文档任务”两条根任务，
        // 用户在说的“已打开的应用”显然指前者。
        if (raw.contains(QLatin1String("visible=true")))
        {
            return currentRoot;
        }
        if (fallback == 0)
        {
            fallback = currentRoot;
        }
    }

    return fallback;
}

DisplayTaskChanges DisplayTaskSnapshot::update(const QSet<int>& current,
                                               const QHash<int, bool>& currentVisibility)
{
    DisplayTaskChanges changes;
    changes.baseline = !initialized;
    if (initialized)
    {
        changes.added = current - ids;
        changes.removed = ids - current;
        for (auto it = currentVisibility.cbegin(); it != currentVisibility.cend(); ++it)
        {
            const auto previous = visibility.constFind(it.key());
            if (!current.contains(it.key()) || !ids.contains(it.key())
                || previous == visibility.cend() || previous.value() == it.value())
            {
                continue;
            }
            (it.value() ? changes.becameVisible : changes.becameHidden).insert(it.key());
        }
    }
    if (!initialized)
    {
        owned = current;
    }
    else
    {
        owned &= current;
        if (owned.isEmpty())
        {
            // 自有任务全部消失但屏上还有同包任务：归属交给它们，不当作新窗口。
            owned = changes.added.isEmpty() ? current : changes.added;
        }
    }
    ids = current;
    visibility = currentVisibility;
    initialized = true;
    return changes;
}

QList<WindowCandidate> windowCandidates(const DisplayTaskChanges& changes,
                                        const DisplayTaskSnapshot& snapshot,
                                        const QSet<int>& claimed)
{
    QList<WindowCandidate> result;
    if (changes.baseline)
    {
        return result;
    }
    auto sorted = [](const QSet<int>& set) {
        QList<int> list(set.cbegin(), set.cend());
        std::sort(list.begin(), list.end());
        return list;
    };
    for (int id : sorted(changes.added))
    {
        if (!snapshot.owned.contains(id) && !claimed.contains(id))
        {
            result.append({id, WindowCandidate::Kind::Created});
        }
    }
    for (int id : sorted(changes.becameVisible))
    {
        if (snapshot.ids.contains(id) && !snapshot.owned.contains(id) && !claimed.contains(id))
        {
            result.append({id, WindowCandidate::Kind::Reactivated});
        }
    }
    return result;
}

bool canMoveDisplayTask(const QList<DisplayTask>& tasks, int taskId,
                        const QString& package, bool requireVisible)
{
    return std::any_of(tasks.cbegin(), tasks.cend(), [&](const DisplayTask& task) {
        return task.id == taskId && task.package == package
               && (!requireVisible || !task.visibilityKnown || task.visible);
    });
}

QList<DisplayTask> Utils::parseDisplayTasks(const QString& output, int displayId, bool* valid)
{
    static const QRegularExpression rootRe(
        QStringLiteral("^[ \\t]*(?:RootTask|Stack) id=(\\d+).*displayId=(\\d+)"));
    static const QRegularExpression rootBoundsRe(
        QStringLiteral("^[ \\t]*(?:RootTask|Stack) id=\\d+\\s+bounds=\\[(-?\\d+),(-?\\d+)\\]\\[(-?\\d+),(-?\\d+)\\]"));
    static const QRegularExpression taskRe(
        QStringLiteral("^[ \\t]*taskId=(\\d+):\\s*([^/\\s]+)/"));
    static const QRegularExpression rootPrefixRe(
        QStringLiteral("^[ \\t]*(?:RootTask|Stack) id="));
    static const QRegularExpression taskPrefixRe(
        QStringLiteral("^[ \\t]*taskId=\\d+:"));
    static const QRegularExpression visibleRe(
        QStringLiteral("(?:^|\\s)visible=(true|false)(?:\\s|$)"));

    QList<DisplayTask> tasks;
    bool recognizedRoot = false;
    bool malformed = false;
    int currentRoot = 0;
    int currentDisplay = -1;
    bool currentIsHome = false;
    int currentIndex = -1;
    QRect currentBounds;

    for (const QString& raw : output.split(QLatin1Char('\n')))
    {
        const QRegularExpressionMatch root = rootRe.match(raw);
        if (root.hasMatch())
        {
            recognizedRoot = true;
            currentRoot = root.captured(1).toInt();
            currentDisplay = root.captured(2).toInt();
            currentIsHome = raw.contains(QLatin1String("mActivityType=home"));
            currentIndex = -1;
            currentBounds = QRect();
            const QRegularExpressionMatch bounds = rootBoundsRe.match(raw);
            if (bounds.hasMatch())
            {
                const int left = bounds.captured(1).toInt();
                const int top = bounds.captured(2).toInt();
                const int right = bounds.captured(3).toInt();
                const int bottom = bounds.captured(4).toInt();
                if (right > left && bottom > top)
                {
                    currentBounds = QRect(left, top, right - left, bottom - top);
                }
            }
            continue;
        }
        if (rootPrefixRe.match(raw).hasMatch())
        {
            malformed = true;
            currentRoot = 0;
            continue;
        }

        if (currentRoot <= 0 || currentDisplay != displayId)
        {
            continue;
        }

        // 根任务的 configuration 行里带 mActivityType；标签缺失时按 task 行判断不了的
        // 情况也不会有 —— 桌面任务一定带 home 这条。
        if (raw.contains(QLatin1String("mActivityType=home")))
        {
            currentIsHome = true;
            continue;
        }
        if (currentIsHome)
        {
            continue;
        }

        const QRegularExpressionMatch task = taskRe.match(raw);
        if (!task.hasMatch())
        {
            if (taskPrefixRe.match(raw).hasMatch()
                && !raw.contains(QLatin1String(": unknown")))
            {
                malformed = true;
            }
            continue;
        }

        const QString package = task.captured(2);
        if (package == QLatin1String("unknown"))
        {
            continue;
        }
        const QRegularExpressionMatch visibleMatch = visibleRe.match(raw);
        const bool visible = visibleMatch.hasMatch()
                             && visibleMatch.captured(1) == QLatin1String("true");

        // 一条根任务底下可能有多个 task（分屏、文档模式）；搬移和归属判断都以
        // 根任务为单位，所以同一条根任务只产出一条，visible 取或。
        if (currentIndex < 0)
        {
            tasks.append(DisplayTask{currentRoot, package, visible, visibleMatch.hasMatch(), currentBounds});
            currentIndex = int(tasks.size()) - 1;
        }
        else
        {
            if (tasks[currentIndex].package != package)
            {
                tasks[currentIndex].package.clear();
            }
            DisplayTask& rootTask = tasks[currentIndex];
            rootTask.visibilityKnown = rootTask.visible || visible
                                       || (rootTask.visibilityKnown && visibleMatch.hasMatch());
            rootTask.visible = rootTask.visible || visible;
        }
    }

    if (valid)
    {
        *valid = recognizedRoot && !malformed;
    }
    return tasks;
}

QIcon Utils::glyphIcon(const QString& iconFamily, ushort codePoint,
                       const QColor& color, int pixelSize)
{
    if (iconFamily.isEmpty() || pixelSize <= 0 || !color.isValid())
    {
        return {};
    }

    QFont font(iconFamily);
    font.setPixelSize(pixelSize);

    // "如果字体允许"：字体里没有这个码位就返回空 —— 让调用方跳过设图标，
    // 而不是画一个豆腐块出来。装在 Windows 上的图标字体是随系统版本变的，
    // 所以这一步不能省。
    if (!QFontMetrics(font).inFont(QChar(codePoint)))
    {
        return {};
    }

    // 2 倍渲染 + devicePixelRatio：菜单图标在 150%/200% 缩放下才不会糊。
    const int side = pixelSize * 2;
    QPixmap pixmap(side, side);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(QRect(0, 0, side, side), Qt::AlignCenter, QString(QChar(codePoint)));
    painter.end();

    pixmap.setDevicePixelRatio(2.0);
    return QIcon(pixmap);
}

namespace {

/// extras 的值在 dump 里是**没有类型**的裸文本（`k=v`），只能按长相猜 `am` 要的开关。
///
/// 猜错的后果有限：某个快捷项落到默认页面而不是指定页面。但**不能不猜** ——
/// `am start` 没有"塞一个 bundle 进去"的写法，每个 extra 必须带类型开关。
QString extraFlagFor(const QString& value)
{
    if (value == QLatin1String("true") || value == QLatin1String("false"))
    {
        return QStringLiteral("--ez");
    }

    bool ok = false;
    const qlonglong n = value.toLongLong(&ok);
    if (ok)
    {
        // am 的 --ei 收 int；越界就用 --el，免得被截断成别的值。
        return (n >= INT_MIN && n <= INT_MAX) ? QStringLiteral("--ei") : QStringLiteral("--el");
    }

    return QStringLiteral("--es");
}

} // namespace

QHash<QString, QList<AppShortcut>> Utils::parseShortcuts(const QString& output)
{
    QHash<QString, QList<AppShortcut>> byPackage;

    static const QRegularExpression rePkg(QStringLiteral("packageName=([^\\r\\n]+)"));
    // shortLabel 里**可能含逗号**，所以用懒惰匹配找那个标志性的 ", resId=<数字>["。
    static const QRegularExpression reLabel(QStringLiteral("shortLabel=(.*?), resId=\\d+\\["));
    static const QRegularExpression reInner(QStringLiteral("Intent \\{(.*?)\\}"));
    static const QRegularExpression reAct(QStringLiteral("\\bact=(\\S+)"));
    static const QRegularExpression reDat(QStringLiteral("\\bdat=(\\S+)"));
    static const QRegularExpression reCmp(QStringLiteral("\\bcmp=(\\S+)"));
    static const QRegularExpression rePkgIn(QStringLiteral("\\bpkg=(\\S+)"));
    static const QRegularExpression reCat(QStringLiteral("\\bcat=\\[([^\\]]*)\\]"));

    // 按 "ShortcutInfo {" 切块，每块就是一条快捷项（块尾可能带上下一段的无关行，
    // 但下面全部用块内锚定的正则取值，不受影响）。
    const QStringList chunks = output.split(QLatin1String("ShortcutInfo {"));
    for (int i = 1; i < chunks.size(); ++i)
    {
        const QString& chunk = chunks.at(i);

        const QRegularExpressionMatch mp = rePkg.match(chunk);
        if (!mp.hasMatch())
        {
            continue; // 没有归属包名的块没法用
        }
        const QString package = mp.captured(1).trimmed();
        if (package.isEmpty())
        {
            continue;
        }

        const QRegularExpressionMatch ml = reLabel.match(chunk);
        const QString label = ml.hasMatch() ? ml.captured(1).trimmed() : QString();

        // id 取块首那个 "id=xxx,"（切块时已经吃掉了 "ShortcutInfo {"，所以还留着 "id="）。
        const int comma = chunk.indexOf(QLatin1Char(','));
        QString id = comma > 0 ? chunk.left(comma).trimmed() : QString();
        if (id.startsWith(QLatin1String("id=")))
        {
            id.remove(0, 3);
        }

        // intents=[…] 在**一行**里。只取第一条 intent：后面的那些是"结果回传"用的
        // 备用 intent（IntentSender），不是主入口。
        QStringList args;
        const int intentsAt = chunk.indexOf(QLatin1String("intents=["));
        if (intentsAt >= 0)
        {
            const int lineEnd = chunk.indexOf(QLatin1Char('\n'), intentsAt);
            QString intents = chunk.mid(intentsAt + 9,
                                        lineEnd < 0 ? -1 : lineEnd - intentsAt - 9);
            // 先 trim 再 chop：adb 的输出在 Windows 上可能带 \r，
            // 直接 chop(1) 会砍掉 \r 而把 ']' 留下。
            intents = intents.trimmed();
            if (intents.endsWith(QLatin1Char(']')))
            {
                intents.chop(1);
            }

            const QString first = intents.split(QLatin1String(", Intent {")).value(0);

            const QRegularExpressionMatch mi = reInner.match(first);
            if (mi.hasMatch())
            {
                const QString inner = mi.captured(1);

                const QRegularExpressionMatch ma = reAct.match(inner);
                if (ma.hasMatch())
                {
                    args << QStringLiteral("-a") << ma.captured(1);
                }

                const QRegularExpressionMatch md = reDat.match(inner);
                if (md.hasMatch())
                {
                    args << QStringLiteral("-d") << md.captured(1);
                }

                const QRegularExpressionMatch mc = reCat.match(inner);
                if (mc.hasMatch())
                {
                    const QStringList cats =
                        mc.captured(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
                    for (const QString& c : cats)
                    {
                        const QString t = c.trimmed();
                        if (!t.isEmpty())
                        {
                            args << QStringLiteral("-c") << t;
                        }
                    }
                }

                const QRegularExpressionMatch mn = reCmp.match(inner);
                if (mn.hasMatch())
                {
                    // 有明确组件就用它，比让系统去解析 action 可靠得多。
                    args << QStringLiteral("-n") << mn.captured(1);
                }
                else
                {
                    // 没有组件：用 -p 把解析范围压到这个包上，否则同名 action
                    // 可能被别的应用抢走（实测 9/59 是这种）。
                    const QRegularExpressionMatch mpIn = rePkgIn.match(inner);
                    const QString scope = mpIn.hasMatch() ? mpIn.captured(1) : package;
                    args << QStringLiteral("-p") << scope;
                }
            }

            // extras：紧跟在第一条 intent 的 "}/" 之后。
            const int afterBrace = first.indexOf(QLatin1String("}/"));
            if (afterBrace >= 0)
            {
                const QString tail = first.mid(afterBrace + 2);
                const int bundleAt = tail.indexOf(QLatin1String("PersistableBundle[{"));
                if (bundleAt >= 0)
                {
                    const int end = tail.lastIndexOf(QLatin1String("}]"));
                    if (end > bundleAt)
                    {
                        const QString pairs =
                            tail.mid(bundleAt + 19, end - bundleAt - 19);
                        for (const QString& pair : pairs.split(QLatin1String(", "), Qt::SkipEmptyParts))
                        {
                            const int eq = pair.indexOf(QLatin1Char('='));
                            if (eq <= 0)
                            {
                                continue;
                            }
                            const QString key = pair.left(eq).trimmed();
                            const QString val = pair.mid(eq + 1).trimmed();
                            if (!key.isEmpty())
                            {
                                args << extraFlagFor(val)
                                     << key << val;
                            }
                        }
                    }
                }
            }
        }

        AppShortcut shortcut;
        shortcut.id = id;
        shortcut.label = label.isEmpty() ? id : label;
        shortcut.intentArgs = args;

        // 一条 intent 都拼不出来的（既没 act 也没 cmp）留着也没用，还会变成菜单里
        // 点了必然失败的一项。
        if (!args.isEmpty())
        {
            byPackage[package].append(shortcut);
        }
    }

    return byPackage;
}

QString Utils::amStartFailureReason(const QString& output)
{
    const QString t = output.trimmed();
    if (t.isEmpty())
    {
        return QString();
    }

    if (t.contains(QLatin1String("unknown error code -96")))
    {
        return QCoreApplication::translate("rs4a", 
            "Android 取消了在虚拟屏上的 Activity 启动（START_CANCELED）。\n"
            "已发送 NEW_TASK；如果仍失败，可能是该组件不支持当前虚拟显示配置。");
    }

    // 这一条单独认，因为它是**最常见**的失败，而且原因对用户完全不直观 ——
    // 需要说清"不是你操作错了，是系统不允许"。
    if (t.contains(QLatin1String("Permission Denial"))
        || t.contains(QLatin1String("Security exception")))
    {
        return QCoreApplication::translate("rs4a", 
            "系统拒绝启动这个界面：它没有导出（non-exported）。\n"
            "安卓只允许应用自己拉起这类界面 —— 连 adb shell 都没有这个权限"
            "（缺 START_ANY_ACTIVITY），只有设备端的应用进程才有。");
    }

    if (t.contains(QLatin1String("Unable to find explicit activity class"))
        || t.contains(QLatin1String("does not exist"))
        || t.contains(QLatin1String("Unknown component")))
    {
        return QCoreApplication::translate("rs4a", "设备上找不到这个组件：应用可能已卸载，或版本与登记的信息不一致。");
    }

    if (t.contains(QLatin1String("Error:")))
    {
        // 只把 "Error:" 那一行给用户，别把整段 Java 栈糊到窗口上。
        for (const QString& line : t.split(QLatin1Char('\n')))
        {
            const QString s = line.trimmed();
            if (s.startsWith(QLatin1String("Error:")))
            {
                return s;
            }
        }
        return QCoreApplication::translate("rs4a", "am start 报告了一个错误，详见“运行状况”的程序日志。");
    }

    return QString();
}

// ---------------------------------------------------------------------------
//  AdbCommand —— 异步 adb 命令
// ---------------------------------------------------------------------------

AdbCommand::AdbCommand(QObject* parent)
    : QObject(parent)
{
}

AdbCommand::~AdbCommand()
{
    cancel();
}

bool AdbCommand::isRunning() const
{
    return m_proc != nullptr;
}

void AdbCommand::start(const QStringList& args, int timeoutMs)
{
    // 重复发起时不是拒绝，是换命令 —— 上一次的进程留着只会占着 adb server。
    cancel();

    m_timedOut = false;
    m_reported = false;

    m_proc = new QProcess(this);
    m_proc->setProgram(AppConfig::adbPath);
    m_proc->setArguments(args);

    // QProcess 没有内建超时，自己拿计时器兜。到时 kill 掉，收尾统一走
    // onProcessFinished()（kill 会让进程以 CrashExit 结束），所以这里只置标记。
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(timeoutMs);
    connect(m_timeout, &QTimer::timeout, this, [this]() {
        if (!m_proc)
        {
            return;
        }
        m_timedOut = true;
        m_proc->kill();
    });

    // 参数用 lambda 吞掉：处理函数内部一律从 m_proc 现读状态，
    // 免得同时维护"信号给的参数"和"成员里的状态"两份真相。
    connect(m_proc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        onProcessFinished();
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        onProcessError();
    });

    m_timeout->start();
    m_proc->start();
}

void AdbCommand::cancel()
{
    if (!m_proc)
    {
        return;
    }
    // 取消是调用方主动的，不该再回一个失败信号去打断它。
    m_reported = true;
    teardown();
}

void AdbCommand::cancelAsync()
{
    m_reported = true;
    if (m_timeout) {
        m_timeout->stop(); m_timeout->deleteLater(); m_timeout = nullptr;
    }
    if (m_proc) {
        auto* process = m_proc;
        m_proc = nullptr;
        process->disconnect(this);
        ProcessCleanup::stopAsync(process);
    }
}

void AdbCommand::onProcessError()
{
    if (!m_proc || m_reported)
    {
        return;
    }

    // FailedToStart 之后 QProcess **不会**再发 finished()。
    // 只等 finished 的话这次命令就永远没有结果，界面会一直卡在转圈上。
    if (m_proc->error() != QProcess::FailedToStart)
    {
        // Crashed 之类紧接着还会有 finished()，交给 onProcessFinished() 统一收尾，
        // 免得同一次失败报两遍。
        return;
    }

    m_reported = true;
    const QString message =
        ExecException(ExecError::FailedToStart,
                      AppConfig::adbPath,
                      QCoreApplication::translate("rs4a", "无法启动进程：%1").arg(m_proc->errorString()))
            .message();
    teardown();
    emit finished(false, QString(), message);
}

void AdbCommand::onProcessFinished()
{
    if (!m_proc || m_reported)
    {
        return;
    }
    m_reported = true;

    // teardown() 会把进程和它的缓冲区一起放掉，所以先把要用的都取出来。
    const int exitCode = m_proc->exitCode();
    const QProcess::ExitStatus status = m_proc->exitStatus();
    // 统一走 execDecodeOutput：adb 输出的是 UTF-8 而非本机 ANSI，
    // 直接 fromLocal8Bit() 会把中文报错变成乱码。
    const QString out = execDecodeOutput(m_proc->readAllStandardOutput());
    const QString err = execDecodeOutput(m_proc->readAllStandardError());
    const bool timedOut = m_timedOut;

    teardown();

    // emit 之后调用方可能把我们删掉，所以每个分支都立刻 return，不再碰成员。
    if (auto failure = adbFailure(exitCode, status, err, timedOut))
    {
        emit finished(false, QString(), failure->message());
        return;
    }
    emit finished(true, out, QString());
}

void AdbCommand::teardown()
{
    if (m_timeout)
    {
        m_timeout->stop();
        m_timeout->deleteLater();
        m_timeout = nullptr;
    }
    if (m_proc)
    {
        // 取消时先断开，再等子进程退出，避免等待中的 finished() 回调旧命令。
        // 用 deleteLater 而非 delete —— 可能正处在该进程自己的信号回调里。
        m_proc->disconnect(this);
        ProcessCleanup::stop(*m_proc);
        m_proc->deleteLater();
        m_proc = nullptr;
    }
}
