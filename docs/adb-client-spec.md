# ADB Client 可实现规格

> 目标：在 `Real Subsystem for Android` 内实现一个**自有的 ADB 客户端**，只把 `adb.exe` 当作
> “设备访问守护进程”（server）使用，不再逐条 fork 命令、不再解析人类可读的 stdout。
>
> 覆盖需求：**USB 直连 + 网络（tcpip / 无线调试）**，以及 `pull` / `forward` / `shell,v2`。
>
> 本文所有帧格式与常量均取自 AOSP 源码，标注 `文件:行号` 的位置为原出处，可直接复核。
> 文末 §10 列出仍未闭合的问题，不在此处臆断。

---

## 1. 架构与连接模型

### 1.1 三层结构

```
Real Subsystem for Android ──TCP:15037──> adb.exe (私有 server) ──USB / tcpip──> adbd (设备)
                        │                                      │
                   §3 smartsocket 协议                    §8 A_* 消息协议
                   §6 shell,v2 帧
                   §7 sync 帧
```

必须分清两条**完全不同**的链路，报文格式毫无关系：

| 链路 | 载体 | 格式 | 章节 |
|---|---|---|---|
| client ↔ server | TCP | ASCII smartsocket | §3 |
| server ↔ adbd | USB / TCP | 24 字节二进制 `A_*` 头 | §8 |

**你自己只实现 §3 那一侧。** §8 那侧交给 `adb.exe` —— 这正是选择“保留 adb.exe
作为 server”的原因：它同时处理 USB 与 tcpip 两种 transport，而自研 §8
（libusb + RSA 认证 + mux）是另一个量级的工程量。

### 1.2 私有端口：本项目最重要的稳定性措施

默认端口 5037 是**全局共享**的，Android Studio、Genymotion、各类国产模拟器
（如 `tfadb.exe`）都会抢占它。一旦端口上跑着**不同版本**的 server，adb 会把它
kill 掉再重启，两个程序互相踩 —— 这是现实中 ADB“不稳定”的头号来源。

因此：**本项目固定使用私有端口，绝不碰 5037。**

```
启动 server：
    adb -H 127.0.0.1 -P 15037 start-server

socket 规格优先级（AOSP 同名环境变量）：
    ADB_SERVER_SOCKET=tcp:127.0.0.1:15037          ← 最高优先级
    ANDROID_ADB_SERVER_ADDRESS + ANDROID_ADB_SERVER_PORT
    默认 localhost:5037
```

CLI 侧对应 `-H <host>` / `-P <port>`。这些环境变量必须由**你**注入到
**每一个** `adb.exe` 子进程（含启动 server 那次），否则会被别人接管。

### 1.3 会话模型（极易踩错）

**一个 socket = 一个会话。** `host:transport:` 成功后 socket 状态被**永久改变**，
之后发的东西直接进设备，不能再发 `host:` 命令。要再发 host 命令必须开新连接。

AOSP 客户端把这件事封装掉了，值得照抄（`client/adb_client.cpp:174-189`）：

```cpp
// _adb_connect()：
if (!service.starts_with("host") || force_switch) {
    // 服务名不以 "host" 开头 → 先透明地做一次 transport 切换
    std::optional<TransportId> transport_result = switch_socket_transport(fd.get(), error);
    if (!transport_result) { return -1; }
}
if (!SendProtocolString(fd.get(), service)) { ... }
if (!adb_status(fd.get(), error)) { return -1; }
```

即：调用方只管写 `shell:ls` / `sync:`，**transport 切换由库自动完成**。
本项目的 client 应按同样方式分层，别把 transport 切换暴露给上层。

---

## 2. 实现范围

### 必须实现（MVP）

| 能力 | 走哪个服务 |
|---|---|
| 列设备 | `host:devices-l` |
| 探测设备能力 | `host-serial:<sn>:features` |
| 选中设备 | `host:transport:<serial>` |
| 执行命令并拿退出码 | `shell,v2,raw:<cmd>`（§6） |
| 取原始输出（二进制安全） | `exec:<cmd>` |
| 推文件 | `sync:` + `SEND`（§7） |
| **拉文件** | `sync:` + `RECV`（§7） |
| **端口转发** | `host-serial:<sn>:forward:<local>;<remote>` |
| **反向转发** | `reverse:forward:<local>;<remote>` |
| 列转发 / 删转发 | `list-forward` / `killforward:<local>` |
| 起停 server | `host:version` / `host:kill` + 进程管理 |

