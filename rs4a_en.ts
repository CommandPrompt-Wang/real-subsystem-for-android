<?xml version='1.0' encoding='utf-8'?>
<TS version="2.1" language="en" sourcelanguage="zh_CN">
<context>
    <name>HomePageContent</name>
    <message>
        <location filename="ui/homepage.ui" line="+6" />
        <source>连接到设备</source>
        <translation>Connect to device</translation>
    </message>
    <message>
        <location line="+31" />
        <source>添加设备</source>
        <translation>Add device</translation>
    </message>
    <message>
        <location line="+26" />
        <source>添加</source>
        <translation>Add</translation>
    </message>
</context>
<context>
    <name>LogPageContent</name>
    <message>
        <location filename="ui/logpage.ui" line="+14" />
        <source>运行状况</source>
        <translation>Status</translation>
    </message>
    <message>
        <location line="+38" />
        <source>就绪。</source>
        <translation>Ready.</translation>
    </message>
    <message>
        <location line="+23" />
        <source>复制全部</source>
        <translation>Copy all</translation>
    </message>
    <message>
        <location line="+7" />
        <source>清空</source>
        <translation>Clear</translation>
    </message>
</context>
<context>
    <name>MirrorPageContent</name>
    <message>
        <location filename="ui/mirrorpage.ui" line="+14" />
        <source>投屏</source>
        <translation>Mirroring</translation>
    </message>
    <message>
        <location line="+21" />
        <source>桌面</source>
        <translation>Desktop</translation>
    </message>
    <message>
        <location line="+23" />
        <source>启动</source>
        <translation>Start</translation>
    </message>
    <message>
        <location line="+25" />
        <source>应用</source>
        <translation>Apps</translation>
    </message>
    <message>
        <location line="+23" />
        <source>刷新</source>
        <translation>Refresh</translation>
    </message>
    <message>
        <location line="+19" />
        <source>搜索应用名或包名</source>
        <translation>Search app name or package</translation>
    </message>
    <message>
        <location line="+7" />
        <source>排序</source>
        <translation>Sort</translation>
    </message>
</context>
<context>
    <name>rs4a</name>
    <message>
        <location filename="main.cpp" line="+185" />
        <source>同步写入程序日志。</source>
        <translation>Write program logs synchronously.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>临时开启逗号分隔的调试日志，例如 D_IME,D_DEVICE。</source>
        <translation>Temporarily enable comma-separated debug logs, e.g. D_IME,D_DEVICE.</translation>
    </message>
    <message>
        <location line="+18" />
        <source>无法同步写入日志（%1）</source>
        <translation>Unable to write logs synchronously (%1)</translation>
    </message>
    <message>
        <location filename="ui/homepage.cpp" line="+85" />
        <source>创建符号链接</source>
        <translation>Creating symbolic links</translation>
    </message>
    <message>
        <location line="+0" />
        <source>&lt;p&gt;RSA 支持读取和创建符号链接。在默认 Windows 权限配置下，非提权进程缺少&lt;a href="https://learn.microsoft.com/en-us/previous-versions/windows/it-pro/windows-10/security/threat-protection/security-policy-settings/create-symbolic-links"&gt;SeCreateSymbolicLinkPrivilege&lt;/a&gt;，即使开启开发者模式，也可能无法在挂载盘上创建符号链接。&lt;/p&gt;&lt;p&gt;提权进程通常看不到普通进程映射的盘符。&lt;a href="https://learn.microsoft.com/zh-cn/troubleshoot/windows-client/networking/mapped-drives-not-available-from-elevated-command"&gt;EnableLinkedConnections&lt;/a&gt; 可以让关联的登录会话共享映射。想避免修改系统设置，可以以管理员身份重启 RSA，再重新挂载手机文件系统。&lt;/p&gt;&lt;p&gt;Android 的 &lt;code&gt;/sdcard&lt;/code&gt; 和 &lt;code&gt;/storage/emulated/0/&lt;/code&gt; 使用 FUSE，这两个路径本身不支持创建符号链接。提升 Windows 权限也无法改变这一限制。&lt;/p&gt;</source>
        <translation>&lt;p&gt;RSA supports reading and creating symbolic links. Under default Windows permissions, non-elevated processes lack &lt;a href="https://learn.microsoft.com/en-us/previous-versions/windows/it-pro/windows-10/security/threat-protection/security-policy-settings/create-symbolic-links"&gt;SeCreateSymbolicLinkPrivilege&lt;/a&gt;, so even with Developer Mode enabled, symbolic links may not be created on the mounted drive.&lt;/p&gt;&lt;p&gt;Elevated processes usually cannot see drives mapped by a non-elevated process. &lt;a href="https://learn.microsoft.com/zh-cn/troubleshoot/windows-client/networking/mapped-drives-not-available-from-elevated-command"&gt;EnableLinkedConnections&lt;/a&gt; lets linked logon sessions share mappings. To avoid changing system settings, restart RSA as administrator and remount the phone file system.&lt;/p&gt;&lt;p&gt;Android's &lt;code&gt;/sdcard&lt;/code&gt; and &lt;code&gt;/storage/emulated/0/&lt;/code&gt; use FUSE and do not support creating symbolic links. Elevating Windows permissions cannot change this limitation.&lt;/p&gt;</translation>
    </message>
    <message>
        <location line="+49" />
        <source>数据丢失风险</source>
        <translation>Data loss risk</translation>
    </message>
    <message>
        <location line="+4" />
        <source>卸载虚拟磁盘后，部分应用可能会因为权限放开而在 /storage/{id}/Android 创建文件夹。
一般来说不会出现保存文件的情况，但是目前没有绝对的保证。
开启后，每次挂载时会直接删除目录重建。取消勾选将删除其中的文件和文件夹。
勾选下面的复选框以在删除前检查确实全为空目录，否则放弃挂载并警告。</source>
        <translation>Unmounting the virtual disk may allow some apps to create folders under /storage/{id}/Android because permissions are opened up.
Files are generally not expected to be saved, but there is currently no absolute guarantee.
When enabled, the directory is deleted and recreated on every mount. Unchecking will delete the files and folders inside.
Check the box below to verify that the directory is completely empty before deletion; otherwise mounting will be aborted with a warning.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>清理前检查空目录（可能减慢加载速度）</source>
        <translation>Check for empty directories before cleanup (may slow loading)</translation>
    </message>
    <message>
        <location line="+4" />
        <location line="+1408" />
        <location filename="ui/mainwindow.cpp" line="+217" />
        <location filename="ui/settingspage.cpp" line="+104" />
        <location line="+47" />
        <location line="+130" />
        <location line="+641" />
        <location filename="ui/widgets/confirmdialog.cpp" line="+62" />
        <location filename="ui/widgets/pairingdialog.cpp" line="+78" />
        <location filename="app/filesystemmount.cpp" line="+140" />
        <source>取消</source>
        <translation>Cancel</translation>
    </message>
    <message>
        <location line="-1406" />
        <location filename="ui/settingspage.cpp" line="-614" />
        <source>确认</source>
        <translation>Confirm</translation>
    </message>
    <message>
        <location line="+47" />
        <location line="+1" />
        <location line="+5" />
        <location filename="ui/mirrorpage.cpp" line="+523" />
        <location filename="ui/settingspage.cpp" line="+497" />
        <location line="+528" />
        <source>刷新</source>
        <translation>Refresh</translation>
    </message>
    <message>
        <location line="+52" />
        <source>如设备尚未与本机配对，请点该设备的“配对”按钮。</source>
        <translation>If the device is not paired with this PC yet, click the "Pair" button for that device.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>如尚未配对，请先在“使用无线连接”里配对。</source>
        <translation>If not paired yet, pair first in "Connect wirelessly".</translation>
    </message>
    <message>
        <location line="+2" />
        <source>如尚未配对，请先在“配对设备”区域完成配对。</source>
        <translation>If not paired yet, complete pairing in the "Pair device" section first.</translation>
    </message>
    <message>
        <location line="+152" />
        <source>就绪。</source>
        <translation>Ready.</translation>
    </message>
    <message>
        <location line="+142" />
        <source>已打开设备 Shell（含 pcpath，%1 个节点）：%2</source>
        <translation>Device Shell opened (with pcpath, %1 nodes): %2</translation>
    </message>
    <message>
        <location line="+6" />
        <source>已打开设备 Shell：%1</source>
        <translation>Device Shell opened: %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>打开设备 Shell 已取消：%1</source>
        <translation>Opening device Shell canceled: %1</translation>
    </message>
    <message>
        <location line="+12" />
        <source>设备端未提供音频（Android 10 及以下或采集失败），画面照常</source>
        <translation>Device provided no audio (Android 10 or below, or capture failed); video continues as usual</translation>
    </message>
    <message>
        <location line="+3" />
        <source>声音共享不可用：%1</source>
        <translation>Audio sharing unavailable: %1</translation>
    </message>
    <message>
        <location line="+9" />
        <source>声音共享不可用</source>
        <translation>Audio sharing unavailable</translation>
    </message>
    <message>
        <location line="+21" />
        <source>设备 Android SDK = %1</source>
        <translation>Device Android SDK = %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>读取设备 Android 版本失败（%1），按 Android 11+ 尝试声音</source>
        <translation>Failed to read device Android version (%1); trying audio as Android 11+</translation>
    </message>
    <message>
        <location line="+1" />
        <source>输出不可解析</source>
        <translation>Output could not be parsed</translation>
    </message>
    <message>
        <location line="+51" />
        <source>选择设备</source>
        <translation>Select device</translation>
    </message>
    <message>
        <location line="+4" />
        <location line="+1810" />
        <source>当前：未选择设备</source>
        <translation>Current: no device selected</translation>
    </message>
    <message>
        <location line="-1804" />
        <location line="+3062" />
        <source>打开 Shell</source>
        <translation>Open Shell</translation>
    </message>
    <message>
        <location line="-3057" />
        <location filename="ui/settingspage.cpp" line="+66" />
        <source>测试</source>
        <translation>Test</translation>
    </message>
    <message>
        <location line="+27" />
        <location filename="app/filesystemmount.cpp" line="+117" />
        <source>挂载手机文件系统</source>
        <translation>Mount phone file system</translation>
    </message>
    <message>
        <location line="+3" />
        <source>创建符号链接说明</source>
        <translation>Symbolic link help</translation>
    </message>
    <message>
        <location line="+6" />
        <location line="+835" />
        <location filename="app/filesystemmount.cpp" line="-129" />
        <source>挂载</source>
        <translation>Mount</translation>
    </message>
    <message>
        <location line="-814" />
        <source>总开关</source>
        <translation>Master switch</translation>
    </message>
    <message>
        <location line="+2" />
        <source>挂载路径</source>
        <translation>Mount path</translation>
    </message>
    <message>
        <location line="+10" />
        <source>挂载路径无效</source>
        <translation>Invalid mount path</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请输入以 / 开头的 Android 绝对路径。</source>
        <translation>Enter an absolute Android path starting with /.</translation>
    </message>
    <message>
        <location line="+12" />
        <source>使用手机上的 su 以 Root 权限挂载</source>
        <translation>Use su on the phone to mount with Root</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+677" />
        <location line="+6" />
        <source>只读</source>
        <translation>Read-only</translation>
    </message>
    <message>
        <location line="-681" />
        <source>命名空间写入</source>
        <translation>Namespace writes</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="ui/settingspage.cpp" line="-245" />
        <source>允许创建、删除、改名和修改链接。关闭后只能修改已有文件内容</source>
        <translation>Allow creating, deleting, renaming, and modifying links. When off, only existing file contents can be modified</translation>
    </message>
    <message>
        <location line="+14" />
        <location line="+1444" />
        <location filename="adb/devicecaps.cpp" line="+303" />
        <source>电脑文件系统挂载</source>
        <translation>PC file system mount</translation>
    </message>
    <message>
        <location line="-1440" />
        <location line="+806" />
        <source>开始转发</source>
        <translation>Start forwarding</translation>
    </message>
    <message>
        <location line="-773" />
        <location filename="ui/settingspage.cpp" line="-306" />
        <source>SMB 转发</source>
        <translation>SMB forwarding</translation>
    </message>
    <message>
        <location line="+3" />
        <location filename="ui/settingspage.cpp" line="+1" />
        <source>模拟磁盘</source>
        <translation>Emulated disk</translation>
    </message>
    <message>
        <location line="+2" />
        <source>需要 root 权限，可以被系统文件管理识别</source>
        <translation>Requires root; recognized by the system file manager</translation>
    </message>
    <message>
        <location line="+7" />
        <location line="+8" />
        <source>重置模拟磁盘标识</source>
        <translation>Reset emulated disk ID</translation>
    </message>
    <message>
        <location line="+1" />
        <source>重置后，手机上已保存的 Windows 卷路径和文档记录将失效。
请先卸载模拟磁盘，并确认要继续。</source>
        <translation>After resetting, saved Windows volume paths and document records on the phone will become invalid.
Unmount the emulated disk first and confirm that you want to continue.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>重置</source>
        <translation>Reset</translation>
    </message>
    <message>
        <location line="+13" />
        <source>无法重置模拟磁盘标识</source>
        <translation>Unable to reset emulated disk ID</translation>
    </message>
    <message>
        <location line="+2" />
        <source>模拟磁盘标识已重置</source>
        <translation>Emulated disk ID reset</translation>
    </message>
    <message>
        <location line="+0" />
        <source>下次挂载时将生成新标识。</source>
        <translation>A new ID will be generated on the next mount.</translation>
    </message>
    <message>
        <location line="+5" />
        <location line="+6" />
        <source>强制清理残留卷</source>
        <translation>Force-clean residual volumes</translation>
    </message>
    <message>
        <location line="+1" />
        <source>将清理当前设备上属于本程序的残留模拟磁盘卷，不会删除共享文件。
请先停止所有模拟磁盘会话。需要 Root 授权。</source>
        <translation>Residual emulated-disk volumes belonging to this program on the current device will be cleaned up; shared files will not be deleted.
Stop all emulated-disk sessions first. Root authorization is required.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>清理</source>
        <translation>Clean</translation>
    </message>
    <message>
        <location line="+14" />
        <location line="+149" />
        <source>已复制</source>
        <translation>Copied</translation>
    </message>
    <message>
        <location line="-149" />
        <source>卷路径</source>
        <translation>Volume path</translation>
    </message>
    <message>
        <location line="+53" />
        <source>模拟磁盘卸载等待解锁：设备已息屏。</source>
        <translation>Emulated disk unmount waiting for unlock: device screen is off.</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+4" />
        <source>等待解锁</source>
        <translation>Waiting for unlock</translation>
    </message>
    <message>
        <location line="-3" />
        <source>设备已息屏，点亮并解锁手机后清理会继续。</source>
        <translation>The device screen is off. Cleanup will continue after you wake and unlock the phone.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>模拟磁盘卸载等待解锁：设备未解锁。</source>
        <translation>Emulated disk unmount waiting for unlock: device is locked.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>设备未解锁，解锁手机后清理会继续。</source>
        <translation>The device is locked. Cleanup will continue after you unlock the phone.</translation>
    </message>
    <message>
        <location line="+36" />
        <source>自动清理挂载点</source>
        <translation>Auto-clean mount points</translation>
    </message>
    <message>
        <location line="+8" />
        <source>半选：仅清理空目录；全选：删除所有内容；未选：关闭。下次挂载时生效。</source>
        <translation>Indeterminate: clean only empty directories; checked: delete all contents; unchecked: off. Takes effect on the next mount.</translation>
    </message>
    <message>
        <location line="+46" />
        <location filename="ui/settingspage.cpp" line="+69" />
        <source>用户名</source>
        <translation>Username</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="ui/settingspage.cpp" line="+1" />
        <source>密码</source>
        <translation>Password</translation>
    </message>
    <message>
        <location line="+23" />
        <source>电脑 SMB 服务已结束</source>
        <translation>PC SMB service ended</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请检查节点路径与 SMB 组件。</source>
        <translation>Check the node path and SMB component.</translation>
    </message>
    <message>
        <location line="+51" />
        <location line="+7" />
        <location line="+23" />
        <location line="+37" />
        <location line="+31" />
        <location line="+51" />
        <source>SMB 转发失败</source>
        <translation>SMB forwarding failed</translation>
    </message>
    <message>
        <location line="-141" />
        <source>缺少适用于设备架构 %1 的转发组件。</source>
        <translation>Missing forwarding component for device architecture %1.</translation>
    </message>
    <message>
        <location line="+22" />
        <location line="+30" />
        <source>设备端转发未能启动。</source>
        <translation>Device-side forwarding failed to start.</translation>
    </message>
    <message>
        <location line="-16" />
        <source>手机端可用 localhost:%1</source>
        <translation>Available on the phone at localhost:%1</translation>
    </message>
    <message>
        <location line="+4" />
        <source>SMB 转发已启动</source>
        <translation>SMB forwarding started</translation>
    </message>
    <message>
        <location line="+1" />
        <source>在手机的文件管理器连接 localhost:%1。</source>
        <translation>Connect to localhost:%1 in a file manager on the phone.</translation>
    </message>
    <message>
        <location line="+10" />
        <source>SMB 转发已结束</source>
        <translation>SMB forwarding ended</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备连接已断开。</source>
        <translation>Device connection was lost.</translation>
    </message>
    <message>
        <location line="+31" />
        <source>尚未配置共享节点</source>
        <translation>No shared nodes configured</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+219" />
        <source>请在设置 → 投屏与设备 → 电脑文件系统共享设置中添加节点。</source>
        <translation>Add nodes in Settings → Mirroring &amp; Device → PC file sharing settings.</translation>
    </message>
    <message>
        <location line="-213" />
        <source>缺少 Android 转发组件。</source>
        <translation>Missing Android forwarding component.</translation>
    </message>
    <message>
        <location line="+8" />
        <source>尚未设置固定凭据</source>
        <translation>No fixed credentials set</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请在设置 → 投屏与设备 → 电脑文件系统共享设置中修改。</source>
        <translation>Change them in Settings → Mirroring &amp; Device → PC file sharing settings.</translation>
    </message>
    <message>
        <location line="+33" />
        <source>启动 SMB 转发</source>
        <translation>Start SMB forwarding</translation>
    </message>
    <message>
        <location line="+1" />
        <source>在手机上转发电脑的 SMB 服务…</source>
        <translation>Forwarding the PC's SMB service to the phone…</translation>
    </message>
    <message>
        <location line="+7" />
        <location line="+1" />
        <source>电脑 SMB 服务启动超时。</source>
        <translation>PC SMB service startup timed out.</translation>
    </message>
    <message>
        <location line="+15" />
        <source>SMB 凭据已更新</source>
        <translation>SMB credentials updated</translation>
    </message>
    <message>
        <location line="+0" />
        <source>请重新启动转发以应用新凭据。</source>
        <translation>Restart forwarding to apply the new credentials.</translation>
    </message>
    <message>
        <location line="+11" />
        <source>SMB 共享设置已更新</source>
        <translation>SMB sharing settings updated</translation>
    </message>
    <message>
        <location line="+0" />
        <source>请重新启动转发以应用新设置。</source>
        <translation>Restart forwarding to apply the new settings.</translation>
    </message>
    <message>
        <location line="+54" />
        <source>清理模拟磁盘残留失败：</source>
        <translation>Failed to clean emulated-disk residuals: </translation>
    </message>
    <message>
        <location line="+1" />
        <source>无法清理残留卷</source>
        <translation>Unable to clean residual volumes</translation>
    </message>
    <message>
        <location line="+2" />
        <source>模拟磁盘残留卷已清理。</source>
        <translation>Emulated-disk residual volumes cleaned up.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>残留卷已清理</source>
        <translation>Residual volumes cleaned</translation>
    </message>
    <message>
        <location line="+1" />
        <source>可以重新挂载模拟磁盘。</source>
        <translation>You can mount the emulated disk again.</translation>
    </message>
    <message>
        <location line="+12" />
        <location line="+125" />
        <source>模拟磁盘：</source>
        <translation>Emulated disk: </translation>
    </message>
    <message>
        <location line="-124" />
        <source>需要强制清理残留卷</source>
        <translation>Residual volumes need force cleanup</translation>
    </message>
    <message>
        <location line="+1" />
        <source>检测到手机上有上次会话残留的模拟磁盘卷：
%1

请确认电脑和手机上没有其他程序正在使用该卷，然后执行强制清理。
该操作只处理属于本程序的残留卷，不会删除共享文件，需要 Root 授权。</source>
        <translation>Residual emulated-disk volumes from the previous session were detected on the phone:
%1

Make sure no other program on the PC or phone is using these volumes, then run force cleanup.
This only handles residual volumes belonging to this program, will not delete shared files, and requires Root authorization.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>强制清理</source>
        <translation>Force clean</translation>
    </message>
    <message>
        <location line="+2" />
        <source>暂时无法强制清理</source>
        <translation>Cannot force clean right now</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请确认设备已连接，且没有正在运行的模拟磁盘会话。</source>
        <translation>Make sure the device is connected and no emulated-disk session is running.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>模拟磁盘正在停止</source>
        <translation>Stopping emulated disk</translation>
    </message>
    <message>
        <location line="+6" />
        <source>模拟磁盘正在停止，先关闭 %1 个关联的映射 Shell。</source>
        <translation>Emulated disk is stopping; closing %1 associated mapped Shells first.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>关闭关联的 Shell</source>
        <translation>Close associated Shells</translation>
    </message>
    <message>
        <location line="+1" />
        <source>模拟磁盘正在停止，正在关闭 %1 个使用 pcpath 映射的 Shell。</source>
        <translation>Emulated disk is stopping; closing %1 Shells using pcpath mappings.</translation>
    </message>
    <message>
        <location line="+6" />
        <source>无法关闭关联的映射 Shell，已取消停止模拟磁盘。</source>
        <translation>Unable to close the associated mapped Shells; stopping the emulated disk was canceled.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无法关闭 Shell</source>
        <translation>Unable to close Shell</translation>
    </message>
    <message>
        <location line="+1" />
        <source>关联的映射 Shell 未能退出，请手动关闭后再试。</source>
        <translation>The associated mapped Shells did not exit. Close them manually and try again.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>已关闭 %1 个关联的映射 Shell。</source>
        <translation>Closed %1 associated mapped Shells.</translation>
    </message>
    <message>
        <location line="+20" />
        <source>尚未配置挂载节点</source>
        <translation>No mount nodes configured</translation>
    </message>
    <message>
        <location line="+10" />
        <source>挂载模拟磁盘</source>
        <translation>Mount emulated disk</translation>
    </message>
    <message>
        <location line="+1" />
        <source>在手机上创建 Windows 卷…</source>
        <translation>Creating Windows volume on the phone…</translation>
    </message>
    <message>
        <location line="+11" />
        <source>Windows 卷已挂载，%1 个节点，%2。</source>
        <translation>Windows volume mounted, %1 nodes, %2.</translation>
    </message>
    <message>
        <location line="+0" />
        <location line="+5" />
        <source>读写</source>
        <translation>Read/write</translation>
    </message>
    <message>
        <location line="-2" />
        <source>%1 个节点，%2</source>
        <translation>%1 nodes, %2</translation>
    </message>
    <message>
        <location line="+4" />
        <source>模拟磁盘已挂载</source>
        <translation>Emulated disk mounted</translation>
    </message>
    <message>
        <location line="+7" />
        <source>模拟磁盘连接已结束</source>
        <translation>Emulated disk connection ended</translation>
    </message>
    <message>
        <location line="+6" />
        <source>模拟磁盘连接已结束，关闭了 %1 个关联的映射 Shell。</source>
        <translation>Emulated disk connection ended; closed %1 associated mapped Shells.</translation>
    </message>
    <message>
        <location line="+15" />
        <source>模拟磁盘会话已结束。</source>
        <translation>Emulated-disk session ended.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>会话已结束。</source>
        <translation>Session ended.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>模拟磁盘连接结束</source>
        <translation>Emulated disk connection ended</translation>
    </message>
    <message>
        <location line="+60" />
        <source>在安卓设备的 localhost:%1 转发 SMB 服务器，不需要 root 权限，但需要支持 SMB 的文件管理器</source>
        <translation>Forwards an SMB server to localhost:%1 on the Android device; no root required, but an SMB-capable file manager is needed</translation>
    </message>
    <message>
        <location line="+7" />
        <source>正在清理…</source>
        <translation>Cleaning…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>正在重置…</source>
        <translation>Resetting…</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="app/filesystemmount.cpp" line="+7" />
        <source>正在卸载…</source>
        <translation>Unmounting…</translation>
    </message>
    <message>
        <location line="+0" />
        <source>卸载</source>
        <translation>Unmount</translation>
    </message>
    <message>
        <location line="+9" />
        <source>挂载于 %1 （Windows）&lt;br&gt;挂载点：%2</source>
        <translation>Mounted at %1 (Windows)&lt;br&gt;Mount point: %2</translation>
    </message>
    <message>
        <location line="+1" />
        <source>未配置节点</source>
        <translation>No nodes configured</translation>
    </message>
    <message>
        <location line="+2" />
        <source>正在清理残留卷，请允许 Root 请求。</source>
        <translation>Cleaning residual volumes; please allow the Root request.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>正在重置模拟磁盘标识，请允许 Root 请求。</source>
        <translation>Resetting emulated disk ID; please allow the Root request.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>在设置中配置节点后，可在手机的 Windows 卷中访问。</source>
        <translation>Configure nodes in Settings to access them in the Windows volume on the phone.</translation>
    </message>
    <message>
        <location line="+6" />
        <source>设备未解锁，等待解锁后挂载</source>
        <translation>Device is locked; waiting for unlock to mount</translation>
    </message>
    <message>
        <location line="+1" />
        <source>仍在等待系统挂载，可以稍作等待，或取消后重试。</source>
        <translation>Still waiting for the system mount; wait a bit longer, or cancel and retry.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>正在转发…</source>
        <translation>Forwarding…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>正在建立 ADB 隧道…</source>
        <translation>Establishing ADB tunnel…</translation>
    </message>
    <message>
        <location line="+2" />
        <source>停止转发</source>
        <translation>Stop forwarding</translation>
    </message>
    <message>
        <location line="+1" />
        <source>smb://127.0.0.1:%1
