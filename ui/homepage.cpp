// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "adb/androidabi.h"
#include <QCoreApplication>
#include "homepage.h"
#include "app/notificationwatcher.h"
#include "app/storageforwardcleanup.h"
#include "uistyle.h"

#include <QFont>
#include <QFontInfo>
#include <QDialog>
#include <QTimer>
#include "elateachingtip.h"
#include <QToolTip>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QClipboard>
#include <QGuiApplication>
#include <utility>
#include <QProcess>
#include <QFileInfo>
#include <QJsonDocument>
#include "pcdisksession.h"
#include "pcsmbcredentials.h"
#include <QUuid>

#include "ElaLineEdit.h"
#include "ElaCheckBox.h"
#include "ElaContentDialog.h"
#include "ElaPushButton.h"
#include "ElaRadioButton.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToolButton.h"
#include "ElaDrawerArea.h"
#include "ElaToggleSwitch.h"
#include <QSet>
#include <QShowEvent>
#include <QHideEvent>
#include "adbdevicerow.h"
#include "logbus.h"
#include "mdnsbrowser.h"
#include "mdnsdevicerow.h"
#include "notify.h"
#include "taskbus.h"
#include "pairingdialog.h"
#include "processcleanup.h"
#include "toast.h"
#include "dangerpushbutton.h"
#include "devicestate.h"
#include "filesystemmount.h"
#include "confirmdialog.h"
#include "scrcpy/scrcpyprotocol.h"
#include "sessionbus.h"
#include "audioplayer.h"
#include "audiorouter.h"
#include "sndcpysession.h"
#include "ui_homepage.h"
#include "utils.h"
#include "appconfig.h"
#include "bandwidth.h"
#include "shell/openshelllauncher.h"

namespace {

constexpr quint16 kPcStorageSmbPort = 1445;

/// 模拟磁盘点“挂载”后等多久还没就绪就去查一次锁屏状态。
constexpr int kPcDiskWaitProbeMs = 5000;

ElaToolButton* makeInfoButton(QWidget* parent, const QString& description)
{
    auto* button = new ElaToolButton(parent);
    button->setElaIcon(ElaIconType::CircleInfo);
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setAccessibleName(description);
    button->setToolTip(description);
    return button;
}

void showFilesystemLinkHelp(QWidget* parent)
{
    showInformationDialog(parent, QCoreApplication::translate("rs4a", "创建符号链接"), QCoreApplication::translate("rs4a", 
        "<p>RSA 支持读取和创建符号链接。在默认 Windows 权限配置下，非提权进程缺少"
        "<a href=\"https://learn.microsoft.com/en-us/previous-versions/windows/it-pro/windows-10/security/threat-protection/security-policy-settings/create-symbolic-links\">"
        "SeCreateSymbolicLinkPrivilege</a>，即使开启开发者模式，也可能无法在挂载盘上创建符号链接。</p>"
        "<p>提权进程通常看不到普通进程映射的盘符。"
        "<a href=\"https://learn.microsoft.com/zh-cn/troubleshoot/windows-client/networking/mapped-drives-not-available-from-elevated-command\">"
        "EnableLinkedConnections</a> 可以让关联的登录会话共享映射。想避免修改系统设置，"
        "可以以管理员身份重启 RSA，再重新挂载手机文件系统。</p>"
        "<p>Android 的 <code>/sdcard</code> 和 <code>/storage/emulated/0/</code> 使用 FUSE，"
        "这两个路径本身不支持创建符号链接。提升 Windows 权限也无法改变这一限制。</p>"));
}

/// 出错文本里带着"本地端口被系统拒绝"的特征时，把本机端口段的说明一并写进日志。
///
/// 这台机器上电脑目录服务起不来，八成不是端口写错了，而是 Windows 的动态端口段里
/// 夹着 Hyper-V/WinNAT 的保留区间；只写"启动失败"，用户只会反复重启程序。
QString withPortHint(const QString& error)
{
    const QString hint = Utils::portExclusionHint(error);
    return hint.isEmpty() ? error : error + QStringLiteral("\n") + hint;
}

/// 这些错误说明手机上有上次会话残留的模拟磁盘卷，必须走“强制清理残留卷”才能恢复。
/// 命中时返回出错的那一行，方便原样展示给用户；普通错误返回空串。
QString pcDiskForceCleanupReason(const QString& error)
{
    static const QStringList markers{
        QStringLiteral("Multiple stub volumes"),
        QStringLiteral("Cannot verify ownership"),
        QStringLiteral("Unmount the simulated disk before cleanup"),
        QStringLiteral("Stale volume is still active"),
        QStringLiteral("Cannot forget stale volume"),
        QStringLiteral("Volume path or UUID is already in use"),
        QStringLiteral("Volume directory contains files"),
    };
    for (const QString& line : error.split(QLatin1Char('\n'))) {
        for (const QString& marker : markers) {
            if (line.contains(marker)) return line.trimmed().left(400);
        }
    }
    return {};
}

bool confirmDiskCleanup(QWidget* parent, bool& emptyOnly)
{
    ElaContentDialog dialog(parent);
    auto* body = new QWidget(&dialog);
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 24, 20, 14);
    auto* title = new ElaText(QCoreApplication::translate("rs4a", "数据丢失风险"), UiStyle::FontDialogTitle, body);
    title->setWordWrap(false);
    layout->addWidget(title);
    layout->addSpacing(10);
    auto* message = new ElaText(QCoreApplication::translate("rs4a", 
        "卸载虚拟磁盘后，部分应用可能会因为权限放开而在 /storage/{id}/Android 创建文件夹。\n"
        "一般来说不会出现保存文件的情况，但是目前没有绝对的保证。\n"
        "开启后，每次挂载时会直接删除目录重建。取消勾选将删除其中的文件和文件夹。\n"
        "勾选下面的复选框以在删除前检查确实全为空目录，否则放弃挂载并警告。"),
        UiStyle::FontItemTitle, body);
    message->setWordWrap(false);
    layout->addWidget(message);
    auto* check = new ElaCheckBox(body);
    check->setText(QCoreApplication::translate("rs4a", "清理前检查空目录（可能减慢加载速度）"));
    check->setChecked(true);
    layout->addWidget(check);
    dialog.setCentralWidget(body);
    dialog.setLeftButtonText(QCoreApplication::translate("rs4a", "取消"));
    dialog.setMiddleButtonText(QString());
    dialog.setRightButtonText(QCoreApplication::translate("rs4a", "确认"));
    if (dialog.exec() != QDialog::Accepted) return false;
    emptyOnly = check->isChecked();
    return true;
}

// Segoe 图标字体的码位。
// Win11 装的是 "Segoe Fluent Icons"，Win10 装的是 "Segoe MDL2 Assets"，
// 两者在下面这两个码位上同码位，可以互为兜底。
//
//   U+E72C = Refresh
//   U+F16A = ProgressRingDots —— 一圈点，就是 Windows 那个进度环的静止形态。
//           （注意 Segoe Fluent Icons 里**没有**会自己转的动画字形，
//             真 Windows 启动转圈用的是另外的 Segoe Boot Mono，普通应用拿不到。）
constexpr ushort kGlyphRefresh = 0xE72C;
constexpr ushort kGlyphSpinner = 0xF16A;

/// 返回第一个真正装了的图标字体族名；都没有就返回空串。
QString pickIconFamily()
{
    const QStringList candidates{
        QStringLiteral("Segoe Fluent Icons"),
        QStringLiteral("Segoe MDL2 Assets"),
    };
    for (const QString& family : candidates)
    {
        // 字体没装时 QFontInfo 会返回被替换后的族名 —— 借这个判定可用性，
        // 比遍历 QFontDatabase::families() 便宜，也不用猜全名。
        if (QFontInfo(QFont(family)).family().compare(family, Qt::CaseInsensitive) == 0)
        {
            return family;
        }
    }
    return {};
}

/// 把按钮做成设备抽屉同款的方形刷新键。
///
/// 没有图标字体时退回“刷新”文字：设备抽屉的按钮是代码创建的，原来直接 return
/// 会留下一个空按钮；这里统一兜底。
void applyRefreshButtonLook(ElaPushButton* button)
{
    if (!button)
    {
        return;
    }

    button->setToolTip(QCoreApplication::translate("rs4a", "刷新"));
    button->setAccessibleName(QCoreApplication::translate("rs4a", "刷新"));

    const QString iconFamily = pickIconFamily();
    if (iconFamily.isEmpty())
    {
        button->setText(QCoreApplication::translate("rs4a", "刷新"));
        button->setFixedWidth(64);
        return;
    }

    QFont iconFont(iconFamily);
    iconFont.setPixelSize(15);
    button->setFont(iconFont);
    button->setText(QString(QChar(kGlyphRefresh)));
    button->setFixedWidth(38);
}

/// `host:port`，IPv6 自动加方括号（adb 也要求这个写法）。
QString formatEndpoint(const QString& host, int port)
{
    if (host.isEmpty() || port <= 0)
    {
        return {};
    }
    if (host.contains(QLatin1Char(':')) && !host.startsWith(QLatin1Char('[')))
    {
        return QStringLiteral("[%1]:%2").arg(host).arg(port);
    }
    return QStringLiteral("%1:%2").arg(host).arg(port);
}

bool isPairingCodeValid(const QString& code)
{
    if (code.size() != 6)
    {
        return false;
    }
    for (const QChar ch : code)
    {
        if (!ch.isDigit())
        {
            return false;
        }
    }
    return true;
}

/// adb connect 失败时，给“可能还没配对”的情况补一句可执行的提示。
QString pairingHintFor(const QString& reason, bool fromMdnsRow, bool fromDeviceRow)
{
    const QString lower = reason.toLower();
    if (lower.contains(QStringLiteral("authenticate"))
        || lower.contains(QStringLiteral("authentication"))
        || lower.contains(QStringLiteral("pairing")))
    {
        if (fromMdnsRow)
        {
            return QCoreApplication::translate("rs4a", "如设备尚未与本机配对，请点该设备的“配对”按钮。");
        }
        if (fromDeviceRow)
        {
            return QCoreApplication::translate("rs4a", "如尚未配对，请先在“使用无线连接”里配对。");
        }
        return QCoreApplication::translate("rs4a", "如尚未配对，请先在“配对设备”区域完成配对。");
    }
    return {};
}

QString mdnsKey(MdnsDiscovery::Kind kind, const QString& instanceName)
{
    return QString::number(static_cast<int>(kind)) + QLatin1Char('|') + instanceName.toLower();
}

/// `adb devices -l` 每行的第二列是状态（device / offline / unauthorized ...）。
QMap<QString, QString> parseAdbDeviceStates(const QString& output)
{
    QMap<QString, QString> states;
    const QStringList lines = output.split(QRegularExpression(QStringLiteral("[\r\n]+")),
                                           Qt::SkipEmptyParts);
    for (const QString& rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('*')) ||
            line.startsWith(QStringLiteral("List of devices")))
        {
            continue;
        }
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")),
                                             Qt::SkipEmptyParts);
        if (parts.size() >= 2)
        {
            states.insert(parts.at(0), parts.at(1));
        }
    }
    return states;
}

QMap<QString, QString> parseAdbDeviceNames(const QString& output)
{
    QMap<QString, QString> names;
    const QStringList lines = output.split(QRegularExpression(QStringLiteral("[\r\n]+")),
                                           Qt::SkipEmptyParts);
    for (const QString& rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('*')) ||
            line.startsWith(QStringLiteral("List of devices")))
        {
            continue;
        }
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.isEmpty())
        {
            continue;
        }
        const QString serial = parts.at(0);
        for (const QString& part : parts)
        {
            if (part.startsWith(QStringLiteral("model:")))
            {
                QString model = part.mid(6).replace(QLatin1Char('_'), QLatin1Char(' '));
                if (!model.isEmpty())
                {
                    names.insert(serial, model);
                }
                break;
            }
        }
    }
    return names;
}

/// 警告小字的颜色 —— 与 logpage.cpp 里 Warn 级别同一套两档。
///
/// 浅色主题**不能直接用黄**：纯黄在白底上几乎看不见，所以取深琥珀。
/// （Ela 主题色板里没有语义状态色，只有 Primary 系列，所以只能写死这两档。）
QColor warnTextColor(ElaThemeType::ThemeMode mode)
{
    return (mode == ElaThemeType::Dark) ? QColor(0xFF, 0xB9, 0x00) : QColor(0x8A, 0x53, 0x00);
}

/// 写一条日志到全局总线。本页不再自己存日志，只负责把过程报出去。
void log(LogLevel level, const QString& text)
{
    LogBus::instance()->append(level, text);
}

void log(const QString& text)
{
    LogBus::instance()->append(text);
}

/// adb 无线调试的默认端口（`adb tcpip 5555` 的约定俗成值）。
constexpr int kDefaultRemotePort = 5555;

/// 解析“主机[:端口]”。
///
/// 端口可省略，缺省用 kDefaultRemotePort —— 让用户少敲 5 个字符，
/// 而 5555 是所有人都在用的默认值，省略不会引起歧义。
///
/// 只按**最后一个**冒号切，所以 `[::1]:5555` 这种带方括号的 IPv6 字面量也能正确解析。
/// 但 `::1` 这种不加括号的写法会被误切（adb 本来也要求 IPv6 加方括号）。
bool parseRemoteAddress(const QString& input, QString* host, int* port)
{
    const QString text = input.trimmed();
    if (text.isEmpty())
    {
        return false;
    }

    const int colon = text.lastIndexOf(QLatin1Char(':'));
    if (colon < 0)
    {
        *host = text;
        return true; // 端口保持调用方给的默认值
    }

    bool ok = false;
    const int value = text.mid(colon + 1).toInt(&ok);
    if (!ok || value <= 0 || value > 65535)
    {
        return false;
    }

    const QString candidate = text.left(colon);
    if (candidate.isEmpty())
    {
        return false;
    }

    *host = candidate;
    *port = value;
    return true;
}

} // namespace

HomePage::HomePage(QWidget *parent)
    : ElaScrollPage(parent)
    , ui(new Ui::HomePageContent)
{
    m_content = new QWidget(this);
    ui->setupUi(m_content);
    // 页面标题用 ElaScrollPage 自带的面包屑，不再在内容区里再画一份。
    addCentralWidget(m_content);
    setPageTitlePixelSize(UiStyle::FontPageTitle);

    initStatus();
    initRefreshButton();
    initButtonColors();
    initConnections();

    refreshStatus();
    updateActionState();

    log(QCoreApplication::translate("rs4a", "就绪。"));

    // 本机端口分配体检：动态端口段被 Hyper-V/WinNAT 切碎时，adb 守护进程和
    // 电脑文件系统转发都会随机失败；先把原因写清楚，后面的报错才看得懂。
    const QString portHint = Utils::loopbackPortHint();
    if (!portHint.isEmpty())
    {
        log(LogLevel::Warn, portHint);
    }
    else
    {
        // 一切正常时只说明"保留段已经读到、新服务会避开"，免得以后又怀疑到端口上。
        const QString excluded = Utils::excludedPortSummary();
        if (!excluded.isEmpty())
        {
            log(excluded);
        }
    }

    // 起来后自动列一次设备。
    // Utils::listAdbDevices() 是同步阻塞的（内部 QProcess::waitForFinished），
    // adb server 已经热着时只有几十毫秒，但冷启动首次拉起 daemon 会久一点。
    // TODO: 把 listAdbDevices() 换成异步版本，彻底去掉这里的阻塞。
    QTimer::singleShot(0, this, &HomePage::onRefreshClicked);
}

HomePage::~HomePage()
{
    if (m_openShell)
    {
        m_openShell->shutdown();
    }
    stopPcStorageForward();
    if (m_pcDisk) {
        m_pcDisk->disconnect(this);
        delete m_pcDisk;
    }
    // 先切断信号再删 ui：ScrcpyConnection 的析构会做收尾，收尾里会发 finished()，
    // 而 HomePage 的槽函数会去写 ui —— 那时 ui 已经没了。
    if (m_conn)
    {
        m_conn->disconnect(this);
    }
    // 从全局总线卸掉：否则 MirrorPage 还以为这条连接活着。
    if (SessionBus::instance()->connection() == m_conn)
    {
        SessionBus::instance()->attach(nullptr);
    }
    delete ui;
}

// U+E72C 普通字体无法显示，为了明确意图这里单独封装成函数。
void HomePage::initRefreshButton()
{
    applyRefreshButtonLook(m_btDeviceRefresh);
}

// 按钮配色集中在这里 —— 之前这两行散在 initRefreshButton() 末尾，
// 和"刷新按钮"本身没关系，容易看漏。
void HomePage::initButtonColors()
{
    // 主操作：走 Ela 的主题强调色。
    // 注意用的是 ElaThemeColor(...) 而非字面量，所以 eTheme->setThemeColor()
    // 在运行期改了强调色后，重新调用本函数即可刷新。
    Utils::setBtnHighlightedColor(m_btDeviceTest);

}

