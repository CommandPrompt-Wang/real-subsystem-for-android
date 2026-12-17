# Real Subsystem for Android™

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
- **响应应用新建窗口**：应用自己新开窗口时（例如微信中打开小程序、Edge 新建窗口），桌面上补一路对应的镜像窗口。通过设备任务栈识别新窗口，默认开启，可在“设置 → 兼容性 → 尝试响应窗口创建功能”关闭；关闭后新窗口仍在原窗口中显示。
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

音频路由中提供“同步系统音量”（默认开启）：本机播放跟随 Android 媒体音量，优先使用系统分贝曲线，旧设备可按音量索引估算；关闭后按 100% 基准播放。播放器自身增益和 Windows 音量仍然有效，此开关不改写 Android 实际音量。

### 键盘与鼠标输入

- **抑制手机软键盘**：在镜像窗口中操作时，通过 UHID 注册虚拟硬件键盘，避免手机端弹出软键盘遮挡画面；窗口失去焦点时立即注销，手机输入法随之恢复。
- **支持本地输入法**：可在镜像窗口内使用 Windows 输入法输入文本。
- **输入映射**：在“设置 → 投屏与设备 → 输入映射”中，为鼠标、笔和触摸选择输出类型。每个输入最多连接一个输出，允许多个输入汇到同一输出；断开连线可禁用该输入。修改全局保存并立即生效，切换时释放旧输出，正在进行的手势需抬起后重新按下。多个输入共用鼠标或笔时，由先按下的输入持有指针；触摸输出保留独立触点，最多 10 指。黄色连线可悬停或轻点查看能力缺失说明。
- **触摸屏输入**：整机投屏和应用虚拟屏窗口可传递最多 10 个触点，支持多指操作并传递设备报告的压力。失焦、隐藏窗口或取消触摸时释放未抬起的触点。远程桌面软件须支持原生多点触摸转发。

触摸输入已通过本机十指接收、全部抬起归零及 Android 应用实际操作验证；Notein 场景中的合成鼠标重复转发问题已修复并复测。

- **原生触控笔**：接收 Qt 笔事件，通过配套服务端以 Android 笔或橡皮擦类型注入，传递位置、压力、倾斜、悬停和侧键。窗口失焦、隐藏或笔离开感应范围时释放状态。数据取决于笔设备和远程软件实际提供的能力；笔身旋转暂不传递。已通过本机事件回归、Android 16 控制通道及 Notein 实际操作验证。

本机真实笔输入与压感已由用户验证；笔点击导致菜单重复触发的问题已修复并复测。当前测试笔不支持倾斜和侧键，相关字段及橡皮擦只有自动化或通道验证，仍需相应硬件实测。

<div class="media-card">
  <img
    src="assets/img/local-ime.png"
    alt="在 Android 文件管理器中使用 Windows 本机输入法"
  />
  <p class="desc">
    使用 Windows 原生输入法
  </p>
</div>

投屏窗口返回按钮右侧提供“旋转屏幕”按钮（Sync 图标），分别操作当前主屏或应用虚拟屏。旋转后普通窗口尽量保持内容区高度，按新画面比例调整宽度；受桌面边界及最小尺寸限制时等比调整，最大化或全屏保持原状态。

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
  - **打开设备 Shell**：选中在线设备后可点击“打开 Shell”，在独立 Windows 控制台打开可交互的 ADB Shell。若设备当前有活动的模拟磁盘挂载，Shell 内提供 `pcpath <Windows 绝对路径>`，将路径转换为对应 Android 卷内路径；转换不访问目标文件，目标是否存在由后续命令判断。映射仅取自启动 Shell 时已挂载的卷与节点，停止对应挂载前会关闭关联 Shell；普通 Shell 不会自动挂载模拟磁盘，SMB 共享也不提供 `pcpath` 映射。启动横幅可通过 `RS4A_NOBANNER=1` 关闭。当前仅 Windows 提供 Shell 启动脚本。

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