共享：%2</source>
        <translation>smb://127.0.0.1:%1
Share: %2</translation>
    </message>
    <message>
        <location line="+3" />
        <source>请使用 Windows 凭据登录</source>
        <translation>Sign in with your Windows credentials</translation>
    </message>
    <message>
        <location line="+2" />
        <source>用户名 %1，请使用您设置的密码登录</source>
        <translation>Username %1; sign in with the password you set</translation>
    </message>
    <message>
        <location line="+2" />
        <source>用户名 &lt;a href="username"&gt;%1&lt;/a&gt; · 密码 &lt;a href="password"&gt;%2&lt;/a&gt;</source>
        <translation>Username &lt;a href="username"&gt;%1&lt;/a&gt; · Password &lt;a href="password"&gt;%2&lt;/a&gt;</translation>
    </message>
    <message>
        <location line="+6" />
        <source>共享在设置中配置的节点。SMB 2.1 仅可只读访问。</source>
        <translation>Shares nodes configured in Settings. SMB 2.1 is read-only.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>共享在设置中配置的节点。读写模式需要客户端支持 SMB 3 加密。</source>
        <translation>Shares nodes configured in Settings. Read/write mode requires a client that supports SMB 3 encryption.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>正在停止…</source>
        <translation>Stopping…</translation>
    </message>
    <message>
        <location line="+63" />
        <source>未发现设备。请确认手机已打开“无线调试”，并与电脑连在同一局域网。</source>
        <translation>No devices found. Make sure wireless debugging is enabled on the phone and it is on the same LAN as the PC.</translation>
    </message>
    <message>
        <location line="+10" />
        <source>使用无线连接</source>
        <translation>Connect wirelessly</translation>
    </message>
    <message>
        <location line="+21" />
        <location line="+54" />
        <location line="+71" />
        <source>正在发现无线调试设备…</source>
        <translation>Discovering wireless debugging devices…</translation>
    </message>
    <message>
        <location line="-52" />
        <location line="+129" />
        <source>系统 mDNS 发现不可用：%1（请确认 Windows DNS Client 服务已启动）</source>
        <translation>System mDNS discovery unavailable: %1 (make sure the Windows DNS Client service is running)</translation>
    </message>
    <message>
        <location line="-125" />
        <source>mDNS 发现启动失败：%1</source>
        <translation>Failed to start mDNS discovery: %1</translation>
    </message>
    <message>
        <location line="+5" />
        <source>开始 mDNS 无线设备发现</source>
        <translation>Start mDNS wireless device discovery</translation>
    </message>
    <message>
        <location line="+69" />
        <source>发现无线设备：%1 · %2:%3（%4）</source>
        <translation>Wireless device found: %1 · %2:%3 (%4)</translation>
    </message>
    <message>
        <location line="+3" />
        <location line="+284" />
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="+22" />
        <location line="+63" />
        <location filename="ui/widgets/pairingdialog.cpp" line="+2" />
        <location line="+7" />
        <source>配对</source>
        <translation>Pair</translation>
    </message>
    <message>
        <location line="-283" />
        <location line="+302" />
        <location filename="ui/widgets/adbdevicerow.cpp" line="+34" />
        <location line="+66" />
        <location line="+10" />
        <location line="+6" />
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="-59" />
        <location line="+63" />
        <source>连接</source>
        <translation>Connect</translation>
    </message>
    <message>
        <location line="-283" />
        <source>无线设备服务消失：%1</source>
        <translation>Wireless device service disappeared: %1</translation>
    </message>
    <message>
        <location line="+32" />
        <source>mDNS 发现失败：%1</source>
        <translation>mDNS discovery failed: %1</translation>
    </message>
    <message>
        <location line="+195" />
        <source>手动无线连接</source>
        <translation>Manual wireless connection</translation>
    </message>
    <message>
        <location line="+20" />
        <source>配对设备</source>
        <translation>Pair device</translation>
    </message>
    <message>
        <location line="+3" />
        <source>如已配对直接连接即可</source>
        <translation>If already paired, just connect</translation>
    </message>
    <message>
        <location line="+9" />
        <source>六位数配对码</source>
        <translation>Six-digit pairing code</translation>
    </message>
    <message>
        <location line="+17" />
        <source>连接设备</source>
        <translation>Connect device</translation>
    </message>
    <message>
        <location line="+3" />
        <source>IP 地址(:端口)</source>
        <translation>IP address (:port)</translation>
    </message>
    <message>
        <location line="+43" />
        <source>功能完整性</source>
        <translation>Feature availability</translation>
    </message>
    <message>
        <location line="+15" />
        <location line="+124" />
        <source>选择设备后显示设备能力</source>
        <translation>Select a device to show its capabilities</translation>
    </message>
    <message>
        <location line="-106" />
        <location filename="ui/settingspage.cpp" line="+177" />
        <location filename="adb/devicecaps.cpp" line="-195" />
        <location line="+5" />
        <location line="+5" />
        <location line="+5" />
        <location line="+5" />
        <location line="+5" />
        <source>声音</source>
        <translation>Audio</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="ui/settingspage.cpp" line="-330" />
        <location filename="adb/devicecaps.cpp" line="+7" />
        <location line="+4" />
        <location line="+5" />
        <source>虚拟屏</source>
        <translation>Virtual display</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="adb/devicecaps.cpp" line="+7" />
        <location line="+4" />
        <location line="+5" />
        <location line="+5" />
        <source>输入法桥</source>
        <translation>IME bridge</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="adb/devicecaps.cpp" line="+7" />
        <location line="+5" />
        <location line="+4" />
        <source>阻止软键盘</source>
        <translation>Block soft keyboard</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="adb/devicecaps.cpp" line="+7" />
        <location line="+4" />
        <location line="+4" />
        <source>剪贴板同步</source>
        <translation>Clipboard sync</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="adb/devicecaps.cpp" line="+7" />
        <location line="+4" />
        <location line="+5" />
        <source>屏幕控制</source>
        <translation>Screen control</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="adb/devicecaps.cpp" line="+5" />
        <source>应用列表与启动</source>
        <translation>App list and launch</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="adb/devicecaps.cpp" line="+3" />
        <source>应用图标</source>
        <translation>App icons</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+11" />
        <location line="+5" />
        <location line="+170" />
        <location filename="adb/devicecaps.cpp" line="+12" />
        <location line="+6" />
        <location line="+5" />
        <source>最大分辨率</source>
        <translation>Max resolution</translation>
    </message>
    <message>
        <location line="-186" />
        <location filename="adb/devicecaps.cpp" line="+6" />
        <location line="+5" />
        <source>屏幕密度</source>
        <translation>Screen density</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="adb/devicecaps.cpp" line="+12" />
        <location line="+4" />
        <source>刷新率</source>
        <translation>Refresh rate</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="adb/devicecaps.cpp" line="+4" />
        <source>摄像头镜像</source>
        <translation>Camera mirroring</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="adb/devicecaps.cpp" line="+3" />
        <source>手机文件系统挂载</source>
        <translation>Phone file system mount</translation>
    </message>
    <message>
        <location line="+11" />
        <source>最大分辨率说明</source>
        <translation>Max resolution info</translation>
    </message>
    <message>
        <location line="+4" />
        <source>某些厂商报告分辨率与实际情况可能不一致</source>
        <translation>Some vendors may report a resolution that differs from the actual display</translation>
    </message>
    <message>
        <location line="+36" />
        <source>编码器上限探测：推送 server 失败（%1）</source>
        <translation>Encoder limit probe: failed to push server (%1)</translation>
    </message>
    <message>
        <location line="+19" />
        <source>编码器上限：%1x%2</source>
        <translation>Encoder limit: %1x%2</translation>
    </message>
    <message>
        <location line="+35" />
        <source>检测中…</source>
        <translation>Checking…</translation>
    </message>
    <message>
        <location line="+42" />
        <source>检测失败：%1</source>
        <translation>Check failed: %1</translation>
    </message>
    <message>
        <location line="+54" />
        <location filename="ui/mainwindow.cpp" line="+83" />
        <location filename="ui/settingspage.cpp" line="-571" />
        <source>设置</source>
        <translation>Settings</translation>
    </message>
    <message>
        <location line="+1" />
        <source>&lt;a href="#settings"&gt;设置&lt;/a&gt;</source>
        <translation>&lt;a href="#settings"&gt;Settings&lt;/a&gt;</translation>
    </message>
    <message>
        <location line="+9" />
        <source>当前SDK</source>
        <translation>Current SDK</translation>
    </message>
    <message>
        <location line="+48" />
        <location filename="ui/settingspage.cpp" line="+17" />
        <source>当前：%1</source>
        <translation>Current: %1</translation>
    </message>
    <message>
        <location line="+56" />
        <source>上一轮设备刷新尚未完成，忽略当前请求</source>
        <translation>Previous device refresh has not finished; ignoring this request</translation>
    </message>
    <message>
        <location line="+83" />
        <source>未发现设备（adb devices 结果为空）</source>
        <translation>No devices found (adb devices returned nothing)</translation>
    </message>
    <message>
        <location line="+4" />
        <source>发现 %1 台设备：%2</source>
        <translation>Found %1 devices: %2</translation>
    </message>
    <message>
        <location line="+8" />
        <source>%1 没有出现在设备列表里（可能已被 adb 归一成别的名字）</source>
        <translation>%1 did not appear in the device list (adb may have normalized it to another name)</translation>
    </message>
    <message>
        <location line="+12" />
        <source>adb 服务无响应</source>
        <translation>adb service is not responding</translation>
    </message>
    <message>
        <location line="+1" />
        <source>adb 守护进程无法启动或连接，可能已经卡死（也可能是另一个 adb 版本占着 5037）。
是否结束所有 adb 进程并重新启动服务？
其他正在使用 adb 的工具会被断开。</source>
        <translation>The adb daemon cannot be started or connected to and may be stuck (or another adb version is occupying port 5037).
Kill all adb processes and restart the service?
Other tools using adb will be disconnected.</translation>
    </message>
    <message>
        <location line="+4" />
        <location filename="ui/settingspage.cpp" line="+1208" />
        <location line="+333" />
        <source>重启 adb 服务</source>
        <translation>Restart adb service</translation>
    </message>
    <message>
        <location line="+13" />
        <source>adb 服务无响应：结束所有 adb.exe 后重新启动…</source>
        <translation>adb service not responding: killing all adb.exe and restarting…</translation>
    </message>
    <message>
        <location line="+18" />
        <source>adb 服务已重启。</source>
        <translation>adb service restarted.</translation>
    </message>
    <message>
        <location line="+5" />
        <location filename="ui/settingspage.cpp" line="-1254" />
        <location filename="app/pcdisksession.cpp" line="+237" />
        <location filename="adb/utils.cpp" line="+101" />
        <location filename="shell/openshelllauncher.cpp" line="+402" />
        <source>退出码 %1</source>
        <translation>Exit code %1</translation>
    </message>
    <message>
        <location line="+2" />
        <source>adb 服务重启失败：%1</source>
        <translation>Failed to restart adb service: %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>adb 服务重启失败</source>
        <translation>Failed to restart adb service</translation>
    </message>
    <message>
        <location line="+222" />
        <location line="+612" />
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="+7" />
        <source>连接中…</source>
        <translation>Connecting…</translation>
    </message>
    <message>
        <location line="-608" />
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="-4" />
        <source>断开中…</source>
        <translation>Disconnecting…</translation>
    </message>
    <message>
        <location line="+17" />
        <location line="+35" />
        <location line="+38" />
        <source>没有可用设备。</source>
        <translation>No devices available.</translation>
    </message>
    <message>
        <location line="-69" />
        <source>正在测试设备：%1</source>
        <translation>Testing device: %1</translation>
    </message>
    <message>
        <location line="+11" />
        <source>设备测试失败</source>
        <translation>Device test failed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备测试失败：%1</source>
        <translation>Device test failed: %1</translation>
    </message>
    <message>
        <location line="+5" />
        <source>设备可用</source>
        <translation>Device available</translation>
    </message>
    <message>
        <location line="+3" />
        <source>设备可用：%1</source>
        <translation>Device available: %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备可用：%1 · %2</source>
        <translation>Device available: %1 · %2</translation>
    </message>
    <message>
        <location line="+8" />
        <source>没有可用设备</source>
        <translation>No devices available</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请先选择一个在线的设备。</source>
        <translation>Select an online device first.</translation>
    </message>
    <message>
        <location line="+23" />
        <source>打开设备 Shell（含 pcpath）：%1</source>
        <translation>Open device Shell (with pcpath): %1</translation>
    </message>
    <message>
        <location line="+4" />
        <source>打开设备 Shell：%1</source>
        <translation>Open device Shell: %1</translation>
    </message>
    <message>
        <location line="+36" />
        <source>声音共享：确认设备 Android 版本…</source>
        <translation>Audio sharing: checking device Android version…</translation>
    </message>
    <message>
        <location line="+28" />
        <source>Android SDK %1 不支持声音共享（需要 10 及以上）</source>
        <translation>Android SDK %1 does not support audio sharing (Android 10+ required)</translation>
    </message>
    <message>
        <location line="+38" />
        <source>音频将混合输出</source>
        <translation>Audio will be mixed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备 Android 版本低于 13，无法按应用分离声音，将混合采集所有应用的音频。</source>
        <translation>The device's Android version is below 13, so per-app audio separation is unavailable; audio from all apps will be mixed.</translation>
    </message>
    <message>
        <location line="+49" />
        <source>会话正在连接中（%1），跳过重复连接请求</source>
        <translation>Session is already connecting (%1); skipping duplicate connection request</translation>
    </message>
    <message>
        <location line="+1" />
        <source>正在建连</source>
        <translation>Connecting</translation>
    </message>
    <message>
        <location line="+11" />
        <source>没有可用设备，无法启动投屏。先在“连接到设备”页刷新或连接设备。</source>
        <translation>No devices available; cannot start mirroring. Refresh or connect a device on the "Connect to device" page first.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无法投屏</source>
        <translation>Unable to mirror</translation>
    </message>
    <message>
        <location line="+7" />
        <source>收到投屏连接请求，正在建立会话…</source>
        <translation>Mirroring connection requested; establishing session…</translation>
    </message>
    <message>
        <location line="+17" />
        <source>程序退出：正在断开设备连接…</source>
        <translation>Exiting: disconnecting device…</translation>
    </message>
    <message>
        <location line="+9" />
        <source>上一轮断开操作尚未完成，忽略当前请求</source>
        <translation>Previous disconnect has not finished; ignoring this request</translation>
    </message>
    <message>
        <location line="+13" />
        <source>%1 正在镜像中，先停止会话</source>
        <translation>%1 is mirroring; stopping the session first</translation>
    </message>
    <message>
        <location line="+9" />
        <source>断开 %1 …</source>
        <translation>Disconnecting %1…</translation>
    </message>
    <message>
        <location line="+17" />
        <source>已断开 %1</source>
        <translation>Disconnected %1</translation>
    </message>
    <message>
        <location line="+11" />
        <source>%1 无可断开的无线连接（USB 设备不会从列表消失，属正常）</source>
        <translation>No wireless connection to disconnect for %1 (USB devices remain in the list, which is normal)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>断开失败</source>
        <translation>Disconnect failed</translation>
    </message>
    <message>
        <location line="+33" />
        <location line="+7" />
        <location filename="ui/widgets/pairingdialog.cpp" line="-35" />
        <location line="+66" />
        <source>无线配对</source>
        <translation>Wireless pairing</translation>
    </message>
    <message>
        <location line="-7" />
        <source>配对地址格式无效</source>
        <translation>Invalid pairing address format</translation>
    </message>
    <message>
        <location line="+7" />
        <source>请输入 6 位数字配对码</source>
        <translation>Enter a 6-digit pairing code</translation>
    </message>
    <message>
        <location line="+47" />
        <source>正在配对 %1…</source>
        <translation>Pairing %1…</translation>
    </message>
    <message>
        <location line="+20" />
        <source>正在连接 %1…</source>
        <translation>Connecting to %1…</translation>
    </message>
    <message>
        <location line="+29" />
        <source>配对失败</source>
        <translation>Pairing failed</translation>
    </message>
    <message>
        <location line="+11" />
        <source>配对失败：%1</source>
        <translation>Pairing failed: %1</translation>
    </message>
    <message>
        <location line="+2" />
        <source>无线配对失败</source>
        <translation>Wireless pairing failed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无线配对失败：%1</source>
        <translation>Wireless pairing failed: %1</translation>
    </message>
    <message>
        <location line="+26" />
        <source>已配对，正在连接设备 %1…</source>
        <translation>Paired; connecting to device %1…</translation>
    </message>
    <message>
        <location line="+9" />
        <source>已配对</source>
        <translation>Paired</translation>
    </message>
    <message>
        <location line="+1" />
        <source>未发现连接端口，请稍后点“连接”。</source>
        <translation>No connection port found; click "Connect" again later.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>已配对 %1，但当前没有可用的连接端口</source>
        <translation>Paired %1, but no connection port is available</translation>
    </message>
    <message>
        <location line="+8" />
        <source>已配对 %1，准备连接 %2</source>
        <translation>Paired %1; preparing to connect to %2</translation>
    </message>
    <message>
        <location line="+10" />
        <source>已配对，但没能发起连接（另一条 adb 命令正在运行）</source>
        <translation>Paired, but could not start connecting (another adb command is running)</translation>
    </message>
    <message>
        <location line="+23" />
        <source>请先填设备地址，例如 192.168.1.5:5555</source>
        <translation>Enter the device address first, e.g. 192.168.1.5:5555</translation>
    </message>
    <message>
        <location line="+1" />
        <source>地址格式无法识别：%1</source>
        <translation>Unrecognized address format: %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无线连接</source>
        <translation>Wireless connection</translation>
    </message>
    <message>
        <location line="+72" />
        <source>无线连接失败</source>
        <translation>Wireless connection failed</translation>
    </message>
    <message>
        <location line="+6" />
        <source>已配对，但连接失败：%1</source>
        <translation>Paired, but connection failed: %1</translation>
    </message>
    <message>
        <location line="+10" />
        <source>adb connect 失败</source>
        <translation>adb connect failed</translation>
    </message>
    <message>
        <location line="+15" />
        <source>已配对并连接设备</source>
        <translation>Paired and connected device</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+3" />
        <source>已配对并连接设备 %1</source>
        <translation>Paired and connected to device %1</translation>
    </message>
    <message>
        <location line="+7" />
        <location filename="ui/widgets/adbdevicerow.cpp" line="-100" />
        <source>已连接</source>
        <translation>Connected</translation>
    </message>
    <message>
        <location line="+1" />
        <source>已连接 %1</source>
        <translation>Connected to %1</translation>
    </message>
    <message>
        <location line="+40" />
        <source>已连接：%1 · %2 · %3x%4</source>
        <translation>Connected: %1 · %2 · %3x%4</translation>
    </message>
    <message>
        <location line="+1" />
        <source>(设备名未上报)</source>
        <translation>(device name not reported)</translation>
    </message>
    <message>
        <location line="+17" />
        <source>已断开</source>
        <translation>Disconnected</translation>
    </message>
    <message>
        <location line="+1" />
        <source>会话结束：%1</source>
        <translation>Session ended: %1</translation>
    </message>
    <message>
        <location line="+59" />
        <source>选择已改变</source>
        <translation>Selection changed</translation>
    </message>
    <message>
        <location line="+4" />
        <location filename="adb/devicestate.cpp" line="+108" />
        <source>设备已离线</source>
        <translation>Device offline</translation>
    </message>
    <message>
        <location line="+22" />
        <source>准备中…</source>
        <translation>Preparing…</translation>
    </message>
    <message>
        <location filename="ui/logpage.cpp" line="+97" />
        <source>资源占用</source>
        <translation>Resource usage</translation>
    </message>
    <message>
        <location line="+32" />
        <source>近 60 秒吞吐量</source>
        <translation>Throughput (last 60 s)</translation>
    </message>
    <message>
        <location line="+10" />
        <location line="+86" />
        <source>未连接 USB 设备</source>
        <translation>No USB device connected</translation>
    </message>
    <message>
        <location line="-84" />
        <source>网络</source>
        <translation>Network</translation>
    </message>
    <message>
        <location line="+1" />
        <source>RSA 投屏、音频、控制和 SMB</source>
        <translation>RSA mirroring, audio, control, and SMB</translation>
    </message>
    <message>
        <location line="+3" />
        <source>程序日志</source>
        <translation>Program log</translation>
    </message>
    <message>
        <location line="+79" />
        <source>请选择要监测的 USB 设备</source>
        <translation>Select the USB device to monitor</translation>
    </message>
    <message>
        <location line="+3" />
        <source>协商速率未知 · 仅显示吞吐量</source>
        <translation>Negotiated speed unknown · throughput only</translation>
    </message>
    <message>
        <location line="+2" />
        <source>协商速率至少 %1</source>
        <translation>Negotiated speed at least %1</translation>
    </message>
    <message>
        <location line="+2" />
        <source>协商 %1 · 约 %2%</source>
        <translation>Negotiated %1 · about %2%</translation>
    </message>
    <message>
        <location line="+54" />
        <source>同步写入</source>
        <translation>Synchronous write</translation>
    </message>
    <message>
        <location line="+2" />
        <source>日志文件路径</source>
        <translation>Log file path</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="ui/settingspage.cpp" line="-402" />
        <source>浏览</source>
        <translation>Browse</translation>
    </message>
    <message>
        <location line="+5" />
        <source>使用 --log &lt;path&gt; 可在启动时指定</source>
        <translation>Use --log &lt;path&gt; to specify at startup</translation>
    </message>
    <message>
        <location line="+20" />
        <source>选择日志文件</source>
        <translation>Select log file</translation>
    </message>
    <message>
        <location line="+1" />
        <source>日志文件 (*.log *.txt);;所有文件 (*)</source>
        <translation>Log files (*.log *.txt);;All files (*)</translation>
    </message>
    <message>
        <location line="+30" />
        <source>日志同步失败</source>
        <translation>Log sync failed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>日志同步失败（%1）</source>
        <translation>Log sync failed (%1)</translation>
    </message>
    <message>
        <location line="+86" />
        <source>已复制 %1 条到剪贴板。</source>
        <translation>Copied %1 entries to clipboard.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>已清空。</source>
        <translation>Cleared.</translation>
    </message>
    <message>
        <location filename="ui/mainwindow.cpp" line="-237" />
        <source>连接已中断。</source>
        <translation>Connection interrupted.</translation>
    </message>
    <message>
        <location line="+2" />
        <location filename="app/sessionbus.cpp" line="+181" />
        <source>设备已断开</source>
        <translation>Device disconnected</translation>
    </message>
    <message>
        <location line="+134" />
        <source>退出</source>
        <translation>Exit</translation>
    </message>
    <message>
        <location line="+2" />
        <source>仍有投屏窗口，是否全部关闭并退出？</source>
        <translation>Mirror windows are still open. Close them all and exit?</translation>
    </message>
    <message>
        <location line="+17" />
        <source>最小化</source>
        <translation>Minimize</translation>
    </message>
    <message>
        <location line="+1" />
        <source>全部关闭并退出</source>
        <translation>Close all and exit</translation>
    </message>
    <message>
        <location line="+36" />
        <source>连接到设备</source>
        <translation>Connect to device</translation>
    </message>
    <message>
        <location line="+6" />
        <source>投屏</source>
        <translation>Mirroring</translation>
    </message>
    <message>
        <location line="+15" />
        <source>Root 挂载成功（%1）</source>
        <translation>Root mount succeeded (%1)</translation>
    </message>
    <message>
        <location line="+1" />
        <source>Root 权限可访问敏感系统文件。写入时请注意换行格式等兼容性问题，误改可能导致系统异常，请先备份。</source>
        <translation>Root access can read and write sensitive system files. Take care with line-ending format and other compatibility issues when writing; accidental changes may cause system problems, so back up first.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>文件系统已挂载</source>
        <translation>File system mounted</translation>
    </message>
    <message>
        <location line="+1" />
        <source>可在资源管理器中打开 %1。</source>
        <translation>You can open %1 in File Explorer.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>文件系统挂载失败</source>
        <translation>File system mount failed</translation>
    </message>
    <message>
        <location line="+30" />
        <source>运行状况</source>
        <translation>Status</translation>
    </message>
    <message>
        <location filename="ui/mirrorpage.cpp" line="-232" />
        <source>搜索应用名或包名 (Ctrl+F)</source>
        <translation>Search app name or package (Ctrl+F)</translation>
    </message>
    <message>
        <location line="+69" />
        <source>%1 失败：%2</source>
        <translation>%1 failed: %2</translation>
    </message>
    <message>
        <location line="+4" />
        <source>在主屏启动</source>
        <translation>Launch on main screen</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+2479" />
        <source>强行终止</source>
        <translation>Force stop</translation>
    </message>
    <message>
        <location line="-2460" />
        <source>应用图标不可用：%1（应用列表不受影响）</source>
        <translation>App icons unavailable: %1 (app list is unaffected)</translation>
    </message>
    <message>
        <location line="+18" />
        <source>应用图标：本轮导出 %1 个，耗时 %2 ms</source>
        <translation>App icons: %1 exported this round in %2 ms</translation>
    </message>
    <message>
        <location line="+5" />
        <source>%1 个图标，%2 ms</source>
        <translation>%1 icons, %2 ms</translation>
    </message>
    <message>
        <location line="+39" />
        <source>切换设备：关闭旧设备投屏会话，应用列表改为 %1</source>
        <translation>Switching device: closing old device mirror session, app list changed to %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>(无)</source>
        <translation>(none)</translation>
    </message>
    <message>
        <location line="+75" />
        <location line="+1290" />
        <source>刷新 (Ctrl+R)</source>
        <translation>Refresh (Ctrl+R)</translation>
    </message>
    <message>
        <location line="-1269" />
        <source>排序</source>
        <translation>Sort</translation>
    </message>
    <message>
        <location line="+9" />
        <location line="+34" />
        <source>包名</source>
        <translation>Package name</translation>
    </message>
    <message>
        <location line="-31" />
        <location line="+32" />
        <source>系统应用优先</source>
        <translation>System apps first</translation>
    </message>
    <message>
        <location line="-29" />
        <location line="+27" />
        <source>名称</source>
        <translation>Name</translation>
    </message>
    <message>
        <location line="-24" />
        <source>排序：%1（%2）</source>
        <translation>Sort: %1 (%2)</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+40" />
        <source>递减</source>
        <translation>Descending</translation>
    </message>
    <message>
        <location line="-39" />
        <location line="+38" />
        <source>递增</source>
        <translation>Ascending</translation>
    </message>
    <message>
        <location line="+23" />
        <source>屏幕</source>
        <translation>Screen</translation>
    </message>
    <message>
        <location line="+9" />
        <source>保持物理屏幕熄灭</source>
        <translation>Keep physical screen off</translation>
    </message>
    <message>
        <location line="+7" />
        <source>亮屏</source>
        <translation>Screen on</translation>
    </message>
    <message>
        <location line="+3" />
        <source>熄屏</source>
        <translation>Screen off</translation>
    </message>
    <message>
        <location line="+28" />
        <source>需要先在“连接到设备”页连上设备：屏幕控制走的是那条会话的控制通道。</source>
        <translation>Connect a device on the "Connect to device" page first: screen control uses that session's control channel.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>让设备醒过来（KEYCODE_WAKEUP），投屏画面恢复。
