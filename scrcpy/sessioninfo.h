// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#ifndef SCRCPYSESSIONINFO_H
#define SCRCPYSESSIONINFO_H

#include <QSize>
#include <QString>
#include <QtGlobal>

/**
 * 会话级**状态值类型**的集中地。
 *
 * 这些结构会被连接层、解码层、渲染层共同携带，所以刻意做成纯值类型
 * （可拷贝、无 QObject、无副作用、不依赖任何一层）。目的是让"同一份状态"
 * 只有一个权威形状：各层各自存一份字段、再靠信号来回同步，是这类代码最容易
 * 长歪的地方。
 *
 * 放这里而不是塞进 scrcpyprotocol.h：那是**协议常量**（线格式布局），
 * 这里是**运行时状态**。两者的变更理由完全不同，混在一起会让"改协议"和
 * "加个字段"看起来像同一件事。
 */
namespace Scrcpy {

/// 设备端 server 的启动参数 —— 即拼进命令行的那部分 `key=value`。
///
/// 字段名一律对应 Options.java 里的同名 key，改字段必须同步改
/// stepLaunch() 里的拼装：
///   scrcpy v4.1 server/src/main/java/com/genymobile/scrcpy/Options.java
/// （本机对照副本：local/docs/reference/scrcpy/，不入库）
///
/// ⚠️ 取值受服务端的白名单约束（server.c:196-201 拒绝空格、引号、`$` 等字符）。
/// 这里全是数字，天然安全 —— 但将来加字符串字段（如 codec 名）时要注意。
struct ServerParams
{
    /// 视频码率上限的 **scrcpy 默认值**，bit/s。
    /// 与它不同时才需要在命令行显式传 `video_bit_rate=` —— 一来保持命令行干净，
    /// 二来便于和原版 scrcpy 的命令行逐字对照排查。
    static constexpr int kDefaultVideoBitRate = 8'000'000;

    /// 视频码率上限，bit/s —— `video_bit_rate=`。
    int videoBitRate = kDefaultVideoBitRate;

    /// 捕获画面最长边的上限。0 表示不限制，保持设备原生桌面分辨率。
    int maxSize = 0;

    /// ScreenCapture 最大帧率。0 表示不限制；可设置为 30/60 验证周期性停顿。
    double maxFps = 0.0;

    /// 服务端启动时是否把设备屏幕点亮 —— `power_on=`，scrcpy 默认 true。
    ///
    /// 置 false 服务于“保持物理屏幕熄灭”，理由在服务端代码里写得很直白
    /// （Controller.java:231-241）：默认行为是启动时注入一次 POWER 把屏点亮，
    /// 然后再 sleep(500ms)，专等客户端随后发来的熄屏消息 —— 若不 sleep，那条
    /// 消息会被"正在开机"这个过程抵消掉。
    ///
    /// 我们不复用那套"先亮再灭"：直接从源头不点亮（省掉 500ms 与一次闪屏），
    /// 再由 MirrorSession 在起流后补一条 SetDisplayPower(false)。
    bool powerOn = true;

    /// 新建一个**虚拟显示**并在它上面开应用 —— `new_display=`，形如 "1080x2340"。
    ///
    /// 对应 scrcpy 的 `--new-display[=WxH]`：服务端用 DisplayManager 建一个虚拟屏，
    /// 然后投**它**而不是主屏。空串表示投主屏（默认行为）。
    ///
    /// 取值格式（Options.parseNewDisplay，Options.java:642-672）：
    ///
    ///     "WxH"          只给尺寸，密度按系统默认
    ///     "WxH/dpi"      尺寸 + 密度
    ///     "/dpi"         只给密度
    ///
    /// 应用虚拟屏启动前按窗口客户区尺寸调整，密度按桌面 devicePixelRatio×160
    /// 显式传入（例如 1.75×=280dpi）。
    ///
    /// 同族的还有两个键，暂时都不传（用服务端默认）：
    ///   `vd_destroy_content=`    断开时是否销毁虚拟屏里的应用内容（默认 true，正合我们意）
    ///   `vd_system_decorations=` 虚拟屏上是否画系统栏/壁纸（默认 false = 干净的画面）
    ///
    /// ⚠️ 这是**服务端启动参数**：想让某个应用跑在虚拟屏上，必须为它单独起一个 server，
    /// 已经在跑的会话改不了。所以每个虚拟屏窗口 = 一路自己的 server，
    /// 不能用 MirrorSession::attach() 去借那条常驻连接。
    QString newDisplay;

