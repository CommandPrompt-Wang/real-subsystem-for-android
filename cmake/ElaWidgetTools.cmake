# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# =============================================================================
#  cmake/ElaWidgetTools.cmake
#  ElaWidgetTools 非侵入接入模块
# -----------------------------------------------------------------------------
#  设计原则
#    1. 子模块 third_party/ElaWidgetTools 永远保持 pristine：
#       不打补丁、不改动任何源文件，`git status` 恒为空。
#    2. Qt 6.11 兼容补丁只施加到“构建树里的暂存副本”上。
#       要回退只需删掉补丁文件，或把 ELA_PATCH_FILE 指向 /dev/null。
#    3. 暂存步骤幂等：子模块 SHA 与补丁哈希都没变时直接跳过。
#
#  用法（在主工程的 CMakeLists.txt 中）
#      include(cmake/ElaWidgetTools.cmake)
#      ela_widget_tools_mount()          # 暂存 + 打补丁 + 引入目标
#      ela_widget_tools_link(my_app)     # 链接并把运行时 DLL 拷到 exe 旁
#
#  ---- 关于换行，这里有个坑，务必留意 ----------------------------------------
#     ELA 仓库里的 blob 是 LF，但在 Windows 上检出后工作区是 CRLF
#     （`git ls-files --eol` 会显示 `i/lf  w/crlf`）。
#     而补丁是相对 blob 生成的（因此是纯 LF）。若把补丁直接打到 CRLF 的副本上，
#     上下文行会匹配不上，只能靠 --ignore-whitespace 放水，非常脆弱。
#     本模块的做法：先把补丁涉及的 32 个文件归一成 LF，再用最严格、
#     不带任何放水 flag 的 `git apply` 打补丁 —— 打不上就立刻报错，绝不静默失败。
#
#  ---- 关于 git apply 的路径解析 ----------------------------------------------
#     当 cwd 属于某个外层仓库时，`git apply` 会按“仓库根”而不是 cwd 解析
#     补丁里的路径，于是会出现 `Skipped patch` / `patch does not apply` 这类
#     莫名其妙的失败（暂存目录位于主仓的 build/ 下时必然触发）。
#     本模块的做法：在暂存目录里临时 `git init`，让它自己成为仓库根，
#     补丁打完后再删掉这个 .git，不在构建树里留下任何残留。
# =============================================================================

include_guard(GLOBAL)

