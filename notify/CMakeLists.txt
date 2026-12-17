# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# =============================================================================
#  rs4a-notify：Windows 通知 helper
#
#  只有 Windows 有 WinRT Toast，别的平台直接跳过这个子工程。
#  产物放到 rs4a.exe 同级的 notify/ 下，主程序按 applicationDirPath()/notify 找它。
#
#  也可脱离本工程单独构建：
#    cmake -S notify -B build/notify
# =============================================================================
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.19)
    project(rs4a_notify LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

if(NOT WIN32)
    return()
endif()

include(GNUInstallDirs)

add_executable(rs4a-notify
    src/main.cpp
    src/aumid.cpp src/aumid.h
    src/json.cpp src/json.h
    src/toast.cpp src/toast.h
    src/winrt.cpp src/winrt.h
)
set_target_properties(rs4a-notify PROPERTIES OUTPUT_NAME "rs4a-notify")
# 纯 Win32 的 exe，不碰 Qt：主工程全局开了 AUTOMOC/AUTOUIC，这里关掉省一轮 moc。
set_target_properties(rs4a-notify PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

target_compile_definitions(rs4a-notify PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

if(MSVC)
    target_compile_options(rs4a-notify PRIVATE /W4 /utf-8)
else()
    target_compile_options(rs4a-notify PRIVATE -Wall -Wextra)
endif()

# runtimeobject：RoInitialize / RoGetActivationFactory / WindowsCreateString。
# 这三个在 mingw 的 libruntimeobject.a 里就有，不用自己 GetProcAddress。
target_link_libraries(rs4a-notify PRIVATE runtimeobject ole32 advapi32)

if(MINGW)
    # helper 是随程序分发的独立 exe：静态链上 libc++/libunwind，别让它拖一串 DLL。
    target_link_options(rs4a-notify PRIVATE -static)
endif()

if(TARGET rs4a)
    add_custom_command(TARGET rs4a-notify POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:rs4a>/notify"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:rs4a-notify>" "$<TARGET_FILE_DIR:rs4a>/notify/"
        COMMENT "部署通知 helper 到 exe 旁的 notify/"
        VERBATIM
    )
    # 和 rs4a_smb_payload 一样：构建主程序时顺带把它编出来并摆好，
    # 免得上层手动构建时 exe 旁边缺 helper。
    add_dependencies(rs4a rs4a-notify)
endif()

install(TARGETS rs4a-notify RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/notify)
