# Android 存储载荷

主工程通过 `cmake/SmbDeployment.cmake` 构建和部署以下变体：

| Android 主 ABI | 文件名后缀 | Go 目标 |
| --- | --- | --- |
| arm64-v8a | arm64 | linux/arm64，GOARM64=v8.0 |
| armeabi-v7a | arm | linux/arm，GOARM=7 |
| x86 | x86 | linux/386 |
| x86_64 | x86_64 | linux/amd64，GOAMD64=v1 |

每个架构包含三个不依赖 cgo 的独立 ELF：

- `rs4a-smb-server-{后缀}`：向 Windows 提供手机文件系统。
- `rs4a-smb-loopback-{后缀}`：在手机 localhost 转发电脑 SMB 服务。
- `rs4a-diskclient-{后缀}`：模拟磁盘的 FUSE 客户端，需要 Root 及相应系统能力。

这些程序沿用现有静态 Linux 目标，经 ADB 推送后执行，并非 APK 中的 JNI 库。客户端查询设备的 `ro.product.cpu.abi`，选择相应文件；未知架构或对应载荷缺失会报告具体错误。保留原有 ARM64 文件名。

scrcpy 服务端、`rs4a-volume.jar` 和 sndcpy APK 均只有 DEX，没有 ABI 专属的 `.so`，共用同一份载荷。CPU 架构支持与 Android API、音频采集、Root、FUSE 及 ROM 行为分别验证。

## 构建和检查

按项目主 README 配置 Windows 构建环境后，正常构建 `rs4a` 会构建并复制全部变体；也可单独构建 `rs4a_smb_payload`。`cmake --install` 包含全部变体，Release 工作流检查完整性及 ELF 架构。

```powershell
cmake --build <构建目录> --target rs4a_smb_payload
ctest --test-dir <构建目录> -R 'android_payloads|devicecaps' --output-on-failure
```

`android_payloads` 检查十二个文件的 ELF 标记、位宽、字节序及机器类型。它不运行 Android 程序。2026-12-15 四架构交叉编译及 ELF 检查通过；新增 ARMv7、x86 和 x86_64 的实际设备运行仍待验证。

真机验收分别测试手机文件系统挂载、localhost SMB 转发，以及具备 Root/FUSE 条件时的模拟磁盘；覆盖读写、只读、关闭和重新连接。`test-share.ps1`、`test-links.ps1` 按所选设备主 ABI 构建测试服务，默认使用隔离的合成文件。

## 本地兼容修改及来源

- SMB 使用仓库内的 go-smb-server 派生源码；Linux 不覆盖重命名改用 `x/sys/unix.Renameat2`，处理不同架构的系统调用编号。
- go-fuse 固定为 v2.12.1。该版本的 splice 实现假定 `syscall.Splice` 的结果始终是 int64，在 ARM32/x86 上不能编译。`cmake/PrepareGoFuse.cmake` 在构建目录暂存模块，通过一个推断原始返回类型并转换为 int64 的包装函数修正；不修改共享 Go 模块缓存。
- go-fuse、Go、x/sys、x/crypto 和 go-smb-server 的许可证随现有载荷部署，来源及致谢见项目主 README。