    /// 虚拟显示跟随桌面窗口大小（scrcpy --flex-display）。
    /// 启用后窗口 resize 会通过 RESIZE_DISPLAY 控制消息同步 Android 屏幕。
    bool flexDisplay = false;

    /// 新任务启动窗口模式 —— `launch_windowing_mode=`，0 表示不指定。
    /// 命中设备小窗适配目标时传 5（WINDOWING_MODE_FREEFORM），让 START_APP 和
    /// LaunchIntent 都以自由小窗方式启动，而不是启动后再迁移窗口模式。
    int launchWindowingMode = 0;

    /// 是否在这条 server 上启用 PC 输入法桥（`ime_bridge=`）。
    ///
    /// 设备上同一时刻只能注册一个 UiAutomation，所以只有常驻的桌面连接置 true；
    /// 应用虚拟屏那几路保持 false（它们仍然可以被常驻连接查询到 ——
    /// UiAutomation 是设备级、能看见所有 display）。
    bool imeBridge = false;

    /// 音频源（`audio_source=`）：空 = 服务端默认（output / REMOTE_SUBMIX 直采，全局）。
    ///
    /// "playback" 走 AudioPlaybackCapture（API 33+），**支持按 UID 定向采集** ——
    /// 应用窗口只抓该应用的音频，不会把主屏别的应用声音一起带过来。
    QString audioSource;
    bool audioDup = true;

    /// 是否转发设备声音 —— `audio=`，scrcpy 服务端默认 true。
    //
    /// 我们只在**桌面投屏**那条常驻连接上开：应用虚拟屏那几路各自一个 server，
    /// 全开会同时响起好几路设备音频。Android 10 及以下开不了（服务端会回
    /// codec id 0），那条路走 sndcpy（见 SndcpySession）。
    bool audio = false;

    /// 虚拟屏的输入法策略 —— `display_ime_policy=`，取值 "local" / "fallback" / "hide"。
    ///
    /// 空 = 不传（用系统默认）。应用虚拟屏必须传 `local`，否则系统会把 IME 放到
    /// 主屏（fallback），应用窗口里点输入框看不到键盘。服务端只在 displayId>0 时
    /// 生效，并在 CleanUp 里还原旧策略。
    QString displayImePolicy;
};

/// 一路视频流的会话信息。
///
/// 生命周期：首个 session 包之前，只有 deviceName / codecId 有值、videoSize 为空；
/// 之后每次旋转或 resize 都会带来新的 videoSize。
struct SessionInfo
{
    bool preferHardware = false;
    /// 64 字节设备名（UTF-8、NUL 补齐）。设备未上报时为空。
    QString deviceName;

    /// codec id —— "h264" 之类的 4 字节大端值，见 ScrcpyProtocol::kCodecH264。
    quint32 codecId = 0;

    /// 视频尺寸。首个 session 包给出，之后随旋转 / resize 变化。
    /// 空表示还没收到过 session 包。
    QSize videoSize;

    /// 本次尺寸变更是否由**客户端** resize 触发（session header 的 R 位，
    /// demuxer.c:137 的 `header[3] & 1`）。
    /// 用途：区分"设备自己转了屏"和"我们请求了 resize"，日志与缩放策略都要用。
    bool clientResized = false;

    /// 是否已具备起解码器的最低条件（有 codec、有尺寸）。
    bool isReady() const { return codecId != 0 && !videoSize.isEmpty(); }
};

} // namespace Scrcpy

#endif // SCRCPYSESSIONINFO_H