### 明确不做

- §8 的 USB 传输层（交给 `adb.exe`）
- `A_AUTH` 的 RSA 签名与密钥管理（属 server↔adbd 之间；**除非**以后要直接连
  网络调试设备，见 §10-Q4）
- 压缩传输（`kSyncFlagBrotli` / `LZ4` / `Zstd`）—— 先跑通 `kSyncFlagNone`

---

## 3. client ↔ server：smartsocket 协议

### 3.1 请求格式（权威：`adb_io.cpp`）

```cpp
bool SendProtocolString(borrowed_fd fd, std::string_view s) {
    unsigned int length = s.size();
    if (length > MAX_PAYLOAD - 4) { errno = EMSGSIZE; return false; }
    auto str = android::base::StringPrintf("%04x", length).append(s);
    return WriteFdExactly(fd, str);
}
```

```
请求 = <4 位小写十六进制长度><payload>      // 中间没有任何分隔符
```

三个必须记牢的点：

1. **`%04x` 是小写**（`a`-`f`）。`protocol.md` 的 ASCII 图写作
   `<hex4> <service-name>`（带空格）**只是排版**；`overview.md` 的权威例子是
   `"000Chost:version"` —— 无空格，但那个 `C` 是大写，属文档笔误，以源码为准。
2. **无分隔符**：`.append(s)` 直接拼接。
3. **解析端大小写通吃**：`ReadProtocolString()` 用
   `strtoul(buf, nullptr, 16)`，两种大小写都能解。

长度上限 `MAX_PAYLOAD - 4`，超了服务端直接拒。

### 3.2 响应格式（权威：`adb_io.cpp`）

```cpp
bool SendOkay(borrowed_fd fd) { return WriteFdExactly(fd, "OKAY", 4); }
bool SendFail(borrowed_fd fd, std::string_view reason) {
    return WriteFdExactly(fd, "FAIL", 4) && SendProtocolString(fd, reason);
}
```

```
成功： "OKAY"                                  (4 字节 ASCII)
失败： "FAIL" <4 位小写 hex 长度> <reason>      (4 + 4 + reason 字节)
```

**`FAIL` 后面那个长度用的是和请求同一个编码器**（`SendProtocolString`），
别把它和请求里的长度混淆。

读取协议串的权威实现（照抄即可）：

```cpp
bool ReadProtocolString(borrowed_fd fd, std::string* s, std::string* error) {
    char buf[5];
    if (!ReadFdExactly(fd, buf, 4)) { ... return false; }
    buf[4] = 0;
    unsigned long len = strtoul(buf, nullptr, 16);
    s->resize(len, '\0');
    if (!ReadFdExactly(fd, &(*s)[0], len)) { ... return false; }
    return true;
}
```

> `ReadFdExactly` 必须循环读到满 —— 一次 `recv` 不保证拿全 4 字节或全 payload。
> 这是网络代码最常见的错误来源。

### 3.3 响应后跟数据的服务

部分 host 服务在 `OKAY` 之后再给一段数据，**格式又是一个 hex4 + payload**：

```
host:devices / host:devices-l :
    OKAY
    <hex4> <设备列表字符串>
    [server 关闭连接]

<host-prefix>:list-forward :
    OKAY
    <hex4> <序列化的转发列表>

<host-prefix>:features :
    OKAY
    <hex4> <逗号分隔的 feature 串>
```

`host:devices-l` 的 payload 是**逐行文本**，是全项目唯一需要解析的文本格式
（格式极稳定，风险可控）。其余都是长度前缀的二进制/字符串。

---

## 4. Host 服务清单

`<host-prefix>` 由 AOSP `format_host_command()` 定义
（`client/adb_client.cpp:415-430`），共五种：

