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

- **桌面镜像**：基于 scrcpy 传输协议，使用 FFmpeg 解码，支持 H.264 / H.265 的硬件与软件解码。
- **应用独立窗口**：可将指定 Android 应用单独投射为独立的 Windows 窗口，与整机镜像同时运行，互不影响，每个窗口可独立缩放和全屏。窗口显示应用名称和图标；图标未加载时使用默认图标。Windows 任务栏按应用包名分组。
- **响应应用新建窗口**：应用自己新开窗口时（例如微信中打开小程序、Edge 新建窗口），桌面上补一路对应的镜像窗口。判定基于设备任务栈快照，属于启发式行为，默认开启，可在「设置 → 兼容性 → 尝试响应窗口创建功能」关闭；关闭后新窗口仍在原窗口中显示。
- **窗口状态记忆**：按设备和应用分别记录窗口尺寸与位置，于下次打开时恢复。

### 声音转发

- **按系统版本自动选择链路**：
  - Android 11 及以上：使用 scrcpy 原生音频通道，48000 Hz 立体声 16 位 PCM。
  - Android 10：使用 sndcpy 链路，由程序自动完成安装与授权引导。
- **随窗口启停**：在兼容的设备上，桌面镜像窗口关闭或最小化时释放音频设备，恢复时重新建立连接。

### 键盘与鼠标输入

- **抑制手机软键盘**：在镜像窗口中操作时，通过 UHID 注册虚拟硬件键盘，避免手机端弹出软键盘遮挡画面；窗口失去焦点时立即注销，手机输入法随之恢复。
- **支持本地输入法**：可在镜像窗口内使用 Windows 输入法输入文本。

### 双向存储访问

- **手机存储挂载为电脑盘符（Android → Windows）**
  - 将手机存储目录（默认 `/sdcard`）映射为 Windows 资源管理器中的网络驱动器。
  - 传输全程使用 SMB 3 加密，并做路径与访问权限校验。
    - 为 SMB 2.1 提供有限的只读支持。
  - 可在资源管理器中直接浏览、复制和编辑文件。
  - Android 符号链接以 Windows 重解析点呈现，可读取目标并访问共享根内的链接；目录链接在资源管理器中显示为带箭头的文件夹。断链、循环和越界链接仍可识别。
  - 默认开启「命名空间写入」：允许在 Windows 端创建、删除、改名和修改链接（`mklink`，仅限共享根内的相对目标）。关闭后只能修改已有文件内容。
- **电脑目录共享给手机（Windows → Android）**
  - 提供了 2 种方式将电脑目录共享给手机：
    - **SMB 服务**：配置多个本地目录节点，手机端使用任意支持 SMB 的文件管理器连接；支持当前 Windows 账户、固定凭据或单次随机密码。
    - **模拟磁盘（需 Root）**：经 Root 授权后，在 Android 中注册名为 `Windows` 的公共存储卷（Stub Volume），系统自带文件管理器可直接访问电脑目录。
  - **访问边界**：限制路径逃逸，未授权的写操作会被拒绝，断线后自动清理连接及活动卷，并保留写入屏障。

### 设备发现与状态

- 支持 USB 有线调试与 Wi-Fi 无线连接。
- 通过 mDNS（DNS-SD）自动发现开启无线调试的设备，并提供图形化配对码连接流程。
- 显示设备型号、电量、USB 链路速率，并以图表实时展示传输带宽。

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

## 使用说明

### 连接设备

**USB 连接**

1. 在手机上开启「设置 → 开发者选项 → USB 调试」。
2. 连接数据线，在手机弹出的授权窗口中选择允许。
3. 设备会出现在 RSA 的设备列表中。

**Wi-Fi 连接**

1. 手机与电脑连接同一局域网。
2. 在手机开发者选项中开启「无线调试」。
3. 设备会通过 mDNS 自动出现在列表中；点击配对按钮并输入配对码即可连接。
   - 如果确实没有自动发现，可以尝试手动输入设备的 IP 地址与端口进行连接。

### 启动镜像

- **整机镜像**：在设备卡片中点击「启动投屏」，即可打开设备画面窗口，可使用电脑鼠标和键盘操作。
- **应用独立窗口**：展开设备卡片的应用列表，双击任意应用，即可将其投射为独立窗口。

### 挂载手机存储为电脑盘符

1. 展开设备卡片中的「挂载文件系统」抽屉。
2. 确认挂载路径（默认为 `/sdcard`）。
3. 点击「挂载」。
4. 挂载成功后会自动分配盘符，在 Windows「此电脑」中即可看到对应网络驱动器。

### 共享电脑目录给手机

**方式一：SMB 服务（无需 Root）**

1. 进入「设置 → 投屏与设备 → 电脑文件系统共享设置」。
2. 在节点编辑器中添加要共享的本地目录，例如节点名 `work` 对应 `D:\WorkProjects`。
3. 启动共享后，在手机端使用支持 SMB 的文件管理器连接 RSA 显示的地址与端口。

**方式二：模拟磁盘（需 Root）**

1. 先按上面的步骤配置节点。
2. 在设备页点击「挂载模拟磁盘」并授权 Root。
3. 手机系统文件管理器中将出现名为 `Windows` 的存储卷。

模拟磁盘的卷标识保存在手机的 Root 私有目录中，同一设备重新挂载时保持不变；会话令牌仍每次随机生成。挂载期间会在文件系统下方设置只读屏障，断开后保留屏障以拒绝向原路径写入；屏障在设备重启后消失。需要更换标识时，先卸载模拟磁盘，再在设备页选择「重置模拟磁盘标识」并确认；重置后以前保存的卷路径和文档记录可能失效，旧标识的屏障会保留到重启。若残留卷无法确认归属，程序会拒绝自动清理并报告错误；升级时请先关闭旧版模拟磁盘会话。

