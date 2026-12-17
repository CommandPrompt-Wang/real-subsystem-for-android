# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# =============================================================================
#  把 FFmpeg 的运行时依赖闭包拷到 exe 旁
# -----------------------------------------------------------------------------
#  用法（由根 CMakeLists.txt 的 POST_BUILD 调用）：
#     cmake -DEXE=<exe> -DFFMPEG_BIN=<msys2>/ucrt64/bin -DDEST=<exe 所在目录>
#           -DCACHE=<build>/.ffmpeg_dll_cache.txt
#           -P cmake/DeployFfmpegDlls.cmake
#
#  ## 为什么必须拷，而且必须**提前**摆在 exe 旁
#
#  exe 的导入表里只有 avcodec-63.dll / avutil-61.dll 两条，但 avcodec 自己又静态
#  导入了 libx264、libx265、zlib、libpng……一路下去近九十来个 DLL。这些依赖在
#  **进程启动时**就被 Windows loader 全部解析完 —— 等 main() 里再
#  AddDllDirectory 已经太晚（那时 DLL 早就被要求加载过了）。
#  所以只有两条路：进 PATH，或提前放在 exe 旁边。这里走后者：不改系统环境、
#  构建产物自包含，而且将来打包用的也是同一条路。
#
#  ## 为什么用 GET_RUNTIME_DEPENDENCIES 而不是自己读 PE 导入表
#
#  它会**递归**解析整条依赖链（avcodec → libx264 → …），并支持按路径排除系统
#  DLL，不用我们自己写 PE 解析。脚本模式（cmake -P）下可用。
#
#  ## 为什么要有指纹缓存（这是本脚本存在感最强的一段）
#
#  实测：本脚本整跑一次 **41.5 秒**，其中
#      GET_RUNTIME_DEPENDENCIES 递归解析  41.2 秒
#      拷贝（COPY_FILE ONLY_IF_DIFFERENT） 0.2 秒
#  也就是说 99.5% 的时间花在解析上。而解析出来的闭包是**FFmpeg 安装的属性**，
#  跟我们自己改哪一行代码毫无关系 —— 却因为挂在 POST_BUILD 上，每次重新链接
#  都要重算一遍。改一行代码等 41 秒，这代价完全没必要。
#
#  于是：把解析结果连同 FFmpeg 树的**指纹**（每个 DLL 的名字 / 大小 / 修改时间）
#  记到 CACHE 里。下次先算指纹，一致就直接用缓存的名字列表，只做拷贝。
#  指纹基于整个 FFMPEG_BIN，所以 pacman 升级 FFmpeg 会自动失效并重算。
#
#  另一类失效（我们改了链接的 FFmpeg 库，比如新加 swscale）由 CMakeLists 在
#  **configure 时删掉缓存**来兜住 —— 改链接就必然要改 CMakeLists，
#  而改 CMakeLists 必然触发 reconfigure。两道闸合起来覆盖了所有会变的情况。
#
#  ## 幂等
#
#  POST_BUILD 每次构建都会跑，所以只拷内容有变化的（CMake >= 3.21 用
#  ONLY_IF_DIFFERENT），否则每构建一次就白写一百多 MB。
# =============================================================================

cmake_minimum_required(VERSION 3.19)

foreach(_v EXE FFMPEG_BIN DEST)
    if(NOT DEFINED ${_v})
        message(FATAL_ERROR "DeployFfmpegDlls: missing argument ${_v}")
    endif()
endforeach()

if(NOT EXISTS "${EXE}")
    message(FATAL_ERROR "DeployFfmpegDlls: exe not found: ${EXE}")
endif()

if(NOT IS_DIRECTORY "${FFMPEG_BIN}")
    message(FATAL_ERROR "DeployFfmpegDlls: FFMPEG_BIN is not a directory: ${FFMPEG_BIN}")
endif()

# 没传 CACHE 就退化成"每次都解析"（旧行为），保证单独手工调用脚本时也能用。
if(NOT DEFINED CACHE)
    set(CACHE "")
endif()

# -----------------------------------------------------------------------------
#  1) 算 FFMPEG_BIN 的指纹
# -----------------------------------------------------------------------------
#
#  只 stat，不读内容：近九十来个 DLL 各自读一遍内容就是一百多 MB 的 I/O，
#  而"名字 / 大小 / 修改时间任一变化"已经足够说明 FFmpeg 变了。
#  改名（avcodec-63 → 64）也会被捕获，因为名字进了指纹。
file(GLOB _ff_dlls "${FFMPEG_BIN}/*.dll")
if(_ff_dlls)
    list(SORT _ff_dlls)
endif()

set(_stamp_input "")
foreach(_f IN LISTS _ff_dlls)
    get_filename_component(_n "${_f}" NAME)
    file(SIZE "${_f}" _sz)
    file(TIMESTAMP "${_f}" _ts "%Y-%m-%dT%H:%M:%S")
    string(APPEND _stamp_input "${_n}|${_sz}|${_ts}\n")
endforeach()
string(SHA256 _stamp "${_stamp_input}")

# -----------------------------------------------------------------------------
#  2) 能命中缓存就不解析
# -----------------------------------------------------------------------------
set(_names "")
set(_fromCache FALSE)