```
host-transport-id:<id>:<request>
host-serial:<serial>:<request>
host-usb:<request>
host-local:<request>
host:<request>
```

### 4.1 查询类

```
host:version
    返回 4 位 hex 版本号（`%04x`，见 adb.cpp:1480）。用于探活。

host:devices-l
    返回设备列表，payload 形如：
        <serial> <state> <extra...>
    常见 state: device / offline / unauthorized / bootloader / recovery / no permissions

<host-prefix>:features
    返回该设备的 feature 集合，**逗号分隔的字符串**。
    AOSP 用 StringToFeatureSet() 解析。
    用途：探测设备是否支持 sync v2 / shell v2 等（见 §10-Q2）。

host:kill
    让 server 立即退出。会同时断掉所有其他客户端的连接，
    因此只在独占场景调用（这正是我们要私有端口的原因）。
```

> Feature 集合还有一条**并行通道**：CONNECT banner 里直接带
> `features=<串>`（`adb.cpp:311`），`adb.cpp:379` 会解析它。
> 走 `features` 服务更简单，不必去解析 §8 的 banner。

### 4.2 transport 切换（有状态！）

```
host:transport:<serial-number>      ← 本项目主力
    OKAY 之后，本 socket 上后续请求直达该设备 adbd。

host:transport-usb      多台 USB 设备时失败
host:transport-local    多台模拟器时失败
host:transport-any      多于一台设备时失败

语义警告：切换单向、不可逆。切换后无法再发 host: 命令。
```

### 4.3 转发（forward）

```
<host-prefix>:forward:<local>;<remote>
<host-prefix>:forward:norebind:<local>;<remote>
<host-prefix>:killforward:<local>
<host-prefix>:killforward-all
<host-prefix>:list-forward
```

`<local>` 取值：

```
tcp:<port>      host 上 localhost:<port>
local:<path>    host 上的 Unix domain socket
```

`<remote>` 取值：

```
tcp:<port>           设备上 localhost:<port>
local:<path>         设备上的 Unix domain socket
jdwp:<pid>           某进程的 JDWP 线程
vsock:<CID>:<port>   vsock
```

**`<local>` 与 `<remote>` 之间用 `;` 分隔**，别漏。

`list-forward` 的 payload 是若干行：

```
<serial> " " <local> " " <remote> "\n"
```

### 4.4 反向转发（reverse）

```
reverse:<forward-command>
```

`<forward-command>` 同 §4.3。语义反转：**`<local>` 是设备上的 socket，
`<remote>` 是 host 上的 socket。**

`reverse:list-forward` 输出格式与 `host:list-forward` 相同，但 `<serial>`
位置恒为字符串 `host`。

---

## 5. 设备侧（adbd）服务

先 `host:transport:<sn>` 拿到 OKAY，再在同一 socket 上发下列服务名。

### 5.1 shell 家族（权威语法）

服务串的构造在 `client/commandline.cpp:595-619`：

```cpp
// Shell service string can look like: shell[,arg1,arg2,...]:[command].
return android::base::StringPrintf("shell%s%s:%s",
                                   args.empty() ? "" : ",",
                                   android::base::Join(args, ',').c_str(),
                                   command.c_str());
```

**文法：**

```
shell[,arg1,arg2,...]:[command]
```

- 有参数时，`,` 紧跟在 `shell` 后
- 多个参数用 `,` 连接
- 然后 `:`，然后命令

**参数取值**（`commandline.cpp:638,772`）：

| 参数 | 含义 |
|---|---|
| `v2` | 启用 shell protocol（`kShellServiceArgShellProtocol`），可分离 stdout/stderr 并拿到退出码 |
| `raw` | raw 模式 |
| `pty` | pty 模式 |
| `TERM=<type>` | 终端类型，**仅当 `use_shell_protocol` 且环境变量 `TERM` 非空时自动追加** |

所以本项目实际会发出的形态：

```
shell,v2,raw:<cmd>           ← 默认：要退出码 + 不要 PTY 处理
shell,v2,TERM=xterm,raw:<cmd>
```

其它服务：

