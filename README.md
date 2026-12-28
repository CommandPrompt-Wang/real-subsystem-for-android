# Real Subsystem for Android™

Click or scroll down for more languages:

[English version](#eng)

<div style="display: flex; align-items: center; gap: 8px;">
  <img src="misc/icon.svg" alt="Logo" width="64" height="64" />
  <p style="margin: 0;">
    Windows 平台上的 Android 设备管理与互联工具，基于 Qt 6 与 Fluent 风格控件库（ElaWidgetTools）构建，提供屏幕镜像、应用多窗口、声音转发，以及手机与电脑之间的双向存储访问。
  </p>
</div>

<br clear="left" />

---

## 功能概览

### 屏幕镜像与应用多窗口

- **桌面镜像**：基于 scrcpy 传输协议，使用 FFmpeg 解码 H.264 / H.265。默认优先 D3D11VA 硬件解码并使用 OpenGL 渲染，硬解不可用时使用软件解码。“CPU 解码与渲染”开关统一切换到软件解码和 CPU 绘制，下次打开投屏窗口生效。日志显示实际解码后端。
- **应用独立窗口**：可将指定 Android 应用单独投射为独立的 Windows 窗口，与整机镜像同时运行，互不影响，每个窗口可独立缩放和全屏。窗口显示应用名称和图标；图标未加载时使用默认图标。Windows 任务栏按应用包名分组。
- **响应应用新建窗口**：应用自己新开窗口时（例如 Android 文件、微信中打开小程序、Edge 新建窗口），桌面上补一路对应的镜像窗口。通过设备任务栈识别新窗口，默认开启，可在“设置 → 兼容性 → 尝试响应窗口创建功能”关闭；关闭后新窗口仍在原窗口中显示。
- **窗口状态记忆**：按设备和应用分别记录窗口尺寸与位置，于下次打开时恢复。

<div class="media-card">
  <img
    src="assets/img/screen-and-app-windows.png"
    alt="多个窗口可同时运行"
  />
  <p class="desc">
    多个窗口可同时运行
  </p>
</div>


### 声音转发

- **按系统版本自动选择链路**：
  - Android 11 及以上：使用 scrcpy 原生音频通道，48000 Hz 立体声 16 位 PCM。
  - Android 10：使用 sndcpy 链路，由程序自动完成安装与授权引导。
- **音频路由**：在“设置 → 投屏与设备 → 音频路由”中连接主屏幕、虚拟屏及 Android 当前耳机音源与“安卓设备”“本机”两个去向，支持一对多和多源混音。默认主屏留在 Android、虚拟屏送到本机，修改保存并立即生效。本机统一使用 Windows 系统默认音频输出，多来源混音去重；输出不可用时保留 Android 播放。
- **系统输出与耳机路由**：Android 系统使用耳机时，主屏声音按“耳机”行的连线播放；其余情况按“主屏幕”行播放。耳机行只连本机时，声音重定向到电脑；同时连接两个去向时双端播放。电脑上的耳机由 Windows 系统音频输出管理。
- **采集限制**：按应用 UID 分离依赖 Android 13 及以上的播放采集能力，同一 UID 的多个虚拟屏不能拆分音轨。受保护或禁止采集的应用可能无声；旧版原生链路和 sndcpy 不能提供完整的应用分离与双端播放能力，界面会说明限制。
- **独立音频线程**：音频混音、声卡写入和定时补充运行在独立工作线程，避免占用图形界面事件循环，开启声音时不再阻塞投屏帧派发。输出重建期间沿用稳定的可用性判据，不会因瞬时状态在本机与端机之间来回切换。

音频路由中提供“同步系统音量”（默认开启）：本机播放跟随 Android 媒体音量，优先使用系统分贝曲线，旧设备可按音量索引估算；关闭后按 100% 基准播放。播放器自身增益和 Windows 音量仍然有效，此开关不会改写 Android 实际音量。

### 键盘与鼠标输入

- **抑制手机软键盘**：在镜像窗口中操作时，通过 UHID 注册虚拟硬件键盘，尽量让 Android 不再弹出软键盘；窗口失去焦点时立即注销。部分输入法（例如部分 MIUI 搜狗版本）仍会强行弹出并争抢输入，此时可开启“使用更强的阻止策略”：设备有活动连接时临时禁用全部 Android 输入法，断开连接、关闭开关或退出程序时恢复原来的启用列表与默认输入法。
- **支持本地输入法**：可在镜像窗口内使用 Windows 输入法输入文本；关闭“传递本机输入法”后，在虚拟屏中只能输入英文。
- **指针输入映射**：在“设置 → 投屏与设备 → 指针输入映射”中，为鼠标、笔和触摸选择输出类型。每个输入最多连接一个输出，允许多个输入汇到同一输出；断开连线可禁用该输入。修改全局保存并立即生效，切换时释放旧输出，正在进行的手势需抬起后重新按下。多个输入共用鼠标或笔时，由先按下的输入持有指针；触摸输出保留独立触点，最多 10 指。黄色连线可悬停或轻点查看能力缺失说明。
- **触摸屏输入**：整机投屏和应用虚拟屏窗口可传递最多 10 个触点，支持多指操作并传递设备报告的压力。失焦、隐藏窗口或取消触摸时释放未抬起的触点。远程桌面软件须支持原生多点触摸转发。

触摸输入已通过本机十指接收、全部抬起归零及 Android 应用实际操作验证；Notein 场景中的合成鼠标重复转发问题已修复并复测。

- **原生触控笔**：接收 Qt 笔事件，通过配套服务端以 Android 笔或橡皮擦类型注入，传递位置、压力、倾斜、悬停和侧键。窗口失焦、隐藏或笔离开感应范围时释放状态。数据取决于笔设备和远程软件实际提供的能力；笔身旋转暂不传递。已通过本机事件回归、Android 16 控制通道及 Notein 实际操作验证。

本机真实笔输入与压感已由用户验证；笔点击导致菜单重复触发的问题已修复并复测。当前测试笔不支持倾斜和侧键，相关字段及橡皮擦只有自动化或通道验证，仍需相应硬件实测。

- **键鼠-触摸映射（实验性）**：按应用或桌面将键盘、鼠标和滚轮映射为点按、滑动、摇杆或鼠标视角，双击 F12 切换当前窗口映射，导入配置的 `toggle` 也支持组合键。窗口菜单的“手动暂停按键映射”或 `Pause` 键可临时暂停/取消暂停，不修改保存的启用状态；切换或重载配置时清除手动暂停。编辑器中“解除鼠标锁定”是独立的按键配置，默认不绑定，支持 LButton、RButton 等鼠标按键；可选择“按住”（按住期间释放光标，松开恢复）或“切换”（按一下释放，再按一下重新锁定）。顶部还可勾选“鼠标被捕获时禁用输入法”（私有 `rs4aDisableImeOnMouseLock`）：鼠标视角锁定期间关闭本机输入法，解除锁定后恢复。鼠标视角生效时，光标被锁定在视角区域内并以相对位移继续转动视角。编辑器还提供“+ 双指”预设：生成两个同键的普通滑动，在属性“方向”中选择内滑或外滑；另以可选的 `rs4aGesture` 元数据标明二者属于同一组合，WSA-Next 会忽略该字段。视角控件的“鼠标滚轮”属性可选择“视角上/下”或“放大/缩小”（私有 `rs4aWheel` 元数据）：前者沿用单指视角触点，后者触发双指缩放并把鼠标移动偏移叠加到双指触点上。点按和滑动控件提供私有“开火键”属性（`rs4aFire`），勾选后仅在鼠标被捕获时触发，独立于解除鼠标锁定；配置里有视角控件但鼠标未被捕获时，鼠标按键默认交给普通光标。点按和滑动控件还可勾选私有“解除鼠标锁定”属性（`rs4aUnlockMouse`），点击时进入解除鼠标锁定状态并释放光标，同时仍正常执行控件自身的点按或滑动；再次点击同一控件不会恢复锁定。按键提示以稍小字体显示在控件的右下角。摇杆方向键从中心小圈上沿方向起笔，避免中心未对齐造成起步抖动。

<div class="media-card">
  <img
    src="assets/img/local-ime.png"
    alt="在 Android 文件管理器中使用 Windows 本机输入法"
  />
  <p class="desc">
    使用 Windows 原生输入法
  </p>
</div>

投屏窗口返回按钮右侧提供“旋转屏幕”按钮（Sync 图标），分别操作当前主屏或应用虚拟屏。主屏旋转锁定时点击会自动解锁本次旋转，并在投屏窗口提示“旋转解锁”，下次点击重新锁定；请求发出后画面方向未变化时，会在投屏窗口红色提示应用未响应旋转。旋转后普通窗口尽量保持内容区高度，按新画面比例调整宽度；受桌面边界及最小尺寸限制时等比调整，最大化或全屏保持原状态。

应用虚拟屏标题栏提供“切到后台”：将现有任务移入 Android 主屏后台，停止该窗口的投屏和本机音频需求。再次从 RSA 打开时，当前进程内登记的后台任务会先按设备、开机标识及组件核对，再迁回虚拟屏。关闭按钮仍删除该窗口的任务。新建任务允许出现在 Android 最近任务列表中；应用自身排除最近任务时，后台操作会报告该限制。此功能使用 Android 11 及以上的任务事务接口，已在 TB710FU 上以 uid 2000 验证任务往返；其它 ROM 与页面内容保留仍需实测。

### 双向存储访问

- **手机存储挂载为电脑盘符（Android → Windows）**
  - 将手机存储目录（默认 `/sdcard`）映射为 Windows 资源管理器中的网络驱动器。
  - 传输全程使用 SMB 3 加密，并做路径与访问权限校验。
    - 为 SMB 2.1 提供有限的只读支持。
  - 可在资源管理器中直接浏览、复制和编辑文件。
  - Android 符号链接以 Windows 重解析点呈现，可读取目标并访问共享根内的链接；目录链接在资源管理器中显示为带箭头的文件夹。断链、循环和越界链接仍可识别。
  - 默认开启“命名空间写入”，支持在读写挂载中创建、删除和改名符号链接。创建链接只接受共享根内的相对目标。关闭后，写入仅限已有文件的内容。
- **电脑目录共享给手机（Windows → Android）**
  - 提供了 2 种方式将电脑目录共享给手机：
    - **SMB 服务**：配置多个本地目录节点，手机端使用任意支持 SMB 的文件管理器连接；支持当前 Windows 账户、固定凭据或单次随机密码。
    - **模拟磁盘（需 Root）**：经 Root 授权后，在 Android 中注册名为 `Windows` 的公共存储卷（Stub Volume），系统自带文件管理器可直接访问电脑目录。
  - **访问边界**：限制路径逃逸，未授权的写操作会被拒绝，断线后自动清理连接及活动卷，并保留写入屏障。
  - **打开设备 Shell**：选中在线设备后可点击“打开 Shell”，在独立 Windows 控制台打开可交互的 ADB Shell。若设备当前有活动的模拟磁盘挂载，Shell 内提供 `pcpath <Windows 绝对路径>`，将路径转换为对应 Android 卷内路径；转换不访问目标文件，目标是否存在由后续命令判断。映射仅取自启动 Shell 时已挂载的卷与节点，停止对应挂载前会关闭关联 Shell；普通 Shell 不会自动挂载模拟磁盘，SMB 共享也不提供 `pcpath` 映射。在模拟磁盘挂载期间还提供 `rs4a-copy SOURCE DEST`，用于在该磁盘内部复制文件；它通过 `copy_file_range` 交由电脑端直接读写本地盘，不把文件内容经 ADB 回传，因此可达到本地 SSD 复制速度。启动横幅可通过 `RS4A_NOBANNER=1` 关闭。当前仅 Windows 提供 Shell 启动脚本。

<div class="media-card">
  <img
    src="assets/img/bidirectional-storage.png"
    alt="Android 与 Windows 双向访问对方的文件系统"
  />
  <p class="desc">
    左：Android 侧电脑共享节点　右：Windows 资源管理器浏览手机目录　背后是带宽估计界面
  </p>
</div>

### 设备发现与状态

- 支持 USB 有线调试与 Wi-Fi 无线连接。
- 通过 mDNS（DNS-SD）自动发现开启无线调试的设备，并提供图形化配对码连接流程。
- 显示设备型号、电量、USB 链路速率，并以图表实时展示传输带宽。

<div class="media-card">
  <img
    src="assets/img/device-connection.png"
    alt="主界面"
  />
  <p class="desc">
    主界面
  </p>
</div>


### 界面

- 使用 ElaWidgetTools 控件库，Windows 11 下支持 Mica 材质。
- 提供浅色与深色主题，可跟随系统切换。
- 支持简体中文与英文界面。可在“设置 → 外观 → 语言/Language”中点击“调整...”弹出窗口选择跟随系统、简体中文或 English，切换后程序自动重启生效。

## 环境要求

### 电脑端

| 项目 | 要求 |
|---|---|
| 操作系统 | Windows 10 或 Windows 11 |
| 架构 | x86_64 |
| 硬件解码 | 支持 H.264 / H.265 的核显或独显（可选） |

### Android 端

| 功能 | 要求 |
|---|---|
| 镜像与应用窗口 | Android 5.0（API 21）及以上，需开启开发者选项与 USB 调试 |
| 声音转发 | Android 10 及以上 |
| 模拟磁盘 | 需要 Root 权限（KernelSU / Magisk / APatch 等） |

模拟磁盘需要 Root；通知原始动作跳转和受限快捷方式提供可选 Root 路径，其余常用功能不需要 Root。

Android 原生存储组件随包构建 `arm64-v8a`、`armeabi-v7a`、`x86`、`x86_64` 四种变体，部署时按设备主 ABI 选择。SMB 服务、SMB 转发器和模拟磁盘客户端分别提供对应二进制；scrcpy 服务端与卷管理 JAR 使用通用 DEX，不按 ABI 重复打包。新增架构的构建检查与真机运行验收分别记录，交叉编译通过不代表已完成相应设备验证。


## 使用说明

### 连接设备

**USB 连接**

1. 在手机上开启“设置 → 开发者选项 → USB 调试”。
2. 连接数据线，在手机弹出的授权窗口中选择允许。
3. 设备会出现在 RSA 的设备列表中。

**Wi-Fi 连接**

1. 手机与电脑连接同一局域网。
2. 在手机开发者选项中开启“无线调试”。
3. 设备会通过 mDNS 自动出现在列表中；点击配对按钮并输入配对码即可连接。
   - 如果确实没有自动发现，可以尝试手动输入设备的 IP 地址与端口进行连接。

### 启动镜像

- **整机镜像**：在设备卡片中点击“启动投屏”，即可打开设备画面窗口，可使用电脑鼠标和键盘操作。
- **应用独立窗口**：展开设备卡片的应用列表，双击任意应用，即可将其投射为独立窗口。

### 挂载手机存储为电脑盘符

1. 展开“挂载手机文件系统”抽屉。
2. 确认挂载路径（默认为 `/sdcard`）。
3. 点击“挂载”。
4. 挂载成功后会自动分配盘符，在 Windows“此电脑”中即可看到对应网络驱动器。

#### 创建符号链接

在支持符号链接的 Android 文件系统上，以读写方式挂载并开启“命名空间写入”后，可通过 `mklink` 创建文件链接，或通过 `mklink /D` 创建目录链接。目标须使用相对路径，并位于共享根内。

- **Windows 权限**。在默认权限配置下，普通终端缺少 `SeCreateSymbolicLinkPrivilege`。即使开启了开发者模式，也可能在 SMB 挂载盘上遇到“拒绝访问”。可用管理员身份重启 RSA 并重新挂载，再从管理员终端运行 `mklink`。[创建符号链接权限](https://learn.microsoft.com/en-us/previous-versions/windows/it-pro/windows-10/security/threat-protection/security-policy-settings/create-symbolic-links)
- **盘符可见性**。管理员终端通常看不到普通进程创建的映射盘符。`EnableLinkedConnections` 可以让关联的 UAC 登录会话共享这些映射。[Microsoft 映射盘符说明](https://learn.microsoft.com/zh-cn/troubleshoot/windows-client/networking/mapped-drives-not-available-from-elevated-command)
- **Android 存储**。`/sdcard` 和 `/storage/emulated/0/` 使用 FUSE，无法在其中创建符号链接。提升 Windows 权限也无法改变这一限制。

也可以点击“挂载手机文件系统”标题旁的 ⓘ 查看此说明。

### 共享电脑目录给手机

**方式一：SMB 服务（无需 Root）**

1. 进入“设置 → 投屏与设备 → 电脑文件系统共享设置”。
2. 在节点编辑器中添加要共享的本地目录，例如节点名 `work` 对应 `D:\WorkProjects`。
3. 启动共享后，在手机端使用支持 SMB 的文件管理器连接 RSA 显示的地址与端口。

**方式二：模拟磁盘（需 Root）**

1. 先按上面的步骤配置节点。
2. 在设备页点击“挂载模拟磁盘”并授权 Root。
3. 手机系统文件管理器中将出现名为 `Windows` 的存储卷。

模拟磁盘的卷标识保存在手机的 Root 私有目录中，同一设备重新挂载时保持不变；会话令牌仍每次随机生成。挂载期间会在文件系统下方设置只读屏障，断开后保留屏障以拒绝向原路径写入；屏障在设备重启后消失。需要更换标识时，先卸载模拟磁盘，再在设备页选择“重置模拟磁盘标识”并确认；重置后以前保存的卷路径和文档记录可能失效，旧标识的屏障会保留到重启。若残留卷无法确认归属，程序会拒绝自动清理并报告错误；升级时请先关闭旧版模拟磁盘会话。

设备页的“自动清理挂载点”默认关闭。半选时，挂载前只清理不含文件或其他非目录条目的残留目录；发现文件时会报告数量并停止挂载。全选时，挂载前会删除已确认归属的残留目录及其中的文件，请先确认数据不再需要。该设置在确认风险后保存，后续挂载会继续使用。

异常断连后若系统仍显示残留卷，可先停止模拟磁盘会话，再使用设备页的“强制清理残留卷”。此操作仅处理能确认属于本程序的卷，不删除共享文件，并保留只读保护层；如果异常中断留下了多个同标识的残留卷，会先逐个销毁再清理目录，无需重启手机。

## 使用提示

- **软键盘**：默认通过 UHID 硬件键盘抑制软键盘，但个别 Android 输入法可能忽略该状态。若输入法仍弹出并丢字，可在“设置 → 兼容性 → 输入与键盘”开启“使用更强的阻止策略”，连接期间直接禁用 Android 输入法，断开后自动恢复。
- **声音**：
  - Android 11 及以上直接使用系统原生 PCM 流。
  - Android 10 首次使用时会自动安装音频辅助服务（[sndcpy](third_party/sndcpy-payload/LICENSE)），请在手机端允许“开始录制或投射”。
  - 声音按照音频路由和当前打开的桌面或应用投屏窗口转发。
- **安全**：
  - 手机存储挂载使用 SMB 3 加密，并拒绝越权路径访问。
  - 共享电脑目录时可启用只读模式。

## 已知限制

1. **部分应用快捷方式需要额外启动权限**

应用快捷方式按 Shell → 辅助 APK → Root 的顺序选择可用后端。当前已实现 Shell 和 Root，辅助 APK 的执行接口已预留。

默认使用 Shell。对于因组件未导出等原因明确被拒绝的快捷方式，可在“设置 → 兼容性 → 输入与键盘”开启“使用 Root 启动受限快捷方式”；没有可用辅助 APK 时，将在核验 `su` 授权后以 Root 在目标虚拟屏启动。此开关默认关闭，不改变普通应用启动或文件系统的 Root 设置。

Root 分支已在 TB710FU 的隔离虚拟屏验证；该设备降权对照受到系统 Hook 干扰，非 Root 设备的实际回退链仍待验证。超时或执行结果未知时不会自动换后端重复启动。没有 Root 或辅助 APK 能力时，受限快捷方式仍可能不可用。

2. **应用新窗口识别与兼容性**

程序通过设备任务栈识别应用新建或重新打开的窗口，并为其创建独立的镜像窗口。Android 文件（系统 DocumentsUI）的多窗口启发人工测试通过；已测试 WPS Office、Microsoft Edge 的多窗口，以及微信、QQ、支付宝等应用的小程序窗口，暂未发现问题。如有问题，请[报告 Issue](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues)。

此功能默认开启，可在“设置 → 兼容性 → 尝试响应窗口创建功能”关闭；关闭后，应用新建的窗口仍在原镜像窗口中显示。普通关闭会删除对应窗口的任务；需要保留页面时，可使用“切到后台”。

“设置 → 兼容性 → 投屏与窗口 → 在编码器受限的情况下降低分辨率”默认开启：编码受限时保留目标虚拟屏分辨率与应用布局，仅等比缩小视频流后重试（受编码器像素对齐要求影响）。关闭则沿用原来的编码约束回退行为，虚拟屏布局及比例可能改变。修改后在新打开的投屏会话生效。

3. **小窗适配模式**

部分设备（例如 WSA）会把应用以自由小窗模式放到虚拟屏上，导致黑边或调整窗口大小后内容不跟随。可在“设置 → 兼容性 → 为设备单独启用小窗适配模式”中点击“编辑列表”，按当前手机的设备 ID（Android ID，可通过 `adb shell settings get secure android_id` 获得）或型号字段添加匹配条目。型号字段为 `制造商,品牌,机型,名称,设备`，空置某段视为匹配任意值。数据库首次建立时会自带 WSA 的预设型号；修改后在新窗口中生效。命中后，从桌面、搜索、快捷项与应用设置启动的新任务都会显式以 freeform 小窗模式启动，随后自动将任务铺满虚拟屏并在虚拟屏尺寸变化时保持铺满；已运行任务的迁入或后台恢复仍沿用任务搬移路径。

> 目前该项目核心功能仅主要在红米 Redmi Note 15 Pro+（代号 fluorite）和联想平板小新 Pro GT（代号 TB710FU）测试过，  
> sndcpy 相关功能曾在华为 Nova 5（代号 SEA-AL00）测试过。
>
> - 理论覆盖面仍有限，欢迎参与长期开放的[设备兼容性问题正向报告（中文）](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/6) / [Device compatibility positive report (English)](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/7)：仅收集各设备上功能正常可用的正向报告，用于统计兼容性覆盖面；遇到异常或缺陷请单独开 Issue 跟踪。
>
> 笔与触摸主要在联想平板小新 Pro GT 测试，转发亦在 fluorite 测试，由于作者的书写笔没有标准侧键和背键，因此相关功能仅完成自动化回归测试。

## 路线图

接下来优先处理投屏稳定性与性能，再扩展设备互联能力。具体实施顺序随实测结果调整。

### 近期：性能、兼容性与互联基础

| 工作 | 下一步目标 | 验证重点 |
| --- | --- | --- |
| 键鼠映射为手柄或触摸 | 在现有指针输入映射上加入按键、摇杆及触摸布局，优先复用 ADB 控制通道和 Android UHID。首版面向单手柄、单活动窗口，并提供输入文本时暂停映射及手动暂停操作 | 验证 Android 正确枚举手柄输入设备及按键、方向帽、摇杆、扳机映射；USB 与无线链路下的延迟、断线和切窗归中；输入文本时暂停且恢复后无粘键；触摸注入、多指并存与按应用保存布局 |
| 设备与音频覆盖 | 通过长期开放的设备兼容性问题正向报告（[中文 #6](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/6) / [English #7](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/7)）征集更多 ROM、Android 版本、ARMv7/x86/x86_64 真机及耳机、笔设备组合上功能正常的案例，仅用于统计覆盖面；异常问题请单独开 Issue | 汇总功能覆盖矩阵；验证存储读写、只读、断线回收、音量同步与输出切换；补测倾斜、侧键和橡皮擦。已有交叉编译检查不替代真机验收 |
| USB 网络共享与端口共享 | 实现本机端口映射（默认 `adb reverse`，按需支持端口段与自定义映射）；实现 Root 虚拟网卡，经 USB ADB 提供主机网络访问 | 端口映射验证同/异端口转发、端口占用与断线清理；虚拟网卡验证 TUN 创建与清理、IPv4 转发、与系统 Wi‑Fi 路由共存，以及异常退出后恢复原网络 |

### 后续：输入与桌面互联

| 工作 | 目标与范围 |
| --- | --- |
| 手机通知同步 | 已接入 Windows 通知展示、应用名、更新去重及撤销；Root 支持复杂正文和原始通知动作；从 Windows 点击时先创建或复用应用投屏窗口，再在对应虚拟屏执行动作。后续补充 APK 通知访问路径，不包含回复、已读回传或历史归档 |
| 投屏窗口拖放 | 将拖入窗口的文本及已共享文件转换为设备端可用内容，区分模拟磁盘中的本地路径与 SMB 访问入口，并明确显示处理结果 |
| 应用快捷方式启动 | 验证可用的启动接口与执行身份，改善未导出组件启动失败时的说明，并区分普通权限与 Root 条件下的能力 |
| 可选的统一 Android 辅助应用 | 评估将确实需要应用身份的能力集中到一个按需启用的辅助 APK，统一部署与授权；现有 ADB shell 服务继续承担镜像、输入等已支持的能力 |
| [暂缓] GPU 视频帧直通 | 零拷贝目标是消除解码到呈现之间的 CPU 像素搬运。目前它暂不是主要的性能瓶颈。主要收益在于减少单帧延迟和 CPU 占用，但全链路改造复杂且存在兼容性风险，因此暂缓实施 |

## 支持这个项目

在实测响应窗口创建功能期间，由于微信响应延迟，意外点开了一个低质短剧小程序并停留数分钟，导致浏览记录被污染，各平台的兴趣推荐直接沦陷……

如果本项目帮到了你，或者你同情作者因此遭受的精神暴击与工伤，欢迎点亮右上角的 **Star** 给予一点安慰！

## 从源码构建

> 这个项目依赖比较复杂，构建相对麻烦，即使是在作者电脑上，以 32 线程进行完全干净的构建也要接近十分钟；对于 Github CI，如果有有效缓存则需约 15 分钟，无缓存则接近二十分钟。
>
> 因此，建议直接使用配置完善的 Github CI，如果一定要在本地构建（供开发），请参照下面的配置
>
> 后续也会设法减少项目的构建复杂度，这也有利于未来可能的跨平台工作

| 项目 | 要求 |
|---|---|
| 操作系统 | Windows 10 / 11 64 位 |
| Qt | Qt 6.11.1（`llvm-mingw_64` 套件，Clang 17） |
| 多媒体库 | FFmpeg（需包含 `libavcodec` 与 `libavutil`） |
| 辅助服务工具链 | Go 1.26+、JDK 8+ |
| 构建工具 | CMake 3.19+、Ninja |

> 理论上 Qt 6.5 至 6.11.1 之间的版本*应该*都能编译。其中 6.11.0 虽然能编译通过，但浮窗渲染有明显问题，右键菜单等弹出控件会出现异常的灰色边缘。
> 
> 总之建议直接使用 6.11.1。

```powershell
# 按实际安装路径调整
$env:PATH = "F:\Qt\6.11.1\llvm-mingw_64\bin;F:\Qt\Tools\llvm-mingw1706_64\bin;F:\Qt\Tools\Ninja;F:\Qt\Tools\CMake_64\bin;" + $env:PATH

cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
      -DCMAKE_PREFIX_PATH=F:/Qt/6.11.1/llvm-mingw_64 `
      -DCMAKE_MAKE_PROGRAM=F:/Qt/Tools/Ninja/ninja.exe

cmake --build build-release
```


### 测试配置

#### 可选的真机回归

在 Windows 上用已授权的测试设备执行。下面的 PowerShell 示例假定已配置 `build/desktop-debug`，并且 Qt 和 adb 在 PATH 中。将 `$wifi` 和 `$usb` 替换为 `adb devices` 中同一台设备的无线地址和 USB 序列号。

```powershell
cmake --build build/desktop-debug --target scrcpy_tunnel_test
./build/desktop-debug/scrcpy_tunnel_test.exe (Get-Command adb).Source $usb
./smb/test-share.ps1 -Serial $wifi -DriveSwitch -DisconnectWireless
./smb/test-share.ps1 -Serial $wifi -DriveSwitch -DisconnectWireless -UsbSerial $usb
```

投屏测试临时占用本次 reverse 端点，检查 forward 建链、视频和控制通道、退出时的映射回收。后两条命令会**断开指定无线 ADB 连接**，请先结束该连接上的其他会话。脚本用两个隔离目录验证盘符复用和旧句柄失效，结束时恢复无线连接。真机测试不随 CTest 自动运行。

#### 本地测试数据

部分测试会用本机 adb 输出的真实文本（设备序列号、无线调试地址）做校验。这些值因人而异，不进入版本库，需自行在仓库根目录创建 `testconfig.local`：

```ini
# 目标设备的 adb 序列号，USB 与无线都可
adb_gone_serial=<设备序列号>

# 无线调试地址，形如 IP:端口
adb_gone_tcp_serial=192.168.1.5:5555
```

以 `#` 或 `;` 开头的行视为注释，空行忽略，未识别的键会被忽略。也可用环境变量 `RS4A_TESTCONFIG` 指向其他路径。文件缺失或缺少上述键时，相关测试会直接以退出码 2 结束，并打印创建方法。

## 许可证

本项目**自有代码**以 **Apache License 2.0** 发布，全文见 [LICENSE](LICENSE)；版权归属与第三方组件说明见 [NOTICE](NOTICE)。

第三方组件、随包载荷以及针对它们的修改补丁保留各自原有许可证，不随本项目自有代码重新授权：

| 组件 | 许可证 | 说明 |
| --- | --- | --- |
| ElaWidgetTools | MIT | 含 `third_party/ElaWidgetTools` 及修改补丁 `patches/ela-qt611.patch` |
| scrcpy | Apache-2.0 | 含 `patches/scrcpy-*.patch` 与修改后的服务端 `third_party/scrcpy/scrcpy-server-v4.1`；修改由本项目完成并记录在对应补丁中 |
| sndcpy | MIT | 随包载荷 `third_party/sndcpy-payload/sndcpy.apk` |
| pinyin-data | MIT | 嵌入程序的离线读音词典 |
| go-smb-server | MIT | 含 `smb/server-dep` 中的本地修改 |
| go-fuse | New BSD | 模拟磁盘客户端使用的 FUSE 库 |
| Go 运行时、x/sys、x/crypto | BSD-3-Clause | 辅助程序的运行时与标准库 |
| Qt 6.11.1 | LGPLv3 | 本项目按 LGPLv3 使用，以动态链接 DLL 分发 |
| FFmpeg | LGPLv2.1+ | 自编最小化版本，关闭 GPL 组件，以动态链接 DLL 分发 |

许可证副本随发行包放在 `licenses/` 与 `smb/` 目录；各组件的来源与详细说明见下文“随程序分发的组件”。

当前仓库中的全部自有代码（包括从早期版本延续下来的部分）统一按 **Apache-2.0** 授权。`v0.3.6` 及更早的历史发布版本在发布时按 **GPLv3** 提供，接收者已取得的 GPLv3 权利继续有效。

## 引用、参考与致谢

### 随程序分发的组件

- **[pinyin-data](https://github.com/mozillazg/pinyin-data)**（MIT，0.16.1，提交 `056e333e26926c3f532519264ec32a6c71aafed2`）：离线汉字读音词典，嵌入程序资源；应用搜索支持全拼前缀、首字母前缀及多音字候选，无需 jieba 或额外运行时。转换缓存最多保留 1024 个名称。采用候选读音匹配而非词语消歧，可能出现多音字误匹配；许可证随安装输出到 `licenses/pinyin-data/`。

- **[ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools)**（MIT）：Fluent 风格 Qt 控件库。
- **[Genymobile/scrcpy](https://github.com/Genymobile/scrcpy)**（Apache-2.0）：屏幕镜像协议与服务端。
- **[rom1v/sndcpy](https://github.com/rom1v/sndcpy)**（MIT）：Android 10 音频转发。
- **[go-smb-server](https://github.com/sonroyaalmerol/go-smb-server)**（MIT）：SMB 服务端，基于上游提交 `d07dc723a292`；本地修改覆盖 Android 存储访问、Windows 客户端兼容与只读控制。
- **[go-fuse](https://github.com/hanwen/go-fuse/tree/v2.12.1)**（New BSD）：FUSE 用户态文件系统库，用于 Android 模拟磁盘；构建副本补充了 32 位 Linux 的 splice 返回类型兼容修正（`cmake/PrepareGoFuse.cmake`），共享模块缓存保持原样。
- **Go 运行时及 x/sys、x/crypto**（BSD-3-Clause）：辅助程序的运行时与标准库。
- **[Qt 6.11.1](https://www.qt.io/)**（LGPLv3 / GPLv3 / 商业许可，本项目按 LGPLv3 使用）：界面、网络、多媒体与 SQL 运行库，以动态链接 DLL 随程序分发。
- **[FFmpeg](https://ffmpeg.org/)**（LGPLv2.1+）：自编最小化 H.264 / H.265 解码库，关闭 GPL 组件，以动态链接 DLL 随程序分发。

许可证原文位于发行包的 `licenses/` 与 `smb/` 目录；版本依据为各模块的 `go.mod` 与 `go version -m` 输出。

### 平台与设计参考

- **Android Open Source Project**：对照 vold 的 stub 卷实现及系统存储服务的挂载流程，验证了锁屏推迟扫描、卷注册、文档根发现和撤销。RSA 在设备上调用 ROM 提供的接口。[vold VolumeManager](https://android.googlesource.com/platform/system/vold/+/refs/heads/main/VolumeManager.cpp) · [Android 16 StorageManagerService](https://android.googlesource.com/platform/frameworks/base/+/android16-release/services/core/java/com/android/server/StorageManagerService.java)
- **LineageOS 项目**：调试中对照了 lineage-23.0 源码里的 stub 卷挂载，以及 ExternalStorageProvider 对卷名、可见性与弹出的处理。[StubVolume.cpp](https://github.com/LineageOS/android_system_vold/blob/lineage-23.0/model/StubVolume.cpp) · [ExternalStorageProvider.java](https://github.com/LineageOS/android_frameworks_base/blob/lineage-23.0/packages/ExternalStorageProvider/src/com/android/externalstorage/ExternalStorageProvider.java)
- **Cygwin 项目**：用户指南中关于盘符、路径映射和符号链接的说明，为评估如何在单个目录树中呈现 Windows 存储提供了参考。RSA 的只读目录服务使用 Go 实现，运行时无需安装 Cygwin。[Cygwin 用户指南，第 3 章](https://cygwin.com/cygwin-ug-net/using.html)
- **dsh-Go 项目**：其后台屏（background display）实现解决了部分厂商 ROM 上独立应用窗口显示不正确、窗口尺寸为 0、出现浮窗边框的问题。RSA 在虚拟屏应用窗口中处理同类兼容问题时参考了这一做法，未使用其代码。[dsh-Go](https://github.com/ccch1mneyyy/dsh-Go)



---

<div id="eng"></div>

# Real Subsystem for Android™

<div style="display: flex; align-items: center; gap: 8px;">
  <img src="misc/icon.svg" alt="Logo" width="64" height="64" />
  <p style="margin: 0;">
    Android device management and interconnection tool for Windows, built with Qt 6 and the Fluent-style ElaWidgetTools library. It provides screen mirroring, multi-window app support, audio forwarding, and bidirectional storage access between your phone and PC.
  </p>
</div>

<br clear="left" />

---

## Feature Overview

### Screen Mirroring and App Multi-Window

- **Desktop mirroring**: Uses the scrcpy protocol and decodes H.264 / H.265 with FFmpeg. Prefers D3D11VA hardware decoding with OpenGL rendering, falling back to software decoding when hardware decoding is unavailable. The "CPU decoding and rendering" switch switches both decoding and drawing to software; it takes effect the next time a mirror window is opened. Logs show the actual decoding backend.
- **Standalone app windows**: Cast a specific Android app into its own Windows window, running alongside full-device mirroring without interfering with it. Each window can be resized and fullscreened independently. Windows show the app name and icon, falling back to a default icon if it has not loaded. Windows taskbar entries are grouped by app package name.
- **Respond to new app windows**: When an app opens a new window of its own (for example a mini-program inside WeChat, or a new Edge window), an additional mirror window is created on the desktop. New windows are detected through the device task stack. This is enabled by default and can be disabled in "Settings → Compatibility → Try responding to new window creation"; when disabled, new windows stay inside the original mirror window.
- **Window state memory**: Window size and position are remembered per device and app and restored the next time they are opened.

<div class="media-card">
  <img
    src="assets/img/screen-and-app-windows.png"
    alt="Multiple windows can run at the same time"
  />
  <p class="desc">
    Multiple windows can run at the same time
  </p>
</div>

### Audio Forwarding

- **Automatic link selection by Android version**:
  - Android 11 and above: native scrcpy audio channel, 48000 Hz stereo 16-bit PCM.
  - Android 10: sndcpy link; the app automatically handles installation and authorization guidance.
- **Audio routing**: In "Settings → Mirroring and Device → Audio Routing", connect audio sources (main screen, virtual displays, and Android's current headset source) to the two destinations "Android device" and "Host". Many-to-many connections and multi-source mixing are supported. By default the main screen stays on Android and virtual displays are sent to the host; changes are saved and take effect immediately. The host always uses the Windows default audio output, and multiple sources are deduplicated when mixed; playback stays on Android when the output is unavailable.
- **System output and headset routing**: When Android is using a headset, main-screen audio follows the "Headset" row; otherwise it follows the "Main screen" row. If the headset row is connected only to the host, audio is redirected to the PC; if connected to both destinations, it plays on both ends. Headsets on the PC side are managed by Windows system audio output.
- **Capture limitations**: Per-app UID separation relies on the playback capture capability of Android 13 and above; multiple virtual displays with the same UID cannot be split into separate audio tracks. Protected apps or apps that disallow capture may be silent; older native paths and sndcpy cannot provide complete per-app separation and dual-end playback, and the UI explains these limitations.
- **Dedicated audio thread**: Mixing, audio device writes, and scheduled refills run on a dedicated worker thread instead of occupying the GUI event loop, so enabling audio no longer blocks mirror frame dispatch. During output rebuilds, a stable availability criterion is used, preventing rapid switching between host and device due to transient state.

Audio routing includes "Sync system volume" (enabled by default): host playback follows Android media volume, preferring the system decibel curve where available and estimating by volume index on older devices; when disabled, playback uses 100% as the baseline. The player's own gain and Windows volume still apply; this switch does not modify Android's actual volume.

### Keyboard and Mouse Input

- **Suppress the phone's soft keyboard**: While operating a mirror window, a virtual hardware keyboard is registered through UHID to prevent the phone's soft keyboard from covering the screen; it is unregistered immediately when the window loses focus and the phone's input method resumes.
- **Support host IME**: Text can be entered into mirror windows using the Windows input method.
- **Input mapping**: In "Settings → Mirroring and Device → Input Mapping", choose the output type for mouse, pen, and touch. Each input can be connected to at most one output, while multiple inputs may feed the same output; disconnect a connection to disable that input. Changes are saved globally and take effect immediately; switching releases the old output, and in-progress gestures must be lifted before pressing again. When multiple inputs share mouse or pen output, the input pressed first owns the pointer; touch output keeps independent touch points, up to 10 fingers. Hover or click a yellow connection to see details about a missing capability.
- **Touchscreen input**: Full-device mirror and app virtual-display windows can forward up to 10 touch points, supporting multi-touch and passing pressure reported by the device. Unlifted points are released when the window loses focus, is hidden, or touch is cancelled. Remote desktop software must support native multi-touch forwarding.

Touch input has been verified with ten-finger reception, all-points-up zeroing, and real operation in Android apps; the duplicate synthetic mouse forwarding issue in Notein was fixed and retested.

- **Native stylus**: Receives Qt pen events and injects them through the matching server as Android stylus or eraser events, carrying position, pressure, tilt, hover, and side buttons. State is released when the window loses focus, is hidden, or the pen leaves range. Data depends on what the pen device and remote software actually provide; barrel rotation is not forwarded yet. Verified through local event regression, Android 16 control-channel tests, and real Notein operation.

Real pen input and pressure have been verified on the host by the user; the duplicate menu trigger caused by pen clicks was fixed and retested. The current test pen does not support tilt or side buttons, so those fields and the eraser have only automated or control-channel verification and still need hardware testing.

- **Keyboard/mouse-to-touch mapping (experimental)**: Maps keyboard, mouse, and wheel input per app or desktop to tap, swipe, joystick, or mouse-look controls; double-press F12 toggles mapping for the current window. In the editor, "Release mouse lock" is an independent key binding, unbound by default, and accepts mouse buttons such as LButton and RButton. It can be set to Hold (release the cursor while held and relock on release) or Toggle (press once to release and again to relock). The top bar also has "Disable IME while mouse is captured" (private `rs4aDisableImeOnMouseLock`), which turns off the local input method while mouse-look is locked and restores it when the lock is released. While mouse-look is active, the cursor is locked inside the look area and relative movement continues turning the camera. The editor also provides a "+ Two-finger" preset that creates two ordinary swipes on the same key; choose pinch-in or pinch-out under "Direction" in the properties panel. Optional `rs4aGesture` metadata marks them as one group, which WSA-Next ignores. A look control's "Mouse wheel" property can be set to "Look up/down" or "Zoom in/out" (private `rs4aWheel` metadata): the former uses the single-finger look contact, while the latter triggers a two-finger zoom and applies mouse movement offsets to the two zoom contacts. Tap and swipe controls provide a private "Fire button" flag (`rs4aFire`) so they trigger only while the mouse is captured, independent of releasing mouse lock; when a profile has a look control but the mouse is not captured, mouse buttons go to the ordinary cursor. Tap and swipe controls also provide a private "Release mouse lock" flag (`rs4aUnlockMouse`): clicking the bound key enters the mouse-lock-released state and frees the cursor while still performing the control's own tap or swipe; clicking the same control again does not restore the lock. Key hints are shown in a slightly smaller font at the control's lower-right corner. Joystick direction keys start on the small centre circle in the pressed direction to avoid startup jitter from centre misalignment.

Use **Manually pause key mapping** in the window menu, or press `Pause`, to temporarily pause/resume without changing the saved enabled state. Switching or reloading a profile clears manual pause. Imported `toggle` bindings also support keyboard combinations.

<div class="media-card">
  <img
    src="assets/img/local-ime.png"
    alt="Using the Windows input method in Android File Manager"
  />
  <p class="desc">
    Using the native Windows input method
  </p>
</div>

A "Rotate screen" button (Sync icon) sits to the right of the back button in mirror windows and rotates the current main display or app virtual display. When the main display is rotation-locked, clicking it unlocks rotation for that rotation and shows "Rotation unlocked" in the mirror window, then re-locks on the next click. If the screen orientation does not change after the request is sent, the window shows a red notice that the app did not respond to rotation. After rotation, normal windows keep their content height where possible and adjust width to the new aspect ratio; when constrained by desktop bounds or minimum size they scale proportionally, while maximized or fullscreen windows stay as they are.

App virtual-display title bars provide "Move to background": move the existing task to the Android main-screen background and stop this window's mirroring and host audio demand. When opened from RSA again, background tasks registered in the current process are checked by device, boot ID, and component before being moved back to the virtual display. The close button still removes the window's task. New tasks are allowed to appear in Android Recents; if the app itself excludes Recents, the background action reports that limitation. This feature uses the Android 11+ task transaction API and has been verified for a task round trip on TB710FU with uid 2000; other ROMs and page-content preservation still need testing.

### Bidirectional Storage Access

- **Mount phone storage as a PC drive (Android → Windows)**
  - Maps a phone storage directory (default `/sdcard`) to a network drive in Windows Explorer.
  - Transfers are encrypted end-to-end with SMB 3 and validated for paths and access permissions.
    - Limited read-only support is provided for SMB 2.1.
  - Browse, copy, and edit files directly in Explorer.
  - Android symlinks appear as Windows reparse points; targets can be read and links inside the shared root can be accessed. Directory links appear as folders with arrows in Explorer. Broken links, loops, and out-of-root links are still detected.
  - "Namespace writes" is enabled by default, allowing symlink creation, deletion, and rename on read-write mounts. Created links only accept relative targets inside the shared root. When disabled, writes are limited to the contents of existing files.
- **Share PC directories with the phone (Windows → Android)**
  - Provides 2 ways to share PC directories with the phone:
    - **SMB service**: Configure multiple local directory nodes and connect from any SMB-capable file manager on the phone; supports the current Windows account, fixed credentials, or a one-time random password.
    - **Emulated disk (Root required)**: After Root authorization, register a public storage volume (Stub Volume) named `Windows` in Android so the system file manager can directly access the PC directory.
  - **Access boundaries**: Path escapes are blocked, unauthorized writes are rejected, connections and active volumes are cleaned up after disconnects, and a write barrier is preserved.
  - **Open device Shell**: With an online device selected, click "Open Shell" to open an interactive ADB Shell in a standalone Windows console. If the device currently has an active emulated-disk mount, the Shell provides `pcpath <absolute Windows path>` to convert a path into the corresponding Android volume path; conversion does not access the target file, and existence is left to subsequent commands. The mapping only includes volumes and nodes mounted when the Shell starts, and associated Shells are closed before the corresponding mount stops; a normal Shell does not auto-mount emulated disks, and SMB shares do not provide `pcpath` mappings. While an emulated disk is mounted, `rs4a-copy SOURCE DEST` copies a file inside that disk; it uses `copy_file_range` so the Windows host copies local-disk data directly without sending file contents back over ADB, reaching local SSD speed. The startup banner can be disabled with `RS4A_NOBANNER=1`. Currently the Shell launcher is only available on Windows.

<div class="media-card">
  <img
    src="assets/img/bidirectional-storage.png"
    alt="Android and Windows access each other's file systems bidirectionally"
  />
  <p class="desc">
    Left: PC share nodes on Android. Right: Windows Explorer browsing phone storage. Background: bandwidth estimation UI
  </p>
</div>

### Device Discovery and Status

- Supports wired USB debugging and wireless Wi-Fi connections.
- Automatically discovers devices with wireless debugging enabled via mDNS (DNS-SD) and provides a graphical pairing-code flow.
- Shows device model, battery level, USB link speed, and real-time transfer bandwidth charts.

<div class="media-card">
  <img
    src="assets/img/device-connection.png"
    alt="Main interface"
  />
  <p class="desc">
    Main interface
  </p>
</div>

### Interface

- Uses the ElaWidgetTools control library and supports Mica material on Windows 11.
- Provides light and dark themes, optionally following the system theme.
- Supports Simplified Chinese and English interfaces. Go to Settings → Appearance → Language and click “Adjust...” to choose Follow system, 简体中文, or English in a pop-up window; the application restarts automatically to apply the change.

## Requirements

### PC

| Item | Requirement |
|---|---|
| Operating system | Windows 10 or Windows 11 |
| Architecture | x86_64 |
| Hardware decoding | Integrated or discrete GPU supporting H.264 / H.265 (optional) |

### Android

| Feature | Requirement |
|---|---|
| Mirroring and app windows | Android 5.0 (API 21) or above; Developer options and USB debugging enabled |
| Audio forwarding | Android 10 or above |
| Emulated disk | Root permission required (KernelSU / Magisk / APatch, etc.) |

Emulated disk requires Root. Original notification actions and restricted shortcuts offer optional Root execution; other common features work without Root.

Native Android storage components are built in four variants: `arm64-v8a`, `armeabi-v7a`, `x86`, and `x86_64`; the primary ABI of the device is selected at deployment time. The SMB service, SMB relay, and emulated-disk client each provide corresponding binaries; the scrcpy server and volume-management JAR use common DEX and are not duplicated per ABI. Build checks for newly added architectures and real-device acceptance are tracked separately; passing cross-compilation does not mean the corresponding device has been validated.

## Usage

### Connecting a Device

**USB connection**

1. Enable "Settings → Developer options → USB debugging" on the phone.
2. Connect a data cable and allow the authorization prompt on the phone.
3. The device appears in RSA's device list.

**Wi-Fi connection**

1. Connect the phone and PC to the same LAN.
2. Enable "Wireless debugging" in the phone's Developer options.
3. The device appears automatically via mDNS; click the pairing button and enter the pairing code to connect.
   - If automatic discovery really does not work, try manually entering the device's IP address and port.

### Starting Mirroring

- **Full-device mirroring**: Click "Start mirroring" on a device card to open the device screen window, which can be controlled with the PC mouse and keyboard.
- **Standalone app windows**: Expand the device card's app list and double-click any app to cast it into a separate window.

### Mounting Phone Storage as a PC Drive

1. Expand the "Mount phone file system" drawer.
2. Confirm the mount path (default `/sdcard`).
3. Click "Mount".
4. After mounting succeeds, a drive letter is assigned automatically and the network drive appears in Windows "This PC".

#### Creating Symbolic Links

On Android file systems that support symlinks, after mounting read-write with "Namespace writes" enabled, you can create file links with `mklink` or directory links with `mklink /D`. The target must be a relative path inside the shared root.

- **Windows permissions**. Under default permissions, standard terminals lack `SeCreateSymbolicLinkPrivilege`. Even with Developer Mode enabled, you may get "Access denied" on an SMB-mounted drive. Restart RSA as administrator and remount, then run `mklink` from an elevated terminal. [Create symbolic links permission](https://learn.microsoft.com/en-us/previous-versions/windows/it-pro/windows-10/security/threat-protection/security-policy-settings/create-symbolic-links)
- **Drive-letter visibility**. Elevated terminals usually cannot see mapped drives created by non-elevated processes. `EnableLinkedConnections` lets linked UAC logon sessions share those mappings. [Microsoft mapped-drive documentation](https://learn.microsoft.com/zh-cn/troubleshoot/windows-client/networking/mapped-drives-not-available-from-elevated-command)
- **Android storage**. `/sdcard` and `/storage/emulated/0/` use FUSE and cannot contain symlinks. Elevating Windows permissions cannot change this limitation.

You can also click the ⓘ icon next to the "Mount phone file system" title to view this note.

### Sharing PC Directories with the Phone

**Method 1: SMB service (no Root)**

1. Go to "Settings → Mirroring and Device → PC file system sharing settings".
2. Add local directories to share in the node editor, for example node `work` mapped to `D:\WorkProjects`.
3. Start sharing, then connect from any SMB-capable file manager on the phone using the address and port shown by RSA.

**Method 2: Emulated disk (Root required)**

1. Configure nodes as above first.
2. On the device page, click "Mount emulated disk" and grant Root.
3. A storage volume named `Windows` appears in the phone's system file manager.

The emulated-disk volume ID is stored in the phone's Root private directory and remains unchanged when remounting the same device; session tokens are still generated randomly each time. While mounted, a read-only barrier is placed under the file system; after disconnecting the barrier remains to reject writes to the old path and disappears after a reboot. To change the ID, unmount the emulated disk first, then choose "Reset emulated disk ID" on the device page and confirm; saved volume paths and document records for the old ID may become invalid, and the old barrier remains until reboot. If a residual volume cannot be attributed, the program refuses automatic cleanup and reports an error; close old-version emulated-disk sessions before upgrading.

"Auto-clean mount points" on the device page is off by default. In the indeterminate state, only residual directories containing no files or other non-directory entries are cleaned before mounting; if files are found, their count is reported and mounting stops. When fully checked, attributed residual directories and their files are deleted before mounting, so make sure the data is no longer needed. This setting is saved after confirming the risk and is used by later mounts.

If a residual volume still appears in the system after an abnormal disconnect, stop the emulated-disk session first and then use "Force-clean residual volumes" on the device page. This only handles volumes confirmed to belong to this program, does not delete shared files, and preserves the read-only protection layer; if an abnormal interruption left multiple residual volumes with the same ID, they are destroyed one by one before cleaning the directory, without rebooting the phone.

## Usage Tips

- **Soft keyboard**: The phone's soft keyboard does not appear while a mirror window has focus; after leaving or minimizing the window, the phone input method resumes normally without manual switching.
- **Audio**:
  - Android 11 and above use the native PCM stream directly.
  - On Android 10, the audio helper service ([sndcpy](third_party/sndcpy-payload/LICENSE)) is installed automatically on first use; allow "Start recording or casting" on the phone.
  - Audio is forwarded according to the audio routing and currently open desktop or app mirror windows.
- **Security**:
  - Phone storage mounting uses SMB 3 encryption and rejects out-of-scope path access.
  - Read-only mode can be enabled when sharing PC directories.

## Known Limitations

1. **Some app shortcuts require extra launch permissions**

App shortcuts choose an available backend in the order Shell → helper APK → Root. Shell and Root are implemented; the helper APK execution interface is reserved.

Shell is used by default. For shortcuts that are explicitly rejected because a component is not exported, enable "Use Root to launch restricted shortcuts" in "Settings → Compatibility → Input and keyboard"; without a helper APK, after verifying `su` authorization the shortcut is launched as Root on the target virtual display. This switch is off by default and does not change Root settings for normal app launch or file systems.

The Root branch has been verified on the isolated virtual display of TB710FU; the demoted comparison on that device was affected by system hooks, so the actual fallback chain on non-Root devices still needs verification. When execution times out or the result is unknown, other backends are not retried automatically. Restricted shortcuts may still be unavailable without Root or helper APK capability.

2. **App new-window detection and compatibility**

The program detects newly opened or reopened app windows through the device task stack and creates separate mirror windows for them. Multi-window tested in WPS Office and Microsoft Edge, and mini-program windows in WeChat, QQ, Alipay, etc. showed no issues so far. If you find a problem, please [open an issue](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues).

This feature is enabled by default and can be disabled in "Settings → Compatibility → Try responding to new window creation"; when disabled, new app windows stay in the original mirror window. Normal closing deletes the corresponding task; to keep the page, use "Move to background".

"Settings → Compatibility → Mirroring and window → Reduce resolution when the encoder is constrained" is enabled by default: when the encoder is constrained, the target virtual-display resolution and app layout are preserved and only the video stream is scaled down proportionally before retrying (subject to encoder pixel-alignment requirements). Disabling it keeps the original encoder-constraint fallback behavior, which may change virtual-display layout and aspect ratio. Changes take effect in newly opened mirror sessions.

> Currently the core features have mainly been tested on Redmi Note 15 Pro+ (codename fluorite) and Lenovo Xiaoxin Pro GT (codename TB710FU),  
> and sndcpy-related features were tested on Huawei Nova 5 (codename SEA-AL00).
>
> - Coverage is still limited. You are welcome to join the long-term [Device compatibility positive report (Chinese)](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/6) / [Device compatibility positive report (English)](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/7): these only collect positive reports of features that work normally on each device to track compatibility coverage; please open a separate issue for errors or defects.
>
> Pen and touch were mainly tested on Lenovo Xiaoxin Pro GT, and forwarding was also tested on fluorite. Because the author's pen has no standard side buttons or back buttons, those features have only automated regression tests.

## Roadmap

Next, mirroring stability and performance come first, then device interconnection capabilities. The implementation order may change based on real-world testing.

### Near Term: Performance, Compatibility, and Connectivity Foundations

| Work | Next goal | Validation focus |
| --- | --- | --- |
| Map keyboard/mouse to gamepad or touch | Add button, joystick, and touch-layout mapping to existing input mapping, preferring the ADB control channel and Android UHID. First version targets one gamepad and one active window, and pauses mapping while typing text or on manual pause | Validate Android enumerates the gamepad input device and maps buttons, hat, sticks, and triggers; latency, disconnects, and neutral reset on window switches over USB and wireless; pausing while typing and no stuck keys after resume; touch injection, coexistence with physical mouse/multi-touch, and per-app saved layouts |
| Device and audio coverage | Collect cases where features work normally across more ROMs, Android versions, ARMv7/x86/x86_64 real devices, and headset/pen combinations through the long-term compatibility positive reports ([Chinese #6](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/6) / [English #7](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues/7)); for coverage statistics only, open a separate issue for problems | Build a feature coverage matrix; validate storage read/write, read-only, disconnect cleanup, volume sync, and output switching; test tilt, side buttons, and eraser. Existing cross-compile checks are not a substitute for real-device acceptance |
| USB network sharing and port sharing | Implement local port mapping (default `adb reverse`, with port ranges and custom mappings as needed); implement a Root virtual NIC that provides host network access over USB ADB | For port mapping, validate same/different-port forwarding, port conflicts, and disconnect cleanup; for the virtual NIC, validate TUN creation and cleanup, IPv4 forwarding, coexistence with system Wi‑Fi routing, and restoring the original network after abnormal exit |

### Later: Input and Desktop Interconnection

| Work | Goal and scope |
| --- | --- |
| Phone notification sync | Windows presentation, app names, updates, deduplication and removal are integrated. Root supports rich bodies and original notification actions. Clicking a Windows notification creates or reuses an app mirror window and sends the original action to that virtual display. A helper APK notification-access path remains planned; replies, read-state sync and history archiving are not included |
| Mirror-window drag and drop | Convert text dropped into a window and shared files into content usable on the device, distinguish local paths in emulated disks from SMB access entry points, and clearly show results |
| App shortcut launch | Validate available launch APIs and execution identities, improve messages for non-exported component launch failures, and distinguish normal-permission vs Root-enabled capabilities |
| Optional unified Android helper app | Evaluate centralizing capabilities that genuinely need app identity into one on-demand helper APK with unified deployment and authorization; the existing ADB shell service continues to handle mirroring, input, and other already-supported capabilities |
| [Postponed] GPU video-frame passthrough | Zero-copy aims to remove CPU pixel copies between decoding and presentation. It is not currently the main performance bottleneck. The main benefit is lower per-frame latency and CPU usage, but end-to-end changes are complex with compatibility risks, so it is postponed |

## Support This Project

While testing the new-window response feature, due to WeChat's delayed response, I accidentally opened a low-quality short-drama mini-program and stayed there for several minutes; my browsing history was polluted, and interest recommendations on every platform collapsed...

If this project has helped you, or you sympathize with the author's mental damage and work injury from that incident, please click **Star** in the top-right corner for a little comfort!

## Building from Source

> This project has complicated dependencies and a relatively painful build. Even on the author's PC, a fully clean build with 32 threads takes close to ten minutes; on GitHub CI it takes about 15 minutes with an effective cache and close to 20 minutes without one.
>
> Therefore, using the preconfigured GitHub CI is recommended. If you must build locally (for development), follow the configuration below.
>
> Build complexity will be reduced later, which will also help possible future cross-platform work.

| Item | Requirement |
|---|---|
| Operating system | Windows 10 / 11 64-bit |
| Qt | Qt 6.11.1 (`llvm-mingw_64` kit, Clang 17) |
| Multimedia library | FFmpeg (must include `libavcodec` and `libavutil`) |
| Helper-service toolchain | Go 1.26+, JDK 8+ |
| Build tools | CMake 3.19+, Ninja |

> Theoretically, Qt versions between 6.5 and 6.11.1 *should* build. Qt 6.11.0 builds, but has obvious popup rendering issues: context menus and other popup controls show abnormal gray edges.
>
> In short, using 6.11.1 directly is recommended.

```powershell
# Adjust to your actual installation paths
$env:PATH = "F:\Qt\6.11.1\llvm-mingw_64\bin;F:\Qt\Tools\llvm-mingw1706_64\bin;F:\Qt\Tools\Ninja;F:\Qt\Tools\CMake_64\bin;" + $env:PATH

cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
      -DCMAKE_PREFIX_PATH=F:/Qt/6.11.1/llvm-mingw_64 `
      -DCMAKE_MAKE_PROGRAM=F:/Qt/Tools/Ninja/ninja.exe

cmake --build build-release
```

### Test Configuration

#### Optional Real-Device Regression

Run on Windows with an authorized test device. The PowerShell examples below assume `build/desktop-debug` is configured and Qt and adb are in PATH. Replace `$wifi` and `$usb` with the wireless address and USB serial of the same device from `adb devices`.

```powershell
cmake --build build/desktop-debug --target scrcpy_tunnel_test
./build/desktop-debug/scrcpy_tunnel_test.exe (Get-Command adb).Source $usb
./smb/test-share.ps1 -Serial $wifi -DriveSwitch -DisconnectWireless
./smb/test-share.ps1 -Serial $wifi -DriveSwitch -DisconnectWireless -UsbSerial $usb
```

The mirroring test temporarily occupies this reverse endpoint and checks forward connection establishment, video and control channels, and mapping cleanup on exit. The last two commands **disconnect the specified wireless ADB connection**; end other sessions on that connection first. The script uses two isolated directories to verify drive-letter reuse and old-handle invalidation, and restores the wireless connection at the end. Real-device tests do not run automatically with CTest.

#### Local Test Data

Some tests validate against real text output from local adb (device serial numbers, wireless debugging addresses). These values vary by user and are not committed, so create `testconfig.local` in the repository root:

```ini
# Target device adb serial, USB or wireless
adb_gone_serial=<device serial>

# Wireless debugging address, in IP:port form
adb_gone_tcp_serial=192.168.1.5:5555
```

Lines starting with `#` or `;` are comments; blank lines and unrecognized keys are ignored. The environment variable `RS4A_TESTCONFIG` can point to another path. If the file is missing or lacks the keys above, related tests exit with code 2 and print instructions for creating it.

## License

The project's **original code** is released under the **Apache License 2.0**; see [LICENSE](LICENSE) for the full text and [NOTICE](NOTICE) for copyright and third-party attribution.

Third-party components, distributed payloads, and the patches applied to them remain under their original licenses and are not relicensed with the project's original code:

| Component | License | Notes |
| --- | --- | --- |
| ElaWidgetTools | MIT | Includes `third_party/ElaWidgetTools` and the modification patch `patches/ela-qt611.patch` |
| scrcpy | Apache-2.0 | Includes `patches/scrcpy-*.patch` and the modified server `third_party/scrcpy/scrcpy-server-v4.1`; modifications were made by this project and are recorded in the corresponding patches |
| sndcpy | MIT | Distributed payload `third_party/sndcpy-payload/sndcpy.apk` |
| pinyin-data | MIT | Offline pronunciation dictionary embedded in the program |
| go-smb-server | MIT | Includes local modifications in `smb/server-dep` |
| go-fuse | New BSD | FUSE library used by the emulated-disk client |
| Go runtime, x/sys, x/crypto | BSD-3-Clause | Runtimes and standard libraries for helper programs |
| Qt 6.11.1 | LGPLv3 | Used by this project under LGPLv3, distributed as dynamically linked DLLs |
| FFmpeg | LGPLv2.1+ | Custom minimal build with GPL components disabled, distributed as dynamically linked DLLs |

License texts are shipped in the `licenses/` and `smb/` directories of the distribution; sources and details for each component are listed under "Components Distributed with the Program" below.

All original code in the current repository—including original code carried forward from earlier releases—is licensed under **Apache-2.0**. Historical releases up to and including `v0.3.6` were distributed under **GPLv3**, and the GPLv3 rights already granted to recipients of those versions remain in effect.

## Credits, References, and Acknowledgments

### Components Distributed with the Program

- **[pinyin-data](https://github.com/mozillazg/pinyin-data)** (MIT, 0.16.1, commit `056e333e26926c3f532519264ec32a6c71aafed2`): offline Chinese character pronunciation dictionary embedded as a program resource; app search supports full-pinyin prefixes, initials prefixes, and polyphonic candidates without jieba or an extra runtime. The conversion cache keeps at most 1024 names. It matches candidate pronunciations rather than disambiguating by word, so polyphonic mismatches are possible; the license is output with the installation under `licenses/pinyin-data/`.

- **[ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools)** (MIT): Fluent-style Qt widget library.
- **[Genymobile/scrcpy](https://github.com/Genymobile/scrcpy)** (Apache-2.0): screen mirroring protocol and server.
- **[rom1v/sndcpy](https://github.com/rom1v/sndcpy)** (MIT): Android 10 audio forwarding.
- **[go-smb-server](https://github.com/sonroyaalmerol/go-smb-server)** (MIT): SMB server based on upstream commit `d07dc723a292`; local modifications cover Android storage access, Windows client compatibility, and read-only control.
- **[go-fuse](https://github.com/hanwen/go-fuse/tree/v2.12.1)** (New BSD): user-space FUSE library used for Android emulated disks; the build copy adds a 32-bit Linux splice return-type compatibility fix (`cmake/PrepareGoFuse.cmake`), while the module cache stays unchanged.
- **Go runtime and x/sys, x/crypto** (BSD-3-Clause): runtimes and standard libraries for helper programs.
- **[Qt 6.11.1](https://www.qt.io/)** (LGPLv3 / GPLv3 / commercial; used by this project under LGPLv3): UI, network, multimedia, and SQL runtime libraries, distributed as dynamically linked DLLs.
- **[FFmpeg](https://ffmpeg.org/)** (LGPLv2.1+): custom minimal H.264 / H.265 decoding libraries built with GPL components disabled, distributed as dynamically linked DLLs.

License texts are in the `licenses/` and `smb/` directories of the distribution; versions are based on each module's `go.mod` and the `go version -m` output of the built artifacts.

### Platform and Design References

- **Android Open Source Project**: Compared against vold's stub-volume implementation and the system storage service mount flow to verify deferred scanning during lock screen, volume registration, document-root discovery, and revocation. RSA calls ROM-provided interfaces on the device. [vold VolumeManager](https://android.googlesource.com/platform/system/vold/+/refs/heads/main/VolumeManager.cpp) · [Android 16 StorageManagerService](https://android.googlesource.com/platform/frameworks/base/+/android16-release/services/core/java/com/android/server/StorageManagerService.java)
- **LineageOS project**: Compared stub-volume mounting and ExternalStorageProvider handling of volume names, visibility, and ejection against lineage-23.0 sources during debugging. [StubVolume.cpp](https://github.com/LineageOS/android_system_vold/blob/lineage-23.0/model/StubVolume.cpp) · [ExternalStorageProvider.java](https://github.com/LineageOS/android_frameworks_base/blob/lineage-23.0/packages/ExternalStorageProvider/src/com/android/externalstorage/ExternalStorageProvider.java)
- **Cygwin project**: Its user guide notes on drive letters, path mapping, and symbolic links informed how Windows storage is presented in a single directory tree. RSA's read-only directory service is implemented in Go and does not require Cygwin at runtime. [Cygwin User's Guide, Chapter 3](https://cygwin.com/cygwin-ug-net/using.html)
- **dsh-Go project**: Its background-display implementation resolved independent app-window display issues on some vendor ROMs, such as incorrect rendering, zero window size, and floating-window borders. RSA referenced that approach for similar compatibility issues in virtual-display app windows without using its code. [dsh-Go](https://github.com/ccch1mneyyy/dsh-Go)

<style>
.media-card {
  max-width: 720px;
  margin: 0 auto;
}
.media-card img {
  display: block;
  width: 100%;
  height: auto;
}
.media-card .desc {
  margin: 8px 0 0;
  color: #888;
  font-size: 14px;
  line-height: 1.5;
  text-align: center;
}    
</style>
