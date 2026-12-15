# 音频测试

`audio_mixer_test` 随 CTest 运行，验证 PCM 混音饱和、单次消费后的多端分发、部分帧、静音及队列上限。

`audio_output_probe` 需单独构建，会向 Windows 默认设备播放约 0.6 秒轻测试音，不改变音量。它验证同一输出合并两路来源，并处理 Qt 初始化时的输出设备更新。

加 `--jitter` 模拟 40ms 音频包以 35/45ms 间隔交替到达，持续约六秒，并打印 D_AUDIO 缓冲统计。播放器先积累 60ms 音频，按声卡可写空间消费 PCM；统计中的 missing 表示消费时来源不足的帧数。多个来源中某一路没有数据时，该路在混音中为静音，因此此数字需结合实际来源数量解读。

```powershell
cmake --build build/desktop-debug --target audio_output_probe scrcpy_tunnel_test
./build/desktop-debug/audio_output_probe.exe
./build/desktop-debug/scrcpy_tunnel_test.exe <adb.exe> <serial> --audio
```

真机测试创建临时虚拟显示器，依次验证全局采集、com.android.shell UID、全局排除该 UID、独占采集、禁用采集及状态回包。独占阶段持续查询三秒，核验物理耳机状态与采集前一致；此项覆盖采集重定向引发路由反馈切换的问题。需要匹配版本的 server JAR。仅有 PCM 数据不代表实际听音通过；存在测试信号时应同时检查峰值。

`AudioTestTone.java` 是可选的 shell 测试音源，不安装 APK。用 Android SDK 的 javac、d8 和 jar 编译为含 classes.dex 的 JAR，推送至独立的 `/data/local/tmp/rs4a-audio-tone-*.jar` 后，以 `CLASSPATH=<jar> app_process / AudioTestTone 2` 播放两秒。采用非阻塞写入和单调时钟截止时间；释放 AudioTrack 后结束进程，避免厂商音频辅助线程阻塞 VM 退出。Android shell 可能报告 `Killed`，属于该测试夹具的主动退出。结束后删除该临时 JAR。

真实耳机热插拔、Windows 默认输出切换、不同采样率设备和旧 Android 链路需要人工听音，不能由这些测试代替。

音量同步回归同时覆盖每音源的 PCM 增益：初始静音不泄漏满幅采样，运行中以 5ms 平滑过渡，左右声道使用同一系数，关闭同步恢复 100% 基准。设备状态提供实际媒体输出的分贝曲线；flourite 的已知峰值测试确认该设备 playback capture 的 PCM 尚未应用系统媒体音量。