“保持物理屏幕熄灭”关着时，物理屏也一起亮；
开着时物理屏只会闪一下、保持熄灭。</source>
        <translation>Wake the device (KEYCODE_WAKEUP); mirroring resumes.
When "Keep physical screen off" is off, the physical screen lights up too;
when it is on, the physical screen only flashes briefly and stays off.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>让设备睡下去（KEYCODE_SLEEP），投屏画面随之变黑。
这是真睡，编码器会停帧 —— 想“屏黑但投屏还在”请用上面那个开关。</source>
        <translation>Put the device to sleep (KEYCODE_SLEEP); the mirror turns black.
This is real sleep and the encoder stops producing frames — for a black screen with mirroring still running, use the switch above.</translation>
    </message>
    <message>
        <location line="+18" />
        <source>已经在投屏了。原型阶段一次只支持一路，先关掉现有窗口。</source>
        <translation>Mirroring is already running. The prototype supports one stream at a time; close the existing window first.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>正在建立连接，连上后会自动开始投屏…</source>
        <translation>Establishing connection; mirroring will start automatically once connected…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>开始投屏（设备已连接）。</source>
        <translation>Starting mirroring (device connected).</translation>
    </message>
    <message>
        <location line="+1" />
        <source>连接设备并开始投屏。
会在“连接到设备”页建会话，连上后自动投屏；
成功后下方的屏幕控件也会随之可用。</source>
        <translation>Connect the device and start mirroring.
A session is created on the "Connect to device" page and mirroring starts automatically once connected;
the screen controls below become available afterward.</translation>
    </message>
    <message>
        <location line="+15" />
        <source>亮屏被忽略：设备尚未连接或控制通道未就绪</source>
        <translation>Screen-on ignored: device not connected or control channel not ready</translation>
    </message>
    <message>
        <location line="+9" />
        <source>熄屏被忽略：设备尚未连接或控制通道未就绪</source>
        <translation>Screen-off ignored: device not connected or control channel not ready</translation>
    </message>
    <message>
        <location line="+16" />
        <source>设备连接已结束，取消分辨率查询和待启动的应用</source>
        <translation>Device connection ended; canceling resolution query and pending app launch</translation>
    </message>
    <message>
        <location line="+5" />
        <source>设备连接已结束，取消主屏任务查询和待启动的应用</source>
        <translation>Device connection ended; canceling main-screen task query and pending app launch</translation>
    </message>
    <message>
        <location line="+34" />
        <source>连接已就绪，开始投屏。</source>
        <translation>Connection ready; starting mirroring.</translation>
    </message>
    <message>
        <location line="+41" />
        <source>退出中：关闭投屏窗口…</source>
        <translation>Exiting: closing mirror windows…</translation>
    </message>
    <message>
        <location line="+9" />
        <source>退出中：关闭应用虚拟屏窗口…</source>
        <translation>Exiting: closing app virtual-display windows…</translation>
    </message>
    <message>
        <location line="+10" />
        <source>未找到 FFmpeg 解码库，无法解码画面。
Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，再以 -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64 重新 configure。</source>
        <translation>FFmpeg decoding libraries were not found; cannot decode video.
On Windows, install MSYS2's mingw-w64-ucrt-x86_64-ffmpeg and reconfigure with -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64.</translation>
    </message>
    <message>
        <location line="+4" />
        <location line="+1421" />
        <location line="+334" />
        <location line="+59" />
        <source>画面解码不可用</source>
        <translation>Video decoding unavailable</translation>
    </message>
    <message>
        <location line="-1813" />
        <source>启动桌面投屏失败：%1</source>
        <translation>Failed to start desktop mirroring: %1</translation>
    </message>
    <message>
        <location line="+7" />
        <source>已在投屏</source>
        <translation>Already mirroring</translation>
    </message>
    <message>
        <location line="+1" />
        <source>原型阶段一次只支持一路，请先关掉现有的投屏窗口。</source>
        <translation>The prototype supports one stream at a time; close the existing mirror window first.</translation>
    </message>
    <message>
        <location line="+13" />
        <source>启动投屏：尚未连接，先请求建立会话…</source>
        <translation>Starting mirroring: not connected yet; requesting a session first…</translation>
    </message>
    <message>
        <location line="+30" />
        <source>启动桌面投屏：复用已连接会话 %1</source>
        <translation>Starting desktop mirroring: reusing connected session %1</translation>
    </message>
    <message>
        <location line="+41" />
        <source>投屏结束</source>
        <translation>Mirroring ended</translation>
    </message>
    <message>
        <location line="+43" />
        <source>应用虚拟屏结束</source>
        <translation>App virtual display ended</translation>
    </message>
    <message>
        <location line="+73" />
        <source>窗口任务观察失败：%1</source>
        <translation>Window task observation failed: %1</translation>
    </message>
    <message>
        <location line="+27" />
        <source>窗口任务观察输出无法解析，保留上次快照</source>
        <translation>Window task observation output could not be parsed; keeping previous snapshot</translation>
    </message>
    <message>
        <location line="+14" />
        <source>窗口任务观察遇到跨包根任务，保留上次快照</source>
        <translation>Window task observation encountered a cross-package root task; keeping previous snapshot</translation>
    </message>
    <message>
        <location line="+25" />
        <source>[D_ACTIVITY] 任务观察基线 display=%1 package=%2 count=%3 ids=[%4]</source>
        <translation>[D_ACTIVITY] Task observation baseline display=%1 package=%2 count=%3 ids=[%4]</translation>
    </message>
    <message>
        <location line="+10" />
        <source>[D_ACTIVITY] 任务观察变化 display=%1 package=%2 count=%3-&gt;%4 added=[%5] removed=[%6]</source>
        <translation>[D_ACTIVITY] Task observation change display=%1 package=%2 count=%3-&gt;%4 added=[%5] removed=[%6]</translation>
    </message>
    <message>
        <location line="+15" />
        <source>[D_ACTIVITY] 任务可见性变化 display=%1 package=%2 visible=[%3] hidden=[%4]</source>
        <translation>[D_ACTIVITY] Task visibility change display=%1 package=%2 visible=[%3] hidden=[%4]</translation>
    </message>
    <message>
        <location line="+10" />
        <source>[D_ACTIVITY] 窗口候选 display=%1 package=%2 task=%3 %4</source>
        <translation>[D_ACTIVITY] Window candidate display=%1 package=%2 task=%3 %4</translation>
    </message>
    <message>
        <location line="+3" />
        <source>新建</source>
        <translation>New</translation>
    </message>
    <message>
        <location line="+0" />
        <source>重新激活</source>
        <translation>Reactivated</translation>
    </message>
    <message>
        <location line="+50" />
        <source>为应用 %1 创建窗口失败（任务 ID：%2）</source>
        <translation>Failed to create window for app %1 (task ID: %2)</translation>
    </message>
    <message>
        <location line="+3" />
        <source>为应用 %1 创建独立投屏窗口（任务 ID：%2）</source>
        <translation>Creating standalone mirror window for app %1 (task ID: %2)</translation>
    </message>
    <message>
        <location line="+18" />
        <source>窗口任务观察已启用；%1</source>
        <translation>Window task observation enabled; %1</translation>
    </message>
    <message>
        <location line="+2" />
        <source>自动补窗已开启</source>
        <translation>Auto window creation enabled</translation>
    </message>
    <message>
        <location line="+1" />
        <source>自动补窗已关闭，新窗口留在原窗口</source>
        <translation>Auto window creation disabled; new windows stay in the original window</translation>
    </message>
    <message>
        <location line="+21" />
        <source>在虚拟屏 %1 启动 %2</source>
        <translation>Launch %2 on virtual display %1</translation>
    </message>
    <message>
        <location line="+16" />
        <source>在虚拟屏 %1 上启动 Intent：%2</source>
        <translation>Launching Intent on virtual display %1: %2</translation>
    </message>
    <message>
        <location line="+15" />
        <source>启动后端：%1</source>
        <translation>Launch backend: %1</translation>
    </message>
    <message>
        <location line="+43" />
        <source>检查 root task %1 是否仍在 display %2…</source>
        <translation>Checking whether root task %1 is still on display %2…</translation>
    </message>
    <message>
        <location line="+31" />
        <source>目标窗口已关闭</source>
        <translation>Target window closed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无法解析来源屏幕任务</source>
        <translation>Could not resolve source display task</translation>
    </message>
    <message>
        <location line="+1" />
        <source>任务已不在来源屏幕或不可见</source>
        <translation>Task is no longer on the source display or is not visible</translation>
    </message>
    <message>
        <location line="+1" />
        <source>取消搬移 task %1：%2</source>
        <translation>Cancel move of task %1: %2</translation>
    </message>
    <message>
        <location line="+20" />
        <source>正在将根任务 %1 迁移至虚拟屏 %2…</source>
        <translation>Moving root task %1 to virtual display %2…</translation>
    </message>
    <message>
        <location line="+86" />
        <source>当前没有选中设备，已清空应用列表。</source>
        <translation>No device selected; app list cleared.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>当前设备已切换为 %1，重新扫描应用列表…</source>
        <translation>Current device switched to %1; rescanning app list…</translation>
    </message>
    <message>
        <location line="+26" />
        <source>扫描桌面应用…</source>
        <translation>Scanning desktop apps…</translation>
    </message>
    <message>
        <location line="+11" />
        <source>读取设备列表失败：%1</source>
        <translation>Failed to read device list: %1</translation>
    </message>
    <message>
        <location line="+10" />
        <location line="+58" />
        <location line="+20" />
        <location line="+35" />
        <location line="+48" />
        <source>无法扫描应用</source>
        <translation>Unable to scan apps</translation>
    </message>
    <message>
        <location line="-145" />
        <source>没有已连接的设备。先在“连接到设备”页连上设备再扫描。</source>
        <translation>No connected devices. Connect a device on the "Connect to device" page before scanning.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>没有设备</source>
        <translation>No devices</translation>
    </message>
    <message>
        <location line="+13" />
        <source>检测到 %1 台设备，本轮只扫描第一台：%2</source>
        <translation>%1 devices detected; scanning only the first this round: %2</translation>
    </message>
    <message>
        <location line="+4" />
        <source>扫描桌面应用（设备 %1）…</source>
        <translation>Scanning desktop apps (device %1)…</translation>
    </message>
    <message>
        <location line="+9" />
        <source>扫描应用列表</source>
        <translation>Scan app list</translation>
    </message>
    <message>
        <location line="+1" />
        <source>读取 %1 上的桌面入口…</source>
        <translation>Reading launcher entries on %1…</translation>
    </message>
    <message>
        <location line="+11" />
        <location filename="app/appiconloader.cpp" line="+221" />
        <location filename="scrcpy/scrcpyconnection.cpp" line="+830" />
        <source>找不到 scrcpy-server jar：%1</source>
        <translation>scrcpy-server jar not found: %1</translation>
    </message>
    <message>
        <location line="+18" />
        <location filename="app/appiconloader.cpp" line="+13" />
        <source>推送 server 失败：%1</source>
        <translation>Failed to push server: %1</translation>
    </message>
    <message>
        <location line="+12" />
        <source>读取应用列表（设备端解析应用名）…</source>
        <translation>Reading app list (app names resolved on device)…</translation>
    </message>
    <message>
        <location line="+23" />
        <source>读取应用列表失败：%1</source>
        <translation>Failed to read app list: %1</translation>
    </message>
    <message>
        <location line="+14" />
        <source>没能从服务端输出里解析出应用。原始输出已记入日志，便于核对格式。</source>
        <translation>Could not parse apps from server output. Raw output was written to the log for format checking.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>没有解析到应用</source>
        <translation>No apps parsed</translation>
    </message>
    <message>
        <location line="+31" />
        <source>读取桌面入口失败：%1</source>
        <translation>Failed to read launcher entries: %1</translation>
    </message>
    <message>
        <location line="+12" />
        <source>没能解析出桌面入口，原始输出已记入日志。</source>
        <translation>Could not parse launcher entries; raw output was written to the log.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>没有解析到桌面入口</source>
        <translation>No launcher entries parsed</translation>
    </message>
    <message>
        <location line="+28" />
        <source>设备：%1
服务端列出 %2 条，其中 %3 条有桌面入口</source>
        <translation>Device: %1
Server listed %2 entries, of which %3 have launcher entries</translation>
    </message>
    <message>
        <location line="+7" />
        <source>桌面应用扫描完成：%1 个（服务端列出 %2 条，桌面入口 %3 条）</source>
        <translation>Desktop app scan complete: %1 (%2 listed by server, %3 launcher entries)</translation>
    </message>
    <message>
        <location line="+5" />
        <location line="+83" />
        <source>%1 个桌面应用</source>
        <translation>%1 desktop apps</translation>
    </message>
    <message>
        <location line="-79" />
        <source>没有桌面应用</source>
        <translation>No desktop apps</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备上没找到任何有桌面入口的应用。</source>
        <translation>No apps with launcher entries were found on the device.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>读取应用快捷项失败（不影响应用列表）：%1</source>
        <translation>Failed to read app shortcuts (app list is unaffected): %1</translation>
    </message>
    <message>
        <location line="+14" />
        <source>应用快捷方式扫描完成：%1 个应用，共 %2 项</source>
        <translation>App shortcut scan complete: %1 apps, %2 items</translation>
    </message>
    <message>
        <location line="+16" />
        <source>adb 命令执行失败。</source>
        <translation>adb command failed.</translation>
    </message>
    <message>
        <location line="+13" />
        <source>这个入口</source>
        <translation>This entry</translation>
    </message>
    <message>
        <location line="+1" />
        <source>无法打开“%1”。

%2

（可在设置 → 兼容性 → 输入与键盘启用 Root 快捷方式启动。部分应用把界面设成不对外导出，只允许它自己拉起。）</source>
        <translation>Unable to open "%1".

%2

(You can enable "Use Root to launch restricted shortcuts" in Settings → Compatibility → Input &amp; keyboard. Some apps keep activities non-exported so only they can launch them.)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>打开“%1”失败：%2</source>
        <translation>Failed to open "%1": %2</translation>
    </message>
    <message>
        <location line="+1" />
        <source>打不开这个入口</source>
        <translation>Unable to open this entry</translation>
    </message>
    <message>
        <location line="+6" />
        <source>扫描中…</source>
        <translation>Scanning…</translation>
    </message>
    <message>
        <location line="+12" />
        <source>没有拿到应用列表</source>
        <translation>No app list available</translation>
    </message>
    <message>
        <location line="+65" />
        <source>共 %1 个应用</source>
        <translation>%1 apps total</translation>
    </message>
    <message>
        <location line="+1" />
        <source>匹配到 %1 个应用</source>
        <translation>%1 apps matched</translation>
    </message>
    <message>
        <location line="+12" />
        <source>未选择设备。先在“连接到设备”页选中一台设备，再点刷新。</source>
        <translation>No device selected. Select a device on the "Connect to device" page, then refresh.</translation>
    </message>
    <message>
        <location line="+74" />
        <location line="+1" />
        <source>启动 %1</source>
        <translation>Launch %1</translation>
    </message>
    <message>
        <location line="+4" />
        <location line="+850" />
        <source>启动</source>
        <translation>Start</translation>
    </message>
    <message>
        <location line="-824" />
        <source>更多操作</source>
        <translation>More actions</translation>
    </message>
    <message>
        <location line="+95" />
        <source>读取应用图标（设备端渲染）…</source>
        <translation>Reading app icons (rendered on device)…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>读取应用图标</source>
        <translation>Reading app icons</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设备端渲染，逐个回传…</source>
        <translation>Rendered on device, returning one by one…</translation>
    </message>
    <message>
        <location line="+114" />
        <source>%1 没有桌面入口，无法在主屏启动</source>
        <translation>%1 has no launcher entry and cannot be launched on the main screen</translation>
    </message>
    <message>
        <location line="+11" />
        <source>在主屏启动 %1（%2）</source>
        <translation>Launch %1 on main screen (%2)</translation>
    </message>
    <message>
        <location line="+20" />
        <source>应用已在设备上启动，但没有 FFmpeg 解码库，无法显示画面。
Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，再以 -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64 重新 configure。</source>
        <translation>The app was launched on the device, but FFmpeg decoding libraries are missing, so video cannot be displayed.
On Windows, install MSYS2's mingw-w64-ucrt-x86_64-ffmpeg and reconfigure with -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>无法显示画面</source>
        <translation>Unable to display video</translation>
    </message>
    <message>
        <location line="+1" />
        <source>投屏不可用：%1</source>
        <translation>Mirroring unavailable: %1</translation>
    </message>
    <message>
        <location line="+11" />
        <source>尚未连接，先请求建立会话；连上后会打开投屏窗口…</source>
        <translation>Not connected yet; requesting a session; the mirror window will open once connected…</translation>
    </message>
    <message>
        <location line="+9" />
        <location line="+334" />
        <location line="+59" />
        <source>未找到 FFmpeg 解码库，无法显示画面。
Windows 上建议装 MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg，再以 -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64 重新 configure。</source>
        <translation>FFmpeg decoding libraries were not found; cannot display video.
