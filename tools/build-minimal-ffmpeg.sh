#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# =============================================================================
#  构建“只留解码”的最小 FFmpeg（Windows / MSYS2）
# -----------------------------------------------------------------------------
#  为什么需要这个脚本
#
#  MSYS2 的 mingw-w64-ucrt-x86_64-ffmpeg 包是个**全能包**，它把 x264 / x265 /
#  aom / SvtAv1Enc / rav1e / vpx / xvid / jxl / cairo / glib / rsvg / openjpeg /
#  webp / theora / vorbis / lame / opus / speex / gsm / amr …… 全部编成**独立的
#  共享库**并硬链接进 avcodec 的导入表。实测 avcodec-63.dll 有 **50 条** DLL 导入。
#
#  于是只要加载 avcodec，那近九十来个 DLL 就一个都不能少（都在**进程启动时**由
#  loader 解析，晚一步 AddDllDirectory 已经来不及）。代价：
#
#      依赖闭包        90 个 DLL / 113 MB
#      exe 旁总计      319 MB（其中还含 148 MB 的 ElaWidgetTools Debug 符号）
#      POST_BUILD      每次构建花 41 秒递归解析整条依赖链
#
#  而我们**只做 H.264 / H.265 解码**，上面那几十个编解码器一个都用不上。
#
#  自编一个最小 FFmpeg 之后（实测）：
#
#      avcodec-63.dll  3.38 MB   导入表 13 条（只有 avutil + KERNEL32 + UCRT 桩）
#      avutil-61.dll   0.84 MB   导入表只有 KERNEL32 / bcrypt / UCRT 桩
#      合计            4.2 MB    外部编解码器依赖 **0 个**
#
#  顺带两个好处：
#    * License 变成 **LGPL v2.1+**（MSYS2 那个是 --enable-gpl 的），再分发更省心
#    * 依赖少 → GET_RUNTIME_DEPENDENCIES 要解析的东西从 90 个降到 2 个，
#      那 41 秒的 POST_BUILD 随之塌缩到 1 秒以内
#
#  用法（在 MSYS2 的 bash 里跑，不是 cmd/PowerShell）：
#
#      ./tools/build-minimal-ffmpeg.sh
#
#  可用环境变量覆盖：
#      FFMPEG_VERSION   默认 9.0.2（必须与你要链接的头文件大版本一致，
#                       否则 libavcodec 的 ABI 对不上 —— 见下）
#      DEPS_ROOT        默认 /e/rs4a-deps
#      JOBS             默认取 nproc
#      QT_TOOLCHAIN     默认 /f/Qt/Tools/llvm-mingw1706_64
#
#  前提（都是一次性的）：
#      1. MSYS2，且装好 nasm 与 make：
#             pacman -S mingw-w64-ucrt-x86_64-nasm make diffutils
#         为什么 nasm 不可省：FFmpeg 的 H.264/HEVC 解码器里，像素预测 / 变换 /
#         环路滤波这些最热的循环都是**手写 x86 汇编**。没有 nasm，configure 会
#         静默退回 C 版本，1080p 软解直接掉到不能看。
#
#      2. 编译器。**直接用 Qt 自带的 llvm-mingw**（`<Qt>/Tools/llvm-mingw*`），
#         里面有 clang / clang++ / ar / ranlib / strip / nm / windres / dlltool，
#         是个完整工具链，不必再装 MSYS2 的 gcc（省 46 MB 下载 / 175 MB 磁盘）。
#
#         额外好处：应用本身也是这个工具链编的 → CRT 与大版本 ABI 天然一致。
#
#  版本为什么必须对齐：本脚本产出的 DLL 要和 `E:/msys64/ucrt64/include` 下那套
#  头文件配套使用（libavcodec 63 / libavutil 61）。所以 FFMPEG_VERSION 必须选
#  **同一个大版本**（9.0.x）。可以用 `ffmpeg -version` 查已装版本。
# =============================================================================

set -eu

FFMPEG_VERSION="${FFMPEG_VERSION:-9.0.2}"
DEPS_ROOT="${DEPS_ROOT:-/e/rs4a-deps}"
QT_TOOLCHAIN="${QT_TOOLCHAIN:-/f/Qt/Tools/llvm-mingw1706_64}"

SRC_DIR="${DEPS_ROOT}/ffmpeg-${FFMPEG_VERSION}"
BUILD_DIR="${DEPS_ROOT}/ffmpeg-build"
PREFIX="${DEPS_ROOT}/ffmpeg-min"

if [ -n "${JOBS:-}" ]; then
    :
elif command -v nproc >/dev/null 2>&1; then
    JOBS="$(nproc)"
else
    JOBS=4
fi

