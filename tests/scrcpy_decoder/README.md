# 视频解码回归

默认运行软件路径，验证 H.264 / H.265 已知颜色、Annex-B 配置包合并、重开与错误处理。

```powershell
cmake --build build/desktop-debug --target scrcpy_decoder_test
./build/desktop-debug/scrcpy_decoder_test.exe
./build/desktop-debug/scrcpy_decoder_test.exe --hardware
```

`--hardware` 在生产码流测试中优先请求 D3D11VA，同时打印实际后端。测试机没有支持该码流的硬件设备时可回落软件路径，因此测试通过本身不等于硬解成功，需同时核对后端输出。解码输出统一为紧密打包的 NV12（Y 平面后紧跟交错 UV），硬件与软件路径都使用同一组颜色断言。

真机验收应确认日志出现 D3D11VA，并观察持续滚动时的解码耗时和排队时间；再开启“CPU 解码与渲染”、重新打开窗口，确认日志为 CPU 软件解码。当前帧接口统一为 8 位 NV12；10 位输出尚未实现。

`solid_green_256x256.h265` 为本地生成的纯色样本，用于避免 64×64 HEVC 超出部分硬件的最小尺寸范围：

```text
ffmpeg -f lavfi -i color=c=green:s=256x256:r=30 -frames:v 10 -c:v libx265 -x265-params bframes=0:log-level=error:pools=1:frame-threads=1 -f hevc solid_green_256x256.h265
```
