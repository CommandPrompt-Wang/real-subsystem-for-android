# 输入接线器 Demo

独立界面原型。不会读取或修改 RSA 配置，也不转发真实输入。

在已配置的主项目构建目录执行：

```powershell
cmake --build build/desktop-debug --target input_routing_demo
./build/desktop-debug/input_routing_demo.exe
```

点击左右端口，或从任意一端拖向另一端建立连接。每个本机输入最多连接一个端机输出，多个输入可连接同一个输出。为某个输入连接新输出时，替换该输入的旧线。再次连接相同端口可断开，也可右键连线删除。Esc 取消接线。

同类型使用蓝色实线，跨类型使用黄色虚线。悬停、鼠标点击或触摸轻点连线可显示项目现有的 ElaTeachingTip，说明转换时缺少的信息。点击打开的详情在指针移开后仍保留，点击其他位置或 Esc 关闭。触摸轻点沿用 Qt 的单指鼠标事件合成。能力说明为原型的预期转换规则，尚未实现对应转换。

`--self-check -platform offscreen` 检查单输入单输出约束、多对一、连接替换、断开、拖线、悬停提示、清空和重置。`--snapshot` 配合自检可保存预览图。

`--audio` 使用同一组件展示音频的多对多接线模式，再连接同一对端口会断开，不替换该来源的其它连接。`--audio --self-check -platform offscreen` 验证扇出、连接掩码和恢复默认。Demo 不采集或播放音频；实际执行由 RSA 的 AudioRouter / AudioPlayer 负责。