void HomePage::initStatus()
{
    m_conn = new ScrcpyConnection(this);
    m_conn->setClipboardSyncEnabled(AppConfig::clipboardSync);
    connect(m_conn, &ScrcpyConnection::deviceClipboardChanged, this, [](const QString& text) {
        QClipboard* clipboard = QGuiApplication::clipboard();
        if (AppConfig::clipboardSync && clipboard->text() != text)
        {
            clipboard->setText(text);
        }
    });

    connect(m_conn, &ScrcpyConnection::stateChanged, this, &HomePage::onConnectionState);
    connect(m_conn, &ScrcpyConnection::logMessage, this, &HomePage::onConnectionLog);
    connect(m_conn, &ScrcpyConnection::sessionReady, this, &HomePage::onSessionReady);
    connect(m_conn, &ScrcpyConnection::finished, this, &HomePage::onConnectionFinished);

    // 挂到全局总线：MirrorPage 的屏幕控制读的是这条连接，不是桌面投屏会话。
    SessionBus::instance()->attach(m_conn);

    // “投屏”页的“启动”在未连接时会从这里请求建会话 —— 本页持有设备选择与码率，
    // 所以真正起会话的只能是本页。
    connect(SessionBus::instance(), &SessionBus::connectRequested, this,
            &HomePage::onConnectRequested);

    // 退出前的全局收尾：把这条会话停掉（设备端 server、reverse 映射都由它收）。
    connect(SessionBus::instance(), &SessionBus::shutdownRequested, this,
            &HomePage::onShutdownRequested);

    // 设备掉线（设备树监听 / 扫描失败 / 会话失败，都汇到 SessionBus::deviceLost）：
    // 立即刷新设备列表，别让下拉框还停在已经拔掉的那台上。
    connect(SessionBus::instance(), &SessionBus::deviceLost, this,
            [this](const QString&, const QString&) { refreshDeviceList(); });

    // 本页**不接 frameArrived**：视频流不在这里处理。
    // 连接层照常收流（必须把 socket 抽干），但帧的归宿是各路投屏会话
    // （见 MirrorSession），本页只关心"握手完了没有"。

    m_refresh = new AdbCommand(this);
    connect(m_refresh, &AdbCommand::finished, this, &HomePage::onRefreshFinished);
    m_adbMdnsLookup = new AdbCommand(this);
    connect(m_adbMdnsLookup, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString&) {
        m_adbMdnsEndpoints = ok ? MdnsDiscovery::adbConnectEndpoints(output) : QHash<QString, QString>{};
        applyDeviceList(true, std::exchange(m_devicesAwaitingMdns, {}), {});
    });

    m_remote = new AdbCommand(this);
    connect(m_remote, &AdbCommand::finished, this, &HomePage::onRemoteConnectFinished);

    m_pair = new AdbCommand(this);
    connect(m_pair, &AdbCommand::finished, this, &HomePage::onPairFinished);

    m_remove = new AdbCommand(this);
    connect(m_remove, &AdbCommand::finished, this, &HomePage::onRemoveFinished);

    m_test = new AdbCommand(this);
    connect(m_test, &AdbCommand::finished, this, &HomePage::onTestFinished);

    m_notifications = new NotificationWatcher([this] { const auto serial=selectedSerial(); return m_deviceStates.value(serial)==QStringLiteral("device")?serial:QString(); }, this);
    m_openShell = new OpenShellLauncher(this);
    connect(m_openShell, &OpenShellLauncher::busyChanged, this, [this](bool) {
        updateActionState();
    });
    connect(m_openShell, &OpenShellLauncher::launchFailed, this,
            [this](const QString& title, const QString& message) {
                log(LogLevel::Error, QStringLiteral("%1：%2").arg(title, message));
                notifyError(this, title, message);
                updateActionState();
            });
    connect(m_openShell, &OpenShellLauncher::shellStarted, this,
            [this](const QString& serial, bool mapped, int nodeCount) {
                if (mapped)
                {
                    log(LogLevel::Success,
                        QCoreApplication::translate("rs4a", "已打开设备 Shell（含 pcpath，%1 个节点）：%2")
                            .arg(nodeCount)
                            .arg(serial));
                }
                else
                {
                    log(LogLevel::Success, QCoreApplication::translate("rs4a", "已打开设备 Shell：%1").arg(serial));
                }
                updateActionState();
            });
    connect(m_openShell, &OpenShellLauncher::preparationCancelled, this,
            [this](const QString& reason) {
                log(LogLevel::Warn, QCoreApplication::translate("rs4a", "打开设备 Shell 已取消：%1").arg(reason));
                updateActionState();
            });

    // ---- 声音 ----
    // 原生链路：scrcpy 的音频 socket 直接送 PCM。默认静音，桌面窗口起来才出声
    // （见 MirrorPage::startMirrorSession）。
    // Native PCM ownership belongs to AudioRouter; one source may feed multiple outputs.
    connect(m_conn, &ScrcpyConnection::audioStreamDisabled, this, [this]() {
        // 设备端显式说"没有音频"：Android 10 及以下，或者锁屏/采集失败。
        // 这是降级，不是错误 —— 视频继续。
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "设备端未提供音频（Android 10 及以下或采集失败），画面照常"));
    });
    connect(m_conn, &ScrcpyConnection::audioUnavailable, this, [this](const QString& reason) {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "声音共享不可用：%1").arg(reason));
    });

    // Android 10：sndcpy。它自己是独立进程，这里只负责编排与收 PCM。
    m_sndcpy = new SndcpySession(this);
    connect(m_sndcpy, &SndcpySession::pcmArrived, this, [](const QByteArray& pcm) {
        AudioPlayer::instance()->write(pcm);
    });
    connect(m_sndcpy, &SndcpySession::failed, this, [this](const QString& reason) {
        notifyWarning(this, QCoreApplication::translate("rs4a", "声音共享不可用"), reason);
    });

    m_sdkProbe = new AdbCommand(this);
    connect(m_sdkProbe, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString& errorMessage) {
                const QString serial = m_pendingStartSerial;
                m_pendingStartSerial.clear();
                if (serial.isEmpty())
                {
                    return;
                }

                int sdk = -1;
                if (ok)
                {
                    sdk = output.trimmed().toInt();
                }
                if (sdk > 0)
                {
                    m_sdkCache.insert(serial, sdk);
                    log(QCoreApplication::translate("rs4a", "设备 Android SDK = %1").arg(sdk));
                }
                else
                {
                    // 探测失败不拦路：按 Android 11+ 试一次，猜错最多没声音。
                    log(LogLevel::Warn,
                        QCoreApplication::translate("rs4a", "读取设备 Android 版本失败（%1），按 Android 11+ 尝试声音")
                            .arg(ok ? QCoreApplication::translate("rs4a", "输出不可解析") : errorMessage));
                }
                startSessionWithSdk(serial, sdk);
            });

    initDeviceDrawer();
    initMdnsDrawer();
    initManualWirelessDrawer();
    initFilesystemDrawer();
    initPcStorageDrawer();
    initCapabilityDrawer();


}

void HomePage::initDeviceList()
{
    m_deviceListHost = new QWidget;
    auto* hostLayout = new QVBoxLayout(m_deviceListHost);
    hostLayout->setContentsMargins(9, 6, 9, 9);
    hostLayout->setSpacing(8);

    // 刷新键放到内容区顶部、右对齐；和“使用无线连接”保持同一套位置。
    auto* toolbar = new QWidget(m_deviceListHost);
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->addStretch();
    m_btDeviceRefresh = new ElaPushButton(toolbar);
    toolbarLayout->addWidget(m_btDeviceRefresh);
    hostLayout->addWidget(toolbar);

    m_deviceRowsHost = new QWidget(m_deviceListHost);
    m_deviceRowsLayout = new QVBoxLayout(m_deviceRowsHost);
    m_deviceRowsLayout->setContentsMargins(0, 0, 0, 0);
    m_deviceRowsLayout->setSpacing(2);
    hostLayout->addWidget(m_deviceRowsHost);
}

void HomePage::initDeviceDrawer()
{
    initDeviceList();

    m_deviceDrawer = new ElaDrawerArea(m_content);
    m_deviceDrawer->setHeaderHeight(54);

    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    // 上下不留 CardMargin：头部总高 54，测试按钮固定 38。留 12 的话内容区只剩
    // 30，按钮会被顶到偏下的位置，和标题不在一条水平中心线上。
    headerLayout->setContentsMargins(UiStyle::CardMargin, 0, UiStyle::CardMargin, 0);

    auto* deviceTitle = new ElaText(QCoreApplication::translate("rs4a", "选择设备"), UiStyle::FontItemTitle, header);
    deviceTitle->setWordWrap(false);
    headerLayout->addWidget(deviceTitle);
    m_currentLabel = new ElaText(header);
    m_currentLabel->setText(QCoreApplication::translate("rs4a", "当前：未选择设备"));
    m_currentLabel->setTextPixelSize(12);
    m_currentLabel->setWordWrap(false);
    headerLayout->addWidget(m_currentLabel);
    headerLayout->addStretch();

    m_btStartShell = new ElaPushButton(QCoreApplication::translate("rs4a", "打开 Shell"), header);
    m_btStartShell->setFixedWidth(90);
    headerLayout->addWidget(m_btStartShell, 0, Qt::AlignVCenter);

    // 测试按钮留在头部；刷新键已移到内容区顶部。
    m_btDeviceTest = new ElaPushButton(QCoreApplication::translate("rs4a", "测试"), header);
    m_btDeviceTest->setFixedWidth(90);
    headerLayout->addWidget(m_btDeviceTest, 0, Qt::AlignVCenter);

    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) {
                updateCurrentDeviceLabel();
            });

    m_deviceDrawer->setDrawerHeader(header);
    m_deviceDrawer->addDrawer(m_deviceListHost);

    const int index = ui->layRoot->indexOf(ui->placeholderDevice);
    ui->layRoot->removeWidget(ui->placeholderDevice);
    ui->placeholderDevice->deleteLater();
    ui->placeholderDevice = nullptr;
    ui->layRoot->insertWidget(index, m_deviceDrawer);
}

void HomePage::initFilesystemDrawer()
{
    auto* drawer = new ElaDrawerArea(m_content);
    drawer->setHeaderHeight(54);
    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                     UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    auto* filesystemTitle = new ElaText(QCoreApplication::translate("rs4a", "挂载手机文件系统"), UiStyle::FontItemTitle, header);
    filesystemTitle->setWordWrap(false);
    headerLayout->addWidget(filesystemTitle);
    auto* linkHelp = makeInfoButton(header, QCoreApplication::translate("rs4a", "创建符号链接说明"));
    headerLayout->addWidget(linkHelp);
    connect(linkHelp, &ElaToolButton::clicked, this, [this]() {
        showFilesystemLinkHelp(window());
    });
    headerLayout->addStretch();
    m_btFilesystemMount = new ElaPushButton(QCoreApplication::translate("rs4a", "挂载"), header);
    m_btFilesystemMount->setMinimumWidth(116);
    m_btFilesystemMount->setEnabled(false);
    headerLayout->addWidget(m_btFilesystemMount);
    connect(m_btFilesystemMount, &ElaPushButton::clicked, this, &HomePage::filesystemMountRequested);
    drawer->setDrawerHeader(header);

    const auto addToggle = [this, drawer](const QString& label, bool& setting,
                                          const QString& description = QString()) {
        const auto row = addDrawerRow(drawer, label, description);
        auto* field = new ElaToggleSwitch(row.widget);
        field->setAccessibleName(label);
        row.layout->addWidget(field);
        connect(field, &ElaToggleSwitch::toggled, this, [this, &setting](bool checked) {
            setting = checked;
            AppConfig::save();
            emit filesystemPreferencesChanged();
        });
        return field;
    };

    m_swFilesystemEnabled = addToggle(QCoreApplication::translate("rs4a", "总开关"), AppConfig::mountFilesystem);
    {
        const auto row = addDrawerRow(drawer, QCoreApplication::translate("rs4a", "挂载路径"));
        m_editFilesystemPath = new ElaLineEdit(row.widget);
        m_editFilesystemPath->setMinimumWidth(220);
        row.layout->addWidget(m_editFilesystemPath);
    }
    connect(m_editFilesystemPath, &ElaLineEdit::editingFinished, this, [this]() {
        const QString path = m_editFilesystemPath->text().trimmed();
        static const QRegularExpression controls(QStringLiteral(R"([\x00-\x1f])"));
        if (!path.startsWith(QLatin1Char('/')) || controls.match(path).hasMatch()) {
            m_editFilesystemPath->setText(AppConfig::filesystemPath);
            notifyWarning(this, QCoreApplication::translate("rs4a", "挂载路径无效"),
                          QCoreApplication::translate("rs4a", "请输入以 / 开头的 Android 绝对路径。"));
            return;
        }
        m_editFilesystemPath->setText(path);
        if (path == AppConfig::filesystemPath) {
            return;
        }
        AppConfig::filesystemPath = path;
        AppConfig::save();
        emit filesystemPreferencesChanged();
    });
    m_swFilesystemRoot = addToggle(QStringLiteral("Root"), AppConfig::filesystemRoot);
    m_swFilesystemRoot->setToolTip(QCoreApplication::translate("rs4a", "使用手机上的 su 以 Root 权限挂载"));
    m_swFilesystemReadOnly = addToggle(QCoreApplication::translate("rs4a", "只读"), AppConfig::filesystemReadOnly);
    m_swFilesystemNamespaceWrite =
        addToggle(QCoreApplication::translate("rs4a", "命名空间写入"), AppConfig::filesystemNamespaceWrite,
                  QCoreApplication::translate("rs4a", "允许创建、删除、改名和修改链接。关闭后只能修改已有文件内容"));
    syncFilesystemPreferences();
    const int spacerIndex = ui->layRoot->indexOf(ui->spacerRoot);
    ui->layRoot->insertWidget(spacerIndex >= 0 ? spacerIndex : ui->layRoot->count(), drawer);
}

void HomePage::initPcStorageDrawer()
{
    auto* drawer = new ElaDrawerArea(m_content);
    drawer->setHeaderHeight(54);
    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                     UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    auto* pcStorageTitle = new ElaText(QCoreApplication::translate("rs4a", "电脑文件系统挂载"), UiStyle::FontItemTitle, header);
    pcStorageTitle->setWordWrap(false);
    headerLayout->addWidget(pcStorageTitle);
    headerLayout->addStretch();
    m_btPcStorage = new ElaPushButton(QCoreApplication::translate("rs4a", "开始转发"), header);
    m_btPcStorage->setMinimumWidth(116);
    headerLayout->addWidget(m_btPcStorage);
    drawer->setDrawerHeader(header);

    // SMB 转发和模拟磁盘是同一组单选：整组放进同一个 addDrawer 子项，
    // 两项之间不画分割线（分割线只出现在相邻子项之间），否则会像两行复选框。
    struct ModeBlock
    {
        ElaRadioButton* radio{nullptr};
        QVBoxLayout* layout{nullptr};
    };
    auto* modes = new QWidget;
    auto* modesLayout = new QVBoxLayout(modes);
    modesLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                    UiStyle::CardMargin, UiStyle::ListRowMarginV);
    modesLayout->setSpacing(UiStyle::DrawerRowSpacing);
    // QRadioButton 的互斥是按父控件分组的，两个单选必须共用同一个 parent。
    // 所以每项用嵌套的 QVBoxLayout（而不是 QWidget）承载标题和小字 ——
    // 放进子 QWidget 会把单选重新挂到那个子控件下，互斥就断了（两个都能选中）。
    const auto addModeBlock = [this, modes, modesLayout](const QString& label, ElaText** detailOut) {
        auto* blockLayout = new QVBoxLayout;
        blockLayout->setContentsMargins(0, 0, 0, 0);
        blockLayout->setSpacing(UiStyle::TitleDescSpacing);
        auto* radio = new ElaRadioButton(label, modes);
        blockLayout->addWidget(radio);
        auto* detail = detailText(QString(), modes);
        detail->setWordWrap(true);
        blockLayout->addWidget(detail);
        modesLayout->addLayout(blockLayout);
        *detailOut = detail;
        return ModeBlock{radio, blockLayout};
    };
    const auto smbBlock = addModeBlock(QCoreApplication::translate("rs4a", "SMB 转发"), &m_pcStorageSmbDescription);
    auto* smb = smbBlock.radio;
    ElaText* diskDetail = nullptr;
    const auto diskBlock = addModeBlock(QCoreApplication::translate("rs4a", "模拟磁盘"), &diskDetail);
    auto* disk = diskBlock.radio;
    diskDetail->setText(QCoreApplication::translate("rs4a", "需要 root 权限，可以被系统文件管理识别"));

    // 两个磁盘按钮收进一个子容器：容器一起显示/隐藏，隐藏时连它上方的空隙也不占。
    m_pcDiskActions = new QWidget(modes);
    auto* diskActionsLayout = new QVBoxLayout(m_pcDiskActions);
    diskActionsLayout->setContentsMargins(0, UiStyle::DrawerRowSpacing, 0, 0);
    diskActionsLayout->setSpacing(UiStyle::DrawerRowSpacing);
    m_btPcDiskReset = new ElaPushButton(QCoreApplication::translate("rs4a", "重置模拟磁盘标识"), m_pcDiskActions);
    diskActionsLayout->addWidget(m_btPcDiskReset);
    diskBlock.layout->addWidget(m_pcDiskActions);
    drawer->addDrawer(modes);

    connect(m_btPcDiskReset, &ElaPushButton::clicked, this, [this] {
        const QString serial = selectedSerial();
        if (m_pcDisk || m_pcStorageClosing || m_deviceStates.value(serial) != QStringLiteral("device")) return;
        if (!confirmAction(this, QCoreApplication::translate("rs4a", "重置模拟磁盘标识"),
                           QCoreApplication::translate("rs4a", "重置后，手机上已保存的 Windows 卷路径和文档记录将失效。\n"
                                          "请先卸载模拟磁盘，并确认要继续。"),
                           QCoreApplication::translate("rs4a", "重置"))) return;
        if (selectedSerial() != serial || m_pcDisk || m_pcStorageClosing ||
            m_deviceStates.value(serial) != QStringLiteral("device")) return;
        m_pcStorageAttemptedSerial = serial;
        m_pcDisk = new PcDiskSession(AppConfig::adbPath, serial, {}, false, this, PcDiskSession::Action::Reset);
        connect(m_pcDisk, &QThread::finished, this, [this] {
            const QString error = m_pcDisk->failure();
            const bool cancelled = m_pcDisk->isInterruptionRequested();
            m_pcDisk->deleteLater();
            m_pcDisk = nullptr;
            updatePcStorageDrawer();
            if (!error.isEmpty() && !m_pcStorageClosing) {
                if (!promptPcDiskForceCleanup(error))
                    notifyError(this, QCoreApplication::translate("rs4a", "无法重置模拟磁盘标识"), error);
            } else if (!cancelled && error.isEmpty())
                notifySuccess(this, QCoreApplication::translate("rs4a", "模拟磁盘标识已重置"), QCoreApplication::translate("rs4a", "下次挂载时将生成新标识。"));
        });
        m_pcDisk->start();
        updatePcStorageDrawer();
    });
    auto* cleanupButton = new DangerPushButton(QCoreApplication::translate("rs4a", "强制清理残留卷"), m_pcDiskActions);
    m_btPcDiskForceCleanup = cleanupButton;
    diskActionsLayout->addWidget(cleanupButton);
    connect(m_btPcDiskForceCleanup, &ElaPushButton::clicked, this, [this] {
        if (m_pcDisk || m_pcStorageClosing || !m_pcStorageName.isEmpty()
            || m_deviceStates.value(selectedSerial()) != QStringLiteral("device")) return;
        if (!confirmAction(this, QCoreApplication::translate("rs4a", "强制清理残留卷"),
                           QCoreApplication::translate("rs4a", "将清理当前设备上属于本程序的残留模拟磁盘卷，不会删除共享文件。\n"
                                          "请先停止所有模拟磁盘会话。需要 Root 授权。"),
                           QCoreApplication::translate("rs4a", "清理"))) return;
        startPcDiskForceCleanup();
    });
    m_pcStorageDiskMode = AppConfig::pcStorageDefaultDiskMode;
    smb->setChecked(!m_pcStorageDiskMode);
    disk->setChecked(m_pcStorageDiskMode);
    m_pcStorageStatus = detailText(QString(), drawer);
    m_pcStorageStatus->setWordWrap(true);
    // 保持 AutoText：SMB 那一组是纯文本（用 \n 换行），磁盘那一组带可点击的路径链接。
    m_pcStorageStatus->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse
                                               | Qt::LinksAccessibleByKeyboard);
    connect(m_pcStorageStatus, &QLabel::linkActivated, this, [this](const QString& link) {
        if (!link.startsWith(QStringLiteral("/storage/"))) return;
        QGuiApplication::clipboard()->setText(link);
        notifySuccess(this, QCoreApplication::translate("rs4a", "已复制"), QCoreApplication::translate("rs4a", "卷路径"));
    });
    {
        auto* row = new QWidget;
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                      UiStyle::CardMargin, UiStyle::ListRowMarginV);
        rowLayout->addWidget(m_pcStorageStatus);
        drawer->addDrawer(row);
    }

    // 挂载等待过久时的提醒。单独一个抽屉子项：显示时上方自然多出一条分割线，
    // 挂载成功后整行隐藏，分割线也跟着消失。
    m_pcDiskWaitRow = new QWidget;
    {
        auto* rowLayout = new QHBoxLayout(m_pcDiskWaitRow);
        rowLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                      UiStyle::CardMargin, UiStyle::ListRowMarginV);
        m_pcDiskWaitWarning = new ElaText(QString(), UiStyle::FontDescription, m_pcDiskWaitRow);
        m_pcDiskWaitWarning->setWordWrap(true);
        rowLayout->addWidget(m_pcDiskWaitWarning);
    }
    const auto applyWaitWarningColor = [this] {
        const QColor color = eTheme->getThemeMode() == ElaThemeType::Dark
            ? QColor(0xE8, 0xC4, 0x5A) : QColor(0x8A, 0x6D, 0x1B);
        m_pcDiskWaitWarning->setStyleSheet(QStringLiteral("color:%1;").arg(color.name()));
    };
    applyWaitWarningColor();
    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [applyWaitWarningColor](ElaThemeType::ThemeMode) { applyWaitWarningColor(); });
    drawer->addDrawer(m_pcDiskWaitRow);
    m_pcDiskWaitRow->hide();

    m_pcDiskWaitTimer = new QTimer(this);
    m_pcDiskWaitTimer->setSingleShot(true);
    m_pcDiskWaitTimer->setInterval(kPcDiskWaitProbeMs);
    connect(m_pcDiskWaitTimer, &QTimer::timeout, this, &HomePage::probePcDiskWaitState);
    // 卸载阶段的清理同样会被息屏/锁屏卡住：等几秒还没结束就探测一次，右下角提醒解锁。
    m_pcDiskStopTimer = new QTimer(this);
    m_pcDiskStopTimer->setSingleShot(true);
    m_pcDiskStopTimer->setInterval(kPcDiskWaitProbeMs);
    connect(m_pcDiskStopTimer, &QTimer::timeout, this, &HomePage::probePcDiskStopState);
    m_pcDiskStopProbe = new AdbCommand(this);
    connect(m_pcDiskStopProbe, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString&) {
        if (!ok || m_pcStorageClosing || !m_pcDisk || !m_pcDisk->isInterruptionRequested()) return;
        const bool asleep = output.contains(QStringLiteral("mWakefulness=Asleep"))
            || output.contains(QStringLiteral("mWakefulness=Dozing"));
        const bool locked = output.contains(QStringLiteral("showing=true"))
            || output.contains(QStringLiteral("mIsShowing=true"))
            || output.contains(QStringLiteral("mShowingLockscreen=true"))
            || output.contains(QStringLiteral("mDreamingLockscreen=true"));
        if (asleep) {
            log(LogLevel::Warn, QCoreApplication::translate("rs4a", "模拟磁盘卸载等待解锁：设备已息屏。"));
            notifyWarning(this, QCoreApplication::translate("rs4a", "等待解锁"),
                          QCoreApplication::translate("rs4a", "设备已息屏，点亮并解锁手机后清理会继续。"));
        } else if (locked) {
            log(LogLevel::Warn, QCoreApplication::translate("rs4a", "模拟磁盘卸载等待解锁：设备未解锁。"));
            notifyWarning(this, QCoreApplication::translate("rs4a", "等待解锁"),
                          QCoreApplication::translate("rs4a", "设备未解锁，解锁手机后清理会继续。"));
        }
    });
    m_pcDiskWaitProbe = new AdbCommand(this);
    connect(m_pcDiskWaitProbe, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString&) {
        if (m_pcStorageClosing || !m_pcDisk || m_pcDiskMounted || !m_pcStorageDiskMode
            || m_pcDisk->action != PcDiskSession::Action::Mount) return;
        // 探测失败、或者输出里没有锁屏信息：按“原因未知”提示，别硬说没解锁。
        m_pcDiskWaitReason = PcDiskWaitReason::Unknown;
        if (ok) {
            const bool locked = output.contains(QStringLiteral("showing=true"))
                || output.contains(QStringLiteral("mIsShowing=true"))
                || output.contains(QStringLiteral("mShowingLockscreen=true"))
                || output.contains(QStringLiteral("mDreamingLockscreen=true"))
                || output.contains(QStringLiteral("mWakefulness=Asleep"))
                || output.contains(QStringLiteral("mWakefulness=Dozing"));
            if (locked) m_pcDiskWaitReason = PcDiskWaitReason::Locked;
            // 顺带从 /storage 里认出卷目录：只有一个 root 的卷目录时才敢认领。
            static const QRegularExpression volumeLine(
                QStringLiteral("^d[-rwxsStT]{9}\\s+\\d+\\s+root\\s+root\\s+\\d+\\s+\\S+\\s+\\S+\\s+"
                               "([0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12})$"),
                QRegularExpression::MultilineOption);
            QStringList uuids;
            auto match = volumeLine.globalMatch(output);
            while (match.hasNext()) uuids.append(match.next().captured(1));
            uuids.removeDuplicates();
            if (uuids.size() == 1) m_pcDiskUuids.insert(m_pcDisk->serial, uuids.first());
        }
        updatePcStorageDrawer();
    });
    m_pcDiskCleanupSection = new QWidget;
    auto* cleanupLayout = new QVBoxLayout(m_pcDiskCleanupSection);
    cleanupLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                      UiStyle::CardMargin, UiStyle::ListRowMarginV);
    cleanupLayout->setSpacing(UiStyle::DrawerRowSpacing);
    m_pcDiskCleanup = new ElaCheckBox(QCoreApplication::translate("rs4a", "自动清理挂载点"), m_pcDiskCleanupSection);
    m_pcDiskCleanup->setTristate(true);
    const auto cleanupState = [](AppConfig::PcDiskCleanup mode) {
        return mode == AppConfig::PcDiskCleanup::All ? Qt::Checked
             : mode == AppConfig::PcDiskCleanup::EmptyDirectories ? Qt::PartiallyChecked : Qt::Unchecked;
    };
    m_pcDiskCleanup->setCheckState(cleanupState(AppConfig::pcDiskCleanup));
    cleanupLayout->addWidget(m_pcDiskCleanup);
    auto* cleanupDescription = detailText(QCoreApplication::translate("rs4a", "半选：仅清理空目录；全选：删除所有内容；未选：关闭。下次挂载时生效。"),
                                          m_pcDiskCleanupSection);
    cleanupDescription->setWordWrap(true);
    cleanupLayout->addWidget(cleanupDescription);
    const auto onCleanupStateChanged = [this, cleanupState](int) {
        const auto previous = AppConfig::pcDiskCleanup;
        if (previous != AppConfig::PcDiskCleanup::Off) {
            AppConfig::pcDiskCleanup = AppConfig::PcDiskCleanup::Off;
            const QSignalBlocker blocker(m_pcDiskCleanup);
            m_pcDiskCleanup->setCheckState(Qt::Unchecked);
        } else {
            {
                const QSignalBlocker blocker(m_pcDiskCleanup);
                m_pcDiskCleanup->setCheckState(cleanupState(previous));
            }
            bool emptyOnly = true;
            if (!confirmDiskCleanup(this, emptyOnly)) return;
            AppConfig::pcDiskCleanup = emptyOnly ? AppConfig::PcDiskCleanup::EmptyDirectories
                                                : AppConfig::PcDiskCleanup::All;
            const QSignalBlocker blocker(m_pcDiskCleanup);
            m_pcDiskCleanup->setCheckState(cleanupState(AppConfig::pcDiskCleanup));
        }
        AppConfig::save();
    };
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    connect(m_pcDiskCleanup, &ElaCheckBox::checkStateChanged, this, onCleanupStateChanged);
#else
    connect(m_pcDiskCleanup, &ElaCheckBox::stateChanged, this, onCleanupStateChanged);
