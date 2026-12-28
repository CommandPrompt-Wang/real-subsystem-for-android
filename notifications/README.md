# 通知设备端接口

`Rs4aNotifications` 与卷管理类一并编入 `smb/rs4a-volume.jar`，由 `app_process` 执行。每次请求从标准输入读取一行 JSON，向标准输出返回一行 JSON 后退出，不开放网络监听端口。

- `labels`：`packages` 为包名数组，返回 `labels` 对象。使用 Shell 查询 PackageManager。
- `snapshot`：读取活跃通知对象，返回 `notifications` 数组；包含原始 key、package、应用显示名 source、title、text 和 clickable。过滤常驻、前台服务和组汇总。
- `prepareClick`：重新确认通知存在并提供目标应用名；Activity 型动作解析其原始 Intent 的目标包，不重建 Intent。主机据此准备投屏窗口，拿到显示器 ID 后才进入 click。
- `click`：携带原始 key 和目标 display；重新查询活跃通知，执行匹配对象的 contentIntent。不存在时返回 gone，不根据包名重建启动 Intent。成功后处理 AUTO_CANCEL。

正文优先读取 MessagingStyle 消息数组，再读取 BigText、Inbox 行数组、普通正文和 ticker。正文保持 Unicode 和换行，不把 PendingIntent token 传到电脑。

主机 `NotificationDeviceJob` 负责临时部署、摘要核对和清理。Root 模式先检查 su 授权，再在 Root 私有目录复制并执行。临时目录使用会话唯一名称。

执行身份由设置选择 Shell 或 Root Shell；若缺少读取通知对象的权限，展示链路使用 dumpsys 快照。APK 能力通过 Companion adapter 预留，当前没有 APK 实现。只有明确的 permission/unavailable 结果才进入 adapter；已发送但执行结果未知时返回 unknown，不重复执行动作。

Windows helper 的 activated 事件回传 group 与原始 tag。主程序核对当前设备、通知 key 和包名，准备或复用对应应用的虚拟屏，再以该显示器 ID 发起 click；不先启动应用首页。设备切换、离线或关闭同步会取消旧请求并撤回该设备的 Windows 通知。

## 验证

- `notification_snapshot`：活跃区解析、多行正文、截断输入保留旧状态，以及 Shell/Root 到 APK adapter 的分流。
- `notify_json`：helper JSON 协议。
- `tests/notification_snapshot/NotificationProbe.java`：真机合成 BigText、Inbox、MessagingStyle 和带原始 PendingIntent 的通知。仅操作测试专用 tag，测试后使用 cancel 撤销。
- Windows 的真实点击回传需人工点击通知进行验收；直接运行设备 helper 不替代这一步。
