# scrcpy client 实现规格

> **目标**：在 Real Subsystem for Android 内实现一个**自有的 scrcpy client**，把真机画面投进 Qt Widgets 并能反向操作。
>
> **可信度声明**：本规格一切以 **scrcpy v4.1 源码**为唯一事实来源。
> `doc/develop.md` 自称“This section documents the current protocol in **scrcpy 4.0**”，
> 而我们要 pin 的是 **4.1** —— 散文文档不可信，凡有冲突以源码为准，冲突处本文会标注。

---

## 0. 版本锁定与常量

| 项 | 值 | 来源 |
|---|---|---|
| scrcpy 版本 | **4.1** | `meson.build`：`version: '4.1'` |
| 许可证 | **Apache-2.0** | `LICENSE`（Genymobile / Romain Vimont） |
| server jar | `scrcpy-server-v4.1`（733,706 B） | release `v4.1` 独立资产 |
| 设备端路径 | `/data/local/tmp/scrcpy-server.jar` | `app/src/server.c:21` `SC_DEVICE_SERVER_PATH` |
| 默认端口范围 | **27183 : 27199** | `app/meson.build:177-178` |
| socket 名 | `scrcpy_%08x`（scid） | `app/src/server.c:24,1074-1075` |
| 启动主类 | `com.genymobile.scrcpy.Server` | `app/src/server.c:252` |

### 0.1 硬约束：版本必须精确相等

`doc/develop.md`：

> The server fails if the client and the server do not have the exact same version.
> The protocol ... may change from version to version, and there is no backward or forward compatibility.

服务端启动的**第一个位置参数就是 client 版本**（`app/src/server.c:253` 写入 `SCRCPY_VERSION`），不一致直接失败。

→ **决定**：把 v4.1 的 server jar vendored 进仓库；协议常量集中在单一头文件，与版本号绑定；
将来升 scrcpy 版本时，server jar 与协议常量必须同一提交内一起改。

### 0.2 本地参考源码

`docs/reference/scrcpy/`（v4.1 快照，只读参考）：

```
app/src/adb/adb.c, adb_tunnel.c        隧道与 adb 调用
app/src/server.c, server.h             server 启动与参数拼装
app/src/demuxer.c, packet_merger.c     媒体帧解析
app/src/control_msg.c/.h               控制消息序列化
app/src/device_msg.c/.h                设备消息反序列化
app/src/input_manager.c, mouse_sdk.c   输入事件 → 控制消息
app/src/options.c/.h, cli.c            选项默认值
app/tests/test_*.c                     线格式的字节级断言（权威）
server/src/main/java/.../              server 侧对称实现
doc/*.md                              散文文档（仅作参考，可能滞后）
```

---

## 1. 隧道与启动

### 1.1 角色与默认方向

- **应用层**：设备端是 *server*（出视频/音频流、收控制），PC 端是 *client*。
- **网络层**：**默认反向** —— PC 端监听，设备端连过来。

`app/src/adb/adb_tunnel.c:130-144`：

```c
if (!force_adb_forward) {
    // Attempt to use "adb reverse"
    if (enable_tunnel_reverse_any_port(...)) return true;
    // if "adb reverse" does not work (e.g. over "adb connect"), it
    // fallbacks to "adb forward", so the app socket is the client
    LOGW("'adb reverse' failed, fallback to 'adb forward'");
}
return enable_tunnel_forward_any_port(...);
```

为什么默认 reverse（`adb_tunnel.c:26-33` 注释）：

> the client can listen before starting the server app, so there is no need to try to connect until the server socket is listening on the device.

即**消除启动竞态、无需轮询**。

由此确定**不可颠倒的时序**：

```
1. 建隧道         (reverse: 顺带 listen)
2. (reverse) 先 listen  ← 必须早于启动 server
3. 启动 server
4. accept / connect 取 socket
```

reverse 失败（典型场景：`adb connect` 网络设备）则整体退回 forward 模式。

### 1.2 SCID

`scid` 是随机数，用于**同一设备上多实例互不干扰**。

- socket 名：`scrcpy_` + `%08x`（`app/src/server.c:1074-1075`，前缀见 `:24`）
- 同时作为服务端参数 `scid=%08x` 传入（`app/src/server.c:269`）
- 服务端侧：`scid == -1` 时 socket 名退化为 `scrcpy`（无后缀）——
  `DesktopConnection.java:47-53`，仅为方便单独跑 server 而设

### 1.3 精确的 adb 命令

全部来自 `app/src/adb/adb.c:289-329`。**注意 `reverse` 的参数顺序是 `<remote> <local>`**：

| 动作 | argv |
|---|---|
| 建 reverse | `adb -s <serial> reverse localabstract:scrcpy_<scid> tcp:<port>` |
| 删 reverse | `adb -s <serial> reverse --remove localabstract:scrcpy_<scid>` |
| 建 forward | `adb -s <serial> forward tcp:<port> localabstract:scrcpy_<scid>` |
| 删 forward | `adb -s <serial> forward --remove tcp:<port>` |

### 1.4 端口选择与监听

**reverse 模式**（`adb_tunnel.c:16-74`），`port` 从 `27183` 递增至 `27199`：

1. `adb reverse ... tcp:<port>`
2. 新建 socket，`listen(IPV4_LOCALHOST, port, backlog=1)`
3. 成功 → 记录 `server_socket` / `local_port` → 返回
4. 失败 → 关 socket；`adb reverse --remove` 回滚；`port++` 继续
5. 端口耗尽 → 整体失败