get_filename_component(_ELA_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

set(ELA_SUBMODULE_DIR "${_ELA_REPO_ROOT}/third_party/ElaWidgetTools" CACHE PATH
    "ElaWidgetTools 子模块路径（只读，任何情况下都不会被修改）")
set(ELA_PATCH_FILE "${_ELA_REPO_ROOT}/patches/ela-qt611.patch" CACHE FILEPATH
    "施加到暂存副本上的补丁（Qt 6.11 兼容 + ElaContentDialog 崩溃修复 + 抽屉分割线修复）")
set(ELA_STAGE_DIR "${CMAKE_BINARY_DIR}/_ela/ElaWidgetTools-src" CACHE PATH
    "暂存并打补丁后的 ELA 源码（位于构建树内，可随时删除重建）")
set(ELA_LIB_BUILD_DIR "${CMAKE_BINARY_DIR}/_ela/ElaWidgetTools-lib" CACHE PATH
    "ELA 库自身的构建目录")
set(ELA_SKIP_STAGE OFF CACHE BOOL
    "跳过暂存/打补丁步骤（仅当你已经手工准备好 ELA_STAGE_DIR 时使用）")

# -----------------------------------------------------------------------------
# 内部：定位 git
# -----------------------------------------------------------------------------
function(_ela_find_git _out)
    find_program(ELA_GIT_EXECUTABLE NAMES git git.exe)
    if(NOT ELA_GIT_EXECUTABLE)
        message(FATAL_ERROR
            "[ElaWidgetTools] git is required to apply the patch to the staging copy, but it was not found on PATH.")
    endif()
    set(${_out} "${ELA_GIT_EXECUTABLE}" PARENT_SCOPE)
endfunction()

# -----------------------------------------------------------------------------
# 内部：把补丁涉及的文件统一成 LF（见文件头“关于换行”）
# -----------------------------------------------------------------------------
function(_ela_normalize_patched_files_to_lf)
    file(READ "${ELA_PATCH_FILE}" _patch_text)

    # 逐个提取 `diff --git a/<path> b/<path>` 里的路径
    string(REGEX MATCHALL "diff --git a/[^\r\n]+" _headers "${_patch_text}")
    set(_count 0)
    foreach(_header IN LISTS _headers)
        string(REGEX REPLACE "^diff --git a/" "" _rel "${_header}")
        # 去掉可能存在的 " b/..." 尾巴
        string(REGEX REPLACE " b/.*$" "" _rel "${_rel}")
        set(_abs "${ELA_STAGE_DIR}/${_rel}")
        if(EXISTS "${_abs}" AND NOT IS_DIRECTORY "${_abs}")
            file(READ "${_abs}" _content)
            if(_content MATCHES "\r\n")
                string(REPLACE "\r\n" "\n" _content "${_content}")
                file(WRITE "${_abs}" "${_content}")
            endif()
            math(EXPR _count "${_count} + 1")
        else()
            message(WARNING "[ElaWidgetTools] file referenced by the patch does not exist: ${_rel} (patch and submodule revision may not match)")
        endif()
    endforeach()

    if(_count EQUAL 0)
        message(FATAL_ERROR "[ElaWidgetTools] could not parse any file path out of the patch: ${ELA_PATCH_FILE}")
    endif()
    message(STATUS "[ElaWidgetTools] normalized ${_count} patched files to LF")
endfunction()

# -----------------------------------------------------------------------------
# 内部：暂存子模块源码并施加补丁
# -----------------------------------------------------------------------------
function(_ela_stage)
    if(ELA_SKIP_STAGE)
        message(STATUS "[ElaWidgetTools] ELA_SKIP_STAGE=ON, skipping staging")
        return()
    endif()

    if(NOT EXISTS "${ELA_SUBMODULE_DIR}/ElaWidgetTools/CMakeLists.txt")
        message(FATAL_ERROR
            "[ElaWidgetTools] submodule is not initialized: ${ELA_SUBMODULE_DIR}\n"
            "Run:  git submodule update --init --recursive third_party/ElaWidgetTools")
    endif()
    if(NOT EXISTS "${ELA_PATCH_FILE}")
        message(FATAL_ERROR "[ElaWidgetTools] patch file not found: ${ELA_PATCH_FILE}")
    endif()

    _ela_find_git(_git)

    execute_process(
        COMMAND "${_git}" -C "${ELA_SUBMODULE_DIR}" rev-parse HEAD
        OUTPUT_VARIABLE _sub_sha
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE _rv)
    if(NOT _rv EQUAL 0)
        message(FATAL_ERROR "[ElaWidgetTools] could not read submodule HEAD: ${ELA_SUBMODULE_DIR}")
    endif()

    file(SHA256 "${ELA_PATCH_FILE}" _patch_sha)

    # 补丁是构建输入，但 CMake 自己不知道这件事：它只盯着 CMakeLists 和被 include
    # 的 .cmake，不盯 patches/*.patch。结果是"改了补丁 → 只有手动 reconfigure 才会
    # 重新暂存"，在 IDE 里（Qt Creator 的 Kit 构建只跑 cmake --build）就永远用旧补丁
    # 编出来的 ELA —— 主工程 build-cli 和 Kit 构建表现不一致的根源。
    # 登记成 configure 依赖后，补丁一变，任何一次构建都会先自动 reconfigure，
    # 再看下面指纹不一致 → 重新暂存 + 重编 ELA。
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ELA_PATCH_FILE}")

    set(_stamp_file "${CMAKE_BINARY_DIR}/_ela/.stage-stamp")
    set(_want "submodule=${_sub_sha}\npatch=${_patch_sha}\n")

    if(EXISTS "${_stamp_file}" AND EXISTS "${ELA_STAGE_DIR}/ElaWidgetTools/CMakeLists.txt")
        file(READ "${_stamp_file}" _have)
        if(_have STREQUAL _want)
            message(STATUS "[ElaWidgetTools] staging copy is up to date (submodule ${_sub_sha}), skipping rebuild")
            return()
        endif()
    endif()

    message(STATUS "[ElaWidgetTools] staging submodule and applying patch -> ${ELA_STAGE_DIR}")

    # 1) 拷贝子模块工作区（纯字节拷贝，不做任何换行转换）
    file(REMOVE_RECURSE "${ELA_STAGE_DIR}")
    file(MAKE_DIRECTORY "${ELA_STAGE_DIR}")
    file(COPY "${ELA_SUBMODULE_DIR}/"
        DESTINATION "${ELA_STAGE_DIR}"
        PATTERN ".git" EXCLUDE
        PATTERN ".github" EXCLUDE
        PATTERN "build" EXCLUDE)

    # 2) 把补丁涉及的文件归一为 LF，使补丁能严格匹配
    _ela_normalize_patched_files_to_lf()

    # 3) 让暂存目录临时成为独立仓库根，避免 git apply 按外层仓库根解析路径
    execute_process(
        COMMAND "${_git}" init -q "${ELA_STAGE_DIR}"
        RESULT_VARIABLE _rv
        ERROR_VARIABLE _err)
    if(NOT _rv EQUAL 0)
        message(FATAL_ERROR "[ElaWidgetTools] git init failed in the staging directory: ${_err}")
    endif()

    # 4) 施加补丁（严格模式：不加 --ignore-whitespace，打不上就直接报错）
    execute_process(
        COMMAND "${_git}" apply --whitespace=nowarn "${ELA_PATCH_FILE}"
        WORKING_DIRECTORY "${ELA_STAGE_DIR}"
        RESULT_VARIABLE _rv
        ERROR_VARIABLE _err)

    # 无论成败都清掉临时 .git，不在构建树里留残留
    file(REMOVE_RECURSE "${ELA_STAGE_DIR}/.git")

    if(NOT _rv EQUAL 0)
        message(FATAL_ERROR
            "[ElaWidgetTools] failed to apply the patch (git apply exited with ${_rv}).\n"
            "  patch     : ${ELA_PATCH_FILE}\n"
            "  submodule : ${ELA_SUBMODULE_DIR} @ ${_sub_sha}\n"
            "  output    : ${_err}\n"
            "若上游改动了补丁涉及的文件，请重新生成补丁。")
    endif()

    # 5) 断言补丁确实生效，避免“静默无操作”被当成成功
    file(READ "${ELA_STAGE_DIR}/ElaWidgetTools/ElaWidgetToolsDef.h" _def_check)
    if(NOT _def_check MATCHES "elaIconChar")
        message(FATAL_ERROR
            "[ElaWidgetTools] patch reported success but had no effect: elaIconChar is missing from ElaWidgetToolsDef.h.\n"
            "  patch: ${ELA_PATCH_FILE}")
    endif()

    # 6) ElaContentDialog 的延迟信号必须绑定 this 作定时器上下文。
    #
    #   上游写法是 QTimer::singleShot(0, nullptr, ...)，上下文为 nullptr 时定时器不会随
    #   对话框销毁而取消；调用方（如 confirmdialog.cpp）在 exec() 返回后立刻删掉对话框后，
    #   lambda 会在已析构对象上 emit xxxButtonClicked()，崩在 QObject::qt_metacall。
    #   这条断言让“补丁漏掉该文件”在配置阶段就失败，而不是等用户点了确认框才崩。
    file(READ "${ELA_STAGE_DIR}/ElaWidgetTools/ElaContentDialog.cpp" _dialog_check)
    if(_dialog_check MATCHES "QTimer::singleShot\\(0, nullptr")
        message(FATAL_ERROR
            "[ElaWidgetTools] patch had no effect: ElaContentDialog.cpp still uses nullptr as the timer context,"
            "which crashes the dialog after it is destroyed.\n  patch: ${ELA_PATCH_FILE}")
    endif()

    # 7) 抽屉分割线必须跳过隐藏子项。
    #
    #   上游按每个子项的 height() 累加来画分割线，而子项 hide() 之后布局不再给它几何、
    #   height() 却留着旧值 —— 累加位置和真实布局错开，线就画到相邻内容里去了
    #   （现场表现：一整块内容被一条线切成两半）。
    file(READ "${ELA_STAGE_DIR}/ElaWidgetTools/Development/ElaDrawerContainer.cpp" _drawer_check)
    if(NOT _drawer_check MATCHES "isVisible\\(\\)")
        message(FATAL_ERROR
            "[ElaWidgetTools] patch had no effect: ElaDrawerContainer.cpp still draws drawer dividers"
            "for hidden children, which misplaces them into neighbouring rows.\n  patch: ${ELA_PATCH_FILE}")
    endif()

    file(WRITE "${_stamp_file}" "${_want}")
    message(STATUS "[ElaWidgetTools] staging done (submodule stays at ${_sub_sha}, unmodified)")