```
shell:<cmd>           v1。**输出被 PTY 处理过**：LF→CRLF、可能回显、
                      混入控制字符。不要拿它取二进制数据。
shell:                交互式 shell，stdin/stdout/stderr 全接管。
exec:<cmd>            raw PTY，不 mangle 输出。等价 `adb exec-out`。
abb: / abb_exec:      API>=30，直连 Binder。参数分隔符不是空格
                      （见 ABB_ARG_DELIMETER），别按空格拼。
```

### 5.2 文件与杂项

```
sync:                 进入文件同步模式（§7）
remount:              重新挂载为可读写
dev:<path>            直接打开设备文件，之后为裸读写
dev-raw:<path>        同上，raw tty
tcp:<port>            连设备上 localhost:<port>
tcp:<port>:<server>   连第三方主机
local:<path>          设备上的 Unix domain socket
localreserved: / localabstract: / localfilesystem:   其它 socket 命名空间
framebuffer:          截帧。OKAY 后先收 16 字节 LE 结构：
                          uint32 depth   (当前实现恒为 16)
                          uint32 size    (= width*height*2)
                          uint32 width
                          uint32 height
                      之后客户端每发 1 字节，回 size 字节帧数据。
jdwp:<pid>            连某进程的 JDWP 线程
track-jdwp            周期性推送 jdwp pid 列表（hex4 + ASCII 行，永不关闭）
track-app             同上，含 protobuf（hex4 + protobuf）
```

---

## 6. `shell,v2` 帧格式

来源 `shell_protocol.h`（**叙事文档完全没写这一节**）。

### 6.1 帧结构

```
+--------+------------------+---------------------+
|  ID    |     length       |        payload      |
| 1 byte |  4 bytes (LE)    |     length 字节     |
+--------+------------------+---------------------+
```

header = `sizeof(uint8_t) + sizeof(uint32_t)` = **5 字节**，
`length` 为 uint32 小端。

### 6.2 ID 取值

```c
enum Id : uint8_t {
    kIdStdin            = 0,
    kIdStdout           = 1,
    kIdStderr           = 2,
    kIdExit             = 3,   // payload = 退出码
    kIdCloseStdin       = 4,   // 关闭子进程 stdin
    kIdWindowSizeChange = 5,   // ASCII 版 struct winsize
    kIdInvalid          = 255,
};
```

### 6.3 解析要点

- **必须按“流”解析，不能假设一次 `recv` 拿到完整一帧。** 原文：
  > If a packet is too big to fit in the buffer then Read() will split the
  > packet across multiple calls.

  用“累积缓冲区 + 状态机”，别写“读一次解一帧”。
- **退出码在 `kIdExit` 帧的 payload 里** —— 这是相对 v1 的核心价值。
- stdout / stderr 是**两个独立 ID 的流**，可交错到达，必须按 ID 分流。
- 结束时服务端会关闭连接。

---

## 7. `sync:` 服务帧格式

来源 `sync.md`（v1）+ `file_sync_protocol.h`（v1 + **v2，文档缺失**）。

### 7.1 进入与退出

```
1. 在已 transport 的 socket 上发   sync:
2. server 回 OKAY 或 FAIL（普通 smartsocket 响应）
3. 进入二进制 sync 模式
4. 退出：发 ID_QUIT（'QUIT'）
```

> `sync.md` 写了“connection stays in sync mode until explicitly terminated
> (see below)”，但**下文从没写怎么终止**。答案是 `file_sync_protocol.h` 里的
> `ID_QUIT = MKID('Q','U','I','T')`。

### 7.2 ID 常量

`MKID(a,b,c,d) = a | (b<<8) | (c<<16) | (d<<24)` —— **四字符 ASCII 小端**。