**要点**

- **`backlog = 1`**（`adb_tunnel.c:12` 的 `listen_on_port`，`net_listen_intr(..., 1)`）。
  → 我们必须**按顺序 accept，且尽快 accept 下一个**；否则服务端下一次 `connect()` 会阻塞。
  这是本方案**最容易被忽视的坑**。
- reverse 的建立**早于** server 启动（见 §1.1）。
- 失败路径必须 `--remove` 回滚，否则遗留映射会污染后续重试。

**forward 模式**（`adb_tunnel.c:77-113`）：`port` 递增，`adb forward` 首个成功即采用；
**不需要我们自己 listen**。

### 1.5 启动 server

`app/src/server.c:207-270`。先 push，再 shell 启动：

```
adb -s <serial> shell CLASSPATH=/data/local/tmp/scrcpy-server.jar app_process / com.genymobile.scrcpy.Server <VERSION> scid=<%08x> log_level=<...> [key=value ...]
```

- `<VERSION>` = `4.1`，**必须与 client 一致**（§0.1）
- push：`sc_adb_push(intr, serial, server_path, SC_DEVICE_SERVER_PATH, 0)`（`server.c:67`）
- 参数格式 `key=value`，**顺序无关**
- `app_process` 后的 `/` 是占位（`server.c:251` 注释 `// unused`）

**参数值的安全约束**（`server.c:196-201`）：服务端参数**不做 shell 转义**，
改为白名单式拒绝含以下字符的值：

```
空格 ; ' " * $ ? & ` # \ | < > [ ] { } ( ) ! ~ \r \n
```

→ **我们自己拼命令行时必须做同样的校验**，否则用户输入会变成命令注入。

> `server.c:196-201` 注释亦承认：这些参数在 Windows 上“not properly escaped anyway
> (see sys/win/process.c)”，所以干脆禁止特殊字符。这正是我们要走**自有 ADB client** 的理由之一。

### 1.6 握手：dummy byte 与设备名

`socket 打开顺序固定：video → audio → control`，每个可禁用（**但不能全禁**）。

- forward 模式：服务端 `LocalServerSocket.accept()`
- reverse 模式：服务端 `connect()` 到 socket 名
- **两侧的打开顺序都必须是 video → audio → control**（`DesktopConnection.java:64-101`）

#### dummy byte（仅 forward 模式）

`DesktopConnection.java:66-89`：

```java
videoSocket = localServerSocket.accept();
if (sendDummyByte) {
    // send one byte so the client may read() to detect a connection error
    videoSocket.getOutputStream().write(0);
    sendDummyByte = false;
}
```

- 在**第一个被启用的 socket** 上写 **1 个字节 `0x00`**，**仅一次**（写完立即置 false）
- 目的（`doc/develop.md`）：

  > the client connection does not fail as long as there is an adb forward redirection,
  > even if nothing is listening on the device side.

  即 forward 模式下 TCP 连接**必然成功**，必须靠这 1 字节探测服务端是否真的存活。

#### 设备名元数据

`DesktopConnection.java:18,155-165`，由 `Server.java:107-109` 在连接建立后调用：

```java
if (options.getSendDeviceMeta()) {
    connection.sendDeviceMeta(Device.getDeviceName());
}
```

- `DEVICE_NAME_FIELD_LENGTH = 64`
- 在**第一个 socket**（video 优先）上写 **64 字节**：UTF-8、**NUL 补齐**、
  长名截断到 **63 字节**以留终止符（`getUtf8TruncationIndex(..., 63)`）
- 用途：窗口标题

#### 第一个 socket 上的确切字节序

```c
reverse:  [64B 设备名] [4B codec id] [12B session] [media packet ...]
forward:  [1B dummy]  [64B 设备名] [4B codec id] [12B session] [media packet ...]
```

⚠️ 两个“仅一次”的写落在**同一个** socket 上，且 **dummy 在前**（dummy 在 `open()` 内写，
设备名在其后）。实现时必须严格按此顺序读。

### 1.7 关闭

`adb_tunnel.c:147-172`：

- forward → `adb forward --remove tcp:<local_port>`
- reverse → `adb reverse --remove localabstract:<name>`，并关闭我们自己的 listen socket
- **即使 adb 命令失败，也将 tunnel 标记为已禁用**（避免状态卡死）

---

## 待续（分章推进）

- 第 2 章 媒体帧格式（codec id / session packet / 12B frame header / config 合并）
- 第 3 章 控制协议（`INJECT_TOUCH_EVENT` 等；鼠标→触摸转译缺陷与我们的取舍）
- 第 4 章 解码与渲染（FFmpeg + D3D11VA + QRhiWidget）

## 待复核 / 待实测

- [ ] `send_dummy_byte` / `send_stream_meta` 的**默认值与精确语义**：
      `doc/develop.md` 的 standalone 选项列表写作不一致
      （`send_device_meta=false` 与 `send_frame_meta=false` 写了 `=false`，
      而 `send_dummy_byte` / `send_stream_meta` 没写）→ 以 `server/.../Options.java` 为准。
- [ ] reverse 模式下 `listen` 的 `IPV4_LOCALHOST` 是否足够（IPv6 / 双栈环境待确认）。
- [ ] 真机实测：连续 accept 三次的时序（验证 backlog=1 的影响）。
