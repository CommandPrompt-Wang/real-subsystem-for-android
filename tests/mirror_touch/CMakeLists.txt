# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(mirror_touch_test LANGUAGES CXX)

if(NOT WIN32)
    return()
endif()
find_package(Qt6 QUIET COMPONENTS Test Sql)
if(NOT TARGET Qt6::Test)
    return()
endif()
add_executable(mirror_touch_test main.cpp ../../ui/mirrorwindow.cpp
    ../../mirror/keymapmapper.cpp ../../mirror/keymapmapper.h
    ../../ui/keymapeditor.cpp ../../ui/keymapeditor.h
    ../../ui/keymapprofile.cpp ../../ui/keymapprofile.h
    ../../ui/keymapoverlay.cpp ../../ui/keymapoverlay.h
    ../../scrcpy/yuvconvert.cpp ../../scrcpy/yuvconvert.h
    ../../ui/widgets/toast.cpp ../../ui/widgets/toast.h
    ../../app/logbus.cpp ../../app/logbus.h)
target_include_directories(mirror_touch_test PRIVATE ../.. ../../ui)
target_link_libraries(mirror_touch_test PRIVATE Qt6::Test Qt6::OpenGLWidgets Qt6::Sql
    ElaWidgetTools dwmapi shell32 shlwapi ole32 propsys uuid)
set_target_properties(mirror_touch_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
add_test(NAME mirror_touch COMMAND mirror_touch_test -platform offscreen)
