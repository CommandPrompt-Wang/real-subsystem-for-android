# RealSubsystem4Android

Android 相关子系统的主工程仓库。**ElaWidgetTools 已完成非侵入式接入**，主项目
（Qt Widgets + Qt Designer）可直接使用 ELA 控件。

---

## 这个仓库现在有什么

| 路径 | 作用 |
|---|---|
| `third_party/ElaWidgetTools/` | ELA 子模块，**pin 在上游提交 `454cac2d`**（2026-09-16） |
| `patches/ela-qt611.patch` | Qt 6.11 兼容补丁（32 文件 / +79 −60） |
| `cmake/ElaWidgetTools.cmake` | 非侵入挂载逻辑（暂存 → 打补丁 → 引入目标） |
| `tests/smoke/` | 接入冒烟测试，可离屏渲染出 PNG 验证 |
| `CMakeLists.txt` | Qt Creator 生成的主项目 + ELA 接入两块 |
| `main.cpp` / `mainwindow.*` | 主项目骨架（**注意：`main.cpp` 里已加 `eApp->init()`**） |

---

## 构建与运行

本项目用 Qt Creator 的 **`Desktop_Qt_6_11_0_llvm_mingw_64_bit`** Kit：

| 项 | 值 |
|---|---|
| Qt | `F:/Qt/6.11.0/llvm-mingw_64`（**注意不是 `mingw_64`**） |
| 编译器 | `clang++` 17.0.6（`F:/Qt/Tools/llvm-mingw1706_64`） |
| 构建目录 | `build/Desktop_Qt_6_11_0_llvm_mingw_64_bit-Debug` |

> ⚠️ `F:/Qt/6.11.0/` 下同时存在 `mingw_64`（GCC 13.1）与 `llvm-mingw_64`（clang 17），
> 这是**两套不同的 Qt 构建**。ELA 是链接 `Qt6::WidgetsPrivate` 的库，
> **不能跨 Qt 构建混用**。请始终使用你 Kit 对应的那一套。

### 命令行构建

```powershell
$env:PATH = "F:\Qt\6.11.0\llvm-mingw_64\bin;F:\Qt\Tools\llvm-mingw1706_64\bin;F:\Qt\Tools\Ninja;F:\Qt\Tools\CMake_64\bin;" + $env:PATH

cmake -S . -B build-cli -G Ninja -DCMAKE_BUILD_TYPE=Debug `
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ `
      -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/llvm-mingw_64 `
      -DCMAKE_MAKE_PROGRAM=F:/Qt/Tools/Ninja/ninja.exe
cmake --build build-cli
```

### 开发态运行需要 PATH

开发态的 exe **没有被 deploy**，所以要让它能找到 Qt 与 llvm-mingw 的运行时 DLL：

```powershell
$env:PATH = "F:\Qt\6.11.0\llvm-mingw_64\bin;F:\Qt\Tools\llvm-mingw1706_64\bin;" + $env:PATH
.\build-cli\RealSubsystem4Android.exe
```

`ElaWidgetTools.dll` 无需手动处理 —— `ela_widget_tools_link()` 会自动拷到 exe 旁。
**但 Qt 自身的 DLL 要 `cmake --install` / 用 windeployqt 之后才不依赖 PATH。**

### 冒烟测试

```powershell
# 已随主工程一起构建（-DELA_BUILD_SMOKE=OFF 可关掉）
.\build-cli\ela_smoke.exe
```

打印主题色 + 用 `ElaWindow` 搭一个真实应用壳并离屏渲染成 PNG，末尾输出 `RESULT=OK`：

```
ElaWidgetTools smoke test
  Qt            = 6.11.0
  platform      = windows
  widget style  = QWindows11Style
  theme colors:
    light  PrimaryNormal=#0067c0  WindowBase=#ececec  BasicText=#000000
    dark   PrimaryNormal=#4cc2ff  WindowBase=#202020  BasicText=#ffffff
  light grab    = 1575x1085  saved=yes
