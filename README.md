# RealSubsystem4Android

Android 相关子系统的主工程仓库。当前已完成 **ElaWidgetTools 的非侵入式部署**，等待主项目接入。

---

## 这个仓库现在有什么

| 路径 | 作用 |
|---|---|
| `third_party/ElaWidgetTools/` | ELA 子模块，**pin 在上游提交 `454cac2d`**（2026-09-16） |
| `patches/ela-qt611.patch` | Qt 6.11 兼容补丁（32 文件 / +79 −60） |
| `cmake/ElaWidgetTools.cmake` | 非侵入挂载逻辑（暂存 → 打补丁 → 引入目标） |
| `tests/smoke/` | 接入冒烟测试，可离屏渲染出 PNG 验证 |
| `CMakeLists.txt` | 根构建脚本，含主项目接入点 |

---

## 为什么是「非侵入」

Qt 6.11 上原版 ELA **编译不过**，必须打补丁。但直接改子模块里的文件会带来两个问题：
子模块 `git status` 永远脏、上游更新时冲突。

所以这里的做法是：**子模块一个字节都不动，补丁只打在构建树内的暂存副本上。**

```
third_party/ElaWidgetTools/          ← 只读，git status 恒为空
        │
        │  CMake 配置阶段：拷贝（排除 .git/.github/build）
        ▼
build/_ela/ElaWidgetTools-src/       ← 打补丁在这里，纯派生物，随时可删
        │
        │  add_subdirectory()
        ▼
build/_ela/ElaWidgetTools-lib/       ← 目标 ElaWidgetTools
```

好处：

- 想回退 → 删掉 `patches/ela-qt611.patch`（或把 `ELA_PATCH_FILE` 指向空文件）即可；
- 换 Qt 版本 → 只维护补丁文件，不动子模块；
- 上游升级 → `git submodule update --remote` 后重新生成补丁，冲突范围清晰可见。

### 补丁做了什么

| # | 位置 | 改动 |
|---|---|---|
| 1 | `CMakeLists.txt` | 去掉 `QT_SDK_DIR` 的 `FORCE`，否则命令行传的 Qt 路径会被强行覆盖 |
| 2 | `CMakeLists.txt` | `QT > 6.7.0` 的 `FATAL_ERROR` 降级为 `WARNING` |
| 3 | `CMakeLists.txt` | Qt ≥ 6.10 时显式 `find_package(... WidgetsPrivate)` |
| 4 | `ElaWidgetToolsDef.h` | 新增 `elaIconChar()` 转换函数 |
| 5 | 31 个 `.cpp` | `QChar(图标枚举)` → `elaIconChar(图标枚举)`，共 62 处 |

第 4、5 项是同一个根因：**Qt 6.11 把 `QChar` 的构造函数改成了受约束模板**
（`qchar.h` 的 `if_implicit_conversion_char`），枚举类型不再能隐式转换成 `QChar`。
ELA 全库有 62 处把图标枚举直接交给 `QChar`。

没有逐处 cast，而是在 126 个文件都会包含的 `ElaWidgetToolsDef.h` 里加一个函数集中解决：

```cpp
inline QChar elaIconChar(ElaIconType::IconName name)
{
    return QChar(static_cast<char16_t>(name));
}
```

---

## 构建与验证

```powershell
# 1) 取子模块（首次 clone 后必须做）
git submodule update --init --recursive

# 2) 配置 + 构建（按需替换 Qt 路径）
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
      -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/mingw_64 `
      -DCMAKE_MAKE_PROGRAM=F:/Qt/Tools/Ninja/ninja.exe
cmake --build build