#endif
    m_pcSmbLogin = detailText(QString(), drawer);
    m_pcSmbLogin->setTextFormat(Qt::RichText);
    m_pcSmbLogin->setWordWrap(true);
    m_pcSmbLogin->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    {
        auto* row = new QWidget;
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::ListRowMarginV,
                                      UiStyle::CardMargin, UiStyle::ListRowMarginV);
        rowLayout->addWidget(m_pcSmbLogin);
        drawer->addDrawer(row);
    }
    connect(m_pcSmbLogin, &QLabel::linkActivated, this, [this](const QString& link) {
        if (m_pcSmbAuthMode != "random" || !m_pcStoragePort) return;
        if (link == "username") QGuiApplication::clipboard()->setText(m_pcSmbUser);
        else if (link == "password") QGuiApplication::clipboard()->setText(m_pcSmbPassword);
        else return;
        notifySuccess(this, QCoreApplication::translate("rs4a", "已复制"), link == "username" ? QCoreApplication::translate("rs4a", "用户名")
                                                                        : QCoreApplication::translate("rs4a", "密码"));
    });
    drawer->addDrawer(m_pcDiskCleanupSection);
    const int spacerIndex = ui->layRoot->indexOf(ui->spacerRoot);
    ui->layRoot->insertWidget(spacerIndex >= 0 ? spacerIndex : ui->layRoot->count(), drawer);

    m_pcStorageCommand = new AdbCommand(this);
    m_pcSmbHost = new QProcess(this);
    connect(m_pcSmbHost, &QProcess::readyReadStandardOutput, this, [this] {
        while (m_pcSmbHost->canReadLine()) {
            const auto line = m_pcSmbHost->readLine().trimmed();
            if (!line.startsWith("READY ") || m_pcStorageName.isEmpty() || m_pcSmbHostPort) continue;
            m_pcSmbHostPort = line.mid(6).toUShort();
            if (!m_pcSmbHostPort) continue;
            m_pcStorageCommand->start({QStringLiteral("-s"), m_pcStorageSerial,
                QStringLiteral("shell"), QStringLiteral("getprop ro.product.cpu.abi")});
        }
    });
    const auto smbHostFailed = [this] {
        if (m_pcStorageName.isEmpty()) return;
        const auto detail = QString::fromUtf8(m_pcSmbHost->readAllStandardError()).trimmed().right(700);
        stopPcStorageForward();
        updatePcStorageDrawer();
        notifyError(this, QCoreApplication::translate("rs4a", "电脑 SMB 服务已结束"),
                    detail.isEmpty() ? QCoreApplication::translate("rs4a", "请检查节点路径与 SMB 组件。") : detail);
    };
    connect(m_pcSmbHost, &QProcess::finished, this, smbHostFailed);
    connect(m_pcSmbHost, &QProcess::errorOccurred, this, [smbHostFailed](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) smbHostFailed();
    });
    connect(m_pcSmbHost, &QProcess::readyReadStandardError, this, [this] {
        if (!m_pcSmbHostPort) return;
        const QString diagnostics = QString::fromUtf8(m_pcSmbHost->readAllStandardError()).trimmed();
        for (const auto& line : diagnostics.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (line.contains(QStringLiteral("WARN ")))
                log(LogLevel::Warn, QStringLiteral("SMB：") + line.section(QStringLiteral("WARN "), 1));
        }
    });
    m_pcStorageRelay = new QProcess(this);
    m_pcStorageRelay->setProcessChannelMode(QProcess::MergedChannels);
    connect(disk, &ElaRadioButton::toggled, this, [this](bool checked) {
        if (!checked && m_pcDisk) requestStopPcDisk();
        if (!checked) {
            if (m_pcDiskWaitTimer) m_pcDiskWaitTimer->stop();
            if (m_pcDiskWaitProbe) m_pcDiskWaitProbe->cancel();
            m_pcDiskWaitReason = PcDiskWaitReason::None;
        }
        m_pcStorageAttemptedSerial.clear();
        m_pcStorageDiskMode = checked;
        if (checked && !m_pcStorageName.isEmpty()) {
            stopPcStorageForward();
        }
        updatePcStorageDrawer();
        maybeAutoStartPcStorage();
    });
    connect(m_btPcStorage, &ElaPushButton::clicked, this, [this]() {
        if (m_pcStorageDiskMode) {
            mountPcDirectory();
        } else if (m_pcStoragePort) {
            m_pcStorageAttemptedSerial = m_pcStorageSerial;
            stopPcStorageForward();
        } else {
            startPcStorageForward();
        }
        updatePcStorageDrawer();
    });
    connect(m_pcStorageCommand, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString& error) {
        const bool wanted = !m_pcStorageClosing && !m_pcStorageDiskMode
                            && m_deviceRemovingSerial != m_pcStorageSerial
                            && selectedSerial() == m_pcStorageSerial
                            && m_deviceStates.value(m_pcStorageSerial) == QStringLiteral("device");
        if (!ok || !wanted) {
            stopPcStorageForward();
            if (wanted) {
                notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"), error);
            }
        } else if (m_pcStorageRelayPayload.isEmpty()) {
            const QString payloadName = AndroidAbi::payloadName(QStringLiteral("rs4a-smb-loopback"), output);
            const QString payload = QCoreApplication::applicationDirPath() + QStringLiteral("/smb/") + payloadName;
            if (payloadName.isEmpty() || !QFileInfo(payload).isFile()) {
                stopPcStorageForward();
                notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"),
                    QCoreApplication::translate("rs4a", "缺少适用于设备架构 %1 的转发组件。").arg(output.trimmed()));
            } else {
                m_pcStorageRelayPayload = payload;
                m_pcStorageCommand->start({QStringLiteral("-s"), m_pcStorageSerial,
                    QStringLiteral("push"), payload, QStringLiteral("/data/local/tmp/") + m_pcStorageName});
            }
        } else if (!m_pcStoragePushed) {
            m_pcStoragePushed = true;
            m_pcStorageCommand->start({QStringLiteral("-s"), m_pcStorageSerial,
                                       QStringLiteral("reverse"), QStringLiteral("--no-rebind"),
                                       QStringLiteral("localabstract:") + m_pcStorageName,
                                       QStringLiteral("tcp:%1").arg(m_pcSmbHostPort)});
        } else {
            const QString relay = QStringLiteral("/data/local/tmp/") + m_pcStorageName;
            const QString command = QStringLiteral("chmod 700 %1 && exec %1 -port %2 -upstream %3")
                .arg(relay, QString::number(kPcStorageSmbPort), m_pcStorageName);
            m_pcStorageRelay->start(m_pcStorageAdb, {QStringLiteral("-s"), m_pcStorageSerial,
                                                   QStringLiteral("shell"), QStringLiteral("-T"), command});
            QTimer::singleShot(5000, this, [this, session = m_pcStorageName]() {
                if (m_pcStorageName == session && !m_pcStoragePort) {
                    stopPcStorageForward();
                    updatePcStorageDrawer();
                    notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"), QCoreApplication::translate("rs4a", "设备端转发未能启动。"));
                }
            });
        }
        updatePcStorageDrawer();
    });
    connect(m_pcStorageRelay, &QProcess::readyReadStandardOutput, this, [this]() {
        if (m_pcStorageStopping || m_pcStorageName.isEmpty()) { m_pcStorageRelay->readAll(); return; }
        while (m_pcStorageRelay->canReadLine()) {
            const QByteArray line = m_pcStorageRelay->readLine().trimmed();
            if (line.startsWith("PORT ") && !m_pcStoragePort) {
                m_pcStoragePort = line.mid(5).toUShort();
                if (m_pcStoragePort) {
                    TaskBus::instance()->finish(QStringLiteral("pc-disk"), true,
                                                QCoreApplication::translate("rs4a", "手机端可用 localhost:%1")
                                                    .arg(m_pcStoragePort));
                    updatePcStorageDrawer();
                    if (m_capsInfoSerial == m_pcStorageSerial) applyCapabilityInfo(m_capsInfo);
                    notifySuccess(this, QCoreApplication::translate("rs4a", "SMB 转发已启动"),
                                  QCoreApplication::translate("rs4a", "在手机的文件管理器连接 localhost:%1。").arg(m_pcStoragePort));
                }
            }
        }
    });
    connect(m_pcStorageRelay, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (m_pcStorageStopping || m_pcStorageName.isEmpty()) return;
        const bool wasActive = m_pcStoragePort != 0;
        stopPcStorageForward();
        updatePcStorageDrawer();
        notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发已结束"),
                    wasActive ? QCoreApplication::translate("rs4a", "设备连接已断开。") : QCoreApplication::translate("rs4a", "设备端转发未能启动。"));
    });
    connect(m_pcStorageRelay, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (m_pcStorageStopping || m_pcStorageName.isEmpty()) return;
        if (error == QProcess::FailedToStart) {
            stopPcStorageForward();
            updatePcStorageDrawer();
            notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"), m_pcStorageRelay->errorString());
        }
    });
    connect(SessionBus::instance(), &SessionBus::onlineAdbSerialsChanged, this, [this]() {
        if (!SessionBus::instance()->onlineAdbSerials().contains(m_pcStorageAttemptedSerial))
            m_pcStorageAttemptedSerial.clear();
        if (m_pcDisk && !SessionBus::instance()->onlineAdbSerials().contains(m_pcDisk->serial))
            requestStopPcDisk();
        if (!m_pcStorageName.isEmpty() && !m_pcStorageCommand->isRunning()
            && !SessionBus::instance()->onlineAdbSerials().contains(m_pcStorageSerial)) {
            stopPcStorageForward();
        }
        updatePcStorageDrawer();
        maybeAutoStartPcStorage();
    });
    updatePcStorageDrawer();
}

void HomePage::startPcStorageForward()
{
    if (m_pcStorageStopping || m_pcStorageClosing) return;
    const QString smbPayload = QCoreApplication::applicationDirPath() + QStringLiteral("/smb/");
    m_pcStorageAttemptedSerial = selectedSerial();
    if (AppConfig::pcStorageNodes.isEmpty()) {
        notifyWarning(this, QCoreApplication::translate("rs4a", "尚未配置共享节点"),
            QCoreApplication::translate("rs4a", "请在设置 → 投屏与设备 → 电脑文件系统共享设置中添加节点。"));
        return;
    }
    const QString host = smbPayload + QStringLiteral("rs4a-pc-smb.exe");
    if (!AndroidAbi::hasAnyPayload(QDir(smbPayload), QStringLiteral("rs4a-smb-loopback"))
        || !QFileInfo(host).isFile()) {
        notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"), QCoreApplication::translate("rs4a", "缺少 Android 转发组件。"));
        return;
    }
    const QString mode = AppConfig::pcSmbAuthMode;
    PcSmbCredentials::Entry credential;
    if (mode == "fixed") {
        credential = PcSmbCredentials::load();
        if (credential.username.isEmpty() || credential.password.isEmpty()) {
            notifyWarning(this, QCoreApplication::translate("rs4a", "尚未设置固定凭据"),
                QCoreApplication::translate("rs4a", "请在设置 → 投屏与设备 → 电脑文件系统共享设置中修改。"));
            return;
        }
    } else if (mode == "random") {
        credential.username = QStringLiteral("rs4a");
        QByteArray entropy = QUuid::createUuid().toRfc4122();
        entropy.remove(8, 1); // Remove the UUID variant byte.
        entropy.remove(6, 1); // Remove the UUID version byte.
        credential.password = QString::fromLatin1(entropy.toBase64(QByteArray::Base64UrlEncoding).left(16));
    }
    m_pcSmbAuthMode = mode;
    m_pcSmbUser = credential.username;
    if (mode == "random") m_pcSmbPassword = credential.password;
    m_pcStorageSerial = selectedSerial();
    m_pcStorageAdb = AppConfig::adbPath;
    m_pcStorageName = QStringLiteral("rs4a-pc-smb-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_pcStoragePushed = false;
    m_pcStorageRelayPayload.clear();
    m_pcSmbNodes = AppConfig::pcStorageNodes;
    m_pcSmbReadOnly = AppConfig::pcStorageReadOnly;
    m_pcSmb21ReadOnly = AppConfig::pcSmb21ReadOnly;
    const QJsonObject config{{"Nodes", m_pcSmbNodes}, {"Password", credential.password},
                             {"AuthMode", mode}, {"Username", credential.username},
                             {"ReadOnly", m_pcSmbReadOnly}, {"SMB21ReadOnly", m_pcSmb21ReadOnly}};
    // 同 diskhost：端口先在这边挑好，避开系统保留段再交给子进程。
    const quint16 loopbackPort = Utils::pickLoopbackPort();
    if (loopbackPort != 0) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("RS4A_LOOPBACK_PORT"), QString::number(loopbackPort));
        m_pcSmbHost->setProcessEnvironment(environment);
    }
    m_pcSmbHost->start(host, {});
    TaskBus::instance()->start(QStringLiteral("pc-disk"), QCoreApplication::translate("rs4a", "启动 SMB 转发"),
                               QCoreApplication::translate("rs4a", "在手机上转发电脑的 SMB 服务…"));
    m_pcSmbHost->write(QJsonDocument(config).toJson(QJsonDocument::Compact) + '\n');
    QTimer::singleShot(5000, this, [this, session = m_pcStorageName] {
        if (session != m_pcStorageName || m_pcSmbHostPort) return;
        stopPcStorageForward();
        updatePcStorageDrawer();
        TaskBus::instance()->finish(QStringLiteral("pc-disk"), false,
                                    QCoreApplication::translate("rs4a", "电脑 SMB 服务启动超时。"));
        notifyError(this, QCoreApplication::translate("rs4a", "SMB 转发失败"), QCoreApplication::translate("rs4a", "电脑 SMB 服务启动超时。"));
    });
    updatePcStorageDrawer();
}

void HomePage::stopPcSmbForCredentialChanges()
{
    const bool wasForwarding = !m_pcStorageName.isEmpty();
    if (wasForwarding) stopPcStorageForward();
    if (!m_pcStorageDiskMode) {
        m_pcStorageAttemptedSerial.clear();
        maybeAutoStartPcStorage();
    }
    updatePcStorageDrawer();
    if (wasForwarding && !AppConfig::pcStorageAutoMount)
        notifyWarning(this, QCoreApplication::translate("rs4a", "SMB 凭据已更新"), QCoreApplication::translate("rs4a", "请重新启动转发以应用新凭据。"));
}