if(NOT CACHE STREQUAL "" AND EXISTS "${CACHE}")
    file(STRINGS "${CACHE}" _lines)
    list(LENGTH _lines _n_lines)
    if(_n_lines GREATER 0)
        list(GET _lines 0 _cached_stamp)
        if(_cached_stamp STREQUAL _stamp)
            # 第 0 行是指纹，其余每行一个 DLL 名字。
            list(REMOVE_AT _lines 0)
            set(_names ${_lines})
            list(LENGTH _names _n_names)
            if(_n_names GREATER 0)
                set(_fromCache TRUE)
            endif()
        endif()
    endif()
endif()

# -----------------------------------------------------------------------------
#  3) 没命中就真解析（并把结果写回缓存）
# -----------------------------------------------------------------------------
if(NOT _fromCache)
    # 关键取舍：**只拷解析结果落在 FFMPEG_BIN 树内的 DLL**。
    #
    # 为什么不用 POST_EXCLUDE_REGEXES 去排系统 DLL：踩过坑 —— Windows 上
    # %SystemRoot% 报回来的常是 `C:\WINDOWS`（全大写），大小写不敏感的正则很难写全，
    # 一旦漏掉，GET_RUNTIME_DEPENDENCIES 会顺着 kernel32 → ntdll → … 一路递归进
    # System32，把两百多个系统 DLL 也拖出来（实测 328 个 / 479MB）。
    # 反过来"只要 ffmpeg 树里有同名文件就以树里的为准"是**正向**判据：系统 DLL 天生
    # 不在这个树里，自然被排除，也不受路径大小写与写法差异影响。
    file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES "${EXE}"
        RESOLVED_DEPENDENCIES_VAR _deps
        UNRESOLVED_DEPENDENCIES_VAR _unresolved
        DIRECTORIES "${FFMPEG_BIN}"
        PRE_EXCLUDE_REGEXES
            "api-ms-.*"
            "ext-ms-.*"
    )

    # 只留**名字**，并去重：同一个名字可能从多个目录解析到（见下）。
    foreach(_dep IN LISTS _deps)
        get_filename_component(_name "${_dep}" NAME)
        list(APPEND _names "${_name}")
    endforeach()
    list(REMOVE_DUPLICATES _names)
    list(SORT _names)

    # 逐个名字回 **FFMPEG_BIN** 取源，而不是直接用解析出来的路径。
    #
    # 这一步是为了修掉一个真会咬人的陈旧问题：GET_RUNTIME_DEPENDENCIES 会**隐式**
    # 搜索 exe 所在目录（和 Windows loader 的行为一致）。于是上一次构建拷到 exe 旁的
    # 副本会被优先解析到，解析结果就落在 FFmpeg 树外 —— 若照那个路径判断"不在树内就
    # 跳过"，升级 FFmpeg 之后 exe 旁的旧副本将**永远不再更新**，直到你手工删掉它。
    # 改成"只要 FFmpeg 树里有同名文件就以树里的为准"，升级自然就同步过来了。
    #
    # 同时把"树里没有同名文件"的（系统 DLL、Qt/Ela 的 DLL）滤掉 —— 那不归本脚本管，
    # 缓存里也不该留，否则一旦再删一遍还要重解析。
    set(_keep "")
    set(_outside 0)
    foreach(_name IN LISTS _names)
        if(EXISTS "${FFMPEG_BIN}/${_name}")
            list(APPEND _keep "${_name}")
        else()
            math(EXPR _outside "${_outside} + 1")
        endif()
    endforeach()
    set(_names ${_keep})

    if(NOT CACHE STREQUAL "")
        file(WRITE "${CACHE}" "${_stamp}\n")
        foreach(_name IN LISTS _names)
            file(APPEND "${CACHE}" "${_name}\n")
        endforeach()
    endif()
endif()

# -----------------------------------------------------------------------------
#  4) 拷贝（这一步很快，命中缓存时是唯一的工作）
# -----------------------------------------------------------------------------
set(_copied 0)
foreach(_name IN LISTS _names)
    set(_src "${FFMPEG_BIN}/${_name}")
    if(NOT EXISTS "${_src}")
        # 理论上不会走到：解析阶段已经滤过一遍。留在这里是为了万一缓存被手工
        # 改坏也不要静默少拷一个 DLL —— 那会在运行期变成"缺 avxxx.dll"。
        message(WARNING "DeployFfmpegDlls: cached dependency not found in the FFmpeg tree: ${_name}")
        continue()
    endif()

    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.21)
        file(COPY_FILE "${_src}" "${DEST}/${_name}" ONLY_IF_DIFFERENT)
    else()
        file(COPY "${_src}" DESTINATION "${DEST}")
    endif()
    math(EXPR _copied "${_copied} + 1")
endforeach()

list(LENGTH _names _total)
if(_fromCache)
    message(STATUS "DeployFfmpegDlls: fingerprint matches cache, skipping dependency resolution (${_copied}/${_total} deployed)")
else()
    message(STATUS "DeployFfmpegDlls: resolved and deployed ${_copied}/${_total} FFmpeg runtime DLLs to ${DEST}")
endif()