say() { printf '\n=== %s ===\n' "$1"; }
die() { printf '错误：%s\n' "$1" >&2; exit 1; }

# -----------------------------------------------------------------------------
#  1) 工具链
# -----------------------------------------------------------------------------
say "检查工具链"

[ -x "${QT_TOOLCHAIN}/bin/clang" ] || die "找不到 clang：${QT_TOOLCHAIN}/bin/clang
（用 QT_TOOLCHAIN=<路径> 指定 Qt 的 llvm-mingw 目录）"

# Qt 的 bin 必须排在最前：MSYS2 里也有一套 ar / ranlib / strip / nm，它们产出的是
# MSYS 风格的目标文件，混进来会在链接期炸出一堆莫名其妙的错误。
PATH="${QT_TOOLCHAIN}/bin:/ucrt64/bin:/usr/bin:/bin"
export PATH

for t in clang clang++ ar ranlib strip nm windres nasm make; do
    p="$(command -v "$t" 2>/dev/null || true)"
    [ -n "$p" ] || die "缺少 $t（见本脚本头部的前提）"
    printf '  %-10s %s\n' "$t" "$p"
done

# nasm 必须真的在，且能被 configure 认出来。缺了它只会有一行不起眼的警告，
# 然后你就得到一个"能跑但很慢"的解码器 —— 所以这里直接拦住。
case "$(command -v nasm)" in
    /ucrt64/*) : ;;
    *) printf '  提示：nasm 解析到 %s（不是 /ucrt64/bin），确认它可用\n' "$(command -v nasm)" ;;
esac

# -----------------------------------------------------------------------------
#  2) 源码
# -----------------------------------------------------------------------------
say "准备源码 ${FFMPEG_VERSION}"
mkdir -p "${DEPS_ROOT}"
cd "${DEPS_ROOT}"

if [ ! -d "${SRC_DIR}" ]; then
    TARBALL="ffmpeg-${FFMPEG_VERSION}.tar.xz"
    if [ ! -f "${TARBALL}" ]; then
        printf '  下载 %s …\n' "${TARBALL}"
        # 用 ffmpeg.org 的官方 release 包，别用 git —— 我们要的是与
        # 已装头文件精确对应的那一个版本。
        curl -fL --retry 3 -o "${TARBALL}" \
            "https://ffmpeg.org/releases/${TARBALL}" \
            || die "下载失败：${TARBALL}"
    fi
    printf '  解开 %s …\n' "${TARBALL}"
    tar -xf "${TARBALL}" || die "解压失败"
else
    printf '  已存在：%s\n' "${SRC_DIR}"
fi

# -----------------------------------------------------------------------------
#  3) configure
# -----------------------------------------------------------------------------
say "configure"
DEPS_CANONICAL="$(realpath -m "${DEPS_ROOT}")"
for target in "${BUILD_DIR}" "${PREFIX}"; do
    target_canonical="$(realpath -m "${target}")"
    case "${target_canonical}" in
        "${DEPS_CANONICAL}"/*) ;;
        *) die "拒绝清理依赖目录之外的路径：${target_canonical}" ;;
    esac
done
rm -rf "${BUILD_DIR}" "${PREFIX}"
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

# 逐个说明这些开关的用意（改之前请先想清楚代价）：
#
#   --disable-everything        先把所有组件关掉，后面只开需要的。
#                               这是"最小"的根本 —— 不这么写就得靠一长串
#                               --disable-xxx 去追，永远漏。
#   --enable-decoder=h264,hevc  我们只解这两种（scrcpy 就是它俩）。
#   --enable-parser=h264,hevc   码流切分/参数集跟踪，解码器工作要用。
#   --disable-programs          不编 ffmpeg/ffprobe/ffplay，我们只用库。
#   --disable-autodetect        不许它自己探测系统上的 zlib/x264… 一旦探到就会
#                               重新引入外部依赖，"最小"就白做了。
#   --disable-avformat          我们不用容器（码流是从 scrcpy 隧道直接来的裸流）。
#   --disable-swscale           缩放/YUV→RGB 由我们自己的 yuvconvert 做。
#   --disable-swresample        没有音频。
#   --disable-network           不联网。
#   --disable-debug             不带 -g。DLL 里塞几十 MB 的 DWARF 毫无意义
#                               （这正是 ElaWidgetTools.dll 膨胀到 148 MB 的原因）。
#   --enable-runtime-cpudetect  保留 SIMD 运行期分派（默认就开，写出来是强调）。
#
# 注意：**不要**写 --disable-postproc —— FFmpeg 9.0 已经把 libpostproc 整个删了，
# 传了它 configure 会直接报 "Unknown option" 退出。老教程里还有这个参数。
#
# 另外 threading 用默认的 w32threads（Windows 原生），所以产物不依赖
# libwinpthread-1.dll。
# D3D11VA 同时启用 legacy 与 HW_DEVICE_CTX 接口；9.0.2 的对象选择和
# 像素格式候选列表仍受 legacy 开关控制。
../ffmpeg-"${FFMPEG_VERSION}"/configure \
    --prefix="${PREFIX}" \
    --target-os=mingw32 \
    --arch=x86_64 \
    --cc=clang --cxx=clang++ \
    --enable-shared --disable-static \
    --disable-everything \
    --disable-programs --disable-doc --disable-autodetect --disable-network \
    --disable-avdevice --disable-avformat --disable-avfilter \
    --disable-swscale --disable-swresample \
    --enable-decoder=h264,hevc \
    --enable-d3d11va --enable-hwaccel=h264_d3d11va,h264_d3d11va2,hevc_d3d11va,hevc_d3d11va2 \
    --enable-parser=h264,hevc \
    --enable-runtime-cpudetect \
    --disable-debug \
    > configure.log 2>&1 || {
        printf '  configure 失败，末尾输出：\n'
        tail -25 configure.log | sed 's/^/    /'
        die "见 ${BUILD_DIR}/configure.log"
    }

# 把摘要里我们真正在意的那几行打出来 —— 尤其是"有没有外部库"。
printf '  '
grep -E "^  (External libraries|Enabled decoders|Enabled encoders|Enabled hwaccels|Enabled parsers):" \
    configure.log | sed 's/^  //' | sed 's/^/  /'

if grep -qE '^  External libraries: *$' configure.log; then
    printf '  ✓ 无外部库依赖\n'
else
    printf '  ! 出现了外部库依赖，产物可能没达到"最小"：\n'
    sed -n '/^  External libraries:/,/^$/p' configure.log | sed 's/^/    /'
fi

# -----------------------------------------------------------------------------
#  4) 编译与安装
# -----------------------------------------------------------------------------
say "编译（-j${JOBS}）"
make -j"${JOBS}" > build.log 2>&1 || {
    printf '  编译失败，末尾输出：\n'
    tail -25 build.log | sed 's/^/    /'
    die "见 ${BUILD_DIR}/build.log"
}

say "安装到 ${PREFIX}"
make install > install.log 2>&1 || die "make install 失败，见 ${BUILD_DIR}/install.log"
mkdir -p "${PREFIX}/lib"
for lib in avcodec avutil; do
    case "${lib}" in avcodec) major=63 ;; avutil) major=61 ;; esac
    dlltool -m i386:x86-64 -d "${BUILD_DIR}/lib${lib}/${lib}-${major}.def" \
        -l "${PREFIX}/lib/lib${lib}.dll.a" -D "${lib}-${major}.dll"
done

# -----------------------------------------------------------------------------
#  5) 自检
# -----------------------------------------------------------------------------
say "自检"

[ -f "${PREFIX}/bin/avcodec-63.dll" ] || die "没产出 avcodec-63.dll"
[ -f "${PREFIX}/bin/avutil-61.dll" ]  || die "没产出 avutil-61.dll"
[ -f "${PREFIX}/lib/libavcodec.dll.a" ] || die "没产出 libavcodec.dll.a"
[ -f "${PREFIX}/lib/libavutil.dll.a" ]  || die "没产出 libavutil.dll.a"

printf '  产物体积：\n'
ls -l "${PREFIX}/bin"/*.dll | awk '{printf "    %-22s %8.2f MB\n", $NF, $5/1048576}'
printf '  合计 %s\n' "$(du -sh "${PREFIX}/bin" | cut -f1)"

# 导入表是"最小"这件事的**唯一**判据：只要还链着 libx264 之类，
# 那个 DLL 就必须跟着一起发布，前面的省全都白省。
printf '  导入表（应只有 avutil / KERNEL32 / api-ms-win-crt-*）：\n'
if command -v llvm-objdump >/dev/null 2>&1; then
    llvm-objdump -p "${PREFIX}/bin/avcodec-63.dll" \
        | awk '/DLL Name/ {print "    " $3}' | sort -u
else
    printf '    （没找到 llvm-objdump，跳过；可手动检查 %s/bin/avcodec-63.dll）\n' "${PREFIX}"
fi

cat <<EOF

完成。

  前缀：${PREFIX}
  用它：cmake -B <build> -DFFMPEG_ROOT=${PREFIX}

  改完 FFMPEG_ROOT 之后记得清掉 exe 旁边的旧 DLL —— 上一次部署留下的
  那几十个 MSYS2 DLL 不会自动消失，而它们的存在本身就会让
  GET_RUNTIME_DEPENDENCIES 继续解析整棵旧闭包。
EOF