设备页的「自动清理挂载点」默认关闭。半选时，挂载前只清理不含文件或其他非目录条目的残留目录；发现文件时会报告数量并停止挂载。全选时，挂载前会删除已确认归属的残留目录及其中的文件，请先确认数据不再需要。该设置在确认风险后保存，后续挂载会继续使用。

异常断连后若系统仍显示残留卷，可先停止模拟磁盘会话，再使用设备页的「强制清理残留卷」。此操作仅处理能确认属于本程序的卷，不删除共享文件，并保留只读保护层；如果异常中断留下了多个同标识的残留卷，会先逐个销毁再清理目录，无需重启手机。

## 使用提示

- **软键盘**：镜像窗口获得焦点时手机软键盘不弹出；切出窗口或最小化后，手机输入法恢复正常，无需手动切换。
- **声音**：
  - Android 11 及以上直接使用系统原生 PCM 流。
  - Android 10 首次使用时会自动安装音频辅助服务（[sndcpy](third_party/sndcpy-payload/LICENSE)），请在手机端允许「开始录制或投射」。
  - 声音仅在桌面镜像窗口打开时转发。
- **安全**：
  - 手机存储挂载使用 SMB 3 加密，并拒绝越权路径访问。
  - 共享电脑目录时可启用只读模式。

## 已知限制

1. **应用快捷方式只能展示，无法启动**

点击列表中的应用快捷方式（例如 Edge 的「新建 InPrivate 选项卡」任务）会失败，`adb` 返回退出码 255。该快捷方式对应的 Activity 未导出，而 `adb shell` 以 shell 用户（uid 2000）身份执行 `am start`，无权启动其他应用的未导出组件，系统因此抛出 `SecurityException: ... not exported`。

该问题需要修改服务端或启动方式，暂时没有绕开办法。请等待后续版本的更新。

2. **符号链接管理**

目前不能通过 SMB 创建符号链接。

3. **「响应应用新建窗口」是启发式判定**

程序每 600 毫秒读取一次设备任务栈，把「窗口自己的根任务之外新出现的根任务」和「重新变为可见的既有根任务」视为新窗口。返回键等导航操作、以及应用复用后台任务，都可能让隐藏的任务重新可见，因而同样会触发补窗；采样间隔内出现又消失的变化则可能被漏掉。补出的窗口关闭时，系统会删除该窗口范围内的任务，其中的页面与导航记录不会保留。

该行为因应用、系统版本和厂商实现而异，可通过「设置 → 兼容性 → 尝试响应窗口创建功能」关闭；关闭后应用新建的窗口仍在原镜像窗口中显示。

「设置 → 兼容性 → 投屏与窗口 → 在编码器受限的情况下降低分辨率」默认开启：编码受限时保留目标虚拟屏分辨率与应用布局，仅等比缩小视频流后重试（受编码器像素对齐要求影响）。关闭则沿用原来的编码约束回退行为，虚拟屏布局及比例可能改变。修改后在新打开的投屏会话生效。

## 支持这个项目

在实测响应窗口创建功能期间，由于微信响应延迟，意外点开了一个低质短剧小程序并停留数分钟，导致浏览记录被污染，各平台的兴趣推荐直接沦陷……

如果本项目帮到了你，或者你同情作者因此遭受的精神暴击与工伤，欢迎点亮右上角的 **Star** 给予一点安慰！

## 从源码构建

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

设计说明与协议文档见 [`docs/`](docs/) 目录。

### 测试配置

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
- **[go-fuse](https://github.com/hanwen/go-fuse/tree/v2.12.1)**（New BSD）：FUSE 用户态文件系统库，用于 Android 模拟磁盘。
- **Go 运行时及 x/sys、x/crypto**（BSD-3-Clause）：辅助程序的运行时与标准库。

许可证原文位于发行包的 `smb/` 目录；版本依据为各模块的 `go.mod` 与成品的 `go version -m` 输出。

### 平台与设计参考

- **Android Open Source Project**：对照 vold 的 stub 卷实现及系统存储服务的挂载流程，验证了锁屏推迟扫描、卷注册、文档根发现和撤销。RSA 在设备上调用 ROM 提供的接口。[vold VolumeManager](https://android.googlesource.com/platform/system/vold/+/refs/heads/main/VolumeManager.cpp) · [Android 16 StorageManagerService](https://android.googlesource.com/platform/frameworks/base/+/android16-release/services/core/java/com/android/server/StorageManagerService.java)
- **LineageOS 项目**：调试中对照了 lineage-23.0 源码里的 stub 卷挂载，以及 ExternalStorageProvider 对卷名、可见性与弹出的处理。[StubVolume.cpp](https://github.com/LineageOS/android_system_vold/blob/lineage-23.0/model/StubVolume.cpp) · [ExternalStorageProvider.java](https://github.com/LineageOS/android_frameworks_base/blob/lineage-23.0/packages/ExternalStorageProvider/src/com/android/externalstorage/ExternalStorageProvider.java)
- **Cygwin 项目**：用户指南中关于盘符、路径映射和符号链接的说明，为评估如何在单个目录树中呈现 Windows 存储提供了参考。RSA 的只读目录服务使用 Go 实现，运行时无需安装 Cygwin。[Cygwin 用户指南，第 3 章](https://cygwin.com/cygwin-ug-net/using.html)
- **dsh-Go 项目**：其后台屏（background display）实现解决了部分厂商 ROM 上独立应用窗口显示不正确、窗口尺寸为 0、出现浮窗边框的问题。RSA 在虚拟屏应用窗口中处理同类兼容问题时参考了这一做法，未使用其代码。[dsh-Go](https://github.com/ccch1mneyyy/dsh-Go)