On Windows, install MSYS2's mingw-w64-ucrt-x86_64-ffmpeg and reconfigure with -DFFMPEG_ROOT=&lt;msys2&gt;/ucrt64.</translation>
    </message>
    <message>
        <location line="-388" />
        <source>启动 %1 失败：%2</source>
        <translation>Failed to launch %1: %2</translation>
    </message>
    <message>
        <location line="+10" />
        <source>尚未连接，先请求建立会话；连上后会为 %1 打开虚拟屏…</source>
        <translation>Not connected yet; requesting a session; a virtual display will open for %1 once connected…</translation>
    </message>
    <message>
        <location line="+16" />
        <location line="+346" />
        <location line="+45" />
        <source>正在查询设备分辨率…</source>
        <translation>Querying device resolution…</translation>
    </message>
    <message>
        <location line="-369" />
        <source>正在检查 %1 是否在主屏运行…</source>
        <translation>Checking whether %1 is running on the main screen…</translation>
    </message>
    <message>
        <location line="+32" />
        <source>查找主屏任务失败（%1），按常规启动流程处理</source>
        <translation>Failed to find main-screen task (%1); using normal launch flow</translation>
    </message>
    <message>
        <location line="+5" />
        <source>检测到 %1 正在主屏运行（根任务 ID：%2），正在迁移至虚拟屏</source>
        <translation>%1 detected on the main screen (root task ID: %2); moving to virtual display</translation>
    </message>
    <message>
        <location line="+32" />
        <source>已将应用 %1 迁移至虚拟屏</source>
        <translation>Moved app %1 to virtual display</translation>
    </message>
    <message>
        <location line="+12" />
        <source>am display move-stack 没有返回原因</source>
        <translation>am display move-stack returned no reason</translation>
    </message>
    <message>
        <location line="+3" />
        <source>搬移 %1 失败：%2</source>
        <translation>Failed to move %1: %2</translation>
    </message>
    <message>
        <location line="+5" />
        <source>搬移失败</source>
        <translation>Move failed</translation>
    </message>
    <message>
        <location line="+28" />
        <source>尚未获取设备分辨率，无法创建虚拟屏</source>
        <translation>Device resolution not available; cannot create virtual display</translation>
    </message>
    <message>
        <location line="+13" />
        <source>虚拟屏窗口已存在，已激活至前台</source>
        <translation>Virtual display window already exists; brought to front</translation>
    </message>
    <message>
        <location line="+62" />
        <source>正在将 %1（根任务 ID：%2）迁移至虚拟屏（%3）…</source>
        <translation>Moving %1 (root task ID: %2) to virtual display (%3)…</translation>
    </message>
    <message>
        <location line="+8" />
        <source>正在恢复 %1 的后台任务…</source>
        <translation>Restoring background task for %1…</translation>
    </message>
    <message>
        <location line="+6" />
        <source>在虚拟屏 %1 上打开 %2…</source>
        <translation>Opening %2 on virtual display %1…</translation>
    </message>
    <message>
        <location line="+4" />
        <source>正在为 %1 创建虚拟屏（%2）…</source>
        <translation>Creating virtual display for %1 (%2)…</translation>
    </message>
    <message>
        <location line="+23" />
        <source>等待虚拟屏和编码器超时，取消搬移 task %1</source>
        <translation>Timed out waiting for virtual display and encoder; canceling move of task %1</translation>
    </message>
    <message>
        <location line="+18" />
        <source>没有已知的设备，无法强行终止 %1</source>
        <translation>No known device; cannot force-stop %1</translation>
    </message>
    <message>
        <location line="+4" />
        <source>强行终止 %1</source>
        <translation>Force-stop %1</translation>
    </message>
    <message>
        <location line="+17" />
        <source>应用正在虚拟屏中显示，正在关闭对应投屏窗口…</source>
        <translation>App is displayed in a virtual display; closing the corresponding mirror window…</translation>
    </message>
    <message>
        <location line="+14" />
        <source>打开 %1 的应用设置失败：%2</source>
        <translation>Failed to open app settings for %1: %2</translation>
    </message>
    <message>
        <location line="+10" />
        <source>尚未连接，先请求建立会话；连上后会打开 %1 的应用设置…</source>
        <translation>Not connected yet; requesting a session; app settings for %1 will open once connected…</translation>
    </message>
    <message>
        <location line="+25" />
        <location line="+12" />
        <location line="+189" />
        <source>应用设置</source>
        <translation>App settings</translation>
    </message>
    <message>
        <location line="-177" />
        <source>打开 %1 失败：%2</source>
        <translation>Failed to open %1: %2</translation>
    </message>
    <message>
        <location line="+10" />
        <source>尚未连接，先请求建立会话；连上后会打开 %1 的“%2”…</source>
        <translation>Not connected yet; requesting a session; "%2" for %1 will open once connected…</translation>
    </message>
    <message>
        <location line="+43" />
        <source>设备已切换，忽略旧设备的分辨率查询结果</source>
        <translation>Device switched; ignoring resolution query result from old device</translation>
    </message>
    <message>
        <location line="+6" />
        <source>查询设备分辨率失败：%1</source>
        <translation>Failed to query device resolution: %1</translation>
    </message>
    <message>
        <location line="+9" />
        <source>没能从 wm size 的输出里认出分辨率：%1</source>
        <translation>Could not recognize resolution from wm size output: %1</translation>
    </message>
    <message>
        <location line="+4" />
        <source>设备分辨率 %1x%2</source>
        <translation>Device resolution %1x%2</translation>
    </message>
    <message>
        <location line="+89" />
        <source>在独立的虚拟屏里打开；主屏上已经开着的话，把那个任务整体搬过去，不重启</source>
        <translation>Open in a standalone virtual display; if already open on the main screen, move that task over without restarting</translation>
    </message>
    <message>
        <location line="+5" />
        <source>在主屏幕启动</source>
        <translation>Launch on main screen</translation>
    </message>
    <message>
        <location line="+1" />
        <source>直接在主屏幕上把应用切到前台</source>
        <translation>Bring the app to the foreground on the main screen</translation>
    </message>
    <message>
        <location line="+6" />
        <source>杀掉应用进程（am force-stop），不重新启动</source>
        <translation>Kill the app process (am force-stop) without restarting</translation>
    </message>
    <message>
        <location line="+6" />
        <source>在它自己的一块虚拟屏窗口里打开应用详情页（权限、存储、通知…）</source>
        <translation>Open the app details page (permissions, storage, notifications…) in its own virtual-display window</translation>
    </message>
    <message>
        <location line="+26" />
        <source>在它自己的虚拟屏窗口里打开这个入口</source>
        <translation>Open this entry in its own virtual-display window</translation>
    </message>
    <message>
        <location line="+26" />
        <source>该任务排除了最近任务。请使用新版重新打开；应用自身排除最近任务时无法切到后台。</source>
        <translation>This task is excluded from Recents. Reopen it with the new version; if the app itself excludes Recents, it cannot be moved to the background.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>系统未将该任务纳入最近任务列表。</source>
        <translation>The system did not include this task in Recents.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>当前虚拟屏没有可以转入后台的任务。</source>
        <translation>The current virtual display has no task that can be moved to the background.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>当前 Shell 身份没有执行该任务操作所需的系统权限。</source>
        <translation>The current Shell identity lacks the system permission required for this task operation.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>此功能需要 Android 11 及以上的任务事务接口。</source>
        <translation>This feature requires the Android 11+ task transaction API.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>任务操作未完成，具体原因已记录到程序日志。</source>
        <translation>Task operation did not complete; details were written to the program log.</translation>
    </message>
    <message>
        <location line="+39" />
        <source>正在将 %1 切到 Android 后台…</source>
        <translation>Moving %1 to the Android background…</translation>
    </message>
    <message>
        <location line="+9" />
        <source>%1 已切到 Android 后台；再次打开将恢复原任务。</source>
        <translation>%1 moved to the Android background; opening it again will restore the original task.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>切到后台失败：%1</source>
        <translation>Failed to move to background: %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>切到后台失败</source>
        <translation>Failed to move to background</translation>
    </message>
    <message>
        <location line="+25" />
        <source>恢复后台任务失败</source>
        <translation>Failed to restore background task</translation>
    </message>
    <message>
        <location line="+1" />
        <source>恢复后台任务失败：%1</source>
        <translation>Failed to restore background task: %1</translation>
    </message>
    <message>
        <location line="+20" />
        <source>已恢复 %1 的原任务。</source>
        <translation>Restored the original task for %1.</translation>
    </message>
    <message>
        <location line="+5" />
        <source>原后台任务已不存在，按当前请求重新打开。</source>
        <translation>The original background task no longer exists; reopening per the current request.</translation>
    </message>
    <message>
        <location filename="ui/mirrorwindow.cpp" line="+394" />
        <location filename="mirror/mirrorsession.cpp" line="+518" />
        <location line="+103" />
        <source>桌面</source>
        <translation>Desktop</translation>
    </message>
    <message>
        <location line="+26" />
        <location line="+1" />
        <source>旋转屏幕</source>
        <translation>Rotate screen</translation>
    </message>
    <message>
        <location line="+17" />
        <source>切到 Android 后台</source>
        <translation>Move to Android background</translation>
    </message>
    <message>
        <location line="+1" />
        <source>切至后台</source>
        <translation>Move to background</translation>
    </message>
    <message>
        <location line="+113" />
        <source>COM 初始化失败：0x%1</source>
        <translation>COM initialization failed: 0x%1</translation>
    </message>
    <message>
        <location line="+22" />
        <source>设置任务栏分组失败：0x%1</source>
        <translation>Failed to set taskbar grouping: 0x%1</translation>
    </message>
    <message>
        <location filename="ui/settingspage.cpp" line="-36" />
        <source>节点编辑器</source>
        <translation>Node editor</translation>
    </message>
    <message>
        <location line="+7" />
        <location line="+32" />
        <source>节点名</source>
        <translation>Node name</translation>
    </message>
    <message>
        <location line="-32" />
        <location line="+33" />
        <source>路径</source>
        <translation>Path</translation>
    </message>
    <message>
        <location line="-23" />
        <source>清空</source>
        <translation>Clear</translation>
    </message>
    <message>
        <location line="+1" />
        <source>编辑…</source>
        <translation>Edit…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>添加…</source>
        <translation>Add…</translation>
    </message>
    <message>
        <location line="+1" />
        <source>删除</source>
        <translation>Remove</translation>
    </message>
    <message>
        <location line="+6" />
        <location line="+755" />
        <source>编辑节点</source>
        <translation>Edit node</translation>
    </message>
    <message>
        <location line="-755" />
        <source>添加节点</source>
        <translation>Add node</translation>
    </message>
    <message>
        <location line="+16" />
        <location line="+47" />
        <location line="+133" />
        <location line="+638" />
        <source>保存</source>
        <translation>Save</translation>
    </message>
    <message>
        <location line="-814" />
        <source>选择电脑目录</source>
        <translation>Select PC directory</translation>
    </message>
    <message>
        <location line="+17" />
        <source>无法保存节点</source>
        <translation>Unable to save node</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请输入唯一的目录名和有效的本地磁盘目录。</source>
        <translation>Enter a unique directory name and a valid local directory.</translation>
    </message>
    <message>
        <location line="+102" />
        <source>语言/Language</source>
        <translation>Language</translation>
    </message>
    <message>
        <location line="+8" />
        <source>调整...</source>
        <translation>Adjust...</translation>
    </message>
    <message>
        <location line="+7" />
        <source>选择语言</source>
        <translation>Choose language</translation>
    </message>
    <message>
        <location line="+19" />
        <source>简体中文</source>
        <translation>简体中文</translation>
    </message>
    <message>
        <location line="-8" />
        <source>切换界面语言后程序将自动重启。</source>
        <translation>The application will restart automatically after switching the interface language.</translation>
    </message>
    <message>
        <location line="+53" />
        <source>切换界面语言</source>
        <translation>Switch interface language</translation>
    </message>
    <message>
        <location line="+1" />
        <source>将重启 Real Subsystem for Android™，已有的手机连接将断开。</source>
        <translation>Real Subsystem for Android™ will restart. Existing phone connections will be disconnected.</translation>
    </message>
    <message>
        <location line="+166" />
        <source>taskkill adb.exe 已结束（exit=%1），正在重新启动</source>
        <translation>taskkill adb.exe finished (exit=%1); restarting</translation>
    </message>
    <message>
        <location line="+16" />
        <source>adb 可用</source>
        <translation>adb available</translation>
    </message>
    <message>
        <location line="+3" />
        <source>adb 测试通过：%1%2</source>
        <translation>adb test passed: %1%2</translation>
    </message>
    <message>
        <location line="+9" />
        <location line="+15" />
        <source>adb 不可用</source>
        <translation>adb unavailable</translation>
    </message>
    <message>
        <location line="-12" />
        <location line="+15" />
        <source>adb 测试失败：%1（%2）</source>
        <translation>adb test failed: %1 (%2)</translation>
    </message>
    <message>
        <location line="-4" />
        <source>无法启动：%1</source>
        <translation>Unable to start: %1</translation>
    </message>
    <message>
        <location line="+13" />
        <source>adb 服务已启动</source>
        <translation>adb service started</translation>
    </message>
    <message>
        <location line="+1" />
        <source>adb start-server 已完成。</source>
        <translation>adb start-server completed.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>adb start-server 已完成</source>
        <translation>adb start-server completed</translation>
    </message>
    <message>
        <location line="+5" />
        <source>启动 adb 服务失败</source>
        <translation>Failed to start adb service</translation>
    </message>
    <message>
        <location line="+4" />
        <source>adb start-server 失败：%1</source>
        <translation>adb start-server failed: %1</translation>
    </message>
    <message>
        <location line="+11" />
        <source>杀死 adb 服务失败</source>
        <translation>Failed to kill adb service</translation>
    </message>
    <message>
        <location line="+4" />
        <source>adb kill-server 失败：%1</source>
        <translation>adb kill-server failed: %1</translation>
    </message>
    <message>
        <location line="+5" />
        <source>adb kill-server 已完成，正在重新启动</source>
        <translation>adb kill-server completed; restarting</translation>
    </message>
    <message>
        <location line="+4" />
        <source>画面调节</source>
        <translation>Video adjustment</translation>
    </message>
    <message>
        <location line="+15" />
        <source>视频码率上限</source>
        <translation>Video bitrate limit</translation>
    </message>
    <message>
        <location line="+3" />
        <source>过高的码率可能导致设备端握手失败</source>
        <translation>An excessively high bitrate may cause the device handshake to fail</translation>
    </message>
    <message>
        <location line="+21" />
        <source>采集帧率上限</source>
        <translation>Capture frame rate limit</translation>
    </message>
    <message>
        <location line="+4" />
        <source>fps，0 不限制</source>
        <translation>fps, 0 = unlimited</translation>
    </message>
    <message>
        <location line="+15" />
        <source>采集最长边</source>
        <translation>Capture max dimension</translation>
    </message>
    <message>
        <location line="+4" />
        <source>px，0 不限制</source>
        <translation>px, 0 = unlimited</translation>
    </message>
    <message>
        <location line="+11" />
        <source>投屏与设备</source>
        <translation>Mirroring &amp; Device</translation>
    </message>
    <message>
        <location line="+14" />
        <source>剪贴板共享</source>
        <translation>Clipboard sharing</translation>
    </message>
    <message>
        <location line="+4" />
        <source>电脑与 Android 双向同步</source>
        <translation>Two-way sync between PC and Android</translation>
    </message>
    <message>
        <location line="+42" />
        <source>自动挂载手机文件系统</source>
        <translation>Auto-mount phone file system</translation>
    </message>
    <message>
        <location line="+1" />
        <source>所选设备在线后自动挂载</source>
        <translation>Mount automatically when the selected device is online</translation>
    </message>
    <message>
        <location line="+10" />
        <source>指针输入映射</source>
        <translation>Pointer input mapping</translation>
    </message>
    <message>
        <location line="+5" />
        <location line="+39" />
        <source>恢复默认</source>
        <translation>Restore defaults</translation>
    </message>
    <message>
        <location line="-31" />
        <source>点击端口或拖线连接。每个输入最多一个去向，修改立即生效。</source>
        <translation>Click ports or drag wires to connect. Each input has at most one destination; changes take effect immediately.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>黄色虚线表示能力缺失，可悬停或轻点查看详情。右键连线可断开；再次连接同一对端口也可断开。
多个输入连接到鼠标或笔时，先按下的输入持有该指针，抬起后释放。</source>
        <translation>Yellow dashed lines indicate missing capabilities; hover or tap for details. Right-click a connection to disconnect it; connecting the same pair again also disconnects.
When multiple inputs are connected to mouse or pen, the first pressed input owns the pointer until released.</translation>
    </message>
    <message>
        <location line="+19" />
        <source>音频路由</source>
        <translation>Audio routing</translation>
    </message>
    <message>
        <location line="+12" />
        <source>允许一对多。Android 输出遵循系统选择；默认主屏保留在 Android，虚拟屏转发到本机。</source>
        <translation>Many-to-many connections allowed. Android output follows the system selection; by default the main screen stays on Android and virtual displays are forwarded to the host.</translation>
    </message>
    <message>
        <location line="+5" />
        <source>Android 来源</source>
        <translation>Android source</translation>
    </message>
    <message>
        <location line="+1" />
        <source>播放去向</source>
        <translation>Playback destination</translation>
    </message>
    <message>
        <location line="+1" />
        <source>主屏幕</source>
        <translation>Main screen</translation>
    </message>
    <message>
        <location line="+0" />
        <location filename="audio/audiorouter.cpp" line="+180" />
        <source>耳机</source>
        <translation>Headset</translation>
    </message>
    <message>
        <location line="+1" />
        <source>安卓设备</source>
        <translation>Android device</translation>
    </message>
    <message>
        <location line="+0" />
        <source>本机</source>
        <translation>Host</translation>
    </message>
    <message>
        <location line="+1" />
        <source>仅限主屏幕。
Android 当前通过耳机播放的媒体声音。
系统使用耳机时，主屏声音按此行路由；其余情况按主屏幕行路由。</source>
        <translation>Main screen only.
Media audio currently playing through the headset on Android.
When the system uses a headset, main-screen audio follows this row; otherwise it follows the Main screen row.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>在 Android 系统当前选择的媒体设备上播放。</source>
        <translation>Play on the media device currently selected by Android.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>在 Windows 系统默认音频设备上播放。</source>
        <translation>Play on the Windows default audio device.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>
按应用 UID 采集，相同 UID 的虚拟屏共享音源。</source>
        <translation>
Captured per app UID; virtual displays with the same UID share an audio source.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>
系统使用耳机时，主屏声音按耳机行路由。</source>
        <translation>
When the system uses a headset, main-screen audio follows the Headset row.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>
仅限主屏幕。系统使用耳机时，此行决定主屏声音的播放去向。</source>
        <translation>
Main screen only. When the system uses a headset, this row determines where main-screen audio plays.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>
多个来源在本机混音，同一音源只播放一次。应用的音频采集策略决定其声音能否转发。</source>
        <translation>
Multiple sources are mixed on the host, and each source is played only once. An app's audio capture policy determines whether its audio can be forwarded.</translation>
    </message>
    <message>
        <location line="+18" />
        <source>同步系统音量</source>
        <translation>Sync system volume</translation>
    </message>
    <message>
        <location line="+1" />
        <source>本机播放跟随 Android 媒体音量；关闭后按 100% 基准播放。播放器自身音量仍有效。</source>
        <translation>Host playback follows Android media volume; when off, playback uses a 100% baseline. The player's own volume still applies.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>重新检测输出</source>
        <translation>Re-detect output</translation>
    </message>
    <message>
        <location line="+0" />
        <source>输出失败或设备重新连接后重试</source>
        <translation>Retry after output failure or device reconnection</translation>
    </message>
    <message>
        <location line="+14" />
        <source>电脑文件系统共享设置</source>
        <translation>PC file sharing settings</translation>
    </message>
    <message>
        <location line="+13" />
        <source>自动挂载</source>
        <translation>Auto-mount</translation>
    </message>
    <message>
        <location line="+3" />
        <source>设备上线时按当前模式启动 SMB 转发或挂载模拟磁盘</source>
        <translation>Start SMB forwarding or mount the emulated disk in the current mode when the device comes online</translation>
    </message>
    <message>
        <location line="+8" />
        <source>设置挂载路径</source>
        <translation>Set mount path</translation>
    </message>
    <message>
        <location line="+1" />
        <source>打开编辑窗口</source>
        <translation>Open editor dialog</translation>
    </message>
    <message>
        <location line="+3" />
        <source>默认模式</source>
        <translation>Default mode</translation>
    </message>
    <message>
        <location line="+1" />
        <source>SMB 转发需要支持 SMB 的文件管理器，模拟磁盘需要 Root，可由系统文件管理器识别。</source>
        <translation>SMB forwarding requires an SMB-capable file manager; emulated disk requires Root and is recognized by the system file manager.</translation>
    </message>
    <message>
        <location line="+24" />
        <source>SMB 登录凭据</source>
        <translation>SMB login credentials</translation>
    </message>
    <message>
        <location line="+26" />
        <source>使用 Windows 账户和密码</source>
        <translation>Use Windows account and password</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请注意不是！不是！不是！PIN！</source>
        <translation>Note: this is NOT a PIN!</translation>
    </message>
    <message>
        <location line="+1" />
        <source>设置一个固定凭据</source>
        <translation>Set fixed credentials</translation>
    </message>
    <message>
        <location line="+1" />
        <source>保存后不可再次查看，请妥善保管</source>
        <translation>Cannot be viewed again after saving; keep it safe</translation>
    </message>
    <message>
        <location line="+1" />
        <source>修改</source>
        <translation>Change</translation>
    </message>
    <message>
        <location line="+2" />
        <source>每次随机密码</source>
        <translation>Random password each time</translation>
    </message>
    <message>
        <location line="+1" />
        <source>真的有人会有闲心输入这么长吗……</source>
        <translation>Would anyone really bother typing something this long...</translation>
    </message>
    <message>
        <location line="+5" />
        <source>修改 SMB 凭据</source>
        <translation>Change SMB credentials</translation>
    </message>
    <message>
        <location line="+7" />
        <source>输入密码</source>
        <translation>Enter password</translation>
    </message>
    <message>
        <location line="+1" />
        <source>留空则保留现有密码</source>
        <translation>Leave blank to keep the existing password</translation>
    </message>
    <message>
        <location line="+12" />
        <location line="+9" />
        <source>无法保存凭据</source>
        <translation>Unable to save credentials</translation>
    </message>
    <message>
        <location line="-8" />
        <source>请输入不含域的用户名。首次保存时需要填写密码。</source>
        <translation>Enter a username without a domain. A password is required on first save.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>Windows 凭据管理器无法保存此凭据。</source>
        <translation>Windows Credential Manager could not save these credentials.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>兼容性</source>
        <translation>Compatibility</translation>
    </message>
    <message>
        <location line="+23" />
        <source>电脑文件系统</source>
        <translation>PC file system</translation>
    </message>
    <message>
        <location line="+3" />
        <source>为 SMB 2.1 提供只读访问支持</source>
        <translation>Provide read-only access support for SMB 2.1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>针对电脑文件系统挂载。安全起见不提供明文读写，如需要请自行架设 SMB 2.1 服务器。</source>
        <translation>For PC file system mounts. For security, plaintext read/write is not provided; set up an SMB 2.1 server yourself if needed.</translation>
    </message>
    <message>
        <location line="+14" />
        <location line="+602" />
        <source>切换 EnableLinkedConnections 状态</source>
        <translation>Toggle EnableLinkedConnections state</translation>
    </message>
    <message>
        <location line="-599" />
        <location line="+8" />
        <source>切换</source>
        <translation>Toggle</translation>
    </message>
    <message>
        <location line="+3" />
        <source>EnableLinkedConnections 已切换</source>
        <translation>EnableLinkedConnections toggled</translation>
    </message>
    <message>
        <location line="+1" />
        <source>注销或重启后生效。</source>
        <translation>Takes effect after signing out or restarting.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>已取消管理员授权</source>
        <translation>Administrator authorization canceled</translation>
    </message>
    <message>
        <location line="+1" />
        <source>系统设置没有改变。</source>
        <translation>System settings were not changed.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>无法切换 EnableLinkedConnections</source>
        <translation>Unable to toggle EnableLinkedConnections</translation>
    </message>
    <message>
        <location line="+5" />
        <source>投屏与窗口</source>
        <translation>Mirroring &amp; Window</translation>
    </message>
    <message>
        <location line="+3" />
        <source>在编码器受限的情况下降低分辨率</source>
        <translation>Reduce resolution when the encoder is constrained</translation>
    </message>
    <message>
        <location line="+1" />
        <source>如果编码器无法完整编码目标分辨率，则保持比例降低分辨率重试。关闭则以彼时最大支持编码渲染，可能不会遵循本机窗口比例。</source>
        <translation>If the encoder cannot encode the target resolution, lower the resolution proportionally and retry. When off, render at the maximum resolution the encoder supports at that time, which may not match the host window aspect ratio.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>开启：保留目标虚拟屏布局，仅等比降低视频流分辨率。下次打开投屏窗口生效。</source>
        <translation>On: keep the target virtual-display layout and only scale down the video stream proportionally. Takes effect the next time a mirror window is opened.</translation>
    </message>
    <message>
        <location line="+8" />
        <source>CPU 解码与渲染</source>
        <translation>CPU decoding and rendering</translation>
    </message>
    <message>
        <location line="+1" />
        <source>关闭时优先硬件解码并使用 GPU 渲染；开启时使用 CPU。下次打开投屏窗口生效。</source>
        <translation>When off, prefer hardware decoding with GPU rendering; when on, use CPU. Takes effect the next time a mirror window is opened.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>默认关闭：优先 D3D11VA 硬件解码，使用 GPU 渲染；硬解不可用时使用软件解码。
开启：使用 CPU 软件解码与渲染。下次打开投屏窗口生效。</source>
        <translation>Off by default: prefer D3D11VA hardware decoding with GPU rendering, falling back to software decoding when hardware decoding is unavailable.
On: use CPU software decoding and rendering. Takes effect the next time a mirror window is opened.</translation>
    </message>
    <message>
        <location line="+5" />
        <source>尝试响应窗口创建功能</source>
        <translation>Try responding to new window creation</translation>
    </message>
    <message>
        <location line="+1" />
        <source>响应微信小程序、Edge 新窗口的创建，若存在问题可关闭。关闭后会在同一窗口打开。</source>
        <translation>Respond to new window creation for WeChat mini-programs, Edge, etc.; turn off if there are issues. When off, new windows open in the same window.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>开启：应用自己新开窗口时，桌面上补一路对应的投屏窗口。
关闭：新窗口仍在原来那个投屏窗口里显示。</source>
        <translation>On: when an app opens a new window, create a corresponding mirror window on the desktop.
Off: new windows stay in the original mirror window.</translation>
    </message>
    <message>
        <location line="+6" />
        <source>输入与键盘</source>
        <translation>Input &amp; keyboard</translation>
    </message>
    <message>
        <location line="+2" />
        <source>阻止软键盘弹出</source>
        <translation>Prevent soft keyboard popup</translation>
    </message>
    <message>
        <location line="+1" />
        <source>避免遮挡界面</source>
        <translation>Avoid covering the interface</translation>
    </message>
    <message>
        <location line="+4" />
        <source>开启：投屏时向设备注册一个 UHID 硬件键盘（系统眼里就是一把真键盘，走设备自己的键位布局），桌面窗口有焦点时输入框不再弹出软键盘。
