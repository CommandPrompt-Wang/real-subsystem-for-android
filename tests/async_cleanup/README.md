# 异步清理回归

测试程序也作为假的 adb / 常驻服务子进程使用，不连接真机，不删除用户文件。

- 虚拟屏：清理期间保留旧资源，仅移除匹配显示器的任务，完成后释放；子进程超时也释放资源。
- SMB：常驻进程先结束，再按捕获的旧设备、旧会话名清理隧道和临时文件；不存在的 adb 也能完成收尾。
- 原页面销毁时，清理任务继续拥有旧进程，结束后回收；异步取消的进程最终释放。
- 模拟慢响应和超时期间，主事件循环持续处理心跳。

```powershell
cmake --build build/desktop-debug --target async_cleanup_test
ctest --test-dir build/desktop-debug -R async_cleanup --output-on-failure
```

真实 Android 的任务清理、快速重开、SMB 端口复用以及退出后的听音效果仍需真机验收。