```c
// v1
#define ID_STAT  MKID('S','T','A','T')     // 'STAT'
#define ID_LIST  MKID('L','I','S','T')     // 'LIST'
#define ID_DENT  MKID('D','E','N','T')     // 'DENT'
#define ID_SEND  MKID('S','E','N','D')     // 'SEND'
#define ID_RECV  MKID('R','E','C','V')     // 'RECV'
#define ID_DONE  MKID('D','O','N','E')     // 'DONE'
#define ID_DATA  MKID('D','A','T','A')     // 'DATA'
#define ID_OKAY  MKID('O','K','A','Y')     // 'OKAY'
#define ID_FAIL  MKID('F','A','I','L')     // 'FAIL'
#define ID_QUIT  MKID('Q','U','I','T')     // 'QUIT'

// v2（现代设备优先走这些，sync.md 未提及）
#define ID_STAT_V2  MKID('S','T','A','2')  // 'STA2'
#define ID_LSTAT_V2 MKID('L','S','T','2')  // 'LST2'
#define ID_LIST_V2  MKID('L','I','S','2')  // 'LIS2'
#define ID_DENT_V2  MKID('D','N','T','2')  // 'DNT2'
#define ID_SEND_V2  MKID('S','N','D','2')  // 'SND2'
#define ID_RECV_V2  MKID('R','C','V','2')  // 'RCV2'
```

**所有二进制整数一律小端。** 所有结构体都是 `__attribute__((packed))`，
即**无填充**，下列尺寸可直接用作字符串长度计算的依据。

### 7.3 请求头

```c
struct SyncRequest {          // 8 字节
    uint32_t id;
    uint32_t path_length;     // <= 1024
    // 紧跟 path_length 字节路径
    // 注意：路径 **不带 NUL 结尾**
};
```

### 7.4 LIST / 目录遍历

```
发送：SyncRequest{id=LIST 或 LIS2, len} + path
接收：0..n 个 DENT 或 DNT2，然后 DONE
```

```c
struct sync_dent_v1 {         // 20 字节，后跟 namelen 字节名字
    uint32_t id;              // 'DENT'
    uint32_t mode;
    uint32_t size;            // 32 位
    uint32_t mtime;           // 32 位
    uint32_t namelen;
};

struct sync_dent_v2 {         // 76 字节，后跟 namelen 字节名字
    uint32_t id;              // 'DNT2'
    uint32_t error;
    uint64_t dev;
    uint64_t ino;
    uint32_t mode;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint64_t size;            // 64 位
    int64_t  atime;
    int64_t  mtime;           // 64 位
    int64_t  ctime;
    uint32_t namelen;
};
```

`DONE` 表示列举结束。

### 7.5 STAT

```c
struct sync_stat_v1 {         // 16 字节
    uint32_t id;              // 'STAT'
    uint32_t mode;
    uint32_t size;
    uint32_t mtime;
};

struct sync_stat_v2 {         // 72 字节，id 为 'STA2' 或 'LST2'
    uint32_t id;
    uint32_t error;
    uint64_t dev;
    uint64_t ino;
    uint32_t mode;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint64_t size;
    int64_t  atime;
    int64_t  mtime;
    int64_t  ctime;
};
```

### 7.6 SEND（push）

**v1 —— 路径与 mode 合并在一个字符串里：**

```
1. SyncRequest{id=SEND, len} + "<remote_path>,<decimal_mode>"
   - 用 **最后一个逗号** 切分：前半是路径，后半是十进制 mode
2. 反复发送分块：
   sync_data{id=DATA, size=n} + n 字节       // n <= SYNC_DATA_MAX
3. 发送 SyncRequest{id=DONE, len=last_mtime}
4. server 对 **DONE** 回 sync_data{id=OKAY}
   （不对中间的数据块回 OKAY！）
```

**v2 —— 路径与元数据分成两条消息，ID 相同：**

```
1. SyncRequest{id=SND2, len} + "<remote_path>"      ← 只有路径
2. sync_send_v2{id=SND2, mode, flags}               ← 元数据
```

```c
struct sync_send_v2 { uint32_t id; uint32_t mode; uint32_t flags; };  // 12 字节
struct sync_data    { uint32_t id; uint32_t size; };                  // 8 字节，后跟 size 字节
#define SYNC_DATA_MAX (64 * 1024)                                     // 单块上限 64k
```

分块与收尾同 v1。

### 7.7 RECV（**pull —— 这正是 adb-lite 缺的**）