void HomePage::stopPcDiskForNodeChanges()
{
    if (!m_pcStorageName.isEmpty()
        && (m_pcSmbNodes != AppConfig::pcStorageNodes || m_pcSmbReadOnly != AppConfig::pcStorageReadOnly
            || m_pcSmb21ReadOnly != AppConfig::pcSmb21ReadOnly)) {
        stopPcStorageForward();
        updatePcStorageDrawer();
        if (!AppConfig::pcStorageAutoMount)
            notifyWarning(this, QCoreApplication::translate("rs4a", "SMB 共享设置已更新"), QCoreApplication::translate("rs4a", "请重新启动转发以应用新设置。"));
    }
    m_pcStorageAttemptedSerial.clear();
    if (m_pcDisk) {
        if (m_pcDisk->action == PcDiskSession::Action::Mount && (m_pcDisk->nodes != AppConfig::pcStorageNodes
            || m_pcDisk->writable == AppConfig::pcStorageReadOnly)) {
            requestStopPcDisk();
            updatePcStorageDrawer();
        } else {
            m_pcStorageAttemptedSerial = m_pcDisk->serial;
        }
    }
    maybeAutoStartPcStorage();
}

void HomePage::maybeAutoStartPcStorage()
{
    const QString serial = selectedSerial();
    if (!m_autoStorageAllowed)
        return;
    if (m_pcStorageClosing || m_pcStorageStopping || serial.isEmpty() || m_pcDisk || !m_pcStorageName.isEmpty()
        || !AppConfig::pcStorageAutoMount
        || AppConfig::pcStorageNodes.isEmpty() || m_pcStorageAttemptedSerial == serial
        || m_deviceRemovingSerial == serial || m_removeRemaining.contains(serial)
        || m_deviceStates.value(serial) != QStringLiteral("device")
        || !SessionBus::instance()->onlineAdbSerials().contains(serial))
        return;
    if (m_pcStorageDiskMode) mountPcDirectory(true);
    else startPcStorageForward();
}

void HomePage::allowAutoStorage()
{
    m_autoStorageAllowed = true;
    maybeAutoStartPcStorage();
}

bool HomePage::startPcDiskForceCleanup()
{
    const QString serial = selectedSerial();
    if (m_pcDisk || m_pcStorageClosing || m_pcStorageStopping || !m_pcStorageName.isEmpty()
        || m_deviceStates.value(serial) != QStringLiteral("device")) {
        return false;
    }
    m_pcStorageAttemptedSerial = serial;
    m_pcDisk = new PcDiskSession(AppConfig::adbPath, serial, {}, false, this,
                                 PcDiskSession::Action::ForceCleanup);
    connect(m_pcDisk, &QThread::finished, this, [this] {
        const QString error = m_pcDisk->failure();
        const bool cancelled = m_pcDisk->isInterruptionRequested();
        m_pcDisk->deleteLater();
        m_pcDisk = nullptr;
        updatePcStorageDrawer();
        if (!error.isEmpty() && !m_pcStorageClosing) {
            log(LogLevel::Error, QCoreApplication::translate("rs4a", "清理模拟磁盘残留失败：") + withPortHint(error));
            notifyError(this, QCoreApplication::translate("rs4a", "无法清理残留卷"), error);
        } else if (!cancelled && error.isEmpty()) {
            log(QCoreApplication::translate("rs4a", "模拟磁盘残留卷已清理。"));
            notifySuccess(this, QCoreApplication::translate("rs4a", "残留卷已清理"),
                          QCoreApplication::translate("rs4a", "可以重新挂载模拟磁盘。"));
        }
    });
    m_pcDisk->start();
    updatePcStorageDrawer();
    return true;
}

bool HomePage::promptPcDiskForceCleanup(const QString& error)
{
    const QString reason = pcDiskForceCleanupReason(error);
    if (reason.isEmpty()) return false;
    log(LogLevel::Warn, QCoreApplication::translate("rs4a", "模拟磁盘：") + withPortHint(error));
    const bool clean = confirmAction(this, QCoreApplication::translate("rs4a", "需要强制清理残留卷"),
        QCoreApplication::translate("rs4a", "检测到手机上有上次会话残留的模拟磁盘卷：\n%1\n\n"
                       "请确认电脑和手机上没有其他程序正在使用该卷，然后执行强制清理。\n"
                       "该操作只处理属于本程序的残留卷，不会删除共享文件，需要 Root 授权。")
            .arg(reason),
        QCoreApplication::translate("rs4a", "强制清理"));
    if (clean && !startPcDiskForceCleanup()) {
        notifyWarning(this, QCoreApplication::translate("rs4a", "暂时无法强制清理"),
                      QCoreApplication::translate("rs4a", "请确认设备已连接，且没有正在运行的模拟磁盘会话。"));
    }
    return true;
}

void HomePage::requestStopPcDisk()
{
    if (!m_pcDisk)
    {
        return;
    }
    PcDiskSession* disk = m_pcDisk;
    if (m_openShell)
    {
        if (m_openShell->isPreparingForMount(disk))
        {
            m_openShell->cancelPreparation(QCoreApplication::translate("rs4a", "模拟磁盘正在停止"));
        }
        const int count = m_openShell->mountedShellCountFor(disk);
        if (count > 0)
        {
            log(LogLevel::Warn,
                QCoreApplication::translate("rs4a", "模拟磁盘正在停止，先关闭 %1 个关联的映射 Shell。").arg(count));
            notifyWarning(this, QCoreApplication::translate("rs4a", "关闭关联的 Shell"),
                          QCoreApplication::translate("rs4a", "模拟磁盘正在停止，正在关闭 %1 个使用 pcpath 映射的 Shell。")
                              .arg(count));
            int closed = 0;
            if (!m_openShell->stopMountedShellsFor(disk, &closed))
            {
                log(LogLevel::Error,
                    QCoreApplication::translate("rs4a", "无法关闭关联的映射 Shell，已取消停止模拟磁盘。"));
                notifyError(this, QCoreApplication::translate("rs4a", "无法关闭 Shell"),
                            QCoreApplication::translate("rs4a", "关联的映射 Shell 未能退出，请手动关闭后再试。"));
                return;
            }
            log(QCoreApplication::translate("rs4a", "已关闭 %1 个关联的映射 Shell。").arg(closed));
        }
    }
    if (!disk->isInterruptionRequested())
    {
        disk->requestInterruption();
    }
}

void HomePage::mountPcDirectory(bool automatic)
{
    if (m_pcStorageStopping) return;
    if (m_pcDisk) {
        m_pcStorageAttemptedSerial = m_pcDisk->serial;
        requestStopPcDisk();
        updatePcStorageDrawer();
        return;
    }
    const QString serial = selectedSerial();
    if (AppConfig::pcStorageNodes.isEmpty()) {
        if (!automatic) notifyWarning(this, QCoreApplication::translate("rs4a", "尚未配置挂载节点"),
                      QCoreApplication::translate("rs4a", "请在设置 → 投屏与设备 → 电脑文件系统共享设置中添加节点。"));
        return;
    }
    if (m_deviceStates.value(serial) != QStringLiteral("device") || m_pcStorageClosing)
        return;
    m_pcStorageAttemptedSerial = serial;
    m_pcDisk = new PcDiskSession(AppConfig::adbPath, serial, AppConfig::pcStorageNodes,
                                 !AppConfig::pcStorageReadOnly, this, PcDiskSession::Action::Mount,
                                 AppConfig::pcDiskCleanup);
    TaskBus::instance()->start(QStringLiteral("pc-disk"), QCoreApplication::translate("rs4a", "挂载模拟磁盘"),
                               QCoreApplication::translate("rs4a", "在手机上创建 Windows 卷…"));
    connect(m_pcDisk, &PcDiskSession::mounted, this, [this](const QString& uuid) {
        if (m_pcDisk->isInterruptionRequested()) return;
        m_pcDiskUuid = uuid;
        m_pcDiskUuids.insert(m_pcDisk->serial, uuid);
        m_pcDiskMounted = true;
        m_pcDiskWaitTimer->stop();
        m_pcDiskWaitProbe->cancel();
        m_pcDiskWaitReason = PcDiskWaitReason::None;
        updatePcStorageDrawer();
        if (!m_capsInfoSerial.isEmpty()) applyCapabilityInfo(m_capsInfo);
        const QString message = QCoreApplication::translate("rs4a", "Windows 卷已挂载，%1 个节点，%2。").arg(m_pcDisk->nodes.size()).arg(m_pcDisk->writable ? QCoreApplication::translate("rs4a", "读写") : QCoreApplication::translate("rs4a", "只读"));
        log(LogLevel::Success, message);
        TaskBus::instance()->finish(QStringLiteral("pc-disk"), true,
                                    QCoreApplication::translate("rs4a", "%1 个节点，%2")
                                        .arg(m_pcDisk->nodes.size())
                                        .arg(m_pcDisk->writable ? QCoreApplication::translate("rs4a", "读写")
                                                                : QCoreApplication::translate("rs4a", "只读")));
        notifySuccess(this, QCoreApplication::translate("rs4a", "模拟磁盘已挂载"), message);
    });
    connect(m_pcDisk, &QThread::finished, this, [this]() {
        const QString error = m_pcDisk->failure();
        const bool intentional = error.isEmpty() || m_pcStorageClosing;
        if (m_openShell)
        {
            m_openShell->cancelPreparationForMount(m_pcDisk, QCoreApplication::translate("rs4a", "模拟磁盘连接已结束"));
            int closed = 0;
            m_openShell->stopMountedShellsFor(m_pcDisk, &closed);
            if (closed > 0)
            {
                log(LogLevel::Warn,
                    QCoreApplication::translate("rs4a", "模拟磁盘连接已结束，关闭了 %1 个关联的映射 Shell。").arg(closed));
            }
        }
        m_pcDisk->deleteLater();
        m_pcDisk = nullptr;
        m_pcDiskMounted = false;
        m_pcDiskUuid.clear();
        m_pcDiskWaitTimer->stop();
        m_pcDiskWaitProbe->cancel();
        m_pcDiskWaitReason = PcDiskWaitReason::None;
        m_pcDiskStopTimer->stop();
        m_pcDiskStopProbe->cancel();
        updatePcStorageDrawer();
        if (!m_capsInfoSerial.isEmpty()) applyCapabilityInfo(m_capsInfo);
        if (intentional) {
            log(QCoreApplication::translate("rs4a", "模拟磁盘会话已结束。"));
            TaskBus::instance()->finish(QStringLiteral("pc-disk"), true,
                                        QCoreApplication::translate("rs4a", "会话已结束。"));
        } else if (!promptPcDiskForceCleanup(error)) {
            log(LogLevel::Error, QCoreApplication::translate("rs4a", "模拟磁盘：") + withPortHint(error));
            TaskBus::instance()->finish(QStringLiteral("pc-disk"), false, error);
            notifyError(this, QCoreApplication::translate("rs4a", "模拟磁盘连接结束"), error);
        }
        maybeAutoStartPcStorage();
    });
    m_pcDisk->start();
    m_pcDiskWaitReason = PcDiskWaitReason::None;
    m_pcDiskWaitTimer->start();
    updatePcStorageDrawer();
}

void HomePage::probePcDiskWaitState()
{
    if (m_pcStorageClosing || m_pcDiskMounted || !m_pcStorageDiskMode || !m_pcDisk
        || m_pcDisk->action != PcDiskSession::Action::Mount) {
        return;
    }
    m_pcDiskWaitProbe->start({QStringLiteral("-s"), m_pcDisk->serial, QStringLiteral("shell"),
        QStringLiteral("ls -l /storage; dumpsys power | grep -m1 -E 'mWakefulness='; "
                       "dumpsys window policy | grep -E "
                       "'showing=|mIsShowing=|mShowingLockscreen|mDreamingLockscreen'")});
}

void HomePage::probePcDiskStopState()
{
    if (m_pcStorageClosing || !m_pcDisk || !m_pcDisk->isInterruptionRequested()) return;
    m_pcDiskStopProbe->start({QStringLiteral("-s"), m_pcDisk->serial, QStringLiteral("shell"),
        QStringLiteral("dumpsys power | grep -m1 -E 'mWakefulness='; "
                       "dumpsys window policy | grep -E "
                       "'showing=|mIsShowing=|mShowingLockscreen|mDreamingLockscreen'")});
}

void HomePage::updatePcStorageDrawer()
{
    if (!m_btPcStorage) {
        return;
    }
    const bool busy = m_pcStorageStopping || (!m_pcStorageName.isEmpty() && !m_pcStoragePort);
    const bool disk = m_pcStorageDiskMode;
    const QString serial = selectedSerial();
    const bool online = m_deviceStates.value(serial) == QStringLiteral("device");
    // 卸载（清理）迟迟没结束：等几秒探测一次息屏/锁屏，提醒用户解锁，而不是干等超时。
    const bool stopWaiting = m_pcDisk && m_pcDisk->action == PcDiskSession::Action::Mount
        && m_pcDisk->isInterruptionRequested() && !m_pcStorageClosing;
    if (m_pcDiskStopTimer) {
        if (stopWaiting) {
            if (!m_pcDiskStopTimer->isActive()) m_pcDiskStopTimer->start();
        } else {
            m_pcDiskStopTimer->stop();
        }
    }
    m_pcDiskActions->setVisible(disk);
    m_btPcDiskReset->setVisible(disk);
    m_btPcDiskReset->setEnabled(disk && online && !m_pcDisk && !m_pcStorageClosing && m_pcStorageName.isEmpty());
    m_btPcDiskForceCleanup->setVisible(disk);
    m_btPcDiskForceCleanup->setEnabled(disk && online && !m_pcDisk && !m_pcStorageClosing && m_pcStorageName.isEmpty());
    m_pcDiskCleanupSection->setVisible(disk);
    m_pcSmbLogin->setVisible(!disk && m_pcStoragePort);
    if (!disk) m_pcDiskWaitRow->setVisible(false);
    const quint16 displayPort = m_pcStoragePort ? m_pcStoragePort : kPcStorageSmbPort;
    m_pcStorageSmbDescription->setText(
        QCoreApplication::translate("rs4a", "在安卓设备的 localhost:%1 转发 SMB 服务器，不需要 root 权限，但需要支持 SMB 的文件管理器")
            .arg(displayPort));
    m_btPcStorage->setEnabled(!m_pcStorageClosing && !busy && !m_pcDisk && (online || m_pcStoragePort));
    if (disk) {
        const bool stopping = m_pcDisk && m_pcDisk->isInterruptionRequested();
        m_btPcStorage->setEnabled(!m_pcStorageClosing && !m_pcStorageStopping && m_pcStorageName.isEmpty() && !stopping &&
                                  (!m_pcDisk || m_pcDisk->action == PcDiskSession::Action::Mount) && (online || m_pcDisk));
        m_btPcStorage->setText(m_pcDisk && m_pcDisk->action == PcDiskSession::Action::ForceCleanup ? QCoreApplication::translate("rs4a", "正在清理…")
                               : m_pcDisk && m_pcDisk->action == PcDiskSession::Action::Reset ? QCoreApplication::translate("rs4a", "正在重置…")
                               : stopping ? QCoreApplication::translate("rs4a", "正在卸载…") : m_pcDiskMounted ? QCoreApplication::translate("rs4a", "卸载")
                               : m_pcDisk ? QCoreApplication::translate("rs4a", "取消") : QCoreApplication::translate("rs4a", "挂载"));
        // 卷路径与 SMB 那一组一样常驻显示；等解锁期间也能看出到底挂在哪。
        const QJsonObject nodes = m_pcDisk ? m_pcDisk->nodes : AppConfig::pcStorageNodes;
        QString uuid = m_pcDiskUuid;
        if (uuid.isEmpty()) uuid = m_pcDiskUuids.value(serial);
        const QString volume = uuid.isEmpty()
            ? QStringLiteral("<span>/storage/…</span>")
            : QStringLiteral(R"(<a href="/storage/%1">/storage/%1</a>)").arg(uuid);
        const QString volumeStatus = QCoreApplication::translate("rs4a", "挂载于 %1 （Windows）<br>挂载点：%2")
            .arg(volume, nodes.isEmpty() ? QCoreApplication::translate("rs4a", "未配置节点")
                                         : nodes.keys().join(QStringLiteral("、")).toHtmlEscaped());
        m_pcStorageStatus->setText(m_pcDisk && m_pcDisk->action == PcDiskSession::Action::ForceCleanup ? QCoreApplication::translate("rs4a", "正在清理残留卷，请允许 Root 请求。")
                                : m_pcDisk && m_pcDisk->action == PcDiskSession::Action::Reset ? QCoreApplication::translate("rs4a", "正在重置模拟磁盘标识，请允许 Root 请求。")
                                : m_pcDisk ? volumeStatus
                                           : QCoreApplication::translate("rs4a", "在设置中配置节点后，可在手机的 Windows 卷中访问。"));
        const bool waiting = m_pcDisk && m_pcDisk->action == PcDiskSession::Action::Mount
            && !m_pcDiskMounted && m_pcDiskWaitReason != PcDiskWaitReason::None;
        m_pcDiskWaitRow->setVisible(waiting);
        if (waiting) {
            m_pcDiskWaitWarning->setText(m_pcDiskWaitReason == PcDiskWaitReason::Locked
                ? QCoreApplication::translate("rs4a", "设备未解锁，等待解锁后挂载")
                : QCoreApplication::translate("rs4a", "仍在等待系统挂载，可以稍作等待，或取消后重试。"));
        }
    } else if (busy) {
        m_btPcStorage->setText(QCoreApplication::translate("rs4a", "正在转发…"));
        m_pcStorageStatus->setText(QCoreApplication::translate("rs4a", "正在建立 ADB 隧道…"));
    } else if (m_pcStoragePort) {
        m_btPcStorage->setText(QCoreApplication::translate("rs4a", "停止转发"));
        m_pcStorageStatus->setText(QCoreApplication::translate("rs4a", "smb://127.0.0.1:%1\n共享：%2")
                                   .arg(m_pcStoragePort).arg(m_pcSmbNodes.keys().join(QStringLiteral("、"))));
        if (m_pcSmbAuthMode == "windows") {
            m_pcSmbLogin->setText(QCoreApplication::translate("rs4a", "请使用 Windows 凭据登录"));
        } else if (m_pcSmbAuthMode == "fixed") {
            m_pcSmbLogin->setText(QCoreApplication::translate("rs4a", "用户名 %1，请使用您设置的密码登录").arg(m_pcSmbUser.toHtmlEscaped()));
        } else {
            m_pcSmbLogin->setText(QCoreApplication::translate("rs4a", "用户名 <a href=\"username\">%1</a> · 密码 <a href=\"password\">%2</a>")
                                  .arg(m_pcSmbUser.toHtmlEscaped(), m_pcSmbPassword.toHtmlEscaped()));
        }
    } else {
        m_btPcStorage->setText(QCoreApplication::translate("rs4a", "开始转发"));
        m_pcStorageStatus->setText(AppConfig::pcSmb21ReadOnly
            ? QCoreApplication::translate("rs4a", "共享在设置中配置的节点。SMB 2.1 仅可只读访问。")
            : QCoreApplication::translate("rs4a", "共享在设置中配置的节点。读写模式需要客户端支持 SMB 3 加密。"));
    }
    if (m_pcStorageStopping) m_btPcStorage->setText(QCoreApplication::translate("rs4a", "正在停止…"));
}

void HomePage::stopPcStorageForward()
{
    if (m_pcStorageName.isEmpty()) {
        return;
    }
    const QString name = m_pcStorageName;
    const bool wasForwarding = m_pcStoragePort != 0;
    m_pcStorageName.clear();
    m_pcStoragePort = 0;
    m_pcSmbHostPort = 0;
    m_pcSmbPassword.clear();
    m_pcSmbUser.clear();
    m_pcSmbAuthMode.clear();
    m_pcSmbLogin->clear();
    m_pcStorageStopping = true;
    m_pcStorageCommand->cancelAsync();
    const QPointer<HomePage> page(this);
    StorageForwardCleanup::start(m_pcSmbHost, m_pcStorageRelay, m_pcStorageAdb,
        m_pcStorageSerial, name, [page] {
            if (!page) return;
            page->m_pcStorageStopping = false;
            if (page->m_pcStorageClosing) return;
            page->updatePcStorageDrawer();
            page->maybeAutoStartPcStorage();
        });
    if (wasForwarding && !m_pcStorageClosing && !m_capsInfoSerial.isEmpty()
        && m_capsInfoSerial == selectedSerial()) {
        applyCapabilityInfo(m_capsInfo);
    }
}