窗口失焦（比如切到应用窗口）或退出投屏时会注销这把键盘，输入法恢复。
关闭：继续使用系统 SDK 键盘注入，软键盘照常弹出。</source>
        <translation>On: while mirroring, register a UHID hardware keyboard with the device (it appears as a real keyboard to the system and uses the device's own key layout); input fields no longer pop up the soft keyboard while the desktop window has focus.
The keyboard is unregistered when the window loses focus (e.g. switching to an app window) or mirroring stops, and the IME resumes.
Off: keep using SDK key injection, and the soft keyboard pops up as usual.</translation>
    </message>
    <message>
        <source>使用更强的阻止策略</source>
        <translation>Use stronger blocking strategy</translation>
    </message>
    <message>
        <source>有连接时直接禁用输入法。</source>
        <translation>Disable input methods directly while connected.</translation>
    </message>
    <message>
        <source>开启：设备有活动连接时临时禁用全部 Android 输入法，断开或关闭后恢复原来的输入法配置。</source>
        <translation>On: temporarily disable all Android input methods while a device connection is active; restore the original IME configuration when disconnected or turned off.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>传递本机输入法</source>
        <translation>Forward host IME</translation>
    </message>
    <message>
        <location line="+1" />
        <source>关闭后在虚拟屏中只能打英文</source>
        <translation>When off, only English input is possible in virtual displays</translation>
    </message>
    <message>
        <location line="+12" />
        <source>使用 Root 启动受限快捷方式</source>
        <translation>Use Root to launch restricted shortcuts</translation>
    </message>
    <message>
        <location line="+1" />
        <source>Shell 和辅助 APK 无法启动时允许使用 su，需要 Root 授权，仅作用于快捷方式。</source>
        <translation>Allow using su when Shell and the helper APK cannot launch; requires Root authorization and applies only to shortcuts.</translation>
    </message>
    <message>
        <location line="+12" />
        <source>强制使用sndcpy</source>
        <translation>Force sndcpy</translation>
    </message>
    <message>
        <location line="+1" />
        <source>sndcpy默认只对Android 10生效</source>
        <translation>sndcpy is only used for Android 10 by default</translation>
    </message>
    <message>
        <location line="+4" />
        <source>开启：Android 11+ 也用 sndcpy 转发声音（需要设备上授权“录制/投放”）。
关闭：按 Android 版本自动选择 —— 11+ 用 scrcpy 自带音频，10 用 sndcpy。
下次启动投屏生效。</source>
        <translation>On: also use sndcpy for audio forwarding on Android 11+ (requires "Start recording/casting" authorization on the device).
Off: choose automatically by Android version — native scrcpy audio on 11+, sndcpy on 10.
Takes effect the next time mirroring starts.</translation>
    </message>
    <message>
        <location line="+6" />
        <source>强制混合所有音频输出</source>
        <translation>Force-mix all audio output</translation>
    </message>
    <message>
        <location line="+1" />
        <source>调试用：不按应用过滤，采集所有应用的声音</source>
        <translation>For debugging: capture all app audio without per-app filtering</translation>
    </message>
    <message>
        <location line="+4" />
        <source>开启：任何窗口都抓取设备全部音频（等同 Android 13 以下的回退行为）。
关闭：应用窗口只抓它自己的应用，桌面窗口抓全部。</source>
        <translation>On: every window captures all device audio (same as the Android &lt;13 fallback).
Off: app windows capture only their own app, while desktop windows capture everything.</translation>
    </message>
    <message>
        <location line="-908" />
        <source>外观</source>
        <translation>Appearance</translation>
    </message>
    <message>
        <location line="+127" />
        <source>外观设置</source>
        <translation>Appearance settings</translation>
    </message>
    <message>
        <location line="-73" />
        <location line="+85" />
        <location line="+20" />
        <source>跟随系统</source>
        <translation>Follow system</translation>
    </message>
    <message>
        <location line="-19" />
        <location filename="ui/themecontroller.cpp" line="+152" />
        <location line="+33" />
        <source>深色</source>
        <translation>Dark</translation>
    </message>
    <message>
        <location line="+1" />
        <location filename="ui/themecontroller.cpp" line="-32" />
        <location line="+33" />
        <source>浅色</source>
        <translation>Light</translation>
    </message>
    <message>
        <location line="+13" />
        <source>主题色</source>
        <translation>Theme color</translation>
    </message>
    <message>
        <location line="+4" />
        <source>默认</source>
        <translation>Default</translation>
    </message>
    <message>
        <location line="+2" />
        <source>自定义</source>
        <translation>Custom</translation>
    </message>
    <message>
        <location line="+8" />
        <source>选择...</source>
        <translation>Choose...</translation>
    </message>
    <message>
        <location line="+42" />
        <source>选择主题色</source>
        <translation>Choose theme color</translation>
    </message>
    <message>
        <location line="+705" />
        <source>数据与诊断</source>
        <translation>Data &amp; diagnostics</translation>
    </message>
    <message>
        <location line="+6" />
        <source>文件系统写入</source>
        <translation>File system writes</translation>
    </message>
    <message>
        <location line="+2" />
        <source>只读的电脑文件系统</source>
        <translation>Read-only PC file system</translation>
    </message>
    <message>
        <location line="+1" />
        <source>防止通过模拟磁盘修改电脑文件</source>
        <translation>Prevent modifying PC files through the emulated disk</translation>
    </message>
    <message>
        <location line="+11" />
        <source>只读的手机文件系统</source>
        <translation>Read-only phone file system</translation>
    </message>
    <message>
        <location line="+1" />
        <source>防止意外更改</source>
        <translation>Prevent accidental changes</translation>
    </message>
    <message>
        <location line="+11" />
        <source>开启命名空间写入</source>
        <translation>Enable namespace writes</translation>
    </message>
    <message>
        <location line="+18" />
        <source>调试日志</source>
        <translation>Debug logs</translation>
    </message>
    <message>
        <location line="+18" />
        <source>显示帧合成性能</source>
        <translation>Show frame pipeline performance</translation>
    </message>
    <message>
        <location line="+9" />
        <source>开启后在程序日志中显示网络收包、解码提交、FFmpeg 耗时和帧间隔。</source>
        <translation>When enabled, show network packet arrival, decoder submission, FFmpeg timings, and frame intervals in the program log.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>虚拟屏 Activity / 任务栈生命周期事件</source>
        <translation>Virtual display Activity / task stack lifecycle events</translation>
    </message>
    <message>
        <location line="+8" />
        <source>开启后在程序日志中显示任务栈回调、目标任务快照、display 移除和窗口结束原因。</source>
        <translation>When enabled, show task stack callbacks, target task snapshots, display removal, and window end reasons in the program log.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>输入法桥：焦点查询 / 回包 / 写文本</source>
        <translation>IME bridge: focus query / replies / text writing</translation>
    </message>
    <message>
        <location line="+8" />
        <source>开启后在程序日志中显示 D_IME：焦点查询结果、回包、浮框和写文本失败。
设备端日志同样即时生效（走 SET_DEBUG 控制消息）。</source>
        <translation>When enabled, show D_IME entries in the program log: focus query results, replies, floating input box, and text write failures.
Device-side logs take effect immediately too (via the SET_DEBUG control message).</translation>
    </message>
    <message>
        <location line="+17" />
        <source>音频管线：采集目标 / 开关 / UID</source>
        <translation>Audio pipeline: capture target / enable state / UID</translation>
    </message>
    <message>
        <location line="+8" />
        <source>开启后在程序日志中显示 D_AUDIO：采集开关、目标应用、UID 和 AudioPolicy。
设备端日志同样即时生效（走 SET_DEBUG 控制消息）。</source>
        <translation>When enabled, show D_AUDIO entries in the program log: capture enable state, target app, UID, and AudioPolicy.
Device-side logs take effect immediately too (via the SET_DEBUG control message).</translation>
    </message>
    <message>
        <location line="+17" />
        <source>设备树变化 / get-state 结果</source>
        <translation>Device tree changes / get-state results</translation>
    </message>
    <message>
        <location line="+8" />
        <source>开启后记录 USB 设备树变化，以及每次 `adb get-state` 的检查结果。</source>
        <translation>When enabled, log USB device tree changes and the result of each `adb get-state` check.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>窗口尺寸记忆</source>
        <translation>Window size memory</translation>
    </message>
    <message>
        <location line="+13" />
        <source>清除设备的所有窗口尺寸记忆</source>
        <translation>Clear all window size memory for the device</translation>
    </message>
    <message>
        <location line="+5" />
        <source>每个设备与应用窗口的尺寸会保存到本地 SQLite</source>
        <translation>The size of each device and app window is saved to local SQLite</translation>
    </message>
    <message>
        <location line="+5" />
        <location line="+194" />
        <location line="+42" />
        <source>请选择设备</source>
        <translation>Select a device</translation>
    </message>
    <message>
        <location line="-230" />
        <location line="+1" />
        <source>刷新设备列表</source>
        <translation>Refresh device list</translation>
    </message>
    <message>
        <location line="+25" />
        <location line="+181" />
        <source>清除</source>
        <translation>Clear</translation>
    </message>
    <message>
        <location line="-178" />
        <location line="+192" />
        <source>全部清除</source>
        <translation>Clear all</translation>
    </message>
    <message>
        <location line="-181" />
        <source>指定 adb</source>
        <translation>Specify adb</translation>
    </message>
    <message>
        <location line="+17" />
        <source>文件夹和exe均可...</source>
        <translation>Folder or exe...</translation>
    </message>
    <message>
        <location line="+4" />
        <source>浏览...</source>
        <translation>Browse...</translation>
    </message>
    <message>
        <location line="+11" />
        <source>留空或只写 adb.exe 时按 PATH 查找；填文件夹会自动补上 adb.exe</source>
        <translation>Leave blank or specify only adb.exe to search PATH; a folder automatically gets adb.exe appended</translation>
    </message>
    <message>
        <location line="+21" />
        <source>请求重启 adb 服务</source>
        <translation>Request restarting adb service</translation>
    </message>
    <message>
        <location line="+1" />
        <source>先执行 adb kill-server，再执行 adb start-server</source>
        <translation>Run adb kill-server, then adb start-server</translation>
    </message>
    <message>
        <location line="+1" />
        <location line="+9" />
        <location line="+319" />
        <source>执行</source>
        <translation>Run</translation>
    </message>
    <message>
        <location line="-321" />
        <source>杀死所有 adb 服务并重启</source>
        <translation>Kill all adb services and restart</translation>
    </message>
    <message>
        <location line="+1" />
        <source>执行 taskkill /F /T /IM adb.exe 后重新拉起 start-server</source>
        <translation>Run taskkill /F /T /IM adb.exe, then start-server again</translation>
    </message>
    <message>
        <location line="+102" />
        <source>清除窗口尺寸记忆</source>
        <translation>Clear window size memory</translation>
    </message>
    <message>
        <location line="+1" />
        <source>清除设备 %1 的所有应用窗口尺寸记忆？</source>
        <translation>Clear all app window size memory for device %1?</translation>
    </message>
    <message>
        <location line="+13" />
        <source>全部清除窗口尺寸记忆</source>
        <translation>Clear all window size memory</translation>
    </message>
    <message>
        <location line="+1" />
        <source>清除所有设备保存的应用窗口尺寸？此操作不可撤销。</source>
        <translation>Clear saved app window sizes for all devices? This cannot be undone.</translation>
    </message>
    <message>
        <location line="+35" />
        <source>当前状态：%1。开启后，在 UAC 提升的命令行也可以访问挂载的磁盘，但会大大降低安全性。切换状态重启/注销后生效。</source>
        <translation>Current state: %1. When enabled, elevated (UAC) command lines can also access mapped drives, but security is significantly reduced. Changes take effect after restarting/signing out.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>已开启</source>
        <translation>Enabled</translation>
    </message>
    <message>
        <location line="+0" />
        <source>已关闭</source>
        <translation>Disabled</translation>
    </message>
    <message>
        <location line="+8" />
        <source>开启后，任何 UAC 提升的进程都能读到当前用户映射的网络驱动器，安全性明显降低。
继续将请求管理员权限修改系统设置，注销或重启后生效。</source>
        <translation>When enabled, any elevated (UAC) process can read the current user's mapped network drives, noticeably reducing security.
Continuing will request administrator permission to change system settings; takes effect after signing out or restarting.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>关闭后，UAC 提升的进程将看不到当前用户映射的网络驱动器。
继续将请求管理员权限修改系统设置，注销或重启后生效。</source>
        <translation>When disabled, elevated (UAC) processes will no longer see the current user's mapped network drives.
Continuing will request administrator permission to change system settings; takes effect after signing out or restarting.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>继续</source>
        <translation>Continue</translation>
    </message>
    <message>
        <location line="+5" />
        <source>等待授权…</source>
        <translation>Waiting for authorization…</translation>
    </message>
    <message>
        <location line="+67" />
        <source>选择 adb.exe</source>
        <translation>Select adb.exe</translation>
    </message>
    <message>
        <location line="+12" />
        <source>只能选择 adb.exe</source>
        <translation>Only adb.exe can be selected</translation>
    </message>
    <message>
        <location line="+1" />
        <source>请选择 adb.exe 本身，而不是其它可执行文件。</source>
        <translation>Select adb.exe itself, not another executable.</translation>
    </message>
    <message>
        <location line="+18" />
        <source>adb 路径无效</source>
        <translation>Invalid adb path</translation>
    </message>
    <message>
        <location line="+0" />
        <source>请填写文件夹或 adb 可执行文件。</source>
        <translation>Enter a folder or the adb executable.</translation>
    </message>
    <message>
        <location line="+35" />
        <source>将杀死当前 adb 服务进程并重新启动。</source>
        <translation>The current adb service process will be killed and restarted.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>将请求 adb 服务重新启动。</source>
        <translation>The adb service will be asked to restart.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>

请注意以下无线连接将中断：
</source>
        <translation>

Note that the following wireless connections will be disconnected:
</translation>
    </message>
    <message>
        <location line="+7" />
        <source>杀死并重启 adb 服务</source>
        <translation>Kill and restart adb service</translation>
    </message>
    <message>
        <location line="+4" />
        <source>杀死并重启</source>
        <translation>Kill and restart</translation>
    </message>
    <message>
        <location filename="ui/themecontroller.cpp" line="-36" />
        <source>外观：固定为%1，内容不跟随系统</source>
        <translation>Appearance: fixed to %1; content does not follow the system</translation>
    </message>
    <message>
        <location line="+34" />
        <source>外观：标题栏切换为%1，已固定该颜色（退出跟随系统）</source>
        <translation>Appearance: title bar switched to %1; color fixed (follow system off)</translation>
    </message>
    <message>
        <location line="+62" />
        <source>外观：系统强调色变化，已重新应用</source>
        <translation>Appearance: system accent color changed; reapplied</translation>
    </message>
    <message>
        <location filename="ui/widgets/adbdevicerow.cpp" line="+4" />
        <source>离线</source>
        <translation>Offline</translation>
    </message>
    <message>
        <location line="+4" />
        <source>未授权</source>
        <translation>Unauthorized</translation>
    </message>
    <message>
        <location line="+2" />
        <location filename="adb/devicecaps.cpp" line="-142" />
        <location line="+16" />
        <location line="+26" />
        <location line="+11" />
        <location line="+15" />
        <location line="+40" />
        <location line="+11" />
        <location line="+16" />
        <location line="+18" />
        <location line="+19" />
        <location filename="scrcpy/scrcpyconnection.cpp" line="-691" />
        <location line="+1084" />
        <source>未知</source>
        <translation>Unknown</translation>
    </message>
    <message>
        <location line="+42" />
        <source>%1, 状态: %2</source>
        <translation>%1, status: %2</translation>
    </message>
    <message>
        <location line="+22" />
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="-3" />
        <source>断开</source>
        <translation>Disconnect</translation>
    </message>
    <message>
        <location line="+5" />
        <source>USB 设备不支持 adb 断开；请直接拔掉数据线</source>
        <translation>USB devices do not support adb disconnect; unplug the cable instead</translation>
    </message>
    <message>
        <location line="+10" />
        <source>USB 设备处于离线状态，请重新插拔</source>
        <translation>USB device is offline; reconnect the cable</translation>
    </message>
    <message>
        <location line="+7" />
        <source>请先在手机上允许 USB 调试授权</source>
        <translation>Allow USB debugging authorization on the phone first</translation>
    </message>
    <message>
        <location line="+6" />
        <source>当前设备状态不可连接</source>
        <translation>Current device state cannot connect</translation>
    </message>
    <message>
        <location filename="ui/widgets/bandwidthchart.cpp" line="+121" />
        <source>60 秒前</source>
        <translation>60 seconds ago</translation>
    </message>
    <message>
        <location line="+1" />
        <source>现在</source>
        <translation>Now</translation>
    </message>
    <message>
        <location line="+1" />
        <source>对数刻度</source>
        <translation>Logarithmic scale</translation>
    </message>
    <message>
        <location filename="ui/widgets/confirmdialog.cpp" line="+5" />
        <source>关闭</source>
        <translation>Close</translation>
    </message>
    <message>
        <location filename="ui/widgets/inputroutingwidget.h" line="+17" />
        <source>鼠标</source>
        <translation>Mouse</translation>
    </message>
    <message>
        <location line="+1" />
        <source>笔</source>
        <translation>Pen</translation>
    </message>
    <message>
        <location line="+1" />
        <source>触摸</source>
        <translation>Touch</translation>
    </message>
    <message>
        <location line="+5" />
        <source>同类型映射。传递输入设备实际报告的能力。</source>
        <translation>Same-type mapping. Passes the capabilities actually reported by the input device.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>缺少真实笔压、倾斜和橡皮擦信息。
主键按下使用固定压力，副键和滚轮不转为笔输入。</source>
        <translation>Lacks real pen pressure, tilt, and eraser information.
Primary button presses use fixed pressure; secondary buttons and wheel are not converted to pen input.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>鼠标只有一个位置，无法提供真实多指触点。
按下使用固定压力。悬停、副键和滚轮不作为触摸传递。</source>
        <translation>A mouse has only one position and cannot provide true multi-touch points.
Presses use fixed pressure. Hover, secondary buttons, and wheel are not passed as touch.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>鼠标输出无法表达笔压、倾斜和橡皮擦语义。
笔尖按压转换为鼠标主键。</source>
        <translation>Mouse output cannot express pen pressure, tilt, or eraser semantics.
Pen tip presses are converted to the primary mouse button.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>保留位置和设备报告的压力。
触摸输出无法表达笔的倾斜和橡皮擦语义。</source>
        <translation>Keeps position and pressure reported by the device.
Touch output cannot express pen tilt or eraser semantics.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>只转发最先按下的触点，其他触点不控制鼠标。
独立触点和压力信息无法保留。</source>
        <translation>Only the first pressed touch point is forwarded; other points do not control the mouse.
Independent touch points and pressure information cannot be preserved.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>只转发最先按下的触点及其压力。
无法补齐真实笔的倾斜、橡皮擦和笔尖身份信息。</source>
        <translation>Only the first pressed touch point and its pressure are forwarded.
Real pen tilt, eraser, and tool identity cannot be provided.</translation>
    </message>
    <message>
        <location line="+8" />
        <source>本机输入</source>
        <translation>Host input</translation>
    </message>
    <message>
        <location line="+0" />
        <source>端机输出</source>
        <translation>Device output</translation>
    </message>
    <message>
        <location filename="ui/widgets/mdnsdevicerow.cpp" line="-29" />
        <source>%1, 配对: %2, 连接: %3</source>
        <translation>%1, pair: %2, connect: %3</translation>
    </message>
    <message>
        <location line="+24" />
        <source>配对中…</source>
        <translation>Pairing…</translation>
    </message>
    <message>
        <location filename="ui/widgets/pairingdialog.cpp" line="-65" />
        <source>配对 %1</source>
        <translation>Pair %1</translation>
    </message>
    <message>
        <location line="+10" />
        <source>六位配对码</source>
        <translation>Six-digit pairing code</translation>
    </message>
    <message>
        <location line="+8" />
        <source>配对码显示在手机的“使用配对码配对设备”弹窗中</source>
        <translation>The pairing code is shown in the "Pair device with pairing code" dialog on the phone</translation>
    </message>
    <message>
        <location line="+47" />
        <source>请输入 6 位配对码</source>
        <translation>Enter the 6-digit pairing code</translation>
    </message>
    <message>
        <location filename="ui/widgets/taskcenter.cpp" line="+72" />
        <location line="+6" />
        <source>状态中心</source>
        <translation>Activity center</translation>
    </message>
    <message>
        <location line="+14" />
        <source>清除已完成的条目</source>
        <translation>Clear completed items</translation>
    </message>
    <message>
        <location line="+16" />
        <source>暂无任务。</source>
        <translation>No tasks.</translation>
    </message>
    <message>
        <location filename="app/appconfig.cpp" line="+865" />
        <source>无效的调试日志选项“%1”</source>
        <translation>Invalid debug log option "%1"</translation>
    </message>
    <message>
        <location filename="app/appiconloader.cpp" line="-147" />
        <source>无法启动 adb（%1），检查设置页里的 adb 路径</source>
        <translation>Unable to start adb (%1); check the adb path in Settings</translation>
    </message>
    <message>
        <location line="+41" />
        <source>已取消</source>
        <translation>Canceled</translation>
    </message>
    <message>
        <location line="+8" />
        <source>服务端 jar 不支持 app_icons（旧版本），请用仓库里重新构建并部署的 scrcpy-server-v4.1</source>
        <translation>The server jar does not support app_icons (old version); use scrcpy-server-v4.1 rebuilt and deployed from the repository</translation>
    </message>
    <message>
        <location line="+13" />
        <source>超时（%1 秒）</source>
        <translation>Timeout (%1 s)</translation>
    </message>
    <message>
        <location line="+15" />
        <source>adb 被异常终止</source>
        <translation>adb was terminated unexpectedly</translation>
    </message>
    <message>
        <location line="+8" />
        <source>adb 退出码 %1</source>
        <translation>adb exit code %1</translation>
    </message>
    <message>
        <location line="+1" />
        <source>adb 退出码 %1：%2</source>
        <translation>adb exit code %1: %2</translation>
    </message>
    <message>
        <location line="+41" />
        <location filename="audio/sndcpysession.cpp" line="+111" />
        <source>没有可用的设备序列号</source>
        <translation>No device serial number available</translation>
    </message>
    <message>
        <location line="+60" />
        <source>导出图标失败：%1</source>
        <translation>Failed to export icons: %1</translation>
    </message>
    <message>
        <location line="+7" />
        <source>服务端没有报告导出结果（可能中途退出）</source>
        <translation>The server did not report an export result (it may have exited early)</translation>
    </message>
    <message>
        <location filename="app/applauncher.h" line="+46" />
        <source>启动请求缺少设备、显示器或 Intent。</source>
        <translation>The launch request is missing device, display, or Intent.</translation>
    </message>
    <message>
        <location line="+20" />
        <source>启动操作超时，未自动重复执行。</source>
        <translation>Launch operation timed out and was not retried automatically.</translation>
    </message>
    <message>
        <location line="+12" />
        <source>Root 未授权或不可用：</source>
        <translation>Root not authorized or unavailable: </translation>
    </message>
    <message>
        <location line="+18" />
        <source>快捷方式启动权限不足；APK 不可用，Root 启动未启用。</source>
        <translation>Insufficient permission to launch the shortcut; APK unavailable and Root launch not enabled.</translation>
    </message>
    <message>
        <location filename="app/filesystemmount.cpp" line="+3" />
        <source>卸载卷 %1</source>
        <translation>Unmount volume %1</translation>
    </message>
    <message>
        <location line="+18" />
        <source>无法通知文件系统挂载进程卸载。</source>
        <translation>Unable to notify the file system mount process to unmount.</translation>
    </message>
    <message>
        <location line="+6" />
        <location line="+149" />
        <source>手机文件系统：%1</source>
        <translation>Phone file system: %1</translation>
    </message>
    <message>
        <location line="-139" />
        <source>本机 ADB 服务不可用，请在设置中重启 adb 服务。</source>
        <translation>Local ADB service unavailable; restart adb service in Settings.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>，请检查设备连接。</source>
        <translation>, check the device connection.</translation>
    </message>
    <message>
        <location line="+18" />
        <source>文件系统挂载组件未安装。</source>
        <translation>File system mount component is not installed.</translation>
    </message>
    <message>
        <location line="+7" />
        <source>无法创建文件系统挂载会话：%1</source>
        <translation>Unable to create file system mount session: %1</translation>
    </message>
    <message>
        <location line="+48" />
        <source>无法启动文件系统挂载进程：%1</source>
        <translation>Unable to start file system mount process: %1</translation>
    </message>
    <message>
        <location line="+9" />
        <source>正在挂载手机文件系统…</source>
        <translation>Mounting phone file system…</translation>
    </message>
    <message>
        <location line="+2" />
        <source>把手机存储挂成电脑上的盘符…</source>
        <translation>Mounting phone storage as a drive on the PC…</translation>
    </message>
    <message>
        <location line="+35" />
        <source>手机文件系统已挂载为 %1</source>
        <translation>Phone file system mounted as %1</translation>
    </message>
    <message>
        <location line="+2" />
        <source>已挂载为 %1</source>
        <translation>Mounted as %1</translation>
    </message>
    <message>
        <location line="+12" />
        <source>手机文件系统挂载进程异常退出。</source>
        <translation>Phone file system mount process exited unexpectedly.</translation>
    </message>
    <message>
        <location line="+2" />
        <source>进程退出时尚未建立盘符映射。</source>
        <translation>No drive mapping was established before the process exited.</translation>
    </message>
    <message>
        <location line="+4" />
        <source>手机文件系统已卸载。</source>
        <translation>Phone file system unmounted.</translation>
    </message>
    <message>
        <location filename="app/linkedconnections.cpp" line="+82" />
        <source>找不到 powershell.exe，无法请求管理员权限。</source>
        <translation>powershell.exe not found; cannot request administrator permission.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>执行脚本的进程被终止了。</source>
        <translation>The script process was terminated.</translation>
    </message>
    <message>
        <location line="+8" />
        <source>脚本以退出码 %1 结束。</source>
        <translation>The script exited with code %1.</translation>
    </message>
    <message>
        <location line="+5" />
        <source>系统设置没有发生变化。</source>
        <translation>System settings were not changed.</translation>
    </message>
    <message>
        <location filename="app/logbus.cpp" line="+98" />
        <source>请选择日志文件。</source>
        <translation>Select a log file.</translation>
    </message>
    <message>
        <location line="+54" />
        <location line="+8" />
        <source>信息</source>
        <translation>Info</translation>
    </message>
    <message>
        <location line="-6" />
        <source>完成</source>
        <translation>Done</translation>
    </message>
    <message>
        <location line="+2" />
        <source>警告</source>
        <translation>Warning</translation>
    </message>
    <message>
        <location line="+2" />
        <source>错误</source>
        <translation>Error</translation>
    </message>
    <message>
        <location filename="app/pcdisksession.cpp" line="-165" />
        <source>缺少 Android 模拟磁盘组件。</source>
        <translation>Missing Android emulated-disk component.</translation>
    </message>
    <message>
        <location line="+23" />
        <source>ADB 操作超时。</source>
        <translation>ADB operation timed out.</translation>
    </message>
    <message>
        <location line="+14" />
        <source>模拟磁盘清理失败：</source>
        <translation>Emulated disk cleanup failed: </translation>
    </message>
    <message>
        <location line="+1" />
        <source>模拟磁盘清理超时，请检查手机上的残留卷。</source>
        <translation>Emulated disk cleanup timed out; check for residual volumes on the phone.</translation>
    </message>
    <message>
        <location line="+13" />
        <source>缺少适用于设备架构 %1 的模拟磁盘组件。</source>
        <translation>Missing emulated-disk component for device architecture %1.</translation>
    </message>
    <message>
        <location line="+25" />
        <source>电脑目录服务启动失败。</source>
        <translation>PC directory service failed to start.</translation>
    </message>
    <message>
        <location line="+51" />
        <source>/storage/%1 被应用写入，包含 %2 个文件夹、%3 个文件或其他条目。请清理，或更换挂载点（不建议）。</source>
        <translation>/storage/%1 was written to by apps and contains %2 folders and %3 files or other entries. Clean it up, or change the mount point (not recommended).</translation>
    </message>
    <message>
        <location line="+9" />
        <source>Android 模拟磁盘组件返回了无效的卷标识。</source>
        <translation>The Android emulated-disk component returned an invalid volume ID.</translation>
    </message>
    <message>
        <location line="+25" />
        <source>%1已退出（%2）。</source>
        <translation>%1 exited (%2).</translation>
    </message>
    <message>
        <location line="+1" />
        <source>模拟磁盘客户端</source>
        <translation>Emulated disk client</translation>
    </message>
    <message>
        <location line="+1" />
        <source>电脑目录服务</source>
        <translation>PC directory service</translation>
    </message>
    <message>
        <location line="+3" />
        <source>被强制结束</source>
        <translation>Forced termination</translation>
    </message>
    <message>
        <location line="+3" />
        <source>最后输出：</source>
        <translation>Last output: </translation>
    </message>
    <message>
        <location line="+4" />
        <source>等待系统挂载超时，请确认手机已解锁并已授予 Root。</source>
        <translation>Timed out waiting for the system mount; make sure the phone is unlocked and Root is granted.</translation>
    </message>
    <message>
        <location filename="app/sessionbus.cpp" line="+1" />
        <source>设备已断开：%1</source>
        <translation>Device disconnected: %1</translation>
    </message>
    <message>
        <location filename="adb/adbservice.cpp" line="+35" />
        <source>ADB server 响应超时</source>
        <translation>ADB server response timed out</translation>
    </message>
    <message>
        <location line="+11" />
        <source>ADB server 连接已关闭</source>
        <translation>ADB server connection closed</translation>
    </message>
    <message>
        <location line="+13" />
        <source>ADB 请求长度无效</source>
        <translation>Invalid ADB request length</translation>
    </message>
    <message>
        <location line="+20" />
        <source>ADB server 返回无效状态</source>
        <translation>ADB server returned an invalid status</translation>
    </message>
    <message>
        <location line="+17" />
        <source>ADB server 返回无效长度</source>
        <translation>ADB server returned an invalid length</translation>
    </message>
    <message>
        <location line="+9" />
        <source>ADB server 拒绝请求</source>
        <translation>ADB server rejected the request</translation>
    </message>
    <message>
        <location filename="adb/devicecaps.cpp" line="-203" />
        <source>未知（按 Android 11+ 尝试）</source>
        <translation>Unknown (trying as Android 11+)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>⚠️ 混合输出（已强制）</source>
        <translation>⚠️ Mixed output (forced)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>✅ 独立控制（按应用采集）</source>
        <translation>✅ Independent control (per-app capture)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>⚠️ 混合输出（Android 11–12）</source>
        <translation>⚠️ Mixed output (Android 11–12)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>⚠️ 仅 sndcpy（Android 10）</source>
        <translation>⚠️ sndcpy only (Android 10)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>❌ 无法使用（需要 Android 10+）</source>
        <translation>❌ Unavailable (Android 10+ required)</translation>
    </message>
    <message>
        <location line="+11" />
        <source>✅ 支持（Android 10+）</source>
        <translation>✅ Supported (Android 10+)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>❌ 不支持（需要 Android 10+）</source>
        <translation>❌ Not supported (Android 10+ required)</translation>
    </message>
    <message>
        <location line="+11" />
        <source>❌ 需要 Android 8+</source>
        <translation>❌ Android 8+ required</translation>
    </message>
    <message>
        <location line="+5" />
        <source>❌ 缺少 uiautomator.jar</source>
        <translation>❌ Missing uiautomator.jar</translation>
    </message>
    <message>
        <location line="+5" />
        <source>✅ 可用</source>
        <translation>✅ Available</translation>
    </message>
    <message>
        <location line="+7" />
        <source>✅ 可用（UHID）</source>
        <translation>✅ Available (UHID)</translation>
    </message>
    <message>
        <location line="+9" />
        <source>❌ 内核无 UHID</source>
        <translation>❌ Kernel lacks UHID</translation>
    </message>
    <message>
        <location line="+10" />
        <location line="+16" />
        <location line="+9" />
        <location line="+75" />
        <location line="+17" />
        <source>✅ 支持</source>
        <translation>✅ Supported</translation>
    </message>
    <message>
        <location line="-112" />
        <location line="+16" />
        <source>❌ 需要 Android 5.0+</source>
        <translation>❌ Android 5.0+ required</translation>
    </message>
    <message>
        <location line="+8" />
        <source>✅ 支持（设备端渲染）</source>
        <translation>✅ Supported (rendered on device)</translation>
    </message>
    <message>
        <location line="+11" />
        <source>（受设置控制）</source>
        <translation> (controlled by Settings)</translation>
    </message>
    <message>
        <location line="+32" />
        <source>（最高 %1 Hz）</source>
        <translation> (max %1 Hz)</translation>
    </message>
    <message>
        <location line="+11" />
        <source>⏸️ 暂未实现</source>
        <translation>⏸️ Not implemented yet</translation>
    </message>
    <message>
        <location line="+5" />
        <source>✅ 支持（已挂载）</source>
        <translation>✅ Supported (mounted)</translation>
    </message>
    <message>
        <location line="+4" />
        <source>❌ 本机挂载组件不可用</source>
        <translation>❌ Host mount component unavailable</translation>
    </message>
    <message>
        <location line="+12" />
        <location line="+15" />
        <source>❌ 不支持此设备架构</source>
        <translation>❌ This device architecture is not supported</translation>
    </message>
    <message>
        <location line="-11" />
        <source>✅ 已挂载（读写）</source>
        <translation>✅ Mounted (read/write)</translation>
    </message>
    <message>
        <location line="+1" />
        <source>✅ 已挂载（只读）</source>
        <translation>✅ Mounted (read-only)</translation>
    </message>
    <message>
        <location line="+2" />
        <source>✅ SMB 转发中</source>
        <translation>✅ SMB forwarding</translation>
    </message>
    <message>
        <location line="+2" />
        <source>❌ 本机共享组件不可用</source>
        <translation>❌ Host sharing component unavailable</translation>
    </message>
    <message>
        <location filename="adb/devicestate.cpp" line="-76" />
        <source>adb 找不到任何设备</source>
        <translation>adb found no devices</translation>
    </message>
    <message>
        <location line="+4" />
        <source>设备处于 offline 状态</source>
        <translation>Device is offline</translation>
    </message>
    <message>
        <location line="+4" />
        <source>adb 连接被关闭</source>
        <translation>adb connection closed</translation>
    </message>
    <message>
        <location line="+5" />
        <source>adb 上已经没有这台设备</source>
        <translation>Device no longer exists in adb</translation>
    </message>
    <message>
        <location line="+17" />
        <location filename="scrcpy/scrcpyconnection.cpp" line="-19" />
        <source>设备端断开了连接</source>
        <translation>Device disconnected</translation>
    </message>
    <message>
        <location line="+2" />
        <source>设备端关闭了连接</source>
        <translation>Device closed the connection</translation>
    </message>
    <message>
        <location line="+10" />
        <source>连接被对端关闭</source>
        <translation>Connection closed by peer</translation>
    </message>
    <message>
        <location line="+38" />
        <source>设备状态未知</source>
        <translation>Device state unknown</translation>
    </message>
    <message>
        <location line="+5" />
        <source>设备已从系统移除</source>
        <translation>Device removed from system</translation>
    </message>
    <message>
        <location filename="adb/devicewatcher.cpp" line="+68" />
        <source>[D_DEVICE] USB 通知兼容监听已启动</source>
        <translation>[D_DEVICE] USB notification compatibility listener started</translation>
    </message>
    <message>
        <location line="+45" />
        <source>[D_DEVICE] ADB 设备订阅中断：%1</source>
        <translation>[D_DEVICE] ADB device subscription interrupted: %1</translation>
    </message>
    <message>
        <location line="+36" />
        <source>[D_DEVICE] 设备树变化（USB 插拔）</source>
        <translation>[D_DEVICE] Device tree changed (USB plugged/unplugged)</translation>
    </message>
    <message>
        <location line="+69" />
        <source>本机 ADB 服务不可用</source>
        <translation>Local ADB service unavailable</translation>
    </message>
    <message>
        <location line="+0" />
        <source>未确认设备就绪</source>
        <translation>Device readiness not confirmed</translation>
    </message>
    <message>
        <location line="+14" />
        <source>[D_DEVICE] %1 已恢复</source>
        <translation>[D_DEVICE] %1 recovered</translation>
    </message>
    <message>
        <location filename="adb/execexception.cpp" line="+17" />
        <source>%1 执行失败（%2）</source>
        <translation>%1 failed (%2)</translation>
    </message>
    <message>
        <location line="+29" />
        <source>启动失败</source>
        <translation>Start failed</translation>
    </message>
    <message>
        <location line="+2" />
        <source>超时</source>
        <translation>Timeout</translation>
    </message>
    <message>
        <location line="+2" />
        <source>异常终止</source>
        <translation>Terminated unexpectedly</translation>
    </message>
    <message>
        <location line="+2" />
        <source>非零退出码</source>
        <translation>Non-zero exit code</translation>
    </message>
    <message>
        <location line="+2" />
        <source>命令报告失败</source>
        <translation>Command reported failure</translation>
    </message>
    <message>
        <location line="+2" />
        <location filename="mirror/mirrorsession.cpp" line="+799" />
        <source>未知错误</source>
        <translation>Unknown error</translation>
    </message>
    <message>
        <location filename="adb/utils.cpp" line="-61" />
        <source>管理员 PowerShell 里执行 net stop winnat，等几秒再 net start winnat 即可释放这些端口；仍然失败就重启一次电脑。</source>
        <translation>In an administrator PowerShell, run net stop winnat, wait a few seconds, then net start winnat to release these ports; if it still fails, restart the PC.</translation>
    </message>
    <message>
        <location line="+46" />
        <source>超过超时时间仍未结束，已终止</source>
        <translation>Exceeded timeout and was terminated</translation>
    </message>
    <message>
        <location line="+7" />
        <source>进程被异常终止</source>
        <translation>Process terminated unexpectedly</translation>
    </message>
    <message>
        <location line="+108" />
        <source>adb connect 没有建立连接，也没有任何输出</source>
        <translation>adb connect did not establish a connection or produce any output</translation>
    </message>
    <message>
        <location line="+1" />
        <source>adb connect 失败：%1</source>
        <translation>adb connect failed: %1</translation>
    </message>
    <message>
        <location line="+66" />
        <source>adb 守护进程启动失败：无法写入日志文件 adb.log（目录无权限或被占用）。建议：重启 adb 服务（设置 → 数据与诊断）；仍失败则更换 adb.exe（设置 → 指定 adb）。</source>
        <translation>Failed to start the adb daemon: cannot write log file adb.log (directory not writable or in use). Suggestion: restart adb service (Settings → Data &amp; diagnostics); if it still fails, replace adb.exe (Settings → Specify adb).</translation>
    </message>
    <message>
        <location line="+4" />
        <source>adb 守护进程无响应（可能已经卡死，或被另一个 adb 版本占着 5037 端口）。建议：重启 adb 服务（设置 → 数据与诊断）；仍失败则更换 adb.exe（设置 → 指定 adb）。</source>
        <translation>The adb daemon is not responding (it may be stuck, or another adb version is occupying port 5037). Suggestion: restart adb service (Settings → Data &amp; diagnostics); if it still fails, replace adb.exe (Settings → Specify adb).</translation>
    </message>
    <message>
        <location line="+66" />
        <source>系统拒绝了这个进程的本地端口（WSAEACCES/10013），但本机没有查到系统保留端口段 —— 更可能是防火墙或安全软件拦的。</source>
        <translation>The system denied a local port for this process (WSAEACCES/10013), but no system-reserved port ranges were found — it is more likely blocked by a firewall or security software.</translation>
    </message>
    <message>
        <location line="+3" />
        <source>系统拒绝了这个进程的本地端口（WSAEACCES/10013）。
</source>
        <translation>The system denied a local port for this process (WSAEACCES/10013).
</translation>
    </message>
    <message>
        <location line="+31" />
        <source>这可能是 Hyper-V 的保留端口造成的，当前 Hyper-V 的保留端口是：
%1</source>
        <translation>This may be caused by Hyper-V reserved ports. Current Hyper-V reserved ports:
%1</translation>
    </message>
    <message>
        <location line="+7" />
        <source>
（刚才连着试了 %1 次本地绑定，其中 %2 次被系统拒绝）</source>
        <translation>
(Just tried %1 local binds in a row, of which %2 were denied by the system)</translation>
    </message>
    <message>
        <location line="+12" />
        <source>rs4a 无法改变 adb 的端口分配行为（adb 每次连接都要向系统申请临时端口），所以 adb 仍可能被这些保留段打到：遇到连不上时请重试一次；持续失败就按下面处理。
%1</source>
        <translation>rs4a cannot change adb's port allocation behavior (adb requests a temporary port from the system for every connection), so adb may still hit these reserved ranges: retry once if a connection fails; if it keeps failing, follow the steps below.
%1</translation>
    </message>
    <message>
        <location line="+16" />
        <source>本机端口分配异常：连续 %1 次本地绑定里有 %2 次被系统拒绝（WSAEACCES/10013），adb 和电脑文件系统转发会因此随机失败。</source>
        <translation>Local port allocation is abnormal: %2 of %1 consecutive local binds were denied by the system (WSAEACCES/10013), so adb and PC file system forwarding may fail randomly.</translation>
    </message>
    <message>
        <location line="+59" />
        <source>检测到 %1 段系统保留端口（%2），rs4a 自己的服务（电脑目录服务、SMB 转发）已经避开它们。
%3</source>
        <translation>Detected %1 system-reserved port ranges (%2); rs4a's own services (PC directory service, SMB forwarding) already avoid them.
%3</translation>
    </message>
    <message>
        <location line="+837" />
        <source>Android 取消了在虚拟屏上的 Activity 启动（START_CANCELED）。
已发送 NEW_TASK；如果仍失败，可能是该组件不支持当前虚拟显示配置。</source>
        <translation>Android canceled the Activity launch on the virtual display (START_CANCELED).
NEW_TASK was sent; if it still fails, the component may not support the current virtual display configuration.</translation>
    </message>
    <message>
        <location line="+10" />
        <source>系统拒绝启动这个界面：它没有导出（non-exported）。
安卓只允许应用自己拉起这类界面 —— 连 adb shell 都没有这个权限（缺 START_ANY_ACTIVITY），只有设备端的应用进程才有。</source>
        <translation>The system refused to launch this screen: it is not exported (non-exported).
Android only allows the app itself to launch such screens — even adb shell lacks this permission (missing START_ANY_ACTIVITY); only an app process on the device has it.</translation>
    </message>
    <message>
        <location line="+10" />
        <source>设备上找不到这个组件：应用可能已卸载，或版本与登记的信息不一致。</source>
        <translation>The component was not found on the device: the app may have been uninstalled, or its version does not match the registered information.</translation>
    </message>
    <message>
        <location line="+14" />
        <source>am start 报告了一个错误，详见“运行状况”的程序日志。</source>
        <translation>am start reported an error; see the program log in "Status".</translation>
    </message>
    <message>
        <location line="+109" />
        <source>无法启动进程：%1</source>
        <translation>Unable to start process: %1</translation>
    </message>
    <message>
        <location filename="audio/audioplayer.cpp" line="+158" />
        <source>找不到可用的输出设备</source>
        <translation>No usable output device found</translation>
    </message>
    <message>
        <location line="+9" />
        <source>输出设备不支持该音频格式</source>
        <translation>The output device does not support this audio format</translation>
    </message>
    <message>
        <location line="+20" />
        <source>音频输出失败：%1（%2）</source>
        <translation>Audio output failed: %1 (%2)</translation>
    </message>
    <message>
        <location line="+12" />
        <source>无法启动输出：%1</source>
        <translation>Unable to start output: %1</translation>
    </message>
    <message>
        <location line="+26" />
        <location filename="audio/audiorouter.cpp" line="-6" />
        <source>本机输出不可用</source>
        <translation>Host output unavailable</translation>
    </message>
    <message>
        <location filename="audio/audiorouter.cpp" line="-29" />
        <source>部分虚拟屏音频无法按应用采集</source>
        <translation>Some virtual-display audio cannot be captured per app</translation>
    </message>
    <message>
        <location line="+18" />
        <source>未取得 Android 系统音量，当前按 100% 基准播放</source>
        <translation>Android system volume is unavailable; playing at 100% baseline</translation>
    </message>
    <message>
        <location line="+2" />
        <source>系统音量按索引估算</source>
        <translation>System volume estimated by index</translation>
    </message>
    <message>
        <location line="+3" />
        <source>音频通道不可用，请重新建立投屏会话</source>
        <translation>Audio channel unavailable; re-establish the mirror session</translation>
    </message>
    <message>
        <location line="+8" />
        <source>旧版声音通道为全局复制，不能按窗口分离或关闭 Android 本地播放</source>
        <translation>The legacy audio path is a global copy; it cannot separate windows or turn off local Android playback</translation>
    </message>
    <message>
        <location line="+1" />
        <source>调试：强制混合已启用，窗口音频未分离</source>
        <translation>Debug: force-mix enabled; window audio not separated</translation>
    </message>
    <message>
        <location line="+2" />
        <source>Android 当前输出：%1；%2 路采集。本机输出：%3。</source>
        <translation>Android current output: %1; %2 capture streams. Host output: %3.</translation>
    </message>
    <message>
        <location line="+1" />
        <source>系统管理（状态未知）</source>
        <translation>System-managed (status unknown)</translation>
    </message>
    <message>
        <location line="+0" />
        <source>系统默认</source>
        <translation>System default</translation>
    </message>
    <message>
        <location line="+1" />
        <source>不可用</source>
        <translation>Unavailable</translation>
    </message>
    <message>
        <location filename="audio/sndcpysession.cpp" line="+7" />
        <source>找不到 sndcpy.apk：%1</source>
        <translation>sndcpy.apk not found: %1</translation>
    </message>
    <message>
        <location line="+34" />
        <source>声音共享（Android 10）：准备 sndcpy…</source>
        <translation>Audio sharing (Android 10): preparing sndcpy…</translation>
    </message>
    <message>
        <location line="+28" />
        <source>sndcpy 第 %1 步失败：%2</source>
        <translation>sndcpy step %1 failed: %2</translation>
    </message>
    <message>
        <location line="+5" />
        <source>sndcpy 第 %1 步失败（可忽略）：%2</source>
        <translation>sndcpy step %1 failed (can be ignored): %2</translation>
    </message>
    <message>
        <location line="+17" />
        <source>安装 sndcpy.apk 失败：%1</source>
        <translation>Failed to install sndcpy.apk: %1</translation>
    </message>
    <message>
        <location line="+15" />
        <source>声音共享（Android 10）：连接 sndcpy，请在设备上允许“录制或投放”</source>
        <translation>Audio sharing (Android 10): connecting to sndcpy; please allow "Start recording or casting" on the device</translation>
    </message>
    <message>
        <location line="+19" />
        <source>声音共享（Android 10）：sndcpy 已连上</source>
        <translation>Audio sharing (Android 10): sndcpy connected</translation>
    </message>
    <message>
        <location line="+14" />
        <source>声音共享（Android 10）：收到音频数据</source>
        <translation>Audio sharing (Android 10): audio data received</translation>
    </message>
    <message>
        <location line="+25" />
        <source>sndcpy 连接中断：%1</source>
        <translation>sndcpy connection interrupted: %1</translation>
    </message>
    <message>
        <location line="+28" />
        <source>等待设备授权超时（%1 秒）</source>
        <translation>Timed out waiting for device authorization (%1 s)</translation>
    </message>
    <message>
        <location line="+41" />
        <source>声音共享不可用（Android 10）：%1</source>
        <translation>Audio sharing unavailable (Android 10): %1</translation>
    </message>
    <message>
        <location filename="mdns/mdnsbrowser.cpp" line="+107" />
        <source>错误 %1</source>
        <translation>Error %1</translation>
    </message>
    <message>
        <location line="+144" />
        <source>mDNS 浏览失败：%1</source>
        <translation>mDNS browsing failed: %1</translation>
    </message>
    <message>
        <location line="+38" />
        <source>没有可用的地址或端口</source>
        <translation>No address or port available</translation>
    </message>
    <message>
        <location line="+127" />
        <source>系统 mDNS 浏览启动失败：%1</source>
        <translation>Failed to start system mDNS browsing: %1</translation>
    </message>
    <message>
        <location line="+203" />
        <source>当前平台尚未接入 mDNS 发现（Windows 10+ 使用系统 DNS-SD）</source>
        <translation>mDNS discovery is not integrated on this platform yet (Windows 10+ uses system DNS-SD)</translation>
    </message>
    <message>
        <location filename="mirror/mirrorsession.cpp" line="-1261" />
        <source>同步虚拟屏尺寸失败：%1x%2</source>
        <translation>Failed to sync virtual display size: %1x%2</translation>
    </message>
    <message>
        <location line="+50" />
        <source>解码提交间隔：%1 ms</source>
        <translation>Decode submit interval: %1 ms</translation>
    </message>
    <message>
        <location line="+7" />
        <source>FFmpeg submit 耗时：%1 ms</source>
        <translation>FFmpeg submit time: %1 ms</translation>
    </message>
    <message>
        <location line="+7" />
        <source>FFmpeg takeFrame 耗时：%1 ms</source>
        <translation>FFmpeg takeFrame time: %1 ms</translation>
    </message>
    <message>
        <location line="+51" />
        <source>网络收包间隔：%1 ms</source>
        <translation>Network receive interval: %1 ms</translation>
    </message>
    <message>
        <location line="+17" />
        <source>旋转解锁</source>
        <translation>Rotation unlocked</translation>
    </message>
    <message>
        <location line="+1" />
        <source>已自动解锁，将在下次点击时重新锁定</source>
        <translation>Rotation unlocked automatically; it will re-lock on the next click</translation>
    </message>
    <message>
        <location line="+6" />
        <source>[D_IME] 电脑输入法：写文本失败（focus=%1）</source>
        <translation>[D_IME] Host IME: failed to write text (focus=%1)</translation>
    </message>
    <message>
        <location line="+1" />
        <source>&lt;空&gt;</source>
        <translation>&lt;empty&gt;</translation>
    </message>
    <message>
        <location line="+190" />
        <source>没有可投屏的设备</source>
        <translation>No device available to mirror</translation>
    </message>
    <message>
        <location line="+6" />
        <location line="+103" />
        <location filename="scrcpy/videodecodeworker.cpp" line="+40" />
        <source>未找到 FFmpeg 解码库，无法解码画面</source>
        <translation>FFmpeg decoding libraries not found; cannot decode video</translation>
    </message>
    <message>
        <location line="-43" />
        <source>正在连接 %1 …</source>
        <translation>Connecting to %1…</translation>
    </message>
    <message>
        <location line="+15" />
        <source>虚拟屏初始尺寸：%1</source>
        <translation>Virtual display initial size: %1</translation>
    </message>
    <message>
        <location line="+7" />
        <source>开始投屏：%1</source>
        <translation>Starting mirroring: %1</translation>
    </message>
    <message>
        <location line="+16" />
        <source>没有可复用的连接</source>
        <translation>No reusable connection</translation>
    </message>
    <message>
        <location line="+30" />
        <source>正在接入 %1 …</source>
        <translation>Attaching to %1…</translation>
    </message>
    <message>
        <location line="+10" />
        <source>开始投屏：复用已连接的会话（%1）</source>
        <translation>Starting mirroring: reusing connected session (%1)</translation>
    </message>
    <message>
        <location line="+6" />
        <source>请求重置视频编码失败，画面可能异常</source>
        <translation>Failed to request video encoder reset; video may be abnormal</translation>
    </message>
    <message>
        <location line="+73" />
        <source>[D_ACTIVITY] 设置生命周期目标 display=%1 package=%2</source>
        <translation>[D_ACTIVITY] Set lifecycle target display=%1 package=%2</translation>
    </message>
    <message>
        <location line="+23" />
        <source>虚拟屏已移除</source>
        <translation>Virtual display removed</translation>
    </message>
    <message>
        <location line="+1" />
        <source>目标应用已退出虚拟屏</source>
        <translation>Target app exited the virtual display</translation>
    </message>
    <message>
        <location line="+3" />
        <source>[D_ACTIVITY] 收到生命周期结束 display=%1 reason=%2</source>
        <translation>[D_ACTIVITY] Lifecycle end received display=%1 reason=%2</translation>
    </message>
    <message>
        <location line="+10" />
        <location line="+6" />
        <source>%1，关闭投屏窗口</source>
        <translation>%1; closing mirror window</translation>
    </message>
    <message>
        <location line="+125" />
        <source>帧间隔：%1 ms（%2）</source>
        <translation>Frame interval: %1 ms (%2)</translation>
    </message>
    <message>
        <location line="+10" />
        <source>首帧已解码：%1x%2</source>
        <translation>First frame decoded: %1x%2</translation>
    </message>
    <message>
        <location line="+21" />
        <source>解码器已就绪：%1 / %2x%3</source>
        <translation>Decoder ready: %1 / %2x%3</translation>
    </message>
    <message>
        <location line="+12" />
        <source>画面尺寸变化：%1x%2</source>
        <translation>Video size changed: %1x%2</translation>
    </message>
    <message>
        <location line="+37" />
        <source>旋转无响应</source>
        <translation>Rotation not responding</translation>
    </message>
    <message>
        <location line="+1" />
        <source>旋转请求发出，但应用似乎未响应。应用可能不支持旋转。</source>
        <translation>Rotation requested, but the app did not respond. The app may not support rotation.</translation>
    </message>
    <message>
        <location line="+21" />
        <source>投屏已停止（收到 %1 帧）</source>
        <translation>Mirroring stopped (%1 frames received)</translation>
    </message>
    <message>
        <location line="+4" />
        <source>投屏结束：%1（收到 %2 帧）</source>
        <translation>Mirroring ended: %1 (%2 frames received)</translation>
    </message>
    <message>
        <location line="+23" />
        <source>窗口已关闭，结束投屏</source>
        <translation>Window closed; ending mirroring</translation>
    </message>
    <message>
        <location line="+12" />
        <source>[D_ACTIVITY] 点击返回 display=%1，正在查询任务状态</source>
        <translation>[D_ACTIVITY] Back clicked display=%1; querying task state</translation>
    </message>
    <message>
        <location line="+18" />
        <source>[D_ACTIVITY] 返回键 UP 已发送，等待设备状态同步</source>
        <translation>[D_ACTIVITY] Back key UP sent; waiting for device state sync</translation>
    </message>
    <message>
        <location line="+108" />
        <source>[D_IME] 电脑输入法：已浮出输入框 %1x%2 @ %3,%4（display %5）</source>
        <translation>[D_IME] Host IME: input box shown %1x%2 @ %3,%4 (display %5)</translation>
    </message>
    <message>
        <location line="+91" />
        <source>已注册 UHID 硬件键盘（阻止软键盘弹出）</source>
        <translation>UHID hardware keyboard registered (blocks soft keyboard popup)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>注册 UHID 硬件键盘失败，软键盘可能仍会弹出</source>
        <translation>Failed to register UHID hardware keyboard; soft keyboard may still appear</translation>
    </message>
    <message>
        <source>读取 Android 输入法列表失败：%1</source>
        <translation>Failed to read the Android input method list: %1</translation>
    </message>
    <message>
        <source>读取 Android 默认输入法失败：%1</source>
        <translation>Failed to read the default Android input method: %1</translation>
    </message>
    <message>
        <source>部分 Android 输入法禁用失败，更强的阻止策略可能不完整</source>
        <translation>Some Android input methods could not be disabled; the stronger blocking strategy may be incomplete</translation>
    </message>
    <message>
        <source>已禁用全部 Android 输入法（更强的阻止策略）</source>
        <translation>All Android input methods disabled (stronger blocking strategy)</translation>
    </message>
    <message>
        <source>禁用输入法失败（%1）：%2</source>
        <translation>Failed to disable input method (%1): %2</translation>
    </message>
    <message>
        <source>恢复输入法失败（%1）：%2</source>
        <translation>Failed to restore input method (%1): %2</translation>
    </message>
    <message>
        <source>恢复默认输入法失败：%1</source>
        <translation>Failed to restore the default input method: %1</translation>
    </message>
    <message>
        <source>已恢复 Android 输入法配置</source>
        <translation>Android input method configuration restored</translation>
    </message>
    <message>
        <location line="+178" />
        <source>投屏失败：%1</source>
        <translation>Mirroring failed: %1</translation>
    </message>
    <message>
        <location filename="scrcpy/audiostreamparser.cpp" line="+113" />
        <source>设备端音频配置错误</source>
        <translation>Device audio configuration error</translation>
    </message>
    <message>
        <location line="+7" />
        <source>不支持的音频编码（0x%1）</source>
        <translation>Unsupported audio codec (0x%1)</translation>
    </message>
    <message>
        <location filename="scrcpy/ffmpegvideodecoder.cpp" line="+67" />
        <source>错误码 %1</source>
        <translation>Error code %1</translation>
    </message>
    <message>
        <location line="+38" />
        <source>不支持的视频编码：%1</source>
        <translation>Unsupported video codec: %1</translation>
    </message>
    <message>
        <location line="+9" />
        <source>本机 FFmpeg 未提供 %1 解码器</source>
        <translation>Local FFmpeg does not provide the %1 decoder</translation>
    </message>
    <message>
        <location line="+8" />
        <source>分配解码上下文失败</source>
        <translation>Failed to allocate decoding context</translation>
    </message>
    <message>
        <location line="+36" />
        <source>分配软件解码上下文失败</source>
        <translation>Failed to allocate software decoding context</translation>
    </message>
    <message>
        <location line="+11" />
        <source>打开 %1 解码器失败：%2</source>
        <translation>Failed to open %1 decoder: %2</translation>
    </message>
    <message>
        <location line="+11" />
        <source>分配解码缓冲失败</source>
        <translation>Failed to allocate decode buffer</translation>
    </message>
    <message>
        <location line="+58" />
        <source>解码器未打开</source>
        <translation>Decoder is not open</translation>
    </message>
    <message>
        <location line="+17" />
        <source>分配解码包失败：%1</source>
        <translation>Failed to allocate decode packet: %1</translation>
    </message>
    <message>
        <location line="+19" />
        <source>送包给解码器失败：%1</source>
        <translation>Failed to send packet to decoder: %1</translation>
    </message>
    <message>
        <location line="+22" />
        <source>取解码帧失败：%1</source>
        <translation>Failed to receive decoded frame: %1</translation>
    </message>
    <message>
        <location line="+29" />
        <location line="+33" />
        <source>不支持的解码像素格式：%1（支持 8 位 YUV420P / NV12）</source>
        <translation>Unsupported decoded pixel format: %1 (8-bit YUV420P / NV12 supported)</translation>
    </message>
    <message>
        <location line="-15" />
        <source>分配硬件回读缓冲失败：%1</source>
        <translation>Failed to allocate hardware download buffer: %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>硬件解码帧传输失败：%1</source>
        <translation>Failed to transfer hardware-decoded frame: %1</translation>
    </message>
    <message>
        <location line="+25" />
        <source>解码帧 stride 为负（翻转布局），暂不支持</source>
        <translation>Decoded frame has a negative stride (flipped layout), not supported yet</translation>
    </message>
    <message>
        <location line="+79" />
        <source>FFmpeg / D3D11VA 硬件解码</source>
        <translation>FFmpeg / D3D11VA hardware decoding</translation>
    </message>
    <message>
        <location line="+0" />
        <source>FFmpeg / CPU 软件解码</source>
        <translation>FFmpeg / CPU software decoding</translation>
    </message>
    <message>
        <location filename="scrcpy/scrcpyconnection.cpp" line="-1153" />
        <source>adb 无输出</source>
        <translation>adb produced no output</translation>
    </message>
    <message>
        <location line="+23" />
        <source>ADB 命令失败</source>
        <translation>ADB command failed</translation>
    </message>
    <message>
        <location line="+58" />
        <source>设备名：%1</source>
        <translation>Device name: %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>视频编码：%1（codec id 0x%2）</source>
        <translation>Video codec: %1 (codec id 0x%2)</translation>
    </message>
    <message>
        <location line="+10" />
        <source>画面尺寸：%1x%2%3</source>
        <translation>Video size: %1x%2%3</translation>
    </message>
    <message>
        <location line="+3" />
        <source>（由客户端 resize 触发）</source>
        <translation> (triggered by client resize)</translation>
    </message>
    <message>
        <location line="+21" />
        <source>收到首个媒体包：%1 字节，%2%3</source>
        <translation>First media packet received: %1 bytes, %2%3</translation>
    </message>
    <message>
        <location line="+2" />
        <source>关键帧</source>
        <translation>keyframe</translation>
    </message>
    <message>
        <location line="+0" />
        <source>非关键帧</source>
        <translation>non-keyframe</translation>
    </message>
    <message>
        <location line="+2" />
        <source>，编码器配置包</source>
        <translation>, encoder config packet</translation>
    </message>
    <message>
        <location line="+15" />
        <source>音频编码：raw PCM（48000Hz / 立体声 / 16bit）</source>
        <translation>Audio codec: raw PCM (48000Hz / stereo / 16-bit)</translation>
    </message>
    <message>
        <location line="+4" />
        <source>设备端未提供音频（Android 10 及以下，或采集失败）</source>
        <translation>Device provided no audio (Android 10 or below, or capture failed)</translation>
    </message>
    <message>
        <location line="+9" />
        <source>音频 PCM 接收者：%1 个</source>
        <translation>Audio PCM receivers: %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>音频不可用：%1</source>
        <translation>Audio unavailable: %1</translation>
    </message>
    <message>
        <location line="+18" />
        <source>未选择设备，无法连接</source>
        <translation>No device selected; cannot connect</translation>
    </message>
    <message>
        <location line="+32" />
        <source>开始连接 %1（scid=%2）</source>
        <translation>Connecting to %1 (scid=%2)</translation>
    </message>
    <message>
        <location line="+41" />
        <source>控制通道未就绪，无法%1屏幕</source>
        <translation>Control channel not ready; cannot %1 screen</translation>
    </message>
    <message>
        <location line="+1" />
        <source>点亮</source>
        <translation>turn on</translation>
    </message>
    <message>
        <location line="+0" />
        <source>熄灭</source>
        <translation>turn off</translation>
    </message>
    <message>
        <location line="+10" />
        <source>屏幕电源指令发送失败</source>
        <translation>Failed to send screen power command</translation>
    </message>
    <message>
        <location line="+7" />
        <source>已请求点亮设备屏幕</source>
        <translation>Requested to turn on device screen</translation>
    </message>
    <message>
        <location line="+1" />
        <source>已请求熄灭设备屏幕（投屏不受影响）</source>
        <translation>Requested to turn off device screen (mirroring is unaffected)</translation>
    </message>
    <message>
        <location line="+29" />
        <source>控制通道未就绪，无法发送按键</source>
        <translation>Control channel not ready; cannot send key</translation>
    </message>
    <message>
        <location line="+8" />
        <source>按键指令发送失败</source>
        <translation>Failed to send key command</translation>
    </message>
    <message>
        <location line="+24" />
        <source>已发送亮屏键（KEYCODE_WAKEUP）</source>
        <translation>Sent screen-on key (KEYCODE_WAKEUP)</translation>
    </message>
    <message>
        <location line="+2" />
        <source>已发送熄屏键（KEYCODE_SLEEP）</source>
        <translation>Sent screen-off key (KEYCODE_SLEEP)</translation>
    </message>
    <message>
        <location line="+1" />
        <source>已发送按键 %1</source>
        <translation>Sent key %1</translation>
    </message>
    <message>
        <location line="+8" />
        <source>控制通道未就绪，无法请求重置视频</source>
        <translation>Control channel not ready; cannot request video reset</translation>
    </message>
    <message>
        <location line="+7" />
        <source>重置视频指令发送失败</source>
        <translation>Failed to send video reset command</translation>
    </message>
    <message>
        <location line="+5" />
        <source>已请求重置视频编码器</source>
        <translation>Requested video encoder reset</translation>
    </message>
    <message>
        <location line="+12" />
        <source>控制通道未就绪，无法启动应用：%1</source>
        <translation>Control channel not ready; cannot start app: %1</translation>
    </message>
    <message>
        <location line="+7" />
        <source>启动应用指令发送失败：%1</source>
        <translation>Failed to send start app command: %1</translation>
    </message>
    <message>
        <location line="+5" />
        <source>已请服务端启动应用：%1</source>
        <translation>Requested server to start app: %1</translation>
    </message>
    <message>
        <location line="+347" />
        <source>编码器资源不足，此投屏窗口已关闭。请关闭其他投屏窗口后重试。</source>
        <translation>Insufficient encoder resources; this mirror window has been closed. Close other mirror windows and try again.</translation>
    </message>
    <message>
        <location line="+59" />
        <source>推送 server 到设备（%1）…</source>
        <translation>Pushing server to device (%1)…</translation>
    </message>
    <message>
        <location line="+14" />
        <source>推送 scrcpy-server 失败：%1</source>
        <translation>Failed to push scrcpy-server: %1</translation>
    </message>
    <message>
        <location line="+10" />
        <source>部署应用启动载荷失败：%1</source>
        <translation>Failed to deploy app launch payload: %1</translation>
    </message>
    <message>
        <location line="+3" />
        <source>server 已在设备上就位</source>
        <translation>Server is in place on the device</translation>
    </message>
    <message>
        <location line="+32" />
        <source>ADB reverse 隧道就绪（本机端口 %1）</source>
        <translation>ADB reverse tunnel ready (host port %1)</translation>
    </message>
    <message>
        <location line="+13" />
        <source>ADB reverse 失败，尝试 forward：%1</source>
        <translation>ADB reverse failed, trying forward: %1</translation>
    </message>
    <message>
        <location line="+10" />
        <source>ADB forward 建立失败：%1</source>
        <translation>Failed to establish ADB forward: %1</translation>
    </message>
    <message>
        <location line="+0" />
        <source>未返回有效端口</source>
        <translation>No valid port returned</translation>
    </message>
    <message>
        <location line="+6" />
        <source>ADB forward 隧道就绪（本机端口 %1）</source>
        <translation>ADB forward tunnel ready (host port %1)</translation>
    </message>
    <message>
        <location line="+6" />
        <source>等待 forward 投屏通道超时</source>
        <translation>Timed out waiting for forward mirror channel</translation>
    </message>
    <message>
        <location line="+21" />
        <source>回收 ADB 隧道失败：%1</source>
        <translation>Failed to clean up ADB tunnel: %1</translation>
    </message>
    <message>
        <location line="+137" />
        <source>被信号终止</source>
        <translation>Terminated by signal</translation>
    </message>
    <message>
        <location line="+2" />
        <source>设备端 server 结束（%1）</source>
        <translation>Device-side server ended (%1)</translation>
    </message>
    <message>
        <location line="+8" />
        <source>无法启动 adb（%1）：%2</source>
        <translation>Unable to start adb (%1): %2</translation>
    </message>
    <message>
        <location line="+4" />
        <source>启动设备端 server…</source>
        <translation>Starting device-side server…</translation>
    </message>
    <message>
        <location line="+107" />
        <source>服务端已接入，读取流头…</source>
        <translation>Server connected; reading stream header…</translation>
    </message>
    <message>
        <location line="+14" />
        <source>音频通道错误：%1</source>
        <translation>Audio channel error: %1</translation>
    </message>
    <message>
        <location line="+9" />
        <source>音频通道已断开</source>
        <translation>Audio channel disconnected</translation>
    </message>
    <message>
        <location line="+5" />
        <source>音频通道已接入，等待音频流头…</source>
        <translation>Audio channel connected; waiting for audio stream header…</translation>
    </message>
    <message>
        <location line="+33" />
        <source>控制通道断开，屏幕控制不可用</source>
        <translation>Control channel disconnected; screen control unavailable</translation>
    </message>
    <message>
        <location line="+7" />
        <source>控制通道已就绪（屏幕控制可用）</source>
        <translation>Control channel ready (screen control available)</translation>
    </message>
    <message>
        <location line="+29" />
        <source>音频状态消息过大</source>
        <translation>Audio status message too large</translation>
    </message>
    <message>
        <location line="+111" />
        <source>[D_IME] 电脑输入法：回包 display=%1 focused=%2 editable=%3</source>
        <translation>[D_IME] Host IME: reply display=%1 focused=%2 editable=%3</translation>
    </message>
    <message>
        <location line="+115" />
        <source>socket 错误：%1</source>
        <translation>socket error: %1</translation>
    </message>
    <message>
        <location line="+65" />
        <source>虚拟屏已就绪（显示 ID：%1）</source>
        <translation>Virtual display ready (display ID: %1)</translation>
    </message>
    <message>
        <location line="+48" />
        <source>正在还原设备物理屏幕电源状态</source>
        <translation>Restoring device physical screen power state</translation>
    </message>
    <message>
        <location filename="scrcpy/scrcpystreamparser.cpp" line="+159" />
        <source>设备端显式禁用了视频流（codec id = 0）</source>
        <translation>Device explicitly disabled video stream (codec id = 0)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>设备端视频编码配置失败（codec id = 1）</source>
        <translation>Device video encoder configuration failed (codec id = 1)</translation>
    </message>
    <message>
        <location line="+5" />
        <source>不认识的 codec id 0x%1</source>
        <translation>Unknown codec id 0x%1</translation>
    </message>
    <message>
        <location line="+30" />
        <source>session 包给出的尺寸非法：%1x%2</source>
        <translation>Invalid size in session packet: %1x%2</translation>
    </message>
    <message>
        <location line="+19" />
        <source>媒体包长度非法：%1</source>
        <translation>Invalid media packet length: %1</translation>
    </message>
    <message>
        <location filename="shell/openshelllauncher.cpp" line="-279" />
        <source>Win32 错误</source>
        <translation>Win32 error</translation>
    </message>
    <message>
        <location line="+130" />
        <source>程序退出</source>
        <translation>Program exiting</translation>
    </message>
    <message>
        <location line="+20" />
        <source>启动 Shell 失败</source>
        <translation>Failed to start Shell</translation>
    </message>
    <message>
        <location line="+0" />
        <source>adb 可执行文件路径无效。</source>
        <translation>The adb executable path is invalid.</translation>
    </message>
    <message>
        <location line="+14" />
        <location line="+158" />
        <source>启动终端窗口失败</source>
        <translation>Failed to start terminal window</translation>
    </message>
    <message>
        <location line="-145" />
        <source>无法生成 pcpath 映射</source>
        <translation>Unable to generate pcpath mappings</translation>
    </message>
    <message>
        <location line="+7" />
        <location line="+7" />
        <location line="+9" />
        <location line="+10" />
        <location line="+9" />
        <source>准备 Shell 文件失败</source>
        <translation>Failed to prepare Shell files</translation>
    </message>
    <message>
        <location line="-34" />
        <source>当前平台暂未提供 Shell 启动脚本。</source>
        <translation>This platform does not provide a Shell launcher script yet.</translation>
    </message>
    <message>
        <location line="+6" />
        <source>缺少内置 Shell 启动脚本。</source>
        <translation>Built-in Shell launcher script is missing.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>无法创建本地临时目录。</source>
        <translation>Unable to create local temporary directory.</translation>
    </message>
    <message>
        <location line="+10" />
        <source>无法写入 env_win.rc。</source>
        <translation>Unable to write env_win.rc.</translation>
    </message>
    <message>
        <location line="+9" />
        <source>无法写入 pcpath.vars。</source>
        <translation>Unable to write pcpath.vars.</translation>
    </message>
    <message>
        <location line="+43" />
        <source>创建临时目录失败</source>
        <translation>Failed to create temporary directory</translation>
    </message>
    <message>
        <location line="+1" />
        <source>上传 Shell 文件失败</source>
        <translation>Failed to upload Shell files</translation>
    </message>
    <message>
        <location line="+137" />
        <source>无法启动“%1”：%2</source>
        <translation>Unable to start "%1": %2</translation>
    </message>
    <message>
        <location line="+10" />
        <source>当前平台不支持独立 Windows 控制台。</source>
        <translation>This platform does not support a standalone Windows console.</translation>
    </message>
    <message>
        <location filename="shell/pcpathvars.cpp" line="+44" />
        <source>Windows 路径包含控制字符：%1</source>
        <translation>Windows path contains control characters: %1</translation>
    </message>
    <message>
        <location line="+10" />
        <source>Windows 路径必须是以盘符开头的绝对路径：%1</source>
        <translation>Windows path must be an absolute path starting with a drive letter: %1</translation>
    </message>
    <message>
        <location line="+16" />
        <source>Windows 路径越过了盘符根目录：%1</source>
        <translation>Windows path goes above the drive root: %1</translation>
    </message>
    <message>
        <location line="+55" />
        <source>卷根目录必须是以 / 开头的 Android 绝对路径：%1</source>
        <translation>Volume root must be an absolute Android path starting with /: %1</translation>
    </message>
    <message>
        <location line="+6" />
        <source>至少需要一个磁盘映射。</source>
        <translation>At least one drive mapping is required.</translation>
    </message>
    <message>
        <location line="+16" />
        <source>节点名必须是单个目录名：%1</source>
        <translation>Node name must be a single directory name: %1</translation>
    </message>
    <message>
        <location line="+11" />
        <source>同一 Windows 前缀 %1 指向了不同节点：%2 / %3</source>
        <translation>The same Windows prefix %1 points to different nodes: %2 / %3</translation>
    </message>
    <message>
        <source>小窗适配模式列表</source>
        <translation>Small-window compatibility list</translation>
    </message>
    <message>
        <source>增加条目</source>
        <translation>Add entry</translation>
    </message>
    <message>
        <source>增加当前手机 ID</source>
        <translation>Add current phone ID</translation>
    </message>
    <message>
        <source>增加当前手机机型</source>
        <translation>Add current phone model</translation>
    </message>
    <message>
        <source>设备 ID 可通过 %1 获得，将仅在本地保存，不做他用</source>
        <translation>Device ID can be obtained via %1; it is stored only locally and not used for anything else</translation>
    </message>
    <message>
        <source>制造商、品牌、机型、名称和设备以逗号分隔，逗号后不要额外增加空格，分别可通过 %1、%2、%3、%4、%5 获得，空置某段视为匹配任何值（不允许全空），如 Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64 就是省略了最后一个字段的合法型号</source>
        <translation>Manufacturer, brand, model, name, and device are separated by commas with no extra spaces after commas; they can be obtained via %1, %2, %3, %4, %5. Leaving a field empty matches any value (all fields cannot be empty). For example, Microsoft Corporation,Windows,Subsystem for Android(TM),windows_x86_64 is a valid model pattern with the last field omitted</translation>
    </message>
    <message>
        <source>第 %1 条：%2</source>
        <translation>Entry %1: %2</translation>
    </message>
    <message>
        <source>存在重复的条目：%1</source>
        <translation>Duplicate entry: %1</translation>
    </message>
    <message>
        <source>按设备ID</source>
        <translation>By device ID</translation>
    </message>
    <message>
        <source>按型号</source>
        <translation>By model</translation>
    </message>
    <message>
        <source>请先连接并选择一台设备</source>
        <translation>Connect and select a device first</translation>
    </message>
    <message>
        <source>正在读取当前设备信息…</source>
        <translation>Reading current device info...</translation>
    </message>
    <message>
        <source>读取当前设备信息失败：%1</source>
        <translation>Failed to read current device info: %1</translation>
    </message>
    <message>
        <source>添加当前设备的 Android ID</source>
        <translation>Add the current device's Android ID</translation>
    </message>
    <message>
        <source>未读取到设备 ID</source>
        <translation>No device ID found</translation>
    </message>
    <message>
        <source>添加当前设备的型号字段</source>
        <translation>Add the current device's model fields</translation>
    </message>
    <message>
        <source>未读取到型号字段</source>
        <translation>No model fields found</translation>
    </message>
    <message>
        <source>无法保存列表</source>
        <translation>Unable to save list</translation>
    </message>
    <message>
        <source>写入本地数据库失败</source>
        <translation>Failed to write to local database</translation>
    </message>
    <message>
        <source>Windows 键透传</source>
        <translation>Windows key passthrough</translation>
    </message>
    <message>
        <source>禁用：Windows 键保留给本机；仅全屏：仅在投屏全屏时转发给设备；始终：投屏窗口聚焦时始终转发，并拦截本机开始菜单。</source>
        <translation>Disabled: keep the Windows key on the host; Fullscreen only: forward to the device only when mirroring fullscreen; Always: always forward while the mirror window is focused and block the host Start menu.</translation>
    </message>
    <message>
        <source>禁用</source>
        <translation>Disabled</translation>
    </message>
    <message>
        <source>仅全屏</source>
        <translation>Fullscreen only</translation>
    </message>
    <message>
        <source>始终</source>
        <translation>Always</translation>
    </message>
    <message>
        <source>为设备单独启用小窗适配模式</source>
        <translation>Enable small-window compatibility for individual devices</translation>
    </message>
    <message>
        <source>观测到程序以小窗模式打开或大小调整异常请尝试</source>
        <translation>Try this if apps open in small-window mode or resize incorrectly</translation>
    </message>
    <message>
        <source>编辑列表</source>
        <translation>Edit list</translation>
    </message>
    <message>
        <source>在打字时暂停按键映射</source>
        <translation>Pause key mapping while typing</translation>
    </message>
    <message>
        <source>输入文字时不触发映射</source>
        <translation>Do not trigger mappings while typing text</translation>
    </message>
    <message>
        <source>默认开启：Android 焦点落在可编辑文本框，或本机输入法正在组字时，暂停按键映射并释放映射触点，让普通键盘和输入法正常输入。
退出编辑后，仍按住的映射键需先松开再恢复映射。
关闭：输入文字时按键映射仍然生效，可能截获要输入的按键。</source>
        <translation>Enabled by default: when Android focus is on an editable text field or the host IME is composing, pause key mapping and release mapped touches so the regular keyboard and IME work normally.
After leaving text editing, release any still-held mapped keys before mapping resumes.
Disabled: key mapping remains active while typing and may capture the keys being typed.</translation>
    </message>
    <message>
        <source>adb 设置</source>
        <translation>adb settings</translation>
    </message>
    <message>
        <source>制造商,品牌,机型,名称,设备</source>
        <translation>manufacturer,brand,model,name,device</translation>
    </message>
    <message>
        <source>窗口菜单</source>
        <translation>Window menu</translation>
    </message>
    <message>
        <source>按键映射</source>
        <translation>Key mapping</translation>
    </message>
    <message>
        <source>当前窗口还没有已保存的按键映射配置，无法启用</source>
        <translation>This window has no saved key mapping profile yet and cannot be enabled</translation>
    </message>
    <message>
        <source>无法保存按键映射状态</source>
        <translation>Unable to save key mapping state</translation>
    </message>
    <message>
        <source>已启用按键映射</source>
        <translation>Key mapping enabled</translation>
    </message>
    <message>
        <source>已禁用按键映射</source>
        <translation>Key mapping disabled</translation>
    </message>
    <message>
        <source>退出全屏</source>
        <translation>Exit fullscreen</translation>
    </message>
    <message>
        <source>全屏</source>
        <translation>Fullscreen</translation>
    </message>
    <message>
        <source>按键映射……</source>
        <translation>Key mapping...</translation>
    </message>
    <message>
        <source>切换到后台</source>
        <translation>Send to background</translation>
    </message>
    <message>
        <source>再次按下 F11 将退出全屏</source>
        <translation>Press F11 again to exit fullscreen</translation>
    </message>
    <message>
        <source>再次按下 F11 将进入全屏</source>
        <translation>Press F11 again to enter fullscreen</translation>
    </message>
    <message>
        <source>再次按下 %1 将禁用按键映射</source>
        <translation>Press %1 again to disable key mapping</translation>
    </message>
    <message>
        <source>再次按下 %1 将启用按键映射</source>
        <translation>Press %1 again to enable key mapping</translation>
    </message>
    <message>
        <source>[多个值...]</source>
        <translation>[Multiple values...]</translation>
    </message>
    <message>
        <source>已取消绑定（长按 Esc）</source>
        <translation>Binding canceled (long press Esc)</translation>
    </message>
    <message>
        <source>暂无画面快照
仍可放置控件，位置按 16:9 参考画布保存</source>
        <translation>No screen snapshot
Controls can still be placed; positions are saved against a 16:9 reference canvas</translation>
    </message>
    <message>
        <source>选中: 0</source>
        <translation>Selected: 0</translation>
    </message>
    <message>
        <source>选中: %1</source>
        <translation>Selected: %1</translation>
    </message>
    <message>
        <source>摇杆：依次按下 上、左、下、右 四个键（%1/4）；支持鼠标按键，短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>Joystick: press Up, Left, Down, Right in order (%1/4); mouse buttons supported; short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>%1：按下键盘/鼠标组合（如 Ctrl+Q、Ctrl+LButton 或 Shift+WheelUp，当前 %2），短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>%1: press a keyboard/mouse combination (e.g. Ctrl+Q, Ctrl+LButton, or Shift+WheelUp; current %2); short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>已选择 %1 个控件：按下按键/组合键、鼠标按键或滚轮，短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>%1 controls selected: press a key/combination, mouse button, or wheel; short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>已取消绑定</source>
        <translation>Binding canceled</translation>
    </message>
    <message>
        <source>摇杆按键 %1/4：%2</source>
        <translation>Joystick key %1/4: %2</translation>
    </message>
    <message>
        <source>摇杆按键已绑定：%1</source>
        <translation>Joystick keys bound: %1</translation>
    </message>
    <message>
        <source>%1 已绑定到 %2</source>
        <translation>%1 bound to %2</translation>
    </message>
    <message>
        <source>已为 %1 个控件绑定 %2</source>
        <translation>Bound %2 to %1 controls</translation>
    </message>
    <message>
        <source>松开绑定 Escape，长按取消</source>
        <translation>Release to bind Escape; long press to cancel</translation>
    </message>
    <message>
        <source>松开可单独绑定修饰键；按住再按其他键可绑定组合键</source>
        <translation>Release to bind a modifier alone; hold and press another key to bind a combination</translation>
    </message>
    <message>
        <source>该按键不支持绑定</source>
        <translation>This key cannot be bound</translation>
    </message>
    <message>
        <source>已选择全部 %1 个控件</source>
        <translation>Selected all %1 controls</translation>
    </message>
    <message>
        <source>已删除选中控件</source>
        <translation>Deleted selected controls</translation>
    </message>
    <message>
        <source>位置：%1</source>
        <translation>Position: %1</translation>
    </message>
    <message>
        <source>已移动 %1 个控件</source>
        <translation>Moved %1 controls</translation>
    </message>
    <message>
        <source>按键映射 - %1</source>
        <translation>Key mapping - %1</translation>
    </message>
    <message>
        <source>启用</source>
        <translation>Enable</translation>
    </message>
    <message>
        <source>仅对当前投屏窗口生效，切换后立即应用；配置内容修改仍需保存</source>
        <translation>Applies only to the current mirror window and takes effect immediately; changes to the configuration still need to be saved</translation>
    </message>
    <message>
        <source>无配置</source>
        <translation>No profile</translation>
    </message>
    <message>
        <source>当前按键映射配置；* 表示有未保存修改</source>
        <translation>Current key mapping profile; * indicates unsaved changes</translation>
    </message>
    <message>
        <source>导入...</source>
        <translation>Import...</translation>
    </message>
    <message>
        <source>导出...</source>
        <translation>Export...</translation>
    </message>
    <message>
        <source>另存为...</source>
        <translation>Save as...</translation>
    </message>
    <message>
        <source>删除配置</source>
        <translation>Delete profile</translation>
    </message>
    <message>
        <source>删除当前配置文件</source>
        <translation>Delete the current profile</translation>
    </message>
    <message>
        <source>显示按键提示</source>
        <translation>Show key hints</translation>
    </message>
    <message>
        <source>启用后默认显示所有控件的叠加提示；单个控件可选择反转显示状态</source>
        <translation>When enabled, overlay hints are shown for all controls by default; individual controls can invert their visibility</translation>
    </message>
    <message>
        <source>+ 点按</source>
        <translation>+ Tap</translation>
    </message>
    <message>
        <source>添加一个点按控件</source>
        <translation>Add a tap control</translation>
    </message>
    <message>
        <source>+ 滑动</source>
        <translation>+ Swipe</translation>
    </message>
    <message>
        <source>添加一个滑动控件</source>
        <translation>Add a swipe control</translation>
    </message>
    <message>
        <source>+ 摇杆</source>
        <translation>+ Joystick</translation>
    </message>
    <message>
        <source>添加一个 WASD 摇杆控件</source>
        <translation>Add a WASD joystick control</translation>
    </message>
    <message>
        <source>+ 视角</source>
        <translation>+ Look</translation>
    </message>
    <message>
        <source>添加一个鼠标视角区域</source>
        <translation>Add a mouse-look area</translation>
    </message>
    <message>
        <source>删除选中</source>
        <translation>Delete selected</translation>
    </message>
    <message>
        <source>属性</source>
        <translation>Properties</translation>
    </message>
    <message>
        <source>未选择控件</source>
        <translation>No control selected</translation>
    </message>
    <message>
        <source>X 坐标：正数从左边缘，负数从右边缘计算</source>
        <translation>X position: positive from the left edge, negative from the right edge</translation>
    </message>
    <message>
        <source>Y 坐标：正数从上边缘，负数从下边缘计算</source>
        <translation>Y position: positive from the top edge, negative from the bottom edge</translation>
    </message>
    <message>
        <source>滑动终点 X：正数从左边缘，负数从右边缘计算</source>
        <translation>Swipe end X: positive from the left edge, negative from the right edge</translation>
    </message>
    <message>
        <source>滑动终点 Y：正数从上边缘，负数从下边缘计算</source>
        <translation>Swipe end Y: positive from the top edge, negative from the bottom edge</translation>
    </message>
    <message>
        <source>控件半径（高度百分比或像素）</source>
        <translation>Control radius (percentage of height or pixels)</translation>
    </message>
    <message>
        <source>坐标单位：% 兼容 WSA-Next（默认），px 为画面像素；负坐标表示从右/下边缘计算</source>
        <translation>Coordinate unit: % is WSA-Next compatible (default), px is screen pixels; negative coordinates are measured from the right/bottom edge</translation>
    </message>
    <message>
        <source>鼠标视角灵敏度</source>
        <translation>Mouse-look sensitivity</translation>
    </message>
    <message>
        <source>滑动持续时间（毫秒）</source>
        <translation>Swipe duration (ms)</translation>
    </message>
    <message>
        <source>控件与按键提示叠加层的透明度</source>
        <translation>Opacity of the control and key hint overlay</translation>
    </message>
    <message>
        <source>反转显示状态</source>
        <translation>Invert visibility</translation>
    </message>
    <message>
        <source>启用叠加层且“显示按键提示”开启时默认显示；勾选后反转该控件的显示状态（隐藏）</source>
        <translation>Shown by default when the overlay and "Show key hints" are enabled; check to invert this control's visibility (hidden)</translation>
    </message>
    <message>
        <source>例如 F / Ctrl+Q / Ctrl+LButton / WheelUp；摇杆空格分隔四键</source>
        <translation>e.g. F / Ctrl+Q / Ctrl+LButton / WheelUp; for joysticks, separate four keys with spaces</translation>
    </message>
    <message>
        <source>支持键盘修饰键+键盘/鼠标按键/滚轮组合（Ctrl+Shift+Q、Ctrl+LButton）；摇杆依次为上/左/下/右四键</source>
        <translation>Supports modifier keys plus keyboard/mouse button/wheel combinations (Ctrl+Shift+Q, Ctrl+LButton); joysticks use Up/Left/Down/Right in order</translation>
    </message>
    <message>
        <source>绑定...</source>
        <translation>Bind...</translation>
    </message>
    <message>
        <source>捕获按键并绑定到当前控件（短按 Esc 绑定 Escape，长按 Esc 取消）</source>
        <translation>Capture a key and bind it to the current control (short press Esc binds Escape, long press Esc cancels)</translation>
    </message>
    <message>
        <source>X 坐标</source>
        <translation>X</translation>
    </message>
    <message>
        <source>Y 坐标</source>
        <translation>Y</translation>
    </message>
    <message>
        <source>终点 X</source>
        <translation>End X</translation>
    </message>
    <message>
        <source>终点 Y</source>
        <translation>End Y</translation>
    </message>
    <message>
        <source>半径</source>
        <translation>Radius</translation>
    </message>
    <message>
        <source>灵敏度</source>
        <translation>Sensitivity</translation>
    </message>
    <message>
        <source>持续时间</source>
        <translation>Duration</translation>
    </message>
    <message>
        <source>透明度</source>
        <translation>Opacity</translation>
    </message>
    <message>
        <source>按键</source>
        <translation>Key</translation>
    </message>
    <message>
        <source>叠加层</source>
        <translation>Overlay</translation>
    </message>
    <message>
        <source>坐标与半径可切换 %或 px，其中 % 是兼容 WSA-Next 的方案；
坐标填写负数表示从右/下边缘计算。
画布拖动将会自动吸附边缘与中线。</source>
        <translation>Coordinates and radius can switch between % and px; % is the WSA-Next-compatible option.
Negative coordinates are measured from the right/bottom edge.
Dragging on the canvas automatically snaps to edges and center lines.</translation>
    </message>
    <message>
        <source>拖动控件调整位置；双击或 Enter 绑定按键；方向键微调；自动吸附边缘与中线；右侧可精确输入坐标/大小</source>
        <translation>Drag controls to reposition; double-click or press Enter to bind a key; use arrow keys for fine adjustment; snaps to edges and center lines; enter exact coordinates/size on the right</translation>
    </message>
    <message>
        <source>已添加点按控件，拖动到目标位置，双击绑定按键</source>
        <translation>Tap control added; drag it to the target position and double-click to bind a key</translation>
    </message>
    <message>
        <source>已添加滑动控件：拖动起点移动整体，拖动终点箭头改方向</source>
        <translation>Swipe control added: drag the start point to move it, or drag the end arrow to change direction</translation>
    </message>
    <message>
        <source>已添加摇杆控件（默认 W/A/S/D），双击可依次绑定四个方向键</source>
        <translation>Joystick control added (W/A/S/D by default); double-click to bind the four direction keys in order</translation>
    </message>
    <message>
        <source>已添加视角控件，拖动调整区域位置</source>
        <translation>Look control added; drag to adjust its position</translation>
    </message>
    <message>
        <source>另存为</source>
        <translation>Save as</translation>
    </message>
    <message>
        <source>配置名称：</source>
        <translation>Profile name:</translation>
    </message>
    <message>
        <source>当前配置尚未保存，无需删除</source>
        <translation>The current profile has not been saved yet and cannot be deleted</translation>
    </message>
    <message>
        <source>确定删除配置“%1”？</source>
        <translation>Delete profile "%1"?</translation>
    </message>
    <message>
        <source>导入按键映射</source>
        <translation>Import key mapping</translation>
    </message>
    <message>
        <source>按键映射 (*.json);;所有文件 (*)</source>
        <translation>Key mapping (*.json);;All files (*)</translation>
    </message>
    <message>
        <source>导出按键映射</source>
        <translation>Export key mapping</translation>
    </message>
    <message>
        <source>启用失败：无法绑定当前配置</source>
        <translation>Failed to enable: cannot bind the current profile</translation>
    </message>
    <message>
        <source>启用失败：当前还没有已保存的配置</source>
        <translation>Failed to enable: no saved profile yet</translation>
    </message>
    <message>
        <source>已为当前窗口启用映射（立即生效）</source>
        <translation>Mapping enabled for the current window (takes effect immediately)</translation>
    </message>
    <message>
        <source>已为当前窗口禁用映射（立即生效）</source>
        <translation>Mapping disabled for the current window (takes effect immediately)</translation>
    </message>
    <message>
        <source>布局已修改，点击“保存”写入配置</source>
        <translation>Layout changed; click "Save" to write the profile</translation>
    </message>
    <message>
        <source>按键映射 - %1%2</source>
        <translation>Key mapping - %1%2</translation>
    </message>
    <message>
        <source>未保存的更改</source>
        <translation>Unsaved changes</translation>
    </message>
    <message>
        <source>配置“%1”有未保存的更改，关闭前是否保存？</source>
        <translation>Profile "%1" has unsaved changes. Save before closing?</translation>
    </message>
    <message>
        <source>不保存</source>
        <translation>Don't save</translation>
    </message>
    <message>
        <source>已导入：%1</source>
        <translation>Imported: %1</translation>
    </message>
    <message>
        <source>删除失败：%1</source>
        <translation>Delete failed: %1</translation>
    </message>
    <message>
        <source>已删除配置：%1</source>
        <translation>Deleted profile: %1</translation>
    </message>
    <message>
        <source>已选择 %1 个控件</source>
        <translation>%1 controls selected</translation>
    </message>
    <message>
        <source>摇杆需要四个按键（上/左/下/右），请用空格分隔</source>
        <translation>A joystick needs four keys (Up/Left/Down/Right), separated by spaces</translation>
    </message>
    <message>
        <source>按键已更新</source>
        <translation>Key updated</translation>
    </message>
    <message>
        <source>保存配置</source>
        <translation>Save profile</translation>
    </message>
    <message>
        <source>已取消保存</source>
        <translation>Save canceled</translation>
    </message>
    <message>
        <source>已保存：%1</source>
        <translation>Saved: %1</translation>
    </message>
    <message>
        <source>已保存配置，但绑定窗口失败：%1</source>
        <translation>Profile saved, but binding the window failed: %1</translation>
    </message>
    <message>
        <source>保存失败：%1</source>
        <translation>Save failed: %1</translation>
    </message>
    <message>
        <source>点按</source>
        <translation>Tap</translation>
    </message>
    <message>
        <source>滑动</source>
        <translation>Swipe</translation>
    </message>
    <message>
        <source>摇杆</source>
        <translation>Joystick</translation>
    </message>
    <message>
        <source>视角</source>
        <translation>Look</translation>
    </message>
    <message>
        <source>未绑定</source>
        <translation>Unbound</translation>
    </message>
    <message>
        <source>设备 ID 不能为空</source>
        <translation>Device ID cannot be empty</translation>
    </message>
    <message>
        <source>设备 ID 不能包含换行</source>
        <translation>Device ID cannot contain line breaks</translation>
    </message>
    <message>
        <source>型号不能为空</source>
        <translation>Model pattern cannot be empty</translation>
    </message>
    <message>
        <source>型号最多填写 5 段：制造商,品牌,机型,名称,设备</source>
        <translation>A model pattern can contain at most 5 fields: manufacturer,brand,model,name,device</translation>
    </message>
    <message>
        <source>型号不能包含换行</source>
        <translation>Model pattern cannot contain line breaks</translation>
    </message>
    <message>
        <source>型号不能全部为空，至少填写一段</source>
        <translation>A model pattern cannot be completely empty; fill at least one field</translation>
    </message>
    <message>
        <source>解除鼠标锁定不支持绑定滚轮，请按键盘按键或鼠标按键</source>
        <translation>Scroll wheel cannot be bound to release mouse lock; press a keyboard key or mouse button</translation>
    </message>
    <message>
        <source>解除鼠标锁定：按下键盘/鼠标按键或组合键（如 RButton、Ctrl+LButton），短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>Release mouse lock: press a keyboard key, mouse button, or combination (e.g. RButton, Ctrl+LButton); short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>已绑定解除鼠标锁定：%1</source>
        <translation>Release mouse lock bound: %1</translation>
    </message>
    <message>
        <source>解除鼠标锁定</source>
        <translation>Release mouse lock</translation>
    </message>
    <message>
        <source>鼠标视角生效时，光标会被锁定在鼠标视角区域内；设置此按键可解除锁定</source>
        <translation>While mouse-look is active, the cursor is locked inside the mouse-look area; set this key to release the lock</translation>
    </message>
    <message>
        <source>点击后按下要绑定的键盘按键或鼠标按键（如 LButton、RButton）；短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>Click, then press the keyboard key or mouse button to bind (e.g. LButton, RButton); short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>清除解除鼠标锁定按键</source>
        <translation>Clear the release-mouse-lock key</translation>
    </message>
    <message>
        <source>方式</source>
        <translation>Mode</translation>
    </message>
    <message>
        <source>按住</source>
        <translation>Hold</translation>
    </message>
    <message>
        <source>按住：按住该键时解除锁定，松开后重新锁定；切换：按一下解除锁定，再按一下重新锁定</source>
        <translation>Hold: hold the key to release the lock and relock on release; Toggle: press once to release the lock and press again to relock</translation>
    </message>
    <message>
        <source>已清除解除鼠标锁定按键</source>
        <translation>Release-mouse-lock key cleared</translation>
    </message>
    <message>
        <source>未设置</source>
        <translation>Not set</translation>
    </message>
    <message>
        <source>已注册 UHID 触摸屏（按键映射）</source>
        <translation>UHID touchscreen registered (key mapping)</translation>
    </message>
    <message>
        <source>注册 UHID 触摸屏失败，映射触摸改用 scrcpy 注入</source>
        <translation>Failed to register UHID touchscreen; mapped touches fall back to scrcpy injection</translation>
    </message>
    <message>
        <source>+ 双指</source>
        <translation>+ Two-finger</translation>
    </message>
    <message>
        <source>添加双指滑动组合（两个同键滑动），添加后在右侧属性中选择内滑或外滑</source>
        <translation>Add a two-finger swipe group (two swipes sharing one key), then choose pinch-in or pinch-out in the properties panel</translation>
    </message>
    <message>
        <source>已添加双指滑动组合：在右侧属性选择内滑或外滑；拖动起点移动整组，拖动单个终点箭头可分别调整两指轨迹，双击绑定共用按键</source>
        <translation>Two-finger swipe added: choose pinch-in or pinch-out in the properties panel; drag a start point to move the group, drag an end arrow to adjust either finger's path, or double-click to bind a shared key</translation>
    </message>
    <message>
        <source>双指滑动的方向：内滑为两指捏合，外滑为两指张开</source>
        <translation>Two-finger swipe direction: pinch-in closes the fingers, pinch-out spreads them</translation>
    </message>
    <message>
        <source>方向</source>
        <translation>Direction</translation>
    </message>
    <message>
        <source>内滑</source>
        <translation>Pinch in</translation>
    </message>
    <message>
        <source>外滑</source>
        <translation>Pinch out</translation>
    </message>
    <message>
        <source>双指滑动：按下按键/鼠标按键或滚轮（如 E、Ctrl+Q 或 RButton），两个滑动将共用此按键，短按 Esc 绑定 Escape，长按 Esc 取消</source>
        <translation>Two-finger swipe: press a key, mouse button, or scroll wheel (e.g. E, Ctrl+Q, or RButton); both swipes share this key. Short press Esc binds Escape, long press Esc cancels</translation>
    </message>
    <message>
        <source>双指滑动</source>
        <translation>Two-finger swipe</translation>
    </message>
    <message>
        <source>双指内滑</source>
        <translation>Two-finger pinch-in</translation>
    </message>
    <message>
        <source>双指外滑</source>
        <translation>Two-finger pinch-out</translation>
    </message>
    <message>
        <source>无</source>
        <translation>None</translation>
    </message>
    <message>
        <source>视角上/下</source>
        <translation>Look up/down</translation>
    </message>
    <message>
        <source>放大/缩小</source>
        <translation>Zoom in/out</translation>
    </message>
    <message>
        <source>视角控件激活时鼠标滚轮的作用：无、单指视角上/下，或双指放大/缩小</source>
        <translation>Action of the mouse wheel while the look control is active: none, one-finger look up/down, or two-finger zoom in/out</translation>
    </message>
    <message>
        <source>仅在鼠标捕获时触发</source>
        <translation>Trigger only while mouse is captured</translation>
    </message>
    <message>
        <source>当鼠标未被捕获时不捕获，这独立于解除鼠标锁定</source>
        <translation>Do not capture while the mouse is not captured; this is independent of releasing mouse lock</translation>
    </message>
    <message>
        <source>鼠标滚轮</source>
        <translation>Mouse wheel</translation>
    </message>
    <message>
        <source>开火键</source>
        <translation>Fire button</translation>
    </message>
    <message>
        <source>点击后解除</source>
        <translation>Release on click</translation>
    </message>
    <message>
        <source>点击后解除鼠标锁定并释放光标；按键自身的映射点击仍会正常执行</source>
        <translation>Click to release mouse lock and free the cursor; the control's own mapped click still executes normally</translation>
    </message>
    <message>
        <source>鼠标被捕获时禁用输入法</source>
        <translation>Disable IME while mouse is captured</translation>
    </message>
    <message>
        <source>勾选后，鼠标视角锁定（捕获）期间关闭本机输入法；解除锁定后恢复</source>
        <translation>When checked, turns off the local input method while mouse-look is locked (captured) and restores it when the lock is released</translation>
    </message>
    <message>
        <source>手动暂停按键映射</source>
        <translation>Manually pause key mapping</translation>
    </message>
    <message>
        <source>已手动暂停按键映射</source>
        <translation>Key mapping manually paused</translation>
    </message>
    <message>
        <source>已取消手动暂停按键映射</source>
        <translation>Manual key mapping pause cleared</translation>
    </message>
</context>
<context>
    <name>rs4a</name>
    <message>
        <source>手机通知同步</source>
        <translation>Phone notification sync</translation>
    </message>
    <message>
        <source>将所选设备的通知同步到电脑；首次载入静默显示，过滤常驻服务通知。</source>
        <translation>Sync notifications from the selected device to this PC. Initial notifications are silent; ongoing service notifications are filtered.</translation>
    </message>
    <message>
        <source>通知同步使用 Root</source>
        <translation>Use Root for notifications</translation>
    </message>
    <message>
        <source>读取完整通知对象，并以原始通知动作打开对应页面。需要设备授予 Root。</source>
        <translation>Read complete notification objects and open their original actions. Requires Root authorization on the device.</translation>
    </message>
    <message>
        <source>通知排除应用</source>
        <translation>Excluded notification apps</translation>
    </message>
    <message>
        <source>不接收通知的包名，以逗号分隔</source>
        <translation>Package names to exclude, separated by commas</translation>
    </message>
</context>
<context>
    <name>NotificationWatcher</name>
    <message>
        <source>通知查询超时</source>
        <translation>Notification query timed out</translation>
    </message>
    <message>
        <source>通知同步：</source>
        <translation>Notification sync: </translation>
    </message>
    <message>
        <source>缺少通知组件</source>
        <translation>Notification component is missing</translation>
    </message>
    <message>
        <source>Windows 通知展示失败</source>
        <translation>Windows notification display failed</translation>
    </message>
    <message>
        <source>Windows 通知组件已退出</source>
        <translation>Windows notification component exited</translation>
    </message>
    <message>
        <source>通知事件流不可用，改用定时快照</source>
        <translation>Notification event stream is unavailable; using periodic snapshots</translation>
    </message>
    <message>
        <source>通知对象响应无效</source>
        <translation>Invalid notification object response</translation>
    </message>
    <message>
        <source>通知快照过大</source>
        <translation>Notification snapshot is too large</translation>
    </message>
    <message>
        <source>无法读取通知快照（请检查设备连接及 shell 权限）</source>
        <translation>Cannot read notifications; check device connection and shell permissions</translation>
    </message>
    <message>
        <source>无法启动 ADB 通知查询</source>
        <translation>Cannot start the ADB notification query</translation>
    </message>
    <message>
        <source>通知已失效</source>
        <translation>Notification is no longer active</translation>
    </message>
    <message>
        <source>已执行手机通知点击</source>
        <translation>Phone notification action executed</translation>
    </message>
    <message>
        <source>通知点击需要 Root 或辅助 APK</source>
        <translation>Notification actions require Root or the helper APK</translation>
    </message>
    <message>
        <source>通知点击未完成：</source>
        <translation>Notification action did not complete: </translation>
    </message>
</context>
<context><name>NotificationWatcher</name>
    <message><source>通知投屏接口不可用</source><translation>Notification mirroring is unavailable</translation></message>
    <message><source>通知目标应用不可用</source><translation>The notification target app is unavailable</translation></message>
    <message><source>通知投屏未完成：</source><translation>Notification mirroring did not complete: </translation></message>
    <message><source>已在投屏中执行手机通知点击</source><translation>Phone notification action executed in the mirror</translation></message>
</context>
<context><name>rs4a</name>
    <message><source>等待通知投屏超时</source><translation>Timed out waiting for the notification mirror</translation></message>
</context>
</TS>