**v1：**

```
1. SyncRequest{id=RECV, len} + "<remote_path>"
2. 反复接收 sync_data{id=DATA, size=n} + n 字节
3. 收到 id=DONE 的 sync 包，结束
```

**v2：**

```
1. SyncRequest{id=RCV2, len} + "<remote_path>"
2. sync_recv_v2{id=RCV2, flags}

struct sync_recv_v2 { uint32_t id; uint32_t flags; };   // 8 字节
```

之后的分块同 v1。

### 7.8 错误报告

```c
struct sync_status { uint32_t id; uint32_t msglen; };   // 8 字节
// id == ID_FAIL 时，后跟 msglen 字节错误信息
```

**`sync.md` 完全没有提到 sync 模式内的 `FAIL`。** 但实际上任何一步都可能收到
`ID_FAIL` + 错误串，**必须实现**，否则出错时会卡死在等 `DATA` 上。

### 7.9 压缩标志（暂不实现）

```c
enum SyncFlag : uint32_t {
    kSyncFlagNone    = 0,
    kSyncFlagBrotli  = 1,
    kSyncFlagLZ4     = 2,
    kSyncFlagZstd    = 4,
    kSyncFlagDryRun  = 0x8000'0000U,
};
```

MVP 一律传 `kSyncFlagNone`。

---

## 8. 传输层消息格式（参考，由 adb.exe 负责）

列在这里是为了**读懂日志和抓包**，本项目不实现。

```c
struct message {              // 24 字节头，6 个 uint32，全部小端
    unsigned command;         // A_CNXN, ...
    unsigned arg0;
    unsigned arg1;
    unsigned data_length;
    unsigned data_crc32;
    unsigned magic;           // = command ^ 0xffffffff
};
```

命令常量（它们其实就是**四字符 ASCII 的小端编码**，可当助记符）：

```c
#define A_SYNC 0x434e5953    // "SYNC"
#define A_CNXN 0x4e584e43    // "CNXN"
#define A_AUTH 0x48545541    // "AUTH"
#define A_OPEN 0x4e45504f    // "OPEN"
#define A_OKAY 0x59414b4f    // "OKAY"
#define A_CLSE 0x45534c43    // "CLSE"
#define A_WRTE 0x45545257    // "WRTE"
#define A_STLS 0x534c5453    // "STLS"
```

握手机制摘要：

```
CONNECT(version, maxdata, "system-identity")      version=0x01000000, maxdata=256*1024
AUTH(type, 0, "data")                             TOKEN=1 / SIGNATURE=2 / RSAPUBLICKEY=3
OPEN(local-id, 0, destination)                    local-id 不得为 0
READY(local-id, remote-id, "")                    两端都不得为 0
WRITE(local-id, remote-id, data)                  必须收到 READY 后才能再发一个 WRITE
CLOSE(local-id, remote-id, "")
```

流控：`>OPEN <READY >WRITE <READY >WRITE ... <CLOSE`

> 兼容性警告：老版本 adb 硬编码 `maxdata=4096`，所以**在收到设备的 CONNECT
> 之前**发出的 CONNECT 和 AUTH 包不能超过 4096 字节。

---

## 9. 建议的实现顺序

按依赖关系推进，每步可独立验证：

```
M1  server 生命周期
    起 server（私有端口）+ host:version 探活 + host:kill 收尾

M2  smartsocket 编解码
    SendProtocolString / ReadProtocolString / adb_status
    + 二次 hex4 数据段 + FAIL 路径全覆盖

M3  设备枚举与选择
    host:devices-l 解析 + host:transport:<sn>（含自动切换封装，§1.3）

M4  shell,v2  ★核心
    5 字节头状态机、stdout/stderr 分流、kIdExit 取退出码

M5  forward / reverse
    forward / killforward / list-forward / reverse:*

M6  sync  ★含 pull
    v1 全通 + ID_FAIL 处理 + QUIT 退出；再上 v2
```

M4 与 M6 是主要工作量，也是替代 `QProcess` 的全部收益来源。

---

## 10. 尚未闭合的问题