void HomePage::syncFilesystemPreferences()
{
    const QSignalBlocker blockEnabled(m_swFilesystemEnabled);
    const QSignalBlocker blockRoot(m_swFilesystemRoot);
    const QSignalBlocker blockReadOnly(m_swFilesystemReadOnly);
    const QSignalBlocker blockNamespace(m_swFilesystemNamespaceWrite);
    m_swFilesystemEnabled->setIsToggled(AppConfig::mountFilesystem);
    m_swFilesystemRoot->setIsToggled(AppConfig::filesystemRoot);
    m_swFilesystemReadOnly->setIsToggled(AppConfig::filesystemReadOnly);
    m_swFilesystemNamespaceWrite->setIsToggled(AppConfig::filesystemNamespaceWrite);
    if (!m_editFilesystemPath->hasFocus()) {
        m_editFilesystemPath->setText(AppConfig::filesystemPath);
    }
}

void HomePage::initMdnsDrawer()
{
    m_mdnsBrowser = new MdnsBrowser(this);
    connect(m_mdnsBrowser, &MdnsBrowser::serviceFound, this, &HomePage::onMdnsServiceFound);
    connect(m_mdnsBrowser, &MdnsBrowser::serviceLost, this, &HomePage::onMdnsServiceLost);
    connect(m_mdnsBrowser, &MdnsBrowser::failed, this, &HomePage::onMdnsBrowserFailed);

    m_mdnsEmptyTimer = new QTimer(this);
    m_mdnsEmptyTimer->setSingleShot(true);
    m_mdnsEmptyTimer->setInterval(2000);
    connect(m_mdnsEmptyTimer, &QTimer::timeout, this, [this]() {
        if (m_mdnsEmpty && m_mdnsServices.isEmpty())
        {
            m_mdnsEmpty->setText(
                QCoreApplication::translate("rs4a", "未发现设备。请确认手机已打开“无线调试”，并与电脑连在同一局域网。"));
        }
    });

    m_mdnsDrawer = new ElaDrawerArea(m_content);
    m_mdnsDrawer->setHeaderHeight(54);

    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* mdnsTitle = new ElaText(QCoreApplication::translate("rs4a", "使用无线连接"), UiStyle::FontItemTitle, header);
    mdnsTitle->setWordWrap(false);
    headerLayout->addWidget(mdnsTitle);
    headerLayout->addStretch();
    m_mdnsDrawer->setDrawerHeader(header);

    auto* body = new QWidget;
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(9, 6, 9, 9);
    bodyLayout->setSpacing(8);

    // 刷新键放在内容区顶部、右对齐；下面才是条目。
    auto* toolbar = new QWidget(body);
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    toolbarLayout->setContentsMargins(0, 0, 0, 0);
    toolbarLayout->addStretch();
    m_mdnsRefresh = new ElaPushButton(toolbar);
    applyRefreshButtonLook(m_mdnsRefresh);
    toolbarLayout->addWidget(m_mdnsRefresh);
    bodyLayout->addWidget(toolbar);

    m_mdnsEmpty = detailText(QCoreApplication::translate("rs4a", "正在发现无线调试设备…"), body);
    m_mdnsEmpty->setWordWrap(true);
    m_mdnsEmpty->setContentsMargins(3, 0, 3, 0);
    bodyLayout->addWidget(m_mdnsEmpty);

    m_mdnsRowsHost = new QWidget(body);
    m_mdnsRowsLayout = new QVBoxLayout(m_mdnsRowsHost);
    m_mdnsRowsLayout->setContentsMargins(0, 0, 0, 0);
    m_mdnsRowsLayout->setSpacing(2);
    bodyLayout->addWidget(m_mdnsRowsHost);

    m_mdnsDrawer->addDrawer(body);

    const int index = ui->layRoot->indexOf(ui->cardConnectTo);
    if (index >= 0)
    {
        ui->layRoot->insertWidget(index, m_mdnsDrawer);
    }
    else
    {
        const int spacerIndex = ui->layRoot->indexOf(ui->spacerRoot);
        ui->layRoot->insertWidget(spacerIndex >= 0 ? spacerIndex : ui->layRoot->count(),
                                  m_mdnsDrawer);
    }

    connect(m_mdnsRefresh, &ElaPushButton::clicked, this, &HomePage::restartMdnsBrowser);
    connect(m_mdnsDrawer, &ElaDrawerArea::expandStateChanged, this,
            [this](bool) { updateMdnsLifecycle(); });
}

void HomePage::updateMdnsLifecycle()
{
    const bool expanded = m_mdnsDrawer && m_mdnsDrawer->getIsExpand();
    if (expanded && isVisible())
    {
        startMdnsBrowser();
    }
    else
    {
        stopMdnsBrowser();
    }
}

void HomePage::startMdnsBrowser()
{
    if (!m_mdnsBrowser || m_mdnsStarted)
    {
        return;
    }

    resetMdnsState();
    m_mdnsStarted = true;
    if (m_mdnsEmpty)
    {
        m_mdnsEmpty->setText(QCoreApplication::translate("rs4a", "正在发现无线调试设备…"));
        m_mdnsEmpty->setVisible(true);
    }
    if (m_mdnsEmptyTimer)
    {
        m_mdnsEmptyTimer->start();
    }

    QString error;
    if (!m_mdnsBrowser->start(&error))
    {
        m_mdnsStarted = false;
        if (m_mdnsEmptyTimer)
        {
            m_mdnsEmptyTimer->stop();
        }
        if (m_mdnsEmpty)
        {
            m_mdnsEmpty->setText(
                QCoreApplication::translate("rs4a", "系统 mDNS 发现不可用：%1（请确认 Windows DNS Client 服务已启动）")
                    .arg(error));
            m_mdnsEmpty->setVisible(true);
        }
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "mDNS 发现启动失败：%1").arg(error));
        updateMdnsRows();
        return;
    }

    log(QCoreApplication::translate("rs4a", "开始 mDNS 无线设备发现"));
}

void HomePage::stopMdnsBrowser()
{
    if (m_mdnsBrowser)
    {
        m_mdnsBrowser->stop();
    }
    m_mdnsStarted = false;
    resetMdnsState();
}

void HomePage::restartMdnsBrowser()
{
    if (m_mdnsBrowser)
    {
        m_mdnsBrowser->stop();
    }
    m_mdnsStarted = false;
    resetMdnsState();
    startMdnsBrowser();
}

void HomePage::resetMdnsState()
{
    for (MdnsDeviceRow* row : m_mdnsRows)
    {
        m_mdnsRowsLayout->removeWidget(row);
        row->hide();
        row->deleteLater();
    }
    m_mdnsRows.clear();
    m_mdnsServices.clear();
    m_mdnsDevices.clear();
    m_mdnsPairingTarget.clear();

    if (m_mdnsEmptyTimer)
    {
        m_mdnsEmptyTimer->stop();
    }
    if (m_mdnsEmpty)
    {
        m_mdnsEmpty->setText(QCoreApplication::translate("rs4a", "正在发现无线调试设备…"));
        m_mdnsEmpty->setVisible(true);
    }
    updateMdnsRows();
}

void HomePage::onMdnsServiceFound(const MdnsDiscovery::Service& service)
{
    if (!m_mdnsStarted)
    {
        return;
    }

    const QString key = mdnsKey(service.kind, service.instanceName);
    const auto previous = m_mdnsServices.constFind(key);
    const bool isNew = previous == m_mdnsServices.constEnd();
    const bool changed = !isNew
        && (previous->host != service.host || previous->port != service.port
            || previous->model != service.model);
    m_mdnsServices.insert(key, service);

    if (isNew || changed)
    {
        const QString name = service.model.trimmed().isEmpty()
            ? MdnsDiscovery::serialName(service.instanceName)
            : service.model.trimmed();
        log(QCoreApplication::translate("rs4a", "发现无线设备：%1 · %2:%3（%4）")
                .arg(name, service.host)
                .arg(service.port)
                .arg(service.kind == MdnsDiscovery::Kind::Pairing ? QCoreApplication::translate("rs4a", "配对")
                                                                  : QCoreApplication::translate("rs4a", "连接")));
    }

    if (m_mdnsEmptyTimer)
    {
        m_mdnsEmptyTimer->stop();
    }
    rebuildMdnsDevices();
}

void HomePage::onMdnsServiceLost(const MdnsDiscovery::Kind kind, const QString& instanceName)
{
    if (!m_mdnsStarted)
    {
        return;
    }
    const QString key = mdnsKey(kind, instanceName);
    if (m_mdnsServices.remove(key) > 0)
    {
        log(QCoreApplication::translate("rs4a", "无线设备服务消失：%1")
                .arg(MdnsDiscovery::serialName(instanceName)));
    }
    rebuildMdnsDevices();
}

void HomePage::onMdnsBrowserFailed(const QString& message)
{
    m_mdnsStarted = false;
    if (m_mdnsEmptyTimer)
    {
        m_mdnsEmptyTimer->stop();
    }

    for (MdnsDeviceRow* row : m_mdnsRows)
    {
        m_mdnsRowsLayout->removeWidget(row);
        row->hide();
        row->deleteLater();
    }
    m_mdnsRows.clear();
    m_mdnsServices.clear();
    m_mdnsDevices.clear();
    m_mdnsPairingTarget.clear();

    if (m_mdnsEmpty)
    {
        m_mdnsEmpty->setText(
            QCoreApplication::translate("rs4a", "系统 mDNS 发现不可用：%1（请确认 Windows DNS Client 服务已启动）")
                .arg(message));
        m_mdnsEmpty->setVisible(true);
    }
    log(LogLevel::Error, QCoreApplication::translate("rs4a", "mDNS 发现失败：%1").arg(message));
    updateMdnsRows();
}

void HomePage::rebuildMdnsDevices()
{
    if (!m_mdnsRowsLayout)
    {
        return;
    }

    m_mdnsDevices = MdnsDiscovery::groupDevices(m_mdnsServices.values());

    QSet<QString> seen;
    int position = 0;
    QWidget* tabPrevious = m_mdnsRefresh;
    for (const MdnsDiscovery::Device& device : m_mdnsDevices)
    {
        const QString key = device.host.toLower();
        seen.insert(key);

        MdnsDeviceRow* row = m_mdnsRows.value(key);
        if (!row)
        {
            row = new MdnsDeviceRow(m_mdnsRowsHost);
            m_mdnsRowsLayout->addWidget(row);
            m_mdnsRows.insert(key, row);

            connect(row, &MdnsDeviceRow::pairRequested, this, &HomePage::onMdnsPairRequested);
            connect(row, &MdnsDeviceRow::connectRequested, this,
                    &HomePage::onMdnsConnectRequested);
            connect(row, &MdnsDeviceRow::disconnectRequested, this, &HomePage::onRemoveDevice);
            connect(row, &MdnsDeviceRow::expandedChanged, this, [this, row](bool expanded) {
                if (!expanded)
                {
                    return;
                }
                for (MdnsDeviceRow* other : m_mdnsRows)
                {
                    if (other != row)
                    {
                        other->setExpanded(false);
                    }
                }
            });
        }

        const QString endpoint = formatEndpoint(device.host, device.connectPort);
        const QString name = endpoint.isEmpty() ? device.name : m_deviceNames.value(endpoint, device.name);
        row->setDevice(name, device.host, device.pairPort, device.connectPort);

        m_mdnsRowsLayout->removeWidget(row);
        m_mdnsRowsLayout->insertWidget(position++, row);
        QWidget::setTabOrder(tabPrevious, row);
        tabPrevious = row;
    }

    if (tabPrevious && m_manualWirelessDrawer)
    {
        QWidget::setTabOrder(tabPrevious, m_manualWirelessDrawer);
    }

    for (auto it = m_mdnsRows.begin(); it != m_mdnsRows.end();)
    {
        if (seen.contains(it.key()))
        {
            ++it;
            continue;
        }
        MdnsDeviceRow* row = it.value();
        m_mdnsRowsLayout->removeWidget(row);
        row->hide();
        row->deleteLater();
        it = m_mdnsRows.erase(it);
    }

    if (m_mdnsEmpty)
    {
        m_mdnsEmpty->setVisible(m_mdnsDevices.isEmpty());
    }
    updateMdnsRows();
}

void HomePage::updateMdnsRows()
{
    const bool pairBusy = m_pair && m_pair->isRunning();
    const bool connectBusy = m_remote && m_remote->isRunning();
    const bool removeBusy = m_remove && m_remove->isRunning();
    const bool globalBusy = pairBusy || connectBusy || removeBusy;

    if (m_mdnsRefresh)
    {
        m_mdnsRefresh->setEnabled(!globalBusy);
    }

    for (const MdnsDiscovery::Device& device : m_mdnsDevices)
    {
        MdnsDeviceRow* row = m_mdnsRows.value(device.host.toLower());
        if (!row)
        {
            continue;
        }

        const QString pairTarget = formatEndpoint(device.host, device.pairPort);
        const QString connectTarget = formatEndpoint(device.host, device.connectPort);
        const bool pairingThisRow =
            pairBusy && !m_mdnsPairingTarget.isEmpty() && pairTarget == m_mdnsPairingTarget;
        const bool connectingThisRow =
            connectBusy && !m_mdnsConnectingTarget.isEmpty()
            && connectTarget == m_mdnsConnectingTarget;
        const QString connectedSerial = deviceRowSerial(connectTarget);
        const bool disconnectingThisRow = removeBusy && !connectedSerial.isEmpty()
            && wirelessEndpoint(connectedSerial) == wirelessEndpoint(m_deviceRemovingSerial);
        row->setConnectionState(connectedSerial, globalBusy, pairingThisRow, connectingThisRow,
                                disconnectingThisRow);
    }
}

QString HomePage::latestConnectTarget(const QString& host) const
{
    for (const MdnsDiscovery::Device& device : m_mdnsDevices)
    {
        if (device.host.compare(host, Qt::CaseInsensitive) == 0 && device.connectPort > 0)
        {
            return formatEndpoint(device.host, device.connectPort);
        }
    }
    return {};
}

void HomePage::onMdnsPairRequested(const QString& host, int pairPort)
{
    if (pairPort <= 0)
    {
        return;
    }

    MdnsDiscovery::Device device;
    bool found = false;
    for (const MdnsDiscovery::Device& candidate : m_mdnsDevices)
    {
        if (candidate.host.compare(host, Qt::CaseInsensitive) == 0)
        {
            device = candidate;
            found = true;
            break;
        }
    }
    if (!found)
    {
        return;
    }

    const QString connectTarget = formatEndpoint(device.host, device.connectPort);
    const QString displayName =
        connectTarget.isEmpty() ? device.name : m_deviceNames.value(connectTarget, device.name);
    const QString pairTarget = formatEndpoint(host, pairPort);

    QString code;
    if (!askWirelessPairingCode(this, displayName, pairTarget, &code))
    {
        return;
    }

    m_mdnsPairingTarget = pairTarget;
    if (!startPairing(host, pairPort, code, displayName, connectTarget, true))
    {
        m_mdnsPairingTarget.clear();
    }
    updateMdnsRows();
}

void HomePage::onMdnsConnectRequested(const QString& host, int connectPort)
{
    if (connectPort <= 0)
    {
        return;
    }
    const QString target = formatEndpoint(host, connectPort);
    m_mdnsConnectingTarget = target;
    if (!startWirelessConnect(target, false))
    {
        m_mdnsConnectingTarget.clear();
        updateMdnsRows();
    }
}

void HomePage::initManualWirelessDrawer()
{
    m_manualWirelessDrawer = new ElaDrawerArea(m_content);
    m_manualWirelessDrawer->setHeaderHeight(54);

    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* manualTitle = new ElaText(QCoreApplication::translate("rs4a", "手动无线连接"), UiStyle::FontItemTitle, header);
    manualTitle->setWordWrap(false);
    headerLayout->addWidget(manualTitle);
    headerLayout->addStretch();
    m_manualWirelessDrawer->setDrawerHeader(header);

    // 配对行：左边标题+说明，右边地址/配对码/按钮；配对结果再单独占一行（默认隐藏）。
    auto* pairRow = new QWidget;
    auto* pairColumn = new QVBoxLayout(pairRow);
    pairColumn->setContentsMargins(UiStyle::CardMargin, UiStyle::DrawerRowMarginV,
                                   UiStyle::CardMargin, UiStyle::DrawerRowMarginV);
    pairColumn->setSpacing(UiStyle::TitleDescSpacing);

    auto* pairLine = new QHBoxLayout;
    pairLine->setContentsMargins(0, 0, 0, 0);
    pairLine->setSpacing(UiStyle::DrawerRowSpacing);
    auto* pairText = new QWidget(pairRow);
    auto* pairTextLayout = new QVBoxLayout(pairText);
    pairTextLayout->setContentsMargins(0, 0, 0, 0);
    pairTextLayout->setSpacing(UiStyle::TitleDescSpacing);
    auto* pairTitle = new ElaText(QCoreApplication::translate("rs4a", "配对设备"), UiStyle::FontItemTitle, pairText);
    pairTitle->setWordWrap(false);
    pairTextLayout->addWidget(pairTitle);
    pairTextLayout->addWidget(detailText(QCoreApplication::translate("rs4a", "如已配对直接连接即可"), pairText));
    pairLine->addWidget(pairText, 1);

    m_pairAddress = new ElaLineEdit(pairRow);
    m_pairAddress->setPlaceholderText(QStringLiteral("[IP Addr.](:port)"));
    m_pairAddress->setFixedWidth(220);
    pairLine->addWidget(m_pairAddress);

    m_pairCode = new ElaLineEdit(pairRow);
    m_pairCode->setPlaceholderText(QCoreApplication::translate("rs4a", "六位数配对码"));
    m_pairCode->setMaxLength(6);
    m_pairCode->setFixedWidth(120);
    pairLine->addWidget(m_pairCode);

    m_btPairRemote = new ElaPushButton(QCoreApplication::translate("rs4a", "配对"), pairRow);
    m_btPairRemote->setFixedWidth(64);
    pairLine->addWidget(m_btPairRemote);
    pairColumn->addLayout(pairLine);

    m_pairStatus = new ElaText(pairRow);
    m_pairStatus->setTextPixelSize(12);
    m_pairStatus->setVisible(false);
    pairColumn->addWidget(m_pairStatus);
    m_manualWirelessDrawer->addDrawer(pairRow);

    const auto connectRow =
        addDrawerRow(m_manualWirelessDrawer, QCoreApplication::translate("rs4a", "连接设备"));
    m_wirelessConnectAddress = new ElaLineEdit(connectRow.widget);
    m_wirelessConnectAddress->setPlaceholderText(
        QCoreApplication::translate("rs4a", "IP 地址(:端口)"));
    m_wirelessConnectAddress->setFixedWidth(220);
    connectRow.layout->addWidget(m_wirelessConnectAddress);

    m_btWirelessConnect = new ElaPushButton(QCoreApplication::translate("rs4a", "连接"), connectRow.widget);
    m_btWirelessConnect->setFixedWidth(64);
    connectRow.layout->addWidget(m_btWirelessConnect);

    const int index = ui->layRoot->indexOf(ui->cardConnectTo);
    if (index >= 0)
    {
        ui->layRoot->removeWidget(ui->cardConnectTo);
        ui->cardConnectTo->deleteLater();
        ui->layRoot->insertWidget(index, m_manualWirelessDrawer);
    }
    else
    {
        const int spacerIndex = ui->layRoot->indexOf(ui->spacerRoot);
        ui->layRoot->insertWidget(spacerIndex >= 0 ? spacerIndex : ui->layRoot->count(),
                                  m_manualWirelessDrawer);
    }

    connect(m_btPairRemote, &ElaPushButton::clicked,
            this, &HomePage::onPairRemoteClicked);
    connect(m_btWirelessConnect, &ElaPushButton::clicked,
            this, &HomePage::on_btConnectRemote_clicked);
    connect(m_wirelessConnectAddress, &ElaLineEdit::returnPressed,
            this, &HomePage::on_btConnectRemote_clicked);

    // 原来的外观同步改到连接行控件。
    m_remoteIdleText = m_btWirelessConnect->text();
    m_remoteIdleFont = m_btWirelessConnect->font();
    m_btWirelessConnect->setMinimumWidth(64);
}