# 3) 跑冒烟测试
cd build
./tests/smoke/ela_smoke.exe
```

冒烟测试会打印主题色、用 `ElaWindow` 搭一个真实应用壳，并离屏渲染出
`smoke_light.png` / `smoke_dark.png`，末尾输出 `RESULT=OK`。

### 验证「子模块没被改动」

```powershell
git submodule status          # 前面应是空格，不是 +/-/U
git -C third_party/ElaWidgetTools status --short    # 应无输出
```

也可以直接看 CMake 配置阶段的输出，`ela_widget_tools_info()` 会自己报告：

```
[ElaWidgetTools] 子模块 HEAD: 454cac2d
[ElaWidgetTools] 子模块状态 : 干净（符合非侵入预期）
```

---

## 主项目接入

主项目建好后：

**1) 在根 `CMakeLists.txt` 末尾的「主项目接入点」处引入**

```cmake
add_subdirectory(src/app)
ela_widget_tools_link(my_app)
```

`ela_widget_tools_link()` 会一并完成链接，以及 Windows 上把
`ElaWidgetTools.dll` 拷到 exe 旁边。

**2) 代码里按需 include**

```cpp
#include "ElaApplication.h"   // eApp
#include "ElaTheme.h"         // eTheme
#include "ElaWindow.h"        // 无边框 + 侧边导航 + 路由

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    eApp->init();                     // 必须：初始化主题与字体

    ElaWindow w;
    w.addPageNode("首页", new HomePage(), ElaIconType::House);
    w.show();
    return app.exec();
}
```

---

## ⚠️ 接入前必读：ELA 是逐控件实现，不是全局换皮

ELA 的每个控件在**自己的构造函数里**注入 style（`setStyle(new ElaXxxStyle(style()))`，
全库约 30 处），它**不会**调用 `qApp->setStyle()` 或 `qApp->setStyleSheet()`。

这意味着：

| | 说明 |
|---|---|
| ✅ **可以增量迁移** | 把 Ela 控件丢进现有程序，只有那个控件变 Fluent，别处不受影响；也不和你的全局 QSS 打架 |
| ❌ **标准控件不会自动变样** | `QTableView` 不会变 Fluent，要用 `ElaTableView`；`QTabWidget` → `ElaTabWidget`；`QCheckBox` → `ElaCheckBox` |
| ⚠️ **混用会风格不统一** | 标准控件和 Ela 控件放一起，观感会有落差，需自行取舍 |

对比另一个方案 FluentUIStyle（全局 `QProxyStyle`，一行 `app.setStyle("FluentUI3")`
让所有现有控件变样，但会盖掉自定义 QSS、且配色写死不可调）——**本仓库选 ELA 的原因是
配色可用 `eTheme->setThemeColor()` 运行时改，且控件数量是 100+ 的完整集合。**

### 调色

```cpp
eTheme->setThemeColor(ElaThemeType::Light, ElaThemeType::PrimaryNormal, QColor("#005FB8"));
eTheme->setThemeColor(ElaThemeType::Light, ElaThemeType::WindowBase,   QColor("#F3F3F3"));
eTheme->setThemeMode(ElaThemeType::Dark);
```

---

## 已知约束

1. **ELA 链接了 `Qt6::WidgetsPrivate`** —— 这是复刻 Fluent 精确视觉的必然代价。
   Qt 官方警告明确：此类二进制**不能跨 Qt 版本使用**。**升级 Qt 后必须重新构建，
   且补丁可能要跟着更新。** 这是维护本仓库时最需要注意的一点。

2. **换行坑（已在 CMake 里处理）** —— ELA 仓库 blob 是 LF，Windows 检出后工作区是 CRLF，
   而补丁是相对 blob 生成的（纯 LF）。直接往 CRLF 副本上打会匹配失败。
   `cmake/ElaWidgetTools.cmake` 的做法是先把补丁涉及的 32 个文件归一成 LF，
   再用**不带任何放水 flag** 的 `git apply` 打补丁 —— 打不上就立刻报错，绝不静默失败。

3. **`git apply` 路径解析坑（已在 CMake 里处理）** —— 当 cwd 属于某个外层仓库时，
   `git apply` 会按仓库根而非 cwd 解析补丁路径，在 `build/` 下必然触发。
   做法是在暂存目录里临时 `git init`，打完补丁再删掉那个 `.git`。

---

## 升级 ELA 上游

```powershell
cd third_party/ElaWidgetTools
git fetch origin && git checkout <new-sha>

# 回主仓库，让 CMake 重新生成暂存副本并施加补丁
cd ../..
cmake -S . -B build    # 若补丁打不上会直接报错并给出上下文

# 补丁失效时：重新生成
#   在临时 clone 里改好 -> git diff > patches/ela-qt611.patch
```

补丁哈希与子模块 SHA 会被记录在 `build/_ela/.stage-stamp`，两者都没变时
暂存步骤会自动跳过，不会每次配置都重新拷贝。