以下问题**我未能在文档/已取源码中确认**，实现前必须继续核实。
（已在源码中闭合的问题不留在此表。）

| # | 问题 | 去哪查 |
|---|---|---|
| Q1 | **sync v2 的协商与回退**：设备不支持 v2 时如何表现？回 `ID_FAIL` 还是靠 feature 串判断？`RCV2`/`SND2` 前是否必须先 `STAT`？ | `file_sync_client.cpp`（尚未取） |
| Q2 | **`shell,v2` 的分片语义**：包被拆分时，后续分片是否重复携带 5 字节 header | `shell_service_protocol.cpp`（尚未取） |
| Q3 | **无线调试配对**：`adb pair` 是否要求客户端直接参与 RSA 配对；若要主动配对非自配对设备，§5/§8 的边界需重划 | `pairing_connection/` `pairing_auth/` |
| Q4 | **`host:transport-id`** 的确切语义（`format_host_command` 里出现了 `host-transport-id:<id>:...`，`services.md` 未收录） | `services.cpp` `adb.cpp` |
| Q5 | `t->features()` 返回的**完整 feature 名列表**，特别是与 sync v2 / shell v2 相关的名字 | `adb.cpp` `FeatureSetToString` 调用点 |

### 已闭合（供复核）

| 原问题 | 结论 | 证据 |
|---|---|---|
| shell v2 服务串语法 | `shell[,arg1,...]:[cmd]`，`v2`/`raw`/`pty`/`TERM=` | `client/commandline.cpp:595-619, 638, 772` |
| `features` 服务是否存在 | 存在，`<host-prefix>:features`，返回逗号分隔串 | `adb.cpp:1416-1426`，`client/adb_client.cpp:432+` |
| hex4 大小写 | 编码 `%04x` 小写、无分隔符；解析 `strtoul(...,16)` 通吃 | `adb_io.cpp` `SendProtocolString` / `ReadProtocolString` |
| `%04x` 另一个佐证 | `StringPrintf("%04x", ADB_SERVER_VERSION)` | `adb.cpp:1480` |

---

## 参考与出处

全部取自 AOSP `platform/packages/modules/adb`（**Apache-2.0**），原始文件已存于
`docs/reference/aosp-adb/`，`NOTICE` 一并保留以满足归属要求。

### 协议文档（叙事）

| 文件 | 内容 |
|---|---|
| `protocol.md` | `A_*` 消息格式、命令常量、流控 |
| `services.md` | host 服务与设备侧服务清单、forward / reverse |
| `overview.md` | 三层架构、smartsocket 请求/响应格式 |
| `sync.md` | sync 模式（**仅 v1**） |
| `asocket.md` | socket 抽象层内部机制 |
| `internals.md` | 实现细节 |
| `NOTICE` | AOSP 归属声明 |

### 源码（用于闭合文档缺口）

| 文件 | 用途 |
|---|---|
| `shell_protocol.h` | **`shell,v2` 帧格式**（叙事文档缺失） |
| `file_sync_protocol.h` | **sync v2 ID 与结构体、QUIT/FAIL**（叙事文档缺失） |
| `adb_io.cpp` | `SendProtocolString` / `ReadProtocolString` / `SendFail` 权威实现 |
| `client/adb_client.cpp` | `_adb_connect` 自动 transport 切换、`format_host_command` |
| `client/adb_client.h` | 客户端接口声明 |
| `client/commandline.cpp` | shell 服务串构造、`pty`/`raw` 参数 |
| `client/commandline.h` | shell 输出回调接口（stdout/stderr 分离） |
| `adb.cpp` | host 服务实现、`features`、`%04x` 版本响应 |
| `services.cpp` | 设备侧服务注册 |
| `adb.h` | 公共常量与声明 |

> **为什么不用 `hguandl/adb-lite`**：该仓库**没有任何许可证文件**
> （`gh api repos/hguandl/adb-lite` 返回 `"license": null`），默认“保留所有权利”，
> 无授权可用；且它不提供 USB、没有 `pull`、没有 `forward`。
> 本规格按 AOSP 原文与源码书写，不依赖该实现。