void HomePage::initCapabilityDrawer()
{
    m_capsDrawer = new ElaDrawerArea(m_content);
    m_capsDrawer->setHeaderHeight(54);

    auto* header = new QWidget;
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    auto* capsTitle = new ElaText(QCoreApplication::translate("rs4a", "功能完整性"), UiStyle::FontItemTitle, header);
    capsTitle->setWordWrap(false);
    headerLayout->addWidget(capsTitle);
    headerLayout->addStretch();
    m_capsDrawer->setDrawerHeader(header);

    auto* body = new QWidget;
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin, UiStyle::CardMargin);
    bodyLayout->setSpacing(6);

    // 提示行：左“当前SDK”、右对齐 SDK 值（与能力列同一右边界）。
    auto* hintRow = new QWidget(body);
    auto* hintLayout = new QHBoxLayout(hintRow);
    hintLayout->setContentsMargins(0, 0, 0, 0);
    m_capsHint = new ElaText(QCoreApplication::translate("rs4a", "选择设备后显示设备能力"), UiStyle::FontItemTitle, hintRow);
    m_capsHint->setWordWrap(false);
    hintLayout->addWidget(m_capsHint);
    hintLayout->addStretch();
    m_capsSdk = detailText(QString(), hintRow);
    m_capsSdk->setWordWrap(false);
    m_capsSdk->hide();
    hintLayout->addWidget(m_capsSdk);
    bodyLayout->addWidget(hintRow);

    m_capsRowsHost = new QWidget(body);
    auto* rowsLayout = new QVBoxLayout(m_capsRowsHost);
    rowsLayout->setContentsMargins(0, 0, 0, 0);
    // 行距：之前 4 太挤（和 Windows 设置的条目间距比明显密），放到 8；
    // 每行再留 5 的上下内边距，行高约 30+。
    rowsLayout->setSpacing(UiStyle::DrawerRowSpacing);

    // 行顺序固定，与 DeviceCaps::evaluate() 一一对应；探测完成只改文字/颜色。
    const QStringList names{QCoreApplication::translate("rs4a", "声音"),       QCoreApplication::translate("rs4a", "虚拟屏"),
                            QCoreApplication::translate("rs4a", "输入法桥"),   QCoreApplication::translate("rs4a", "阻止软键盘"),
                            QCoreApplication::translate("rs4a", "剪贴板同步"), QCoreApplication::translate("rs4a", "屏幕控制"),
                            QCoreApplication::translate("rs4a", "应用列表与启动"), QCoreApplication::translate("rs4a", "应用图标"),
                            QCoreApplication::translate("rs4a", "最大分辨率"), QCoreApplication::translate("rs4a", "屏幕密度"),
                            QCoreApplication::translate("rs4a", "刷新率"),     QCoreApplication::translate("rs4a", "摄像头镜像"),
                            QCoreApplication::translate("rs4a", "手机文件系统挂载"), QCoreApplication::translate("rs4a", "电脑文件系统挂载")};
    for (const QString& name : names)
    {
        auto* row = new QWidget(m_capsRowsHost);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, UiStyle::DrawerRowMarginV, 0, UiStyle::DrawerRowMarginV);
        auto* nameLabel = new ElaText(name, UiStyle::FontItemTitle, row);
        nameLabel->setWordWrap(false);
        rowLayout->addWidget(nameLabel);
        if (name == QCoreApplication::translate("rs4a", "最大分辨率"))
        {
            auto* info = makeInfoButton(row, QCoreApplication::translate("rs4a", "最大分辨率说明"));
            m_capsTip = new ElaTeachingTip(window());
            info->setObjectName(QStringLiteral("CapsInfoButton"));
            m_capsTip->setTitle(QCoreApplication::translate("rs4a", "最大分辨率"));
            m_capsTip->setSubtitle(QCoreApplication::translate("rs4a", "某些厂商报告分辨率与实际情况可能不一致"));
            m_capsTip->attachTo(info);
            rowLayout->addWidget(info);
            rowLayout->addSpacing(4);
        }
        rowLayout->addStretch();
        auto* ability = new ElaText(QStringLiteral("—"), UiStyle::FontDescription, row);
        ability->setWordWrap(false);
        // “受设置控制”里的“设置”是可点击链接（见 applyCapabilityInfo 的富文本渲染）。
        connect(ability, &QLabel::linkActivated, this,
                [this](const QString&) { emit openSettingsRequested(); });
        rowLayout->addWidget(ability);
        rowsLayout->addWidget(row);
        m_capAbilityLabels.append(ability);
    }
    m_capsRowsHost->setVisible(false);
    bodyLayout->addWidget(m_capsRowsHost);

    m_capsDrawer->addDrawer(body);

    // 插到“手动无线连接”之后、底部弹簧之前。用锚点而不是写死索引：
    // 上面新增了“使用无线连接”抽屉，硬编码 3 会把它挤到错误位置。
    const int spacerIndex = ui->layRoot->indexOf(ui->spacerRoot);
    ui->layRoot->insertWidget(spacerIndex >= 0 ? spacerIndex : ui->layRoot->count(),
                              m_capsDrawer);

    m_capsProbe = new AdbCommand(this);
    connect(m_capsProbe, &AdbCommand::finished, this, &HomePage::onCapabilityProbeFinished);

    // 编码器上限：先把 server jar 推到设备（探针要跑 app_process），再让 server 打印 CODEC_MAX。
    m_codecMaxPush = new AdbCommand(this);
    m_codecMaxProbe = new AdbCommand(this);
    connect(m_codecMaxPush, &AdbCommand::finished, this,
            [this](bool ok, const QString&, const QString& errorMessage) {
                if (!ok || m_codecMaxSerial.isEmpty())
                {
                    log(LogLevel::Warn, QCoreApplication::translate("rs4a", "编码器上限探测：推送 server 失败（%1）").arg(errorMessage));
                    return;
                }
                m_codecMaxProbe->start({
                    QStringLiteral("-s"), m_codecMaxSerial, QStringLiteral("shell"),
                    QStringLiteral("CLASSPATH=/data/local/tmp/scrcpy-server.jar app_process / "
                                    "com.genymobile.scrcpy.Server 4.1 log_level=info codec_max=true")});
            });
    connect(m_codecMaxProbe, &AdbCommand::finished, this,
            [this](bool ok, const QString& output, const QString&) {
                if (!ok) {
                    return;
                }
                const QRegularExpression re(QStringLiteral("CODEC_MAX=(\\d+)x(\\d+)"));
                const QRegularExpressionMatch m = re.match(output);
                if (!m.hasMatch()) {
                    return;
                }
                const QSize codecMax(m.captured(1).toInt(), m.captured(2).toInt());
                log(QCoreApplication::translate("rs4a", "编码器上限：%1x%2").arg(codecMax.width()).arg(codecMax.height()));
                SessionBus::instance()->setCodecMaxSize(m_codecMaxSerial, codecMax);
            });

    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) { refreshCapabilityColors(); });

    // 编码器上限探测完成：刷新“最大分辨率”那一行。
    connect(SessionBus::instance(), &SessionBus::codecMaxSizeChanged, this,
            [this](const QString& serial) {
                if (serial == selectedSerial() && serial == m_capsInfoSerial)
                {
                    applyCapabilityInfo(m_capsInfo);
                }
            });
}

void HomePage::scheduleCapabilityProbe(const QString& serial)
{
    if (!m_capsProbe || !m_capsHint || !m_capsRowsHost)
    {
        return;
    }

    m_capsInfoSerial.clear();
    if (serial.isEmpty())
    {
        m_capsProbeSerial.clear();
        m_capsRowsHost->setVisible(false);
        m_capsSdk->hide();
        m_capsHint->setText(QCoreApplication::translate("rs4a", "选择设备后显示设备能力"));
        return;
    }

    m_capsProbeSerial = serial;
    m_capsHint->setText(QCoreApplication::translate("rs4a", "检测中…"));

    // 编码器上限探测（每台设备一次）：先推 jar，再跑 server 的 codec_max 探针。
    if (m_codecMaxPush && m_codecMaxProbe && !SessionBus::instance()->codecMaxSize(serial).isValid())
    {
        m_codecMaxSerial = serial;
        m_codecMaxPush->start({QStringLiteral("-s"), serial, QStringLiteral("push"),
                               ScrcpyConnection::serverJarPath(),
                               QStringLiteral("/data/local/tmp/scrcpy-server.jar")});
    }
    m_capsSdk->hide();
    m_capsRowsHost->setVisible(true);
    for (ElaText* label : m_capAbilityLabels)
    {
        label->setText(QStringLiteral("…"));
    }

    // 一次 shell 把要的都取回来；每段失败只影响对应 CAP_ 行。
    m_capsProbe->start(
        {QStringLiteral("-s"), serial, QStringLiteral("shell"),
         QStringLiteral("echo CAP_SDK=$(getprop ro.build.version.sdk); "
                        "echo CAP_ABI=$(getprop ro.product.cpu.abi); "
                        "echo CAP_SIZE=$(wm size | grep -m1 -o '[0-9]*x[0-9]*'); "
                        "echo CAP_DENSITY=$(wm density | grep -m1 -o '[0-9][0-9]*'); "
                        "echo CAP_UIA=$([ -f /system/framework/uiautomator.jar ] && echo 1 || echo 0); "
                        "echo CAP_UHID=$([ -e /dev/uhid ] && echo 1 || echo 0); "
                        "echo CAP_RR=$(dumpsys display | grep -m1 -o 'renderFrameRate [0-9.]*')")});
}

void HomePage::onCapabilityProbeFinished(bool ok, const QString& output,
                                        const QString& errorMessage)
{
    // 探测期间换了设备：旧结果直接丢。
    if (m_capsProbeSerial.isEmpty() || selectedSerial() != m_capsProbeSerial)
    {
        return;
    }

    if (!ok)
    {
        m_capsRowsHost->setVisible(false);
        m_capsSdk->hide();
        m_capsHint->setText(QCoreApplication::translate("rs4a", "检测失败：%1").arg(errorMessage));
        return;
    }

    DeviceCaps::Info info = DeviceCaps::parseProbe(output);
    info.forceMixAudio = AppConfig::forceMixAudio;
    info.maxSize = AppConfig::maxSize;
    info.filesystemHostAvailable = FilesystemMount::isAvailable();
    m_capsInfo = info;
    m_capsInfoSerial = m_capsProbeSerial;
    applyCapabilityInfo(info);
}

void HomePage::applyCapabilityInfo(const DeviceCaps::Info& info)
{
    auto currentInfo = info;
    const QString payload = QCoreApplication::applicationDirPath() + QStringLiteral("/smb/");
    const bool smbAvailable = QFileInfo(payload + QStringLiteral("rs4a-pc-smb.exe")).isFile()
        && QFileInfo(payload + AndroidAbi::payloadName(QStringLiteral("rs4a-smb-loopback"), info.primaryAbi)).isFile();
    const bool diskAvailable = QFileInfo(payload + QStringLiteral("rs4a-diskhost.exe")).isFile()
        && QFileInfo(payload + AndroidAbi::payloadName(QStringLiteral("rs4a-diskclient"), info.primaryAbi)).isFile()
        && QFileInfo(payload + QStringLiteral("rs4a-volume.jar")).isFile();
    currentInfo.pcStorageHostAvailable = smbAvailable || diskAvailable;
    currentInfo.pcSmbForwarding = m_pcStoragePort && m_pcStorageSerial == m_capsInfoSerial;
    currentInfo.pcDiskWritable = m_pcDisk && m_pcDisk->writable;
    currentInfo.pcDiskMounted = m_pcDiskMounted && m_pcDisk && m_pcDisk->serial == m_capsInfoSerial;
    currentInfo.filesystemMounted = !m_capsInfoSerial.isEmpty() &&
                                   m_mountedFilesystemSerial == m_capsInfoSerial;
    m_capsRowsData = DeviceCaps::evaluate(currentInfo);

    // “最大分辨率”补上编码器计算出的上限（服务端 codec_max 探针）：
    // 设备物理分辨率不一定 16 对齐（1280×2772），编码器实际最大是 1264×2768。
    const QSize codecMax = SessionBus::instance()->codecMaxSize(selectedSerial());
    if (codecMax.isValid())
    {
        for (DeviceCaps::Row& row : m_capsRowsData)
        {
            if (row.name == QCoreApplication::translate("rs4a", "最大分辨率"))
            {
                row.ability = QStringLiteral("%1×%2")
                                  .arg(codecMax.width())
                                  .arg(codecMax.height());
                break;
            }
        }
    }
    for (int i = 0; i < m_capsRowsData.size() && i < m_capAbilityLabels.size(); ++i)
    {
        const DeviceCaps::Row& row = m_capsRowsData[i];
        ElaText* label = m_capAbilityLabels[i];
        QString text = row.ability;
        if (row.linkToSettings)
        {
            // “设置”渲染成链接，点了由主窗口 navigation() 跳到设置页。
            text.replace(QCoreApplication::translate("rs4a", "设置"),
                         QCoreApplication::translate("rs4a", "<a href=\"#settings\">设置</a>"));
            label->setTextFormat(Qt::RichText);
        }
        else
        {
            label->setTextFormat(Qt::PlainText);
        }
        label->setText(text);
    }
    m_capsHint->setText(QCoreApplication::translate("rs4a", "当前SDK"));
    m_capsSdk->setText(QString::number(info.sdk));
    m_capsSdk->show();
    m_capsRowsHost->setVisible(true);
    refreshCapabilityColors();
}

void HomePage::refreshCapabilityColors()
{
    const bool dark = eTheme->getThemeMode() == ElaThemeType::Dark;
    for (int i = 0; i < m_capsRowsData.size() && i < m_capAbilityLabels.size(); ++i)
    {
        QColor color;
        switch (m_capsRowsData[i].level)
        {
        case DeviceCaps::Level::Ok:
            color = dark ? QColor(0x81C784) : QColor(0x2E7D32);
            break;
        case DeviceCaps::Level::Warn:
            color = dark ? QColor(0xFFB74D) : QColor(0xB26A00);
            break;
        case DeviceCaps::Level::Bad:
            color = dark ? QColor(0xEF9A9A) : QColor(0xC62828);
            break;
        }
        QPalette palette = m_capAbilityLabels[i]->palette();
        palette.setColor(QPalette::WindowText, color);
        m_capAbilityLabels[i]->setPalette(palette);
    }
}

void HomePage::updateCurrentDeviceLabel()
{
    if (!m_currentLabel)
    {
        return;
    }
    QPalette palette = m_currentLabel->palette();
    palette.setColor(QPalette::WindowText,
                     ElaThemeColor(eTheme->getThemeMode(), BasicDetailsText));
    m_currentLabel->setPalette(palette);
    const QString serial = selectedSerial();
    if (serial.isEmpty())
    {
        m_currentLabel->setText(QCoreApplication::translate("rs4a", "当前：未选择设备"));
        return;
    }
    const QString name = m_deviceNames.value(serial, serial);
    m_currentLabel->setText(QCoreApplication::translate("rs4a", "当前：%1").arg(name));
}

void HomePage::initConnections()
{
    connect(m_btDeviceRefresh, &ElaPushButton::clicked, this, &HomePage::onRefreshClicked);
    connect(m_btDeviceTest, &ElaPushButton::clicked, this, &HomePage::onConnectClicked);
    connect(m_btStartShell, &ElaPushButton::clicked, this, &HomePage::onStartShellClicked);

    // 小字说明的颜色是样式表写死的，切主题时统一重刷。
    connect(eTheme, &ElaTheme::themeModeChanged, this,
            [this](ElaThemeType::ThemeMode) { refreshDetailColors(); });

    // 显式 connect，而不是靠 on_<name>_<signal> 的自动连接：
    // connectSlotsByName() 是在 setupUi(m_content) 里对 m_content 调的，
    // 只会去 m_content（一个普通 QWidget）的元对象里找槽，找不到 HomePage 上的。
}

ElaText* HomePage::detailText(const QString& text, QWidget* parent)
{
    auto* label = new ElaText(text, UiStyle::FontDescription, parent);
    UiStyle::ApplyDetailTextColor(label);
    m_detailLabels.append(label);
    return label;
}

DrawerRow::Row HomePage::addDrawerRow(ElaDrawerArea* drawer, const QString& title,
                                      const QString& description)
{
    const auto row = DrawerRow::add(drawer, title, description);
    m_detailLabels.append(row.detail);
    return row;
}

void HomePage::refreshDetailColors()
{
    for (ElaText* label : m_detailLabels)
    {
        if (label) UiStyle::ApplyDetailTextColor(label);
    }
}

// ---------------------------------------------------------------------------
//  设备列表
// ---------------------------------------------------------------------------

QString HomePage::selectedSerial() const
{
    return m_selectedSerial;
}

void HomePage::onRefreshClicked()
{
    // 上一轮设备扫描正在执行时忽略重复触发
    if (m_refresh->isRunning())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "上一轮设备刷新尚未完成，忽略当前请求"));
        return;
    }
    m_adbMdnsLookup->cancel();
    m_refresh->start({QStringLiteral("devices"), QStringLiteral("-l")});
}

void HomePage::setFilesystemMountButton(const QString& label, bool enabled, const QString& mountedSerial)
{
    m_btFilesystemMount->setText(label);
    m_btFilesystemMount->setEnabled(enabled);
    if (m_mountedFilesystemSerial != mountedSerial)
    {
        m_mountedFilesystemSerial = mountedSerial;
        if (!m_capsInfoSerial.isEmpty() && m_capsInfoSerial == selectedSerial())
        {
            applyCapabilityInfo(m_capsInfo);
        }
    }
}

void HomePage::refreshDeviceList()
{
    onRefreshClicked();
}

void HomePage::onRefreshFinished(bool ok, const QString& output, const QString& errorMessage)
{
    if (ok) {
        const auto serials = Utils::parseAdbDevices(output);
        for (const QString& serial : serials) {
            if (MdnsDiscovery::isAdbMdnsSerial(serial)) {
                m_devicesAwaitingMdns = output;
                m_adbMdnsLookup->start({QStringLiteral("mdns"), QStringLiteral("services")}, 2500);
                return;
            }
        }
    }
    m_adbMdnsEndpoints.clear();
    applyDeviceList(ok, output, errorMessage);
}

void HomePage::applyDeviceList(bool ok, const QString& output, const QString& errorMessage)
{
    // “连接成功后刷新”那一轮的待选项，优先于"还原上次选择"。
    const QString pending = m_pendingSelect;
    m_pendingSelect.clear();

    if (!ok)
    {
        // 暂时全部忽略：不弹窗、不改按钮状态，一律按"没有设备"处理。
        //
        // 但还是要记一条日志 —— 否则 adb 路径配错时，界面上只会显示"(无设备)"，
        // 完全看不出是 adb 挂了还是真没插设备。刷新是后台例行动作，
        // 打断用户不合适，记进日志页刚好。
        log(LogLevel::Error, errorMessage);
        // 守护进程起不来时给方向：光有一堆 adb 原文，用户不知道该怎么办。
        const QString advice = Utils::adbFailureHint(errorMessage);
        if (!advice.isEmpty())
        {
            log(LogLevel::Warn, advice);
            maybePromptAdbRestart(errorMessage);
        }
        m_deviceStates.clear();
        Bandwidth::updateAdbTransports({});
        refillDevices({}, m_selectedSerial);
        return;
    }

    Bandwidth::updateAdbTransports(output);
    m_deviceNames = parseAdbDeviceNames(output);
    m_deviceStates = parseAdbDeviceStates(output);
    const QStringList serials = Utils::parseAdbDevices(output);
    // adb 恢复正常了：下次再卡死可以重新问一次。
    m_adbRestartPrompted = false;

    // 刷新前记住当前选择，重填后尽量还原 ——
    // 否则每点一次刷新，用户刚选好的设备就被重置到第一项。
    const QString previous = pending.isEmpty() ? m_selectedSerial : pending;
    refillDevices(serials, previous);

    if (serials.isEmpty())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "未发现设备（adb devices 结果为空）"));
    }
    else
    {
        log(QCoreApplication::translate("rs4a", "发现 %1 台设备：%2").arg(m_deviceRows.size())
                .arg(m_deviceRows.keys().join(QStringLiteral(", "))));
    }

    // 刚连上的目标没出现在列表里 —— 说清楚，免得用户以为连接白做了。
    if (!pending.isEmpty() && deviceRowSerial(pending).isEmpty())
    {
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "%1 没有出现在设备列表里（可能已被 adb 归一成别的名字）").arg(pending));
    }
}