endfunction()

# -----------------------------------------------------------------------------
# 公开：暂存 + 引入 ELA 目标
#   调用前请先 find_package(Qt6 REQUIRED COMPONENTS Widgets)
#   之后可使用目标 ElaWidgetTools
# -----------------------------------------------------------------------------
function(ela_widget_tools_mount)
    # 幂等：根工程和子目录（如 tests/smoke）都调用本函数是正常用法，
    # 重复 add_subdirectory 会因目标重名直接报错，这里提前挡掉。
    if(TARGET ElaWidgetTools)
        message(STATUS "[ElaWidgetTools] target ElaWidgetTools already exists, skipping duplicate import")
        return()
    endif()

    _ela_stage()

    if(NOT DEFINED QT_VERSION_MAJOR OR QT_VERSION_MAJOR STREQUAL "")
        if(TARGET Qt6::Core)
            set(QT_VERSION_MAJOR 6)
        elseif(TARGET Qt5::Core)
            set(QT_VERSION_MAJOR 5)
        else()
            message(FATAL_ERROR
                "[ElaWidgetTools] call find_package(Qt6 REQUIRED COMPONENTS Widgets) "
                "before ela_widget_tools_mount()")
        endif()
    endif()

    if(NOT CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD LESS 17)
        message(WARNING
            "[ElaWidgetTools] ELA requires C++17, CMAKE_CXX_STANDARD is ${CMAKE_CXX_STANDARD}; "
            "forcing 17 for this directory")
        set(CMAKE_CXX_STANDARD 17)
        set(CMAKE_CXX_STANDARD_REQUIRED ON)
    endif()

    # ELA 链接了 Qt6::WidgetsPrivate（要复刻 Fluent 观感必须碰 private API）。
    # Qt 6.10 起 private 模块被拆成独立 CMake 包，不再随 Widgets 一起提供，
    # 必须显式 find_package，否则 add_subdirectory 时目标不存在会直接报错。
    # 下面这几行 find_package 会触发 Qt 的“私有模块可能崩溃”警告：这里就是要用，
    # 而且构建/部署都按具体 Qt 版本锁死，所以按 Qt 的建议关掉该警告。
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    if(NOT TARGET Qt${QT_VERSION_MAJOR}::WidgetsPrivate)
        find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS WidgetsPrivate)
    endif()

    # ELA 自身 CMakeLists 依赖父作用域打开这几个开关
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTOUIC ON)
    set(CMAKE_AUTORCC ON)

    # 只引入“库子目录”，刻意绕开 ELA 顶层 CMakeLists：
    #   - 顶层会 FATAL_ERROR 拒绝 Qt > 6.7
    #   - 顶层会 FORCE 改写全局 CMAKE_INSTALL_PREFIX
    #   - 顶层会额外构建约 19MB 的示例可执行文件
    add_subdirectory("${ELA_STAGE_DIR}/ElaWidgetTools" "${ELA_LIB_BUILD_DIR}" EXCLUDE_FROM_ALL)

    # 让 `cmake --install` 也带上 ELA 的运行时 DLL，否则安装/打包出来的
    # 程序会因为找不到 ElaWidgetTools.dll 而起不来。
    # （本工程的 qt_generate_deploy_app_script 只部署 Qt 自身的库。）
    if(NOT CMAKE_INSTALL_BINDIR)
        include(GNUInstallDirs)
    endif()
    install(TARGETS ElaWidgetTools
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})

    set(QT_VERSION_MAJOR "${QT_VERSION_MAJOR}" PARENT_SCOPE)
    message(STATUS "[ElaWidgetTools] imported target ElaWidgetTools (source: ${ELA_STAGE_DIR})")
