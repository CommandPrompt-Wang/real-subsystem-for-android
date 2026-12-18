# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

project(scrcpy_tunnel_test LANGUAGES CXX)

if(NOT WIN32)
    return()
endif()
# Hardware test. Build explicitly and pass an ADB serial. Not registered with CTest.
get_filename_component(RS4A_ROOT "../.." ABSOLUTE)
add_executable(scrcpy_tunnel_test EXCLUDE_FROM_ALL main.cpp
    ${RS4A_ROOT}/adb/adbservice.cpp ${RS4A_ROOT}/adb/utils.cpp ${RS4A_ROOT}/adb/execexception.cpp
    ${RS4A_ROOT}/scrcpy/scrcpyconnection.cpp ${RS4A_ROOT}/scrcpy/scrcpystreamparser.cpp
    ${RS4A_ROOT}/scrcpy/audiostreamparser.cpp
    ${RS4A_ROOT}/mirror/uhidtouchscreen.cpp
    ${RS4A_ROOT}/app/sessionbus.cpp ${RS4A_ROOT}/app/bandwidth.cpp
    ${RS4A_ROOT}/app/appconfig.cpp ${RS4A_ROOT}/app/logbus.cpp)
target_include_directories(scrcpy_tunnel_test PRIVATE ${RS4A_ROOT} ${RS4A_ROOT}/adb ${RS4A_ROOT}/app ${RS4A_ROOT}/mirror)
target_link_libraries(scrcpy_tunnel_test PRIVATE Qt6::Widgets Qt6::Network ElaWidgetTools ws2_32)
target_compile_definitions(scrcpy_tunnel_test PRIVATE SCRCPY_SERVER_JAR_FALLBACK="${SCRCPY_SERVER_JAR}")
set_target_properties(scrcpy_tunnel_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