void HomePage::maybePromptAdbRestart(const QString& errorMessage)
{
    if (m_adbRestartProcess || m_adbRestartPrompted || m_pcStorageClosing
        || !Utils::adbDaemonUnavailable(errorMessage))
    {
        return;
    }
    m_adbRestartPrompted = true;
    if (!confirmAction(this, QCoreApplication::translate("rs4a", "adb 服务无响应"),
                       QCoreApplication::translate("rs4a", "adb 守护进程无法启动或连接，可能已经卡死"
                                      "（也可能是另一个 adb 版本占着 5037）。\n"
                                      "是否结束所有 adb 进程并重新启动服务？\n"
                                      "其他正在使用 adb 的工具会被断开。"),
                       QCoreApplication::translate("rs4a", "重启 adb 服务")))
    {
        return;
    }
    restartAdbServer();
}

void HomePage::restartAdbServer()
{
    if (m_adbRestartProcess)
    {
        return;
    }
    log(LogLevel::Warn, QCoreApplication::translate("rs4a", "adb 服务无响应：结束所有 adb.exe 后重新启动…"));
    auto* taskkill = new QProcess(this);
    m_adbRestartProcess = taskkill;
    connect(taskkill, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, taskkill] {
        taskkill->deleteLater();
        m_adbRestartProcess = nullptr;

        auto* start = new QProcess(this);
        m_adbRestartProcess = start;
        connect(start, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, start](int exitCode, QProcess::ExitStatus status) {
            const QString error =
                QString::fromLocal8Bit(start->readAllStandardError()).trimmed();
            start->deleteLater();
            m_adbRestartProcess = nullptr;
            if (status == QProcess::NormalExit && exitCode == 0)
            {
                log(QCoreApplication::translate("rs4a", "adb 服务已重启。"));
                onRefreshClicked();
                return;
            }
            const QString reason = error.isEmpty()
                ? QCoreApplication::translate("rs4a", "退出码 %1").arg(exitCode)
                : error;
            log(LogLevel::Error, QCoreApplication::translate("rs4a", "adb 服务重启失败：%1").arg(reason));
            notifyError(this, QCoreApplication::translate("rs4a", "adb 服务重启失败"), reason);
        });
        start->start(AppConfig::adbPath, {QStringLiteral("start-server")});
    });
    // taskkill 找不到进程时返回非零，不用管：下面照样 start-server。
    taskkill->start(QStringLiteral("taskkill"),
                    {QStringLiteral("/F"), QStringLiteral("/T"), QStringLiteral("/IM"),
                     QStringLiteral("adb.exe")});
}

void HomePage::refillDevices(const QStringList& serials, const QString& previous)
{
    m_serials = serials;
    // 顺手把这份结果发布出去：设置页的“重启 adb 服务”确认框要列出将被中断的
    // 无线连接，直接读缓存即可，不必再跑一次 adb（那会在 server 没起来时把它拉起来）。
    SessionBus::instance()->setAdbSerials(serials);

    // 设备行是自绘控件，每次刷新重建；展开态不跨刷新保留。
    for (AdbDeviceRow* row : m_deviceRows)
    {
        m_deviceRowsLayout->removeWidget(row);
        row->hide();
        row->deleteLater();
    }
    m_deviceRows.clear();

    QWidget* tabPrevious = m_btDeviceRefresh;
    for (const QString& serial : serials)
    {
        if (deviceRowSerial(serial) != serial) {
            continue;
        }
        auto* row = new AdbDeviceRow(m_deviceRowsHost);
        m_deviceRowsLayout->addWidget(row);
        m_deviceRows.insert(serial, row);
        // 动态创建的行默认排在焦点链末尾，按页面上的顺序插回刷新按钮之后。
        QWidget::setTabOrder(tabPrevious, row);
        tabPrevious = row;

        // 点整行 = 选中这台设备；展开/重播由行控件自己处理。
        connect(row, &ExpandableDeviceRow::rowClicked, this, [this, serial]() {
            selectSerial(serial);
        });
        connect(row, &AdbDeviceRow::connectRequested, this, &HomePage::onDeviceConnect);
        connect(row, &AdbDeviceRow::disconnectRequested, this, &HomePage::onRemoveDevice);
        connect(row, &ExpandableDeviceRow::expandedChanged, this, [this, row](bool expanded) {
            if (!expanded)
            {
                return;
            }
            for (AdbDeviceRow* other : m_deviceRows)
            {
                if (other != row)
                {
                    other->setExpanded(false);
                }
            }
        });
    }

    if (tabPrevious && m_mdnsDrawer)
    {
        QWidget::setTabOrder(tabPrevious, m_mdnsDrawer);
    }

    if (serials.isEmpty())
    {
        m_selectedSerial.clear();
        updateCurrentDeviceLabel();
    }
    else
    {
        const QString restored = deviceRowSerial(previous);
        selectSerial(restored.isEmpty() ? deviceRowSerial(serials.first()) : restored);
    }

    // 兜底：上一次选中的设备可能已经不在列表里（拔掉 / 换了设备）。
    //
    // selectSerial() 对不在列表里的序列号**直接返回 false 且不改 m_selectedSerial**，
    // 于是"当前设备"会一直停在已经拔掉的那台 —— 投屏页的扫描和图标全打给它，表现就是
    // "切了设备、点刷新还是旧的设备"（实测日志：切换设备后仍反复扫描上一台设备）。
    if (serials.isEmpty())
    {
        m_selectedSerial.clear();
    }
    else if (!m_serials.contains(m_selectedSerial))
    {
        selectSerial(deviceRowSerial(serials.first()));
    }

    updateCurrentDeviceLabel();
    updateActionState();
    updateDeviceRows();
    // 刷新“使用无线连接”里各行的“已连接”状态。
    updateMdnsRows();

    // 走到这里 m_selectedSerial 一定和列表一致了，再发布出去 ——
    // “投屏”页据此清空旧列表并按新目标重扫。
    auto* bus = SessionBus::instance();
    bus->setSelectedSerial(m_selectedSerial, m_deviceNames.value(m_selectedSerial, m_selectedSerial));
    QStringList online;
    for (const QString& serial : serials) {
        if (m_deviceStates.value(serial) == QStringLiteral("device")) {
            online.append(serial);
        }
    }
    bus->setOnlineAdbSerials(online);
}

QString HomePage::wirelessEndpoint(const QString& serial) const
{
    if (MdnsDiscovery::isAdbMdnsSerial(serial)) {
        const QString endpoint = m_adbMdnsEndpoints.value(MdnsDiscovery::adbMdnsInstanceKey(serial));
        if (!endpoint.isEmpty()) {
            return endpoint;
        }
    }
    return serial;
}

QStringList HomePage::matchingWirelessSerials(const QString& serial) const
{
    QStringList matches;
    if (!serial.isEmpty()) {
        const QString endpoint = wirelessEndpoint(serial);
        for (const QString& candidate : m_serials) {
            if (wirelessEndpoint(candidate) == endpoint) {
                matches.append(candidate);
            }
        }
    }
    return matches;
}

QString HomePage::deviceRowSerial(const QString& serial) const
{
    const QStringList matches = matchingWirelessSerials(serial);
    const auto online = [this, &matches](const QString& candidate) {
        return matches.contains(candidate) && m_deviceStates.value(candidate) == QStringLiteral("device");
    };
    if (online(m_selectedSerial)) {
        return m_selectedSerial;
    }
    const QString endpoint = wirelessEndpoint(serial);
    if (online(endpoint)) {
        return endpoint;
    }
    for (const QString& candidate : matches) {
        if (online(candidate)) {
            return candidate;
        }
    }
    return matches.value(0);
}

bool HomePage::selectSerial(const QString& serial)
{
    if (!m_serials.contains(serial))
    {
        return false;
    }
    m_selectedSerial = serial;
    updateCurrentDeviceLabel();
    updateActionState();

    // 直接调用点（比如连接成功后自动选中）也要让“投屏”页知道换了设备。
    SessionBus::instance()->setSelectedSerial(serial, m_deviceNames.value(serial, serial));

    // 换设备后重新探测“功能完整性”。
    scheduleCapabilityProbe(m_selectedSerial);
    return true;
}

void HomePage::onDeviceConnect(const QString& serial)
{
    if (!m_serials.contains(serial))
    {
        return;
    }
    // 只有 offline 的 TCP 设备需要“连接”；unauthorized 的按钮已禁用。
    const QString state = m_deviceStates.value(serial);
    if (state.compare(QStringLiteral("offline"), Qt::CaseInsensitive) != 0)
    {
        return;
    }

    m_deviceConnectingSerial = serial;
    updateDeviceRows();
    if (!startWirelessConnect(serial, false))
    {
        m_deviceConnectingSerial.clear();
        updateDeviceRows();
    }
}

void HomePage::updateDeviceRows()
{
    const bool pairBusy = m_pair && m_pair->isRunning();
    const bool connectBusy = m_remote && m_remote->isRunning();
    const bool removeBusy = m_remove && m_remove->isRunning();
    const bool globalBusy = pairBusy || connectBusy || removeBusy;

    if (m_btDeviceRefresh)
    {
        m_btDeviceRefresh->setEnabled(!globalBusy);
    }

    for (const QString& serial : m_serials)
    {
        AdbDeviceRow* row = m_deviceRows.value(serial);
        if (!row)
        {
            continue;
        }

        const QString state = m_deviceStates.value(serial, QStringLiteral("device"));
        const bool online = state.compare(QStringLiteral("device"), Qt::CaseInsensitive) == 0;
        const bool tcp = serial.contains(QLatin1Char(':')) || MdnsDiscovery::isAdbMdnsSerial(serial);

        QString busyText;
        if (serial == m_deviceConnectingSerial)
        {
            busyText = QCoreApplication::translate("rs4a", "连接中…");
        }
        else if (serial == m_deviceRemovingSerial)
        {
            busyText = QCoreApplication::translate("rs4a", "断开中…");
        }

        row->setDevice(m_deviceNames.value(serial, serial), serial, wirelessEndpoint(serial), state, online, tcp,
                       globalBusy, busyText);
    }
}

// ---------------------------------------------------------------------------
//  连接 / 断开
// ---------------------------------------------------------------------------

void HomePage::onConnectClicked()
{
    const QString serial = selectedSerial();
    if (serial.isEmpty())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "没有可用设备。"));
        return;
    }

    log(QCoreApplication::translate("rs4a", "正在测试设备：%1").arg(serial));
    m_test->start({QStringLiteral("-s"), serial,
                   QStringLiteral("shell"), QStringLiteral("getprop"),
                   QStringLiteral("ro.product.model")});
}

void HomePage::onTestFinished(bool ok, const QString& output, const QString& errorMessage)
{
    const QString serial = selectedSerial();
    if (!ok)
    {
        notifyError(this, QCoreApplication::translate("rs4a", "设备测试失败"), errorMessage);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "设备测试失败：%1").arg(errorMessage));
        return;
    }

    const QString model = output.trimmed();
    notifySuccess(this, QCoreApplication::translate("rs4a", "设备可用"),
                  model.isEmpty() ? serial : QStringLiteral("%1 · %2").arg(serial, model));
    log(LogLevel::Success,
        model.isEmpty() ? QCoreApplication::translate("rs4a", "设备可用：%1").arg(serial)
                        : QCoreApplication::translate("rs4a", "设备可用：%1 · %2").arg(serial, model));
}

void HomePage::onStartShellClicked()
{
    const QString serial = selectedSerial();
    if (serial.isEmpty() || m_deviceStates.value(serial) != QStringLiteral("device"))
    {
        notifyError(this, QCoreApplication::translate("rs4a", "没有可用设备"),
                    QCoreApplication::translate("rs4a", "请先选择一个在线的设备。"));
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "没有可用设备。"));
        return;
    }
    if (!m_openShell || m_openShell->isPreparing())
    {
        return;
    }

    const QString adb = AppConfig::adbPath;
    PcDiskSession* mountedSession = nullptr;
    QString volume;
    if (m_pcDisk && m_pcDisk->action == PcDiskSession::Action::Mount
        && m_pcDisk->serial == serial && m_pcDiskMounted
        && !m_pcDisk->isInterruptionRequested() && !m_pcDiskUuid.isEmpty()
        && !m_pcDisk->nodes.isEmpty() && !m_pcStorageClosing)
    {
        mountedSession = m_pcDisk;
        volume = QStringLiteral("/storage/") + m_pcDiskUuid;
    }

    if (mountedSession)
    {
        log(QCoreApplication::translate("rs4a", "打开设备 Shell（含 pcpath）：%1").arg(serial));
    }
    else
    {
        log(QCoreApplication::translate("rs4a", "打开设备 Shell：%1").arg(serial));
    }
    m_openShell->start(serial, adb, mountedSession != nullptr, volume,
                       mountedSession ? mountedSession->nodes : QJsonObject{},
                       mountedSession);
}

void HomePage::startSession()
{
    const QString serial = selectedSerial();
    if (serial.isEmpty())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "没有可用设备。"));
        return;
    }

    // 新一轮会话：上一轮的"曾经连上"标记作废，附带的声音链路也先停。
    m_wasStreaming = false;
    stopAudioSideChannels();

    // 强制 sndcpy 时不需要问设备 Android 版本；只有 Auto 才要按版本选链路。
    if (AppConfig::audioBackend != AppConfig::AudioBackend::Auto)
    {
        startSessionWithSdk(serial, -1);
        return;
    }

    const auto cached = m_sdkCache.constFind(serial);
    if (cached != m_sdkCache.constEnd())
    {
        startSessionWithSdk(serial, cached.value());
        return;
    }

    // 只有 Auto 才需要知道设备是哪个 Android。一条 getprop，几十毫秒。
    m_pendingStartSerial = serial;
    log(QCoreApplication::translate("rs4a", "声音共享：确认设备 Android 版本…"));
    m_sdkProbe->start({QStringLiteral("-s"), serial, QStringLiteral("shell"),
                       QStringLiteral("getprop"), QStringLiteral("ro.build.version.sdk")});
}

HomePage::AudioRoute HomePage::audioRouteFor(int sdk) const
{
    switch (AppConfig::audioBackend)
    {
    case AppConfig::AudioBackend::Scrcpy:
        return AudioRoute::Scrcpy;
    case AppConfig::AudioBackend::Sndcpy:
        return AudioRoute::Sndcpy;
    case AppConfig::AudioBackend::Auto:
        break;
    }

    if (sdk >= 30)
    {
        return AudioRoute::Scrcpy;
    }
    if (sdk == 29)
    {
        return AudioRoute::Sndcpy;
    }
    if (sdk > 0)
    {
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "Android SDK %1 不支持声音共享（需要 10 及以上）").arg(sdk));
        return AudioRoute::None;
    }

    // 版本未知：按 Android 11+ 试。猜错（其实是 10）服务端会回"禁用"码，
    // 最多没声音，不会影响画面。
    return AudioRoute::Scrcpy;
}

void HomePage::startSessionWithSdk(const QString& serial, int sdk)
{
    m_pendingStartSerial.clear();

    const AudioRoute route = audioRouteFor(sdk);

    Scrcpy::ServerParams params;
    params.videoBitRate =
        qRound(AppConfig::videoBitRateMbps * 1'000'000.0);
    params.maxFps = AppConfig::maxFps;
    params.maxSize = AppConfig::maxSize;

    // “保持物理屏幕熄灭”偏好在 MirrorPage，经 SessionBus 传到这里：
    // 起会话时写成 power_on=false，省掉服务端默认的"先点亮再等客户端熄屏"。
    params.powerOn = !SessionBus::instance()->keepPhysScreenOff();

    // 只有原生链路才在 scrcpy 连接上开音频；sndcpy 是另一条独立通道。
    params.audio = (route == AudioRoute::Scrcpy);

    // Android 13+ 用 AudioPlaybackCapture（playback）：它支持按 UID 定向采集，
    // 应用窗口只抓自己的应用，不会把主屏别的应用声音带过来。
    // 更低版本没有这个能力，退回服务端默认（output / REMOTE_SUBMIX，全局采集）。
    if (route == AudioRoute::Scrcpy && sdk >= 33)
    {
        params.audioSource = QStringLiteral("playback");
    }
    else if (route == AudioRoute::Scrcpy && sdk > 0 && sdk < 33)
    {
        // 与“强制混合”开关无关：这是系统能力缺失，独立提示一次。
        Toast::show(this, Toast::Warning, QCoreApplication::translate("rs4a", "音频将混合输出"),
                    QCoreApplication::translate("rs4a", "设备 Android 版本低于 13，无法按应用分离声音，"
                                   "将混合采集所有应用的音频。"),
                    6000);
    }

    // 这条是常驻连接：由它独占设备上的 UiAutomation，提供 PC 输入法桥
    // （读焦点输入框 / 写文本）。应用虚拟屏那几路 server 不再注册（会冲突）。
    params.imeBridge = true;

    m_pendingSndcpySerial =
        (route == AudioRoute::Sndcpy) ? serial : QString();

    m_conn->start(serial, params);
}

void HomePage::stopAudioSideChannels()
{
    m_pendingSndcpySerial.clear();
    if (m_sndcpy)
    {
        m_sndcpy->stop();
    }
    AudioPlayer::instance()->stop();
    // 连接没了：窗口计数清零、播放器静音，设备端采集随之关闭。
    AudioRouter::instance()->reset();
}

void HomePage::onReconnectClicked()
{
    startSession();
}

void HomePage::onDisconnectClicked()
{
    m_conn->stop();
}

void HomePage::onConnectRequested()
{
    // 从“投屏”页的“启动”过来。
    //
    // ⚠️ 第一件事必须是**判断会话是否在途**，不能直接复用“连接”按钮那条路径。
    //
    //   ScrcpyConnection::start() 开头就是 `if (isActive()) stop();`
    //   （scrcpyconnection.cpp:138-141，为"换设备 / 重连"准备的）。而"在途"包含
    //   Pushing / Tunneling / Launching / Handshaking 这些**还没连上**的阶段 ——
    // 会话正在握手建立中时忽略重复请求，避免中断正在建立的会话
    if (m_conn && m_conn->isActive())
    {
        log(QCoreApplication::translate("rs4a", "会话正在连接中（%1），跳过重复连接请求")
                .arg(m_conn->serial().isEmpty() ? QCoreApplication::translate("rs4a", "正在建连") : m_conn->serial()));
        return;
    }

    // 未选择设备时回退至设备列表首项
    if (selectedSerial().isEmpty())
    {
        const QString first = m_serials.isEmpty() ? QString() : m_serials.first();
        if (first.isEmpty())
        {
            const QString hint =
                QCoreApplication::translate("rs4a", "没有可用设备，无法启动投屏。先在“连接到设备”页刷新或连接设备。");
            notifyError(this, QCoreApplication::translate("rs4a", "无法投屏"), hint);
            log(LogLevel::Warn, hint);
            return;
        }
        selectSerial(first);
    }

    log(QCoreApplication::translate("rs4a", "收到投屏连接请求，正在建立会话…"));
    startSession();
}

void HomePage::onShutdownRequested()
{
    m_pcStorageClosing = true;
    if (m_pcDiskWaitTimer) m_pcDiskWaitTimer->stop();
    if (m_pcDiskWaitProbe) m_pcDiskWaitProbe->cancel();
    if (m_pcDiskStopTimer) m_pcDiskStopTimer->stop();
    if (m_pcDiskStopProbe) m_pcDiskStopProbe->cancel();
    if (m_openShell) m_openShell->shutdown();
    if (m_pcDisk) m_pcDisk->requestInterruption();
    stopPcStorageForward();
    stopAudioSideChannels();
    if (m_conn && m_conn->isActive())
    {
        log(QCoreApplication::translate("rs4a", "程序退出：正在断开设备连接…"));
        m_conn->stop();
    }
}

