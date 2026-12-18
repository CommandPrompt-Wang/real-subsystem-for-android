// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYPROTOCOL_H
#define SCRCPYPROTOCOL_H

#include <QByteArray>
#include <QString>
#include <QtGlobal>
#include <cstring>
#include <initializer_list>

/**
 * scrcpy 4.1 线格式常量。
 *
 * 一切以 scrcpy v4.1 上游源码为准（本机对照副本在 local/docs/reference/scrcpy/，不入库），散文文档不作数：
 *   - 服务端默认值      server/src/main/java/com/genymobile/scrcpy/Options.java:85-89
 *   - 第一个 socket 布局 server/.../device/DesktopConnection.java:155-165
 *   - 包 header 布局    server/.../device/Streamer.java:38-124
 *   - 客户端解析镜像    app/src/demuxer.c:62-173（字节级断言，最权威）
 *
 * ⚠️ 版本必须精确相等：服务端启动的第一个位置参数就是 client 版本，不一致直接失败
 *    （Options.java:328-333）。升 scrcpy 版本时，本文件与 vendored jar 必须同一提交内一起改。
 */
namespace ScrcpyProtocol {

// ---------------------------------------------------------------------------
//  版本与设备端路径
// ---------------------------------------------------------------------------

/// 传给服务端的位置参数，必须与 vendored jar 的版本号一字不差。
inline constexpr char kServerVersion[] = "4.1";

/// 设备端 jar 路径 —— app/src/server.c:21 的 SC_DEVICE_SERVER_PATH。
inline constexpr char kDeviceServerPath[] = "/data/local/tmp/scrcpy-server.jar";

/// 服务端主类 —— app/src/server.c:252。
inline constexpr char kServerMainClass[] = "com.genymobile.scrcpy.Server";

// ---------------------------------------------------------------------------
//  从服务端**日志**里读它新建虚拟屏的 display id
// ---------------------------------------------------------------------------

/// 取 "New display: … (id=N)" 里的 N；不是那一行就返回 -1。
///
/// 服务端建虚拟屏时会打这一行（NewDisplayCapture.java:237-238）：
///
///     New display: 1080x2340/480 (id=8)
///                                  ^^^^^^ 这个
///
/// ## 为什么只能从日志里抠，而不是 patch 服务端
///
/// “在一块**指定的屏**上跑任意 intent”（应用设置、将来的"扫一扫"）要靠
/// `am start --display <id>`，所以必须知道 id。而 scrcpy 本身：
///
///   · **不给指定 id 的选项** —— Options.java 只有 `display_id`（指定一块**已有**的屏），
///     没有 `new_display_id`；我们解出 classes.dex 直接搜过，确认不存在。
///   · **不把 id 放进任何设备消息** —— DeviceMessageWriter.java:25-44 只有剪贴板、
///     ACK、uhid 输出三种，没有显示相关的，也没有空闲类型可借用。
///
/// 结论：**不需要给 scrcpy 打补丁。** 它本来就把 id 打在 stdout 里，而那行日志经
/// onServerOutput() 已经进到我们的日志页了 —— 白白省掉一个自有 fork。
///
/// 实测（原版 v4.1，未做任何修改）：
///     [server] INFO: New display: 1080x2340/480 (id=8)
///
/// 不锚定整行：前缀会随尺寸/密度变，日志也可能还带着 "[server] INFO: " 之类的包装。
/// 用字符串查找而不是 QRegularExpression，是为了让本头文件保持零额外依赖。
inline int parseVirtualDisplayId(const QString& serverLogLine)
{
    const int at = serverLogLine.indexOf(QLatin1String("(id="));
    if (at < 0)
    {
        return -1;
    }

    const int from = at + 4;
    int to = from;
    while (to < serverLogLine.size() && serverLogLine.at(to).isDigit())
    {
        ++to;
    }
    if (to == from)
    {
        return -1;
    }

    bool ok = false;
    const int id = serverLogLine.mid(from, to - from).toInt(&ok);

    // display id 0 是主屏，虚拟屏不可能是 0；负数更不可能 —— 宁可当"没解析到"。
    return (ok && id > 0) ? id : -1;
}

// ---------------------------------------------------------------------------
//  隧道
// ---------------------------------------------------------------------------

/// 设备端 abstract socket 名前缀。完整名是 "scrcpy_%08x"（scid 为十六进制）。
inline constexpr char kSocketNamePrefix[] = "scrcpy_";

// ---------------------------------------------------------------------------
//  流元数据布局
// ---------------------------------------------------------------------------

/// 设备名字段长度 —— DesktopConnection.java:18。
/// UTF-8 写入、NUL 补齐；名字过长时截断到 63 字节以留终止符（:159）。
inline constexpr int kDeviceNameFieldLength = 64;

/// codec id 字段长度（大端 uint32）—— Streamer.java:39-57。
inline constexpr int kCodecMetaSize = 4;

/// 媒体包头长度 —— Streamer.java:26 的 `ByteBuffer.allocate(12)`。
/// 结构：[8B pts|flags][4B packet size]，大端。
inline constexpr int kPacketHeaderSize = 12;

// ---------------------------------------------------------------------------
//  包头 flag 位
// ---------------------------------------------------------------------------
//
// pts 的高 3 位被借作标志位（Streamer.java:17-19，demuxer.c:12-16）：
//
//   byte 0   byte 1 ...
//  0CK..... ........   C = config packet, K = key frame
//  ^
//   `- session packet 标志（此时整个 12B header 就是全部内容，没有负载）
//
// 因此 session 与 media 两类包靠**最高位**区分，而不是靠独立的 type 字段。

inline constexpr quint64 kPacketFlagSession = quint64(1) << 63;
inline constexpr quint64 kPacketFlagConfig = quint64(1) << 62;
inline constexpr quint64 kPacketFlagKeyFrame = quint64(1) << 61;

/// 扣掉三个 flag 位之后剩下的才是真正的 pts。
inline constexpr quint64 kPacketPtsMask = kPacketFlagKeyFrame - 1;

// ---------------------------------------------------------------------------
//  codec id
// ---------------------------------------------------------------------------
//
// 取值就是 4 个 ASCII 字符按**大端**读出的 uint32（demuxer.c:22-30）。
// 例如 "h264" 的字节序是 'h','2','6','4'，大端组装即 0x68323634。

inline constexpr quint32 kCodecH264 = 0x68323634; // "h264"
inline constexpr quint32 kCodecH265 = 0x68323635; // "h265"
inline constexpr quint32 kCodecAv1 = 0x00617631;  // "av1"
inline constexpr quint32 kCodecVp8 = 0x00767038;  // "vp8"
inline constexpr quint32 kCodecVp9 = 0x00767039;  // "vp9"
inline constexpr quint32 kCodecOpus = 0x6f707573; // "opus"
inline constexpr quint32 kCodecAac = 0x00616163;  // "aac"
inline constexpr quint32 kCodecFlac = 0x666c6163; // "flac"
inline constexpr quint32 kCodecRaw = 0x00726177;  // "raw"

/// 0 与 1 不是真 codec，而是 Streamer.writeDisableStream() 的哨兵（Streamer.java:57-64）：
///   0 = 设备端显式禁用了该流（音频采集失败时会这样，客户端应继续只投视频）
///   1 = 设备端发生配置错误，客户端必须停止
inline constexpr quint32 kCodecDisabled = 0;
inline constexpr quint32 kCodecConfigError = 1;

/// codec id → 可读名；未知返回空串。
inline QString codecName(quint32 codecId)
{
    switch (codecId)
    {
    case kCodecH264:
        return QStringLiteral("H.264");
    case kCodecH265:
        return QStringLiteral("H.265");
    case kCodecAv1:
        return QStringLiteral("AV1");
    case kCodecVp8:
        return QStringLiteral("VP8");
    case kCodecVp9:
        return QStringLiteral("VP9");
    case kCodecOpus:
        return QStringLiteral("Opus");
    case kCodecAac:
        return QStringLiteral("AAC");
    case kCodecFlac:
        return QStringLiteral("FLAC");
    case kCodecRaw:
        return QStringLiteral("PCM (raw)");
    default:
        return {};
    }
}

// ---------------------------------------------------------------------------
//  控制通道消息
// ---------------------------------------------------------------------------
//
// 我们只用到 SET_DISPLAY_POWER 这一条：它切的是**物理显示**本身，采集与编码不受
// 影响，所以熄屏之后画面照旧。这正是“保持物理屏幕熄灭”在投屏时仍然看得见的前提，
// 也是 `adb shell input keyevent 223`（真让设备休眠 → 编码器停帧 → 画面变黑）
// 做不到的事。scrcpy 的 --turn-screen-off 走的同一条路。
//
// 线格式（app/src/control_msg.c:104-156）：buf[0] = type；SET_DISPLAY_POWER 只多一个
// 字节 buf[1] = on，**总共 2 字节**。type 的取值就是 control_msg.h:29-53 枚举的下标
// （0..9 之后第 10 个），服务端 ControlMessageReader.java:27-69 按同一套编号分派。
//
// ⚠️ 与包头不同，控制消息**没有统一的长度字段** —— 每条消息解析多长完全由 type 决定。
//    所以新增消息类型时，必须同时核对 control_msg.c 的 sc_control_msg_serialize()
//    和服务端的对应 *Reader.java，只改一边一定出问题。
inline constexpr quint8 kControlMsgTypeSetDisplayPower = 10;

/// SetDisplayPower 的**完整线格式**（2 字节）。
///
/// 抽成纯函数只为一件事：让这个编号能被脱机断言钉住。它错了不会崩、不会报错 ——
/// 服务端 ControlMessageReader 会抛 ControlProtocolException，或者干脆按别的类型
/// 解析掉，表现成"点了没反应"，比崩溃难查得多。断言见 tests/scrcpy_parser。
inline QByteArray setDisplayPowerMessage(bool on)
{
    QByteArray msg(2, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetDisplayPower);
    msg[1] = char(on ? 1 : 0);
    return msg;
}

// ---------------------------------------------------------------------------
//  在服务端正在投的显示上启动应用（START_APP）
// ---------------------------------------------------------------------------

/// START_APP —— 让服务端在**它正在投的那个显示**上启动一个应用。
///
/// 这是 scrcpy `--start-app=` 的落地方式。注意它是**控制消息、不是启动参数**：
/// server.c 只转发 new_display，start_app 由客户端连上之后才发这条
/// （app/src/cli.c:3437）。所以"在虚拟屏里开应用"必须两步配合 ——
/// 先用 `new_display=` 起 server（见 ServerParams::newDisplay），再发这条消息。
///
/// 线格式（control_msg.c:182）：buf[0] = type，buf[1] = 长度，其后是 UTF-8 包名。
/// 用的是 **tiny string**（长度只有 1 字节，上限 255），不是 32 位长度 —— 别写成
/// injectText 那种 4 字节长度。
///
/// ## 包名的三种前缀（Controller.java:774-805）
///
///   `+com.foo` —— 启动**前**先 force-stop（`forceStopBeforeStart`）
///   `?名字`    —— 按**人类可读的应用名**查（要现列一遍已装应用，慢）
///   `com.foo`  —— 默认：按包名找到应用后直接起
///
/// “强行终止”**不**走这条：scrcpy 没有"只强杀不启动"的控制消息，那个 `+` 是附带
/// 在启动上的。要单独强杀得用 adb 的 `am force-stop`。
///
/// ## ⚠️ 没有虚拟屏（或 display_id）时这条一定失败
///
/// 服务端要决定"在哪个显示上起"，见 Controller.getStartAppDisplayId()：
/// 只有在 `display_id=` 显式指定、或者本会话是 `new_display=` 起的虚拟屏时才拿得到
/// 显示 id，否则直接 `Ln.e("No known display id to start app")` 什么都不做。
///
/// 这条约束正是“启动 / 在主屏幕启动”必须分成两条路的原因：
///   · 启动（虚拟屏）      → new_display= + 这条消息
///   · 在主屏幕启动        → adb `am start -n`（主屏根本没有 display id 可给）
inline constexpr quint8 kControlMsgTypeStartApp = 16;

/// StartApp 的完整线格式。
///
/// 与 setDisplayPowerMessage 同样抽成纯函数：编号错了不会崩，服务端
/// ControlMessageReader 会抛 ControlProtocolException 或者干脆按别的类型解析掉，
/// 表现成"点了没反应"。断言见 tests/scrcpy_parser。
inline QByteArray startAppMessage(const QString& package)
{
    const QByteArray utf8 = package.toUtf8();
    QByteArray msg;
    msg.reserve(2 + utf8.size());
    msg.append(char(kControlMsgTypeStartApp));
    msg.append(char(quint8(utf8.size() & 0xFF)));
    msg.append(utf8);
    return msg;
}

// ---------------------------------------------------------------------------
//  剪贴板双向同步（GET_CLIPBOARD / SET_CLIPBOARD）
// ---------------------------------------------------------------------------

inline constexpr quint8 kControlMsgTypeGetClipboard = 8;
inline constexpr quint8 kControlMsgTypeSetClipboard = 9;
inline constexpr quint64 kSequenceInvalid = 0xFFFFFFFFFFFFFFFFULL;

inline QByteArray setClipboardMessage(const QString& text, bool paste = false)
{
    QByteArray utf8 = text.toUtf8();
    constexpr int kMaxTextLength = (1 << 18) - 14;
    if (utf8.size() > kMaxTextLength)
    {
        QString truncated = text;
        while (!truncated.isEmpty() && truncated.toUtf8().size() > kMaxTextLength)
        {
            truncated.chop(1);
        }
        utf8 = truncated.toUtf8();
    }

    QByteArray msg(14 + utf8.size(), Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetClipboard);
    for (int i = 0; i < 8; ++i)
    {
        msg[1 + i] = char((kSequenceInvalid >> (56 - i * 8)) & 0xff);
    }
    msg[9] = char(paste ? 1 : 0);
    const quint32 len = quint32(utf8.size());
    msg[10] = char((len >> 24) & 0xff);
    msg[11] = char((len >> 16) & 0xff);
    msg[12] = char((len >> 8) & 0xff);
    msg[13] = char(len & 0xff);
    if (!utf8.isEmpty())
    {
        std::memcpy(msg.data() + 14, utf8.constData(), size_t(utf8.size()));
    }
    return msg;
}

// ---------------------------------------------------------------------------
//  调整虚拟屏尺寸（TYPE_RESIZE_DISPLAY）
// ---------------------------------------------------------------------------

inline constexpr quint8 kControlMsgTypeResizeDisplay = 21;

inline QByteArray resizeDisplayMessage(quint16 width, quint16 height)
{
    QByteArray msg(5, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeResizeDisplay);
    msg[1] = char((width >> 8) & 0xff);
    msg[2] = char(width & 0xff);
    msg[3] = char((height >> 8) & 0xff);
    msg[4] = char(height & 0xff);
    return msg;
}

// ---------------------------------------------------------------------------
//  虚拟屏目标生命周期监听（TYPE_SET_LIFECYCLE_TARGET）
// ---------------------------------------------------------------------------

/// 主机把目标包名交给设备端监听器。设备端在任务栈变化或虚拟屏移除时，
/// 向主机主动推送 DeviceMessage.TYPE_VIRTUAL_DISPLAY_ENDED。
inline constexpr quint8 kControlMsgTypeSetLifecycleTarget = 23;

inline QByteArray setLifecycleTargetMessage(const QString& package)
{
    const QByteArray raw = package.toUtf8();
    QByteArray msg(5 + raw.size(), Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetLifecycleTarget);
    const quint32 length = quint32(qMin(raw.size(), 262139));
    msg[1] = char((length >> 24) & 0xff);
    msg[2] = char((length >> 16) & 0xff);
    msg[3] = char((length >> 8) & 0xff);
    msg[4] = char(length & 0xff);
    if (length)
    {
        memcpy(msg.data() + 5, raw.constData(), length);
    }
    return msg;
}

// ---------------------------------------------------------------------------
//  Activity 事件调试开关（TYPE_SET_ACTIVITY_EVENT_DEBUG）
// ---------------------------------------------------------------------------
inline constexpr quint8 kControlMsgTypeSetActivityEventDebug = 24;

inline QByteArray setActivityEventDebugMessage(bool enabled)
{
    QByteArray msg(2, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetActivityEventDebug);
    msg[1] = char(enabled ? 1 : 0);
    return msg;
}

// ---------------------------------------------------------------------------
//  Activity 生命周期即时快照（TYPE_REPORT_ACTIVITY_STATE）
// ---------------------------------------------------------------------------
inline constexpr quint8 kControlMsgTypeReportActivityState = 25;

inline QByteArray reportActivityStateMessage()
{
    return QByteArray(1, char(kControlMsgTypeReportActivityState));
}

// ---------------------------------------------------------------------------
//  UHID 硬件键盘（阻止软键盘弹出）
// ---------------------------------------------------------------------------

inline constexpr quint8 kControlMsgTypeUhidCreate = 12;
inline constexpr quint8 kControlMsgTypeUhidInput = 13;
inline constexpr quint8 kControlMsgTypeUhidDestroy = 14;
inline constexpr quint16 kHidKeyboardId = 1;
inline constexpr quint16 kHidTouchscreenId = 0x0100;

inline const QByteArray& hidKeyboardReportDescriptor()
{
    static const QByteArray descriptor = [] {
        static const quint8 bytes[] = {
            0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,
            0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,
            0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
            0x95, 0x08, 0x81, 0x02,
            0x75, 0x08, 0x95, 0x01, 0x81, 0x01,
            0x05, 0x08, 0x19, 0x01, 0x29, 0x05,
            0x75, 0x01, 0x95, 0x05, 0x91, 0x02,
            0x75, 0x03, 0x95, 0x01, 0x91, 0x01,
            0x05, 0x07, 0x19, 0x00, 0x29, 0x65,
            0x15, 0x00, 0x25, 0x65, 0x75, 0x08,
            0x95, 0x06, 0x81, 0x00, 0xC0
        };
        QByteArray result;
        result.reserve(sizeof(bytes));
        for (quint8 byte : bytes)
        {
            result.append(char(byte));
        }
        return result;
    }();
    return descriptor;
}

inline QByteArray uhidCreateMessage(quint16 id, quint16 vendorId, quint16 productId,
                                    const QByteArray& name, const QByteArray& descriptor)
{
    const QByteArray shortName = name.left(127);
    QByteArray msg;
    msg.reserve(10 + shortName.size() + descriptor.size());
    msg.append(char(kControlMsgTypeUhidCreate));
    msg.append(char((id >> 8) & 0xff));
    msg.append(char(id & 0xff));
    msg.append(char((vendorId >> 8) & 0xff));
    msg.append(char(vendorId & 0xff));
    msg.append(char((productId >> 8) & 0xff));
    msg.append(char(productId & 0xff));
    msg.append(char(shortName.size()));
    msg.append(shortName);
    msg.append(char((descriptor.size() >> 8) & 0xff));
    msg.append(char(descriptor.size() & 0xff));
    msg.append(descriptor);
    return msg;
}

inline QByteArray uhidInputMessage(quint16 id, const QByteArray& report)
{
    QByteArray msg;
    msg.reserve(5 + report.size());
    msg.append(char(kControlMsgTypeUhidInput));
    msg.append(char((id >> 8) & 0xff));
    msg.append(char(id & 0xff));
    msg.append(char((report.size() >> 8) & 0xff));
    msg.append(char(report.size() & 0xff));
    msg.append(report);
    return msg;
}

inline QByteArray uhidDestroyMessage(quint16 id)
{
    QByteArray msg(3, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeUhidDestroy);
    msg[1] = char((id >> 8) & 0xff);
    msg[2] = char(id & 0xff);
    return msg;
}

/// 10 点触摸屏（Win8 并行/混合模式）：报告开头是 Contact Count(8 bit)，
/// 随后固定 10 个 Finger 逻辑集合，每个触点依次为 Tip Switch(1 bit + 7 bit 填充)、
/// Contact Identifier(8 bit)、X/Y(16 bit 小端)。触点 ID 固定为槽位 0..9。
inline const QByteArray& hidTouchscreenReportDescriptor()
{
    static const QByteArray descriptor = [] {
        QByteArray d;
        const auto put = [&d](std::initializer_list<quint8> bytes) {
            for (quint8 byte : bytes)
            {
                d.append(char(byte));
            }
        };
        put({0x05, 0x0D, 0x09, 0x04, 0xA1, 0x01}); // Digitizers / Touch Screen / Application
        put({
            0x05, 0x0D, 0x09, 0x54, 0x15, 0x00, 0x25, 0x0A, // Contact Count, 0..10
            0x75, 0x08, 0x95, 0x01, 0x81, 0x02
        });
        for (int i = 0; i < 10; ++i)
        {
            put({
                0x05, 0x0D, 0x09, 0x22, 0xA1, 0x02, // Digitizers / Finger / Logical
                0x09, 0x42, 0x15, 0x00, 0x25, 0x01, // Tip Switch, 0..1
                0x75, 0x01, 0x95, 0x01, 0x81, 0x02, // 1 bit Input
                0x95, 0x07, 0x81, 0x03,             // 7 bits padding
                0x75, 0x08, 0x09, 0x51,             // Contact Identifier, 8 bit
                0x15, 0x00, 0x25, 0x09, 0x95, 0x01, 0x81, 0x02,
                0x05, 0x01, 0x15, 0x00, 0x26, 0xFF, 0x7F, // Generic Desktop, 0..32767
                0x75, 0x10, 0x95, 0x01,             // 16 bit
                0x09, 0x30, 0x81, 0x02,             // X
                0x09, 0x31, 0x81, 0x02,             // Y
                0xC0
            });
        }
        put({0xC0});
        return d;
    }();
    return descriptor;
}

inline QByteArray uhidCreateTouchscreenMessage()
{
    return uhidCreateMessage(kHidTouchscreenId, 0, 0,
                             QByteArrayLiteral("RSA Virtual Touchscreen"),
                             hidTouchscreenReportDescriptor());
}

inline QByteArray uhidTouchscreenInputMessage(const QByteArray& report)
{
    return uhidInputMessage(kHidTouchscreenId, report);
}

inline QByteArray uhidDestroyTouchscreenMessage()
{
    return uhidDestroyMessage(kHidTouchscreenId);
}

inline QByteArray uhidCreateKeyboardMessage()
{
    const QByteArray& descriptor = hidKeyboardReportDescriptor();
    QByteArray msg;
    msg.reserve(9 + 1 + 2 + descriptor.size());
    msg.append(char(kControlMsgTypeUhidCreate));
    msg.append(char((kHidKeyboardId >> 8) & 0xff));
    msg.append(char(kHidKeyboardId & 0xff));
    msg.append(char(0)); // vendor id
    msg.append(char(0));
    msg.append(char(0)); // product id
    msg.append(char(0));
    msg.append(char(0)); // tiny name length
    msg.append(char((descriptor.size() >> 8) & 0xff));
    msg.append(char(descriptor.size() & 0xff));
    msg.append(descriptor);
    return msg;
}

inline QByteArray uhidKeyboardInputMessage(const QByteArray& report)
{
    QByteArray msg;
    msg.reserve(5 + report.size());
    msg.append(char(kControlMsgTypeUhidInput));
    msg.append(char((kHidKeyboardId >> 8) & 0xff));
    msg.append(char(kHidKeyboardId & 0xff));
    msg.append(char((report.size() >> 8) & 0xff));
    msg.append(char(report.size() & 0xff));
    msg.append(report);
    return msg;
}

inline QByteArray uhidDestroyKeyboardMessage()
{
    QByteArray msg(3, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeUhidDestroy);
    msg[1] = char((kHidKeyboardId >> 8) & 0xff);
    msg[2] = char(kHidKeyboardId & 0xff);
    return msg;
}

// ---------------------------------------------------------------------------
//  原样注入鼠标 / 滚轮 / 文本 / 键盘
// ---------------------------------------------------------------------------

inline constexpr quint8 kControlMsgTypeInjectText = 1;
inline constexpr quint8 kControlMsgTypeInjectTouchEvent = 2;
inline constexpr quint8 kControlMsgTypeInjectScrollEvent = 3;

inline constexpr quint8 kMotionActionDown = 0;
inline constexpr quint8 kMotionActionUp = 1;
inline constexpr quint8 kMotionActionMove = 2;
inline constexpr quint8 kMotionActionHoverMove = 7;

inline constexpr quint64 kPointerIdMouse = quint64(-1);
inline constexpr quint8 kControlMsgTypeInjectPen = 32;
inline constexpr quint8 kToolStylus = 2;
inline constexpr quint8 kToolEraser = 4;
inline constexpr quint8 kMotionActionHoverEnter = 9;
inline constexpr quint8 kMotionActionHoverExit = 10;

inline constexpr qint32 kMotionButtonPrimary = 1;
inline constexpr qint32 kMotionButtonSecondary = 2;
inline constexpr qint32 kMotionButtonTertiary = 4;
inline constexpr qint32 kMotionButtonBack = 8;
inline constexpr qint32 kMotionButtonForward = 16;

inline QByteArray injectTextMessage(const QString& text)
{
    const QByteArray utf8 = text.toUtf8();
    QByteArray msg(5 + utf8.size(), Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeInjectText);
    const quint32 len = quint32(utf8.size());
    msg[1] = char((len >> 24) & 0xff);
    msg[2] = char((len >> 16) & 0xff);
    msg[3] = char((len >> 8) & 0xff);
    msg[4] = char(len & 0xff);
    std::memcpy(msg.data() + 5, utf8.constData(), size_t(utf8.size()));
    return msg;
}

inline QByteArray injectTouchMessage(quint8 action, quint64 pointerId,
                                     quint32 x, quint32 y,
                                     quint16 screenWidth, quint16 screenHeight,
                                     quint16 pressure, qint32 actionButton, qint32 buttons)
{
    QByteArray msg(32, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeInjectTouchEvent);
    msg[1] = char(action);
    for (int i = 0; i < 8; ++i)
    {
        msg[2 + i] = char((pointerId >> (56 - i * 8)) & 0xff);
    }
    const auto put32 = [&msg](int offset, quint32 value) {
        msg[offset] = char((value >> 24) & 0xff);
        msg[offset + 1] = char((value >> 16) & 0xff);
        msg[offset + 2] = char((value >> 8) & 0xff);
        msg[offset + 3] = char(value & 0xff);
    };
    put32(10, x);
    put32(14, y);
    msg[18] = char((screenWidth >> 8) & 0xff);
    msg[19] = char(screenWidth & 0xff);
    msg[20] = char((screenHeight >> 8) & 0xff);
    msg[21] = char(screenHeight & 0xff);
    msg[22] = char((pressure >> 8) & 0xff);
    msg[23] = char(pressure & 0xff);
    put32(24, quint32(actionButton));
    put32(28, quint32(buttons));
    return msg;
}

// RSA extension. Existing touch packets remain unchanged.
inline QByteArray injectPenMessage(quint8 action, quint8 tool, quint32 x, quint32 y,
                                  quint16 width, quint16 height, quint16 pressure,
                                  qint16 xTilt, qint16 yTilt, qint32 buttons)
{
    QByteArray msg = injectTouchMessage(action, 0, x, y, width, height, pressure, 0, buttons);
    msg[0] = char(kControlMsgTypeInjectPen);
    msg.append(char(tool));
    for (qint16 tilt : {xTilt, yTilt}) {
        msg.append(char(quint16(tilt) >> 8));
        msg.append(char(quint16(tilt) & 0xff));
    }
    return msg;
}

inline QByteArray injectScrollMessage(quint32 x, quint32 y,
                                      quint16 screenWidth, quint16 screenHeight,
                                      float hScroll, float vScroll,
                                      qint32 buttons)
{
    QByteArray msg(21, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeInjectScrollEvent);
    const auto put32 = [&msg](int offset, quint32 value) {
        msg[offset] = char((value >> 24) & 0xff);
        msg[offset + 1] = char((value >> 16) & 0xff);
        msg[offset + 2] = char((value >> 8) & 0xff);
        msg[offset + 3] = char(value & 0xff);
    };
    put32(1, x);
    put32(5, y);
    msg[9] = char((screenWidth >> 8) & 0xff);
    msg[10] = char(screenWidth & 0xff);
    msg[11] = char((screenHeight >> 8) & 0xff);
    msg[12] = char(screenHeight & 0xff);
    hScroll = qBound(-16.f, hScroll, 16.f) / 16.f;
    vScroll = qBound(-16.f, vScroll, 16.f) / 16.f;
    const quint16 hFixed = quint16(qRound(hScroll * 32767.f));
    const quint16 vFixed = quint16(qRound(vScroll * 32767.f));
    msg[13] = char((hFixed >> 8) & 0xff);
    msg[14] = char(hFixed & 0xff);
    msg[15] = char((vFixed >> 8) & 0xff);
    msg[16] = char(vFixed & 0xff);
    put32(17, quint32(buttons));
    return msg;
}

// ---------------------------------------------------------------------------
//  按键注入（INJECT_KEYCODE）
// ---------------------------------------------------------------------------
//
// 界面上的分工（两个按钮一套开关，都由实测定下来 —— 探针见 build/_keyprobe.ps1、
// build/_recoverprobe.ps1，设备 HUAWEI SEA-AL00 / Android 10）：
//
//   “亮屏”/“熄屏” → 注入 KEYCODE_WAKEUP / KEYCODE_SLEEP。
//       它们控制的是**逻辑电源态**，也就是投屏画面的亮灭；开关关着时物理屏跟着一起亮灭。
//       为什么不用 KEYCODE_POWER(26)：那是**切换**，而这是两个确定方向，用确定性键才对得上。
//
//   “保持物理屏幕熄灭”开关 → 发 SET_DISPLAY_POWER(false/true)。
//       它控制的是**物理面板**，走的完全是另一条路：服务端 `Device.setDisplayPower()`
//       用 SurfaceControl 的 `setDisplayPowerMode(displayId, POWER_MODE_OFF/NORMAL)`
//       （服务端日志里 "Display: using SurfaceControl API" 那行就是它），**不经过
//       PowerManager**，所以它关得掉面板、也保得住采集 —— "屏黑但投屏还在"正是靠这个。
//
// 两者叠起来才是用户要的效果，而且**不需要我们额外造**：
//
//   发了 SET_DISPLAY_POWER(false) 之后，服务端会把内部的 `keepDisplayPowerOff` 置为
//   true（Controller.java:863）。此后**每一次**注入的 POWER / WAKEUP 键抬起，它都会在
//   200ms 后强制关一次面板（Controller.java:444-446 → scheduleDisplayPowerOff，
//   服务端日志里的 "Forcing display off"）。
//
//   于是：开关开着时按“亮屏”→ 设备真的醒过来（投屏有画面），但面板 200ms 后又被压回去，
//   只闪一下 —— 这正是"物理屏保持熄灭、投屏照常"的实现，也是实测里那个现象的来源。
//   开关关掉时先发 SET_DISPLAY_POWER(true) 把标志清掉（同一行），面板就会跟着逻辑态
//   一起亮灭。
//
// 线格式（app/src/control_msg.c:107-112，返回 14）：
//   buf[0]    = type
//   buf[1]    = action
//   buf[2..5] = keycode   （大端 32 位）
//   buf[6..9] = repeat    （大端 32 位）
//   buf[10..13] = metastate（大端 32 位）
// 服务端对应 ControlMessageReader.java:72-78。

/// INJECT_KEYCODE 的枚举下标 —— control_msg.h:30，排在第一个，所以是 0。
inline constexpr quint8 kControlMsgTypeInjectKeycode = 0;

/// Android KeyEvent 的 action。与服务端 ControlMessageReader 读到的值直接对应。
inline constexpr quint8 kActionDown = 0;
inline constexpr quint8 kActionUp = 1;

/// Android 的**确定性**电源键（android/view/KeyEvent.java 的常量）。
///
/// 这里刻意**不用** KEYCODE_POWER(26)：POWER 是**切换**，而界面上“亮屏”“熄屏”
/// 是两个确定的方向，用确定性键才对得上，也不需要客户端去猜当前屏态。
///   KEYCODE_SLEEP  = 223 → 设备睡下去：屏黑、编码器停帧（投屏随之变黑）
///   KEYCODE_WAKEUP = 224 → 设备醒过来：屏亮、投屏恢复
inline constexpr qint32 kKeycodeSleep = 223;
inline constexpr qint32 kKeycodeWakeup = 224;
inline constexpr qint32 kKeycodeBack = 4;

/// INJECT_KEYCODE 的**完整线格式**（14 字节）。
///
/// 大端是必须的：服务端 `dis.readInt()` 是 big-endian，而 scrcpy 客户端也用
/// `sc_write32be`。小端会让 keycode 变成 0x1A000000（约 4.3 亿），按下去毫无反应。
inline QByteArray injectKeycodeMessage(quint8 action, qint32 keycode, qint32 repeat = 0,
                                       qint32 metaState = 0)
{
    QByteArray msg(14, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeInjectKeycode);
    msg[1] = char(action);

    const auto put32be = [&msg](int offset, qint32 value) {
        const quint32 v = quint32(value);
        msg[offset] = char((v >> 24) & 0xFF);
        msg[offset + 1] = char((v >> 16) & 0xFF);
        msg[offset + 2] = char((v >> 8) & 0xFF);
        msg[offset + 3] = char(v & 0xFF);
    };
    put32be(2, keycode);
    put32be(6, repeat);
    put32be(10, metaState);
    return msg;
}

// ---------------------------------------------------------------------------
//  重置视频（RESET_VIDEO）
// ---------------------------------------------------------------------------
//
// 为什么需要它：**中途挂到一条已经在跑的连接上时，编码参数（SPS/PPS）早就过去了。**
//
// H26xConfigMerger 的语义是"config 包暂存起来，前置到下一条媒体包上，**此后再不带**"。
// 所以第二次挂上来时，裸媒体包直接喂 FFmpeg 就会报
// "Invalid data found when processing input" —— 实测就是这样：
//
//     窗口已关闭，结束投屏
//     启动桌面投屏：复用已连接会话 …
//     解码器已就绪：FFmpeg / 500x1088
//     投屏失败：送包给解码器失败：Invalid data found when processing input
//
// 发这条消息让服务端**重置编码器**，它会重新吐一份 config + 关键帧，
// 中途挂上来的人才有完整的解码起点。
// 服务端处理见 Controller.java:337-338 → resetVideo()，**不受 supportsInputEvents
// 门禁**（这点和 SET_DISPLAY_POWER 不同，那条是受的）。
//
// 线格式：空载荷类型，**只有 1 个字节**（control_msg.c:197-206 与其它 createEmpty 类型共用）。

/// RESET_VIDEO 的枚举下标 —— control_msg.h 里第 18 个，即 17。
inline constexpr quint8 kControlMsgTypeResetVideo = 17;

inline QByteArray rotateDeviceMessage() { return QByteArray(1, char(11)); }

/// RESET_VIDEO 的完整线格式（1 字节，没有载荷）。
inline QByteArray resetVideoMessage()
{
    return QByteArray(1, char(kControlMsgTypeResetVideo));
}

// ---------------------------------------------------------------------------
//  PC 输入法桥（GET_FOCUS_INFO / SET_TEXT）
// ---------------------------------------------------------------------------
//
// 设备端（ImeBridge）用 UiAutomation 读焦点输入框并写文本；这里只负责发请求、
// 解析回包。回包类型见 DeviceMessageWriter：
//   TYPE_FOCUS_INFO     = 4: [4][displayId 4][focused 1][editable 1][l,t,r,b 4x4][len 4][utf8]
//   TYPE_SET_TEXT_RESULT= 5: [5][success 1][len 4][utf8]
//
// 请求：
//   GET_FOCUS_INFO = 26: 1 字节，无载荷
//   SET_TEXT       = 27: [27][len 4][utf8]（长度与 INJECT_TEXT 一样用 4 字节大端）

inline constexpr quint8 kControlMsgTypeGetFocusInfo = 26;
inline constexpr quint8 kControlMsgTypeSetText = 27;

/// 音频采集开关（服务端默认关闭；有镜像窗口才开）。
/// 关闭 = 设备端释放 REMOTE_SUBMIX，设备声音回到本地外放。
inline constexpr quint8 kControlMsgTypeAudioEnable = 28;
inline constexpr quint8 kControlMsgTypeAudioDisable = 29;
/// 定向采集：只抓指定包的音频（空串 = 所有应用，桌面窗口用）。
inline constexpr quint8 kControlMsgTypeAudioTarget = 30;
/// 运行时切换调试日志（bit0 = D_IME，bit1 = D_AUDIO）。
inline constexpr quint8 kControlMsgTypeSetDebug = 31;

inline QByteArray audioEnableMessage()
{
    return QByteArray(1, char(kControlMsgTypeAudioEnable));
}

inline QByteArray audioDisableMessage()
{
    return QByteArray(1, char(kControlMsgTypeAudioDisable));
}

inline QByteArray audioTargetMessage(const QString& package)
{
    const QByteArray utf8 = package.toUtf8();
    const quint32 len = quint32(utf8.size());
    QByteArray msg(5 + utf8.size(), Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeAudioTarget);
    msg[1] = char((len >> 24) & 0xff);
    msg[2] = char((len >> 16) & 0xff);
    msg[3] = char((len >> 8) & 0xff);
    msg[4] = char(len & 0xff);
    if (!utf8.isEmpty())
    {
        std::memcpy(msg.data() + 5, utf8.constData(), size_t(utf8.size()));
    }
    return msg;
}

/// SET_DEBUG：一个字节的标志位（bit0 = D_IME，bit1 = D_AUDIO）。
inline QByteArray setDebugMessage(quint8 flags)
{
    QByteArray msg(2, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetDebug);
    msg[1] = char(flags);
    return msg;
}

/// GET_FOCUS_INFO：目标 display id（4 字节大端）。服务端只认这块屏，找不到就返回空焦点。
inline QByteArray getFocusInfoMessage(int displayId)
{
    QByteArray msg(5, Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeGetFocusInfo);
    msg[1] = char((displayId >> 24) & 0xff);
    msg[2] = char((displayId >> 16) & 0xff);
    msg[3] = char((displayId >> 8) & 0xff);
    msg[4] = char(displayId & 0xff);
    return msg;
}

/// SET_TEXT：[27][displayId 4][len 4][utf8]
inline QByteArray setTextMessage(int displayId, const QString& text)
{
    const QByteArray utf8 = text.toUtf8();
    const quint32 len = quint32(utf8.size());
    QByteArray msg(9 + utf8.size(), Qt::Uninitialized);
    msg[0] = char(kControlMsgTypeSetText);
    msg[1] = char((displayId >> 24) & 0xff);
    msg[2] = char((displayId >> 16) & 0xff);
    msg[3] = char((displayId >> 8) & 0xff);
    msg[4] = char(displayId & 0xff);
    msg[5] = char((len >> 24) & 0xff);
    msg[6] = char((len >> 16) & 0xff);
    msg[7] = char((len >> 8) & 0xff);
    msg[8] = char(len & 0xff);
    if (!utf8.isEmpty())
    {
        std::memcpy(msg.data() + 9, utf8.constData(), size_t(utf8.size()));
    }
    return msg;
}

} // namespace ScrcpyProtocol

#endif // SCRCPYPROTOCOL_H