RESULT=OK
```

> 注意产物在**构建目录根部**而不是 `tests/smoke/`。原因是
> `qt_add_executable()` 内部会执行
> `set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})`
> （见 `Qt6CoreMacros.cmake`），而它在根 CMakeLists 被调用，于是这个**全局变量**
> 被钉在构建根，后面所有可执行目标（含子目录里的 `ela_smoke`）都跟着落在这里。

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

## 验证「子模块没被改动」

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

## 主项目接入（已完成）

`CMakeLists.txt` 里已经接好了两块，无需再改：

```cmake
# 在 qt_standard_project_setup() 之后
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ElaWidgetTools.cmake)
ela_widget_tools_info()
ela_widget_tools_mount()

# 在 qt_add_executable(...) 之后
ela_widget_tools_link(RealSubsystem4Android)
```

`main.cpp` 里也已加上 `eApp->init()`（**必须在创建任何 Ela 控件之前调用**）：

```cpp
#include "ElaApplication.h"

int main(int argc, char *argv[]) {
    QApplication a(argc, argv);
    eApp->init();          // 初始化主题与字体，缺了它 Ela 控件取不到正确配色/字号
    MainWindow w;
    w.show();
    return a.exec();
}
```

### 添加新的 ELA 控件

直接 include 头文件用即可，**不需要往 CMake 里加任何东西**：

```cpp
#include "ElaPushButton.h"
#include "ElaTableView.h"
#include "ElaTabWidget.h"

auto *btn = new ElaPushButton("确定", parent);
auto *table = new ElaTableView(parent);
```

⚠️ 一个注意点：`mainwindow.ui` 是纯 Qt Designer 文件，**Designer 里看不到 Ela 控件**
（ELA 没提供 Designer 自定义控件插件）。所以 Ela 控件要在 C++ 里创建后塞进布局，
或者把 `.ui` 里的占位 `QWidget` 用 `findChild<>()` 找到再填进去：

```cpp
// mainwindow.cpp
auto *host = ui->contentWidget;        // .ui 里放一个空的 QWidget 占位
auto *lay  = new QVBoxLayout(host);
lay->addWidget(new ElaPushButton("由代码创建的 ELA 按钮"));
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

4. **两套 Qt 别混用** —— `F:/Qt/6.11.0/` 下 `mingw_64`（GCC 13.1）与
   `llvm-mingw_64`（clang 17）是两套独立构建。本项目 Kit 用后者。
   由于 ELA 链接 `Qt6::WidgetsPrivate`，**两者编译产物不可互换**，
   命令行构建时务必 `-DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/llvm-mingw_64`。

5. **`cmake --install` 已包含 ELA 的 DLL** —— `ela_widget_tools_mount()` 里注册了
   `install(TARGETS ElaWidgetTools ...)`，因为 Qt 自带的
   `qt_generate_deploy_app_script` 只负责 Qt 自身的库，不会带上 ELA。
   少了这一步，安装/打包出来的程序会因为找不到 `ElaWidgetTools.dll` 而起不来。

6. **ELA 上游自带 24 条 clang 警告**（缺 `override`、Qt 6.11 弃用 API 等），
   不影响构建。它们来自 `third_party`，本仓库不去修补，以免扩大补丁范围。

---

## 升级 ELA 上游

```powershell
cd third_party/ElaWidgetTools
git fetch origin && git checkout <new-sha>

# 回主仓库，让 CMake 重新生成暂存副本并施加补丁
cd ../..
cmake -S . -B build-cli -DCMAKE_PREFIX_PATH=F:/Qt/6.11.0/llvm-mingw_64
#                                      ↑ 若补丁打不上会直接报错并给出上下文

# 补丁失效时：重新生成
#   在临时 clone 里改好 -> git diff > patches/ela-qt611.patch
```

补丁哈希与子模块 SHA 会被记录在 `build/_ela/.stage-stamp`，两者都没变时
暂存步骤会自动跳过，不会每次配置都重新拷贝。