void HomePage::onRemoveDevice(const QString& serial)
{
    if (m_remove->isRunning())
    {
        log(LogLevel::Warn, QCoreApplication::translate("rs4a", "上一轮断开操作尚未完成，忽略当前请求"));
        return;
    }

    m_removeRemaining = matchingWirelessSerials(serial);
    if (m_removeRemaining.isEmpty()) {
        return;
    }

    // 正在镜像这台设备的话，先把会话停掉再断 adb。
    // 不然 adb 一断，会话会吊在半路，要等它自己发现 socket 没了才收场。
    if (m_conn->isActive() && m_removeRemaining.contains(m_conn->serial()))
    {
        log(QCoreApplication::translate("rs4a", "%1 正在镜像中，先停止会话").arg(serial));
        m_conn->stop();
    }

    if (m_pcDisk && m_removeRemaining.contains(m_pcDisk->serial)) requestStopPcDisk();
    if (m_removeRemaining.contains(m_pcStorageSerial)) {
        stopPcStorageForward();
        updatePcStorageDrawer();
    }
    log(QCoreApplication::translate("rs4a", "断开 %1 …").arg(serial));
    m_deviceRemovingSerial = deviceRowSerial(serial);
    m_removeTarget = m_removeRemaining.takeFirst();
    m_remove->start({QStringLiteral("disconnect"), m_removeTarget});
    updateDeviceRows();
    updateMdnsRows();
}

void HomePage::onRemoveFinished(bool ok, const QString& output, const QString& errorMessage)
{
    const QString serial = m_removeTarget;
    m_removeTarget.clear();

    if (ok)
    {
        const QString text = output.trimmed();
        log(LogLevel::Success,
            text.isEmpty() ? QCoreApplication::translate("rs4a", "已断开 %1").arg(serial) : text);
    }
    else if (Utils::disconnectWasNoop(errorMessage))
    {
        // ⚠️ 这是**预期内**的结果，不是故障 —— 绝不能弹红色报错。
        //
        // adb disconnect 只认 TCP 目标：参数里没冒号时它会补上默认端口 5555，
        // 拿 "r58m1234abcd" 去找 "r58m1234abcd:5555"，必然找不到，于是报
        // `error: no such device` 并以退出码 1 结束。而 USB 设备本来就没有
        // "断开"这一说 —— 所以表现就是"删了它还在"，这正是同事描述的正常现象。
        log(LogLevel::Info,
            QCoreApplication::translate("rs4a", "%1 无可断开的无线连接（USB 设备不会从列表消失，属正常）").arg(serial));
    }
    else
    {
        // 用户主动点的操作，真失败了要让他立刻看见（和“无线连接失败”一致）。
        notifyError(this, QCoreApplication::translate("rs4a", "断开失败"), errorMessage);
        log(LogLevel::Error, errorMessage);
    }

    if (!m_removeRemaining.isEmpty()) {
        m_removeTarget = m_removeRemaining.takeFirst();
        m_remove->start({QStringLiteral("disconnect"), m_removeTarget});
        return;
    }

    // 不管成败都刷新一次，列表以 adb 的实际情况为准。
    m_deviceRemovingSerial.clear();
    updateDeviceRows();
    updateMdnsRows();
    onRefreshClicked();
}

void HomePage::on_lineRemote_returnPressed()
{
    on_btConnectRemote_clicked();
}

void HomePage::onPairRemoteClicked()
{
    if (!m_pairAddress || !m_pairCode)
    {
        return;
    }

    QString host;
    int port = kDefaultRemotePort;
    if (!parseRemoteAddress(m_pairAddress->text(), &host, &port))
    {
        notifyError(this, QCoreApplication::translate("rs4a", "无线配对"), QCoreApplication::translate("rs4a", "配对地址格式无效"));
        return;
    }

    const QString code = m_pairCode->text().trimmed();
    if (!isPairingCodeValid(code))
    {
        notifyError(this, QCoreApplication::translate("rs4a", "无线配对"), QCoreApplication::translate("rs4a", "请输入 6 位数字配对码"));
        return;
    }

    // 手动抽屉维持既有行为：配对成功后连 host:5555。
    startPairing(host, port, code, QString(), formatEndpoint(host, kDefaultRemotePort), false);
}

bool HomePage::startPairing(const QString& host, int port, const QString& code,
                            const QString& displayName, const QString& connectTarget,
                            bool fromMdns)
{
    if (!m_pair || m_pair->isRunning() || (m_remote && m_remote->isRunning()))
    {
        return false;
    }

    const QString target = formatEndpoint(host, port);
    if (target.isEmpty() || !isPairingCodeValid(code))
    {
        return false;
    }

    m_pairHost = host;
    m_pairConnectTarget = connectTarget;
    m_pairDeviceName = displayName;
    m_pairFromMdns = fromMdns;
    m_pairingInProgress = false;

    if (m_btPairRemote)
    {
        m_btPairRemote->setEnabled(false);
    }
    if (m_pairStatus && !fromMdns)
    {
        m_pairStatus->setVisible(false);
    }
    // 配对期间不允许再发手动连接，避免两条 adb 命令互相打断。
    if (m_btWirelessConnect)
    {
        m_btWirelessConnect->setEnabled(false);
    }
    if (m_wirelessConnectAddress)
    {
        m_wirelessConnectAddress->setEnabled(false);
    }

    log(QCoreApplication::translate("rs4a", "正在配对 %1…").arg(target));
    m_pair->start({QStringLiteral("pair"), target, code});
    updateMdnsRows();
    updateDeviceRows();
    return true;
}

bool HomePage::startWirelessConnect(const QString& target, bool showSpinner)
{
    if (target.isEmpty() || !m_remote)
    {
        return false;
    }
    // 配对还在进行时不允许连接 —— 两条命令会互相取消。
    if (m_remote->isRunning() || (m_pair && m_pair->isRunning()))
    {
        return false;
    }

    m_remoteTarget = target;
    log(QCoreApplication::translate("rs4a", "正在连接 %1…").arg(target));
    setRemoteBusy(true, showSpinner);
    m_remote->start({QStringLiteral("connect"), target});
    // start() 之后 m_remote->isRunning() 才是 true；这时再刷一遍才能把
    // 另一排（mDNS / 选择设备）的按钮和刷新键正确禁用。
    updateMdnsRows();
    updateDeviceRows();
    return true;
}

void HomePage::onPairFinished(bool ok, const QString& output,
                              const QString& errorMessage)
{
    if (m_btPairRemote)
    {
        m_btPairRemote->setEnabled(true);
    }
    // pair 命令已结束：先把两排按钮恢复，成功的话 startWirelessConnect 会再禁用。
    updateDeviceRows();

    const bool fromMdns = m_pairFromMdns;
    const QString text = output.trimmed();
    const bool paired = ok
        && (text.contains(QStringLiteral("Successfully paired"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("已配对"), Qt::CaseInsensitive));

    if (!paired)
    {
        const QString reason = errorMessage.isEmpty()
            ? text.isEmpty() ? QCoreApplication::translate("rs4a", "配对失败") : text
            : errorMessage;

        m_pairingInProgress = false;
        m_pairFromMdns = false;
        m_mdnsPairingTarget.clear();
        setRemoteBusy(false);

        if (!fromMdns && m_pairStatus)
        {
            m_pairStatus->setVisible(true);
            m_pairStatus->setText(QCoreApplication::translate("rs4a", "配对失败：%1").arg(reason));
        }
        notifyError(this, QCoreApplication::translate("rs4a", "无线配对失败"), reason);
        log(LogLevel::Error, QCoreApplication::translate("rs4a", "无线配对失败：%1").arg(reason));
        updateMdnsRows();
        return;
    }

    m_pairingInProgress = true;
    QString connectTarget;
    if (fromMdns)
    {
        // 配对期间端口可能已经变了：优先用当前发现结果，其次用打开弹窗时记下的目标。
        connectTarget = latestConnectTarget(m_pairHost);
        if (connectTarget.isEmpty())
        {
            connectTarget = m_pairConnectTarget;
        }
        m_mdnsPairingTarget.clear();
    }
    else
    {
        connectTarget = m_pairConnectTarget.isEmpty()
            ? formatEndpoint(m_pairHost, kDefaultRemotePort)
            : m_pairConnectTarget;
        if (m_pairStatus)
        {
            m_pairStatus->setVisible(true);
            m_pairStatus->setText(
                QCoreApplication::translate("rs4a", "已配对，正在连接设备 %1…").arg(connectTarget));
        }
    }

    if (connectTarget.isEmpty())
    {
        m_pairingInProgress = false;
        m_pairFromMdns = false;
        setRemoteBusy(false);
        notifyWarning(this, QCoreApplication::translate("rs4a", "已配对"),
                      QCoreApplication::translate("rs4a", "未发现连接端口，请稍后点“连接”。"));
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "已配对 %1，但当前没有可用的连接端口").arg(m_pairDeviceName));
        updateMdnsRows();
        return;
    }

    if (fromMdns)
    {
        m_mdnsConnectingTarget = connectTarget;
        log(QCoreApplication::translate("rs4a", "已配对 %1，准备连接 %2").arg(m_pairDeviceName, connectTarget));
    }

    if (!startWirelessConnect(connectTarget, !fromMdns))
    {
        m_pairingInProgress = false;
        m_pairFromMdns = false;
        m_mdnsConnectingTarget.clear();
        setRemoteBusy(false);
        log(LogLevel::Warn,
            QCoreApplication::translate("rs4a", "已配对，但没能发起连接（另一条 adb 命令正在运行）"));
        updateMdnsRows();
    }
}

void HomePage::on_btConnectRemote_clicked()
{
    // 按钮在连接期间是禁用的，这里是第二道保险（也挡掉回车键那条路）。
    if (!m_remote || m_remote->isRunning())
    {
        return;
    }

    QString host;
    int port = kDefaultRemotePort;

    // .ui 里的 lineRemote 所属卡片在 initManualWirelessDrawer() 里已被删掉，
    // 不能再拿它兜底（那是悬空指针）。
    const QString input = m_wirelessConnectAddress ? m_wirelessConnectAddress->text() : QString();
    if (!parseRemoteAddress(input, &host, &port))
    {
        // 输入本身有问题，不是外部命令失败 —— 走提示而不是异常分支。
        const QString hint = input.trimmed().isEmpty()
                                 ? QCoreApplication::translate("rs4a", "请先填设备地址，例如 192.168.1.5:5555")
                                 : QCoreApplication::translate("rs4a", "地址格式无法识别：%1").arg(input.trimmed());
        notifyError(this, QCoreApplication::translate("rs4a", "无线连接"), hint);
        log(LogLevel::Warn, hint);
        return;
    }

    // adb devices 里显示的序列号就是 "主机:端口"，所以这既是 adb 的参数，
    // 也是稍后要在下拉框里定位的那个字符串。
    startWirelessConnect(formatEndpoint(host, port), true);
}

void HomePage::setRemoteBusy(bool busy, bool showSpinner)
{
    if (m_wirelessConnectAddress)
    {
        m_wirelessConnectAddress->setEnabled(!busy);
    }
    if (m_btWirelessConnect)
    {
        m_btWirelessConnect->setEnabled(!busy);
    }
    if (m_btPairRemote)
    {
        m_btPairRemote->setEnabled(!busy);
    }

    if (busy && showSpinner)
    {
        const QString iconFamily = pickIconFamily();
        if (!iconFamily.isEmpty())
        {
            QFont iconFont(iconFamily);
            iconFont.setPixelSize(15);
            if (m_btWirelessConnect)
            {
                m_btWirelessConnect->setFont(iconFont);
                m_btWirelessConnect->setText(QString(QChar(kGlyphSpinner)));
            }
            updateMdnsRows();
            return;
        }
    }

    if (m_btWirelessConnect)
    {
        m_btWirelessConnect->setFont(m_remoteIdleFont);
        m_btWirelessConnect->setText(
            busy && showSpinner ? QCoreApplication::translate("rs4a", "连接中…") : m_remoteIdleText);
    }
    updateMdnsRows();
}

void HomePage::onRemoteConnectFinished(bool ok, const QString& output, const QString& errorMessage)
{
    // 先记下来源再清状态：失败提示要知道这是 mDNS 行、设备行还是手动抽屉发起的。
    const bool fromMdnsConnect = !m_mdnsConnectingTarget.isEmpty();
    const bool fromMdnsPairing = m_pairFromMdns;
    const bool fromDeviceRow = !m_deviceConnectingSerial.isEmpty();
    const bool fromMdnsRow = fromMdnsConnect || fromMdnsPairing;

    m_pairFromMdns = false;
    m_mdnsConnectingTarget.clear();
    m_deviceConnectingSerial.clear();

    const QString target = m_remoteTarget;
    m_remoteTarget.clear();

    setRemoteBusy(false);
    updateDeviceRows();

    const auto fail = [&](const QString& reason) {
        const QString hint = pairingHintFor(reason, fromMdnsRow, fromDeviceRow);
        const QString text = hint.isEmpty() ? reason : reason + QLatin1Char('\n') + hint;
        notifyError(this, QCoreApplication::translate("rs4a", "无线连接失败"), text);
        log(LogLevel::Error,
            hint.isEmpty() ? reason : QStringLiteral("%1 %2").arg(reason, hint));

        if (m_pairingInProgress && !fromMdnsPairing && m_pairStatus)
        {
            m_pairStatus->setText(QCoreApplication::translate("rs4a", "已配对，但连接失败：%1").arg(reason));
            m_pairStatus->setVisible(true);
        }
        m_pairingInProgress = false;
        updateMdnsRows();
        updateDeviceRows();
    };

    if (!ok)
    {
        fail(errorMessage.isEmpty() ? QCoreApplication::translate("rs4a", "adb connect 失败") : errorMessage);
        return;
    }

    // ⚠️ 退出码 0 不代表连上了：adb connect 连不上时照样返回 0，只在输出里写
    // "failed to connect to ..."。所以还得看输出内容。
    const QString reason = Utils::connectFailureReason(output.trimmed());
    if (!reason.isEmpty())
    {
        fail(reason);
        return;
    }

    if (m_pairingInProgress)
    {
        notifySuccess(this, QCoreApplication::translate("rs4a", "已配对并连接设备"), target);
        log(LogLevel::Success, QCoreApplication::translate("rs4a", "已配对并连接设备 %1").arg(target));
        if (m_pairStatus && !fromMdnsPairing)
        {
            m_pairStatus->setText(QCoreApplication::translate("rs4a", "已配对并连接设备 %1").arg(target));
            m_pairStatus->setVisible(true);
        }
        m_pairingInProgress = false;
    }
    else
    {
        notifySuccess(this, QCoreApplication::translate("rs4a", "已连接"), target);
        log(LogLevel::Success, QCoreApplication::translate("rs4a", "已连接 %1").arg(target));
    }
    updateMdnsRows();

    // 连上之后设备才出现在 adb devices 里，所以刷新一次把它拉进列表。
    // 这里不能复用 onRefreshClicked() —— 它只是"发起"，结果要等异步回来；
    // 而"把当前项切到刚连上的目标"必须在列表重填**之后**才做。
    // 于是这一轮刷新单独记下待选目标，由 onRefreshFinished 收尾。
    m_pendingSelect = target;
    onRefreshClicked();
}

// ---------------------------------------------------------------------------
//  会话回调
// ---------------------------------------------------------------------------

void HomePage::onConnectionState(ScrcpyConnection::State state, const QString& detail)
{
    Q_UNUSED(state);
    if (!detail.isEmpty())
    {
        log(detail);
    }
    refreshStatus();
    updateActionState();
}

void HomePage::onConnectionLog(const QString& line)
{
    // 连接层报上来的原文统一进入日志页，本页只保留设备操作入口。
    // 带 "✗" 前缀的是失败信息（ScrcpyConnection::fail 加的），按错误级别上色。
    const bool isError = line.startsWith(QStringLiteral("✗"));
    log(isError ? LogLevel::Error : LogLevel::Info, line);
}

void HomePage::onSessionReady(const QString& deviceName, quint32 codecId, const QSize& size)
{
    // 握手完成 = 已连接。尺寸 / 编码都是握手产物，此刻已知，不必等任何一帧。
    m_wasStreaming = true;
    log(LogLevel::Success,
        QCoreApplication::translate("rs4a", "已连接：%1 · %2 · %3x%4")
            .arg(deviceName.isEmpty() ? QCoreApplication::translate("rs4a", "(设备名未上报)") : deviceName,
                 ScrcpyProtocol::codecName(codecId))
            .arg(size.width())
            .arg(size.height()));
    refreshStatus();

    // Android 10 的声音链路等会话真的开始收流后再起：连接失败时不用白装一次 APK。
    if (!m_pendingSndcpySerial.isEmpty())
    {
        const QString serial = m_pendingSndcpySerial;
        m_pendingSndcpySerial.clear();
        m_sndcpy->start(serial);
    }
}

void HomePage::onConnectionFinished(const QString& reason)
{
    log(reason.isEmpty() ? QCoreApplication::translate("rs4a", "已断开")
                         : QCoreApplication::translate("rs4a", "会话结束：%1").arg(reason));

    // 只有"设备真的不在了"才提示，用户主动停（原因为空）什么都不做。
    //
    // 两条来源要分开看：
    //   · adb 层面的失败（推 jar / 建隧道 / 起 server 时设备没了）—— 任何时候都认；
    //   · 会话层面的"对端关闭"—— 只在**已经收过流**之后认，否则启动阶段被关掉也会
    //     被说成"设备已断开"，那是误导。
    if (!reason.isEmpty())
    {
        const QString adbWhy = DeviceState::adbGoneReason(reason);
        const QString sessionWhy = DeviceState::sessionGoneReason(reason);
        if (!adbWhy.isEmpty())
        {
            SessionBus::instance()->reportDeviceLost(m_conn ? m_conn->serial() : QString(),
                                                     adbWhy);
        }
        else if (m_wasStreaming && !sessionWhy.isEmpty())
        {
            SessionBus::instance()->reportDeviceLost(m_conn ? m_conn->serial() : QString(),
                                                     sessionWhy);
        }
    }

    m_wasStreaming = false;
    stopAudioSideChannels();
    refreshStatus();
    updateActionState();
}

// ---------------------------------------------------------------------------
//  显示
// ---------------------------------------------------------------------------

void HomePage::showEvent(QShowEvent* event)
{
    ElaScrollPage::showEvent(event);
    updateMdnsLifecycle();
}

void HomePage::hideEvent(QHideEvent* event)
{
    // 页面切走就停发现，别让 mDNS 浏览在后台一直被别的页面占着。
    // 已经发出的 adb pair/connect 不受影响，它们的回调照常回来。
    stopMdnsBrowser();
    ElaScrollPage::hideEvent(event);
}

void HomePage::refreshStatus()
{
}

void HomePage::updateActionState()
{
    if (m_openShell && m_openShell->isPreparing())
    {
        const QString preparing = m_openShell->preparingSerial();
        if (selectedSerial() != preparing)
        {
            m_openShell->cancelPreparation(QCoreApplication::translate("rs4a", "选择已改变"));
        }
        else if (m_deviceStates.value(preparing) != QStringLiteral("device"))
        {
            m_openShell->cancelPreparation(QCoreApplication::translate("rs4a", "设备已离线"));
        }
    }
    if (selectedSerial() != m_pcStorageAttemptedSerial) m_pcStorageAttemptedSerial.clear();
    if (m_pcDisk && selectedSerial() != m_pcDisk->serial) requestStopPcDisk();
    if (!m_pcStorageName.isEmpty() && !m_pcStorageCommand->isRunning()
        && selectedSerial() != m_pcStorageSerial) {
        stopPcStorageForward();
    }
    updatePcStorageDrawer();
    maybeAutoStartPcStorage();
    const QString serial = selectedSerial();
    const bool hasDevice = !serial.isEmpty();
    const bool online = hasDevice && m_deviceStates.value(serial) == QStringLiteral("device");
    if (m_btDeviceTest)
    {
        m_btDeviceTest->setEnabled(hasDevice);
    }
    if (m_btStartShell)
    {
        const bool preparing = m_openShell && m_openShell->isPreparing();
        m_btStartShell->setEnabled(online && !preparing);
        m_btStartShell->setText(preparing ? QCoreApplication::translate("rs4a", "准备中…") : QCoreApplication::translate("rs4a", "打开 Shell"));
    }
}