除模拟磁盘外，其余功能均不需要 Root。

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

- **软键盘**：镜像窗口获得焦点时手机软键盘不弹出；切出窗口或最小化后，手机输入法恢复正常，无需手动切换。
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

程序通过设备任务栈识别应用新建或重新打开的窗口，并为其创建独立的镜像窗口。已测试 WPS Office、Microsoft Edge 的多窗口，以及微信、QQ、支付宝等应用的小程序窗口，暂未发现问题。如有问题，请[报告 Issue](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues)。

此功能默认开启，可在“设置 → 兼容性 → 尝试响应窗口创建功能”关闭；关闭后，应用新建的窗口仍在原镜像窗口中显示。普通关闭会删除对应窗口的任务；需要保留页面时，可使用“切到后台”。

“设置 → 兼容性 → 投屏与窗口 → 在编码器受限的情况下降低分辨率”默认开启：编码受限时保留目标虚拟屏分辨率与应用布局，仅等比缩小视频流后重试（受编码器像素对齐要求影响）。关闭则沿用原来的编码约束回退行为，虚拟屏布局及比例可能改变。修改后在新打开的投屏会话生效。

> 目前该项目核心功能仅主要在红米 Redmi Note 15 Pro+（代号 fluorite）和联想平板小新 Pro GT（代号 TB710FU）测试过，  
> sndcpy 相关功能曾在华为 Nova 5（代号 SEA-AL00）测试过。
>
> - 理论上这三家的“私有问题”已覆盖了一大类情况，如仍有问题，请[报告 Issue](https://github.com/CommandPrompt-Wang/real-subsystem-for-android/issues)
>
> 笔与触摸主要在联想平板小新 Pro GT 测试，转发亦在 fluorite 测试，由于作者的书写笔没有标准侧键和背键，因此相关功能仅完成自动化回归测试。

## 路线图

接下来优先处理投屏稳定性与性能，再扩展设备互联能力。具体实施顺序随实测结果调整。

### 已修复

- **虚拟屏间歇性卡顿**（2026-12-17）：根因是音频播放、混音和声卡写入此前运行在图形界面线程，音频首包或调度抖动会长时间占用事件循环，导致投屏帧成批延迟；关闭声音后卡顿同步消失。已将音频输出移至独立工作线程，保留原有物理路由判据，并修复输出重建期间在本机与端机之间来回切换的问题。`audio_output_probe --jitter` 自动回归通过。

### 近期：性能与兼容性

| 工作 | 下一步目标 | 验证重点 |
| --- | --- | --- |
| 投屏帧路径优化 | 直接以 NV12 两平面（Y + UV）上传 OpenGL 并在着色器中转换，省去 CPU 重打包；复用硬件回读缓冲，避免每帧重新分配 | 保持 D3D11VA / 软件回退 / CPU 模式颜色一致；对比解码线程耗时、CPU 占用与资源占用。先做低风险优化，暂不改呈现架构 |
| 设备与音频覆盖 | 补充 ARMv7、x86、x86_64 的实际设备验证，以及更多 Android 版本、耳机和笔设备组合 | 验证存储读写、只读、断线回收、音量同步与输出切换；补测倾斜、侧键和橡皮擦。已有交叉编译检查不替代真机验收 |

### 后续：输入与桌面互联

| 工作 | 目标与范围 |
| --- | --- |
| 键鼠映射为手柄或触摸 | 在现有输入映射上加入按键、摇杆及触摸布局，优先复用 ADB 控制通道和 Android UHID。首版面向单手柄、单活动窗口，并提供输入文本时暂停映射及手动暂停操作 |
| 手机通知同步 | 将手机通知增量接入 Windows 通知，处理同一通知的更新与去重。首阶段仅做手机 → 电脑，不包含回复、已读回传或通知历史归档 |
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

本项目以 **GNU 通用公共许可证第三版（GPLv3）** 发布，全文见 [LICENSE](LICENSE)。

同时提供一份中文参考译本 [LICENSE.zh-CN.md](LICENSE.zh-CN.md)。该译本为社区维护的非官方翻译，**仅供参考，不具有法律效力**；实际条款与法律效力一律以英文原版 [LICENSE](LICENSE) 为准。

## 引用、参考与致谢

### 随程序分发的组件

- **[pinyin-data](https://github.com/mozillazg/pinyin-data)**（MIT，0.16.1，提交 `056e333e26926c3f532519264ec32a6c71aafed2`）：离线汉字读音词典，嵌入程序资源；应用搜索支持全拼前缀、首字母前缀及多音字候选，无需 jieba 或额外运行时。转换缓存最多保留 1024 个名称。采用候选读音匹配而非词语消歧，可能出现多音字误匹配；许可证随安装输出到 `licenses/pinyin-data/`。

- **[ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools)**（MIT）：Fluent 风格 Qt 控件库。
- **[Genymobile/scrcpy](https://github.com/Genymobile/scrcpy)**（Apache-2.0）：屏幕镜像协议与服务端。
- **[rom1v/sndcpy](https://github.com/rom1v/sndcpy)**（MIT）：Android 10 音频转发。
- **[go-smb-server](https://github.com/sonroyaalmerol/go-smb-server)**（MIT）：SMB 服务端，基于上游提交 `d07dc723a292`；本地修改覆盖 Android 存储访问、Windows 客户端兼容与只读控制。
- **[go-fuse](https://github.com/hanwen/go-fuse/tree/v2.12.1)**（New BSD）：FUSE 用户态文件系统库，用于 Android 模拟磁盘；构建副本补充了 32 位 Linux 的 splice 返回类型兼容修正（`cmake/PrepareGoFuse.cmake`），共享模块缓存保持原样。
- **Go 运行时及 x/sys、x/crypto**（BSD-3-Clause）：辅助程序的运行时与标准库。

许可证原文位于发行包的 `smb/` 目录；版本依据为各模块的 `go.mod` 与成品的 `go version -m` 输出。

### 平台与设计参考

- **Android Open Source Project**：对照 vold 的 stub 卷实现及系统存储服务的挂载流程，验证了锁屏推迟扫描、卷注册、文档根发现和撤销。RSA 在设备上调用 ROM 提供的接口。[vold VolumeManager](https://android.googlesource.com/platform/system/vold/+/refs/heads/main/VolumeManager.cpp) · [Android 16 StorageManagerService](https://android.googlesource.com/platform/frameworks/base/+/android16-release/services/core/java/com/android/server/StorageManagerService.java)
- **LineageOS 项目**：调试中对照了 lineage-23.0 源码里的 stub 卷挂载，以及 ExternalStorageProvider 对卷名、可见性与弹出的处理。[StubVolume.cpp](https://github.com/LineageOS/android_system_vold/blob/lineage-23.0/model/StubVolume.cpp) · [ExternalStorageProvider.java](https://github.com/LineageOS/android_frameworks_base/blob/lineage-23.0/packages/ExternalStorageProvider/src/com/android/externalstorage/ExternalStorageProvider.java)
- **Cygwin 项目**：用户指南中关于盘符、路径映射和符号链接的说明，为评估如何在单个目录树中呈现 Windows 存储提供了参考。RSA 的只读目录服务使用 Go 实现，运行时无需安装 Cygwin。[Cygwin 用户指南，第 3 章](https://cygwin.com/cygwin-ug-net/using.html)
- **dsh-Go 项目**：其后台屏（background display）实现解决了部分厂商 ROM 上独立应用窗口显示不正确、窗口尺寸为 0、出现浮窗边框的问题。RSA 在虚拟屏应用窗口中处理同类兼容问题时参考了这一做法，未使用其代码。[dsh-Go](https://github.com/ccch1mneyyy/dsh-Go)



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