endfunction()

# -----------------------------------------------------------------------------
# 公开：链接 ELA 并自动部署运行时 DLL
# -----------------------------------------------------------------------------
function(ela_widget_tools_link _target)
    if(NOT TARGET ElaWidgetTools)
        message(FATAL_ERROR "[ElaWidgetTools] call ela_widget_tools_mount() first")
    endif()

    target_link_libraries(${_target} PRIVATE ElaWidgetTools)

    if(WIN32)
        add_custom_command(TARGET ${_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:ElaWidgetTools>"
                "$<TARGET_FILE_DIR:${_target}>"
            COMMENT "[ElaWidgetTools] 部署运行时 DLL 到 $<TARGET_FILE_DIR:${_target}>")
    endif()
endfunction()

# -----------------------------------------------------------------------------
# 公开：打印接入状态，排查问题时很方便
# -----------------------------------------------------------------------------
function(ela_widget_tools_info)
    message(STATUS "[ElaWidgetTools] repo root     : ${_ELA_REPO_ROOT}")
    message(STATUS "[ElaWidgetTools] submodule     : ${ELA_SUBMODULE_DIR}")
    message(STATUS "[ElaWidgetTools] patch         : ${ELA_PATCH_FILE}")
    message(STATUS "[ElaWidgetTools] staging dir   : ${ELA_STAGE_DIR}")
    message(STATUS "[ElaWidgetTools] lib build dir : ${ELA_LIB_BUILD_DIR}")

    if(EXISTS "${ELA_SUBMODULE_DIR}/.git")
        _ela_find_git(_git)
        execute_process(COMMAND "${_git}" -C "${ELA_SUBMODULE_DIR}" rev-parse --short HEAD
            OUTPUT_VARIABLE _sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        execute_process(COMMAND "${_git}" -C "${ELA_SUBMODULE_DIR}" status --short
            OUTPUT_VARIABLE _st OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        message(STATUS "[ElaWidgetTools] submodule HEAD: ${_sha}")
        if(_st STREQUAL "")
            message(STATUS "[ElaWidgetTools] submodule state: clean (as expected for non-invasive integration)")
        else()
            message(WARNING "[ElaWidgetTools] submodule has uncommitted changes, non-invasive contract broken:\n${_st}")
        endif()
    endif()
endfunction()
