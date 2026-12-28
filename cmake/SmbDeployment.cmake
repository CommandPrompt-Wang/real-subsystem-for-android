# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

option(RS4A_BUILD_SMB "Build and package the Android SMB payload" ${WIN32})
if(NOT RS4A_BUILD_SMB)
    return()
endif()
if(NOT WIN32)
    message(FATAL_ERROR "The SMB payload currently targets Windows and Android.")
endif()

find_program(RS4A_GO_EXECUTABLE NAMES go REQUIRED)
set(smb_src "${PROJECT_SOURCE_DIR}/smb")
set(smb_output "${CMAKE_CURRENT_BINARY_DIR}/rs4a-smb-payload")
set(diskclient_modfile "${smb_output}/diskclient.go.mod")
add_custom_command(
    OUTPUT "${diskclient_modfile}" "${smb_output}/diskclient.go.sum"
    COMMAND "${CMAKE_COMMAND}" "-DGO=${RS4A_GO_EXECUTABLE}" "-DSOURCE=${smb_src}/diskclient"
            "-DOUTPUT=${smb_output}" -P "${PROJECT_SOURCE_DIR}/cmake/PrepareGoFuse.cmake"
    DEPENDS "${smb_src}/diskclient/go.mod" "${smb_src}/diskclient/go.sum"
            "${PROJECT_SOURCE_DIR}/cmake/PrepareGoFuse.cmake"
    VERBATIM)
set(smb_proxy "${smb_output}/rs4a-smb-proxy.exe")
set(smb_pc_host "${smb_output}/rs4a-pc-smb.exe")
set(smb_launcher "${smb_src}/mount-session.ps1")
set(smb_license "${smb_src}/server-dep/LICENSE")
file(GLOB_RECURSE smb_sources CONFIGURE_DEPENDS "${smb_src}/server-dep/*.go" "${smb_src}/proxy/*.go" "${smb_src}/loopback/*.go" "${smb_src}/pchost/*.go")
list(APPEND smb_sources "${smb_src}/main.go")

# Pure-Go static Linux executables, launched by adb shell (no APK/native JNI).
# Keep the existing ARM64 filenames for compatibility with deployed packages.
set(android_payloads)
foreach(abi IN ITEMS arm64 arm x86 x86_64)
    if(abi STREQUAL "x86")
        set(go_arch 386)
    elseif(abi STREQUAL "x86_64")
        set(go_arch amd64)
    else()
        set(go_arch "${abi}")
    endif()
    foreach(component IN ITEMS server loopback diskclient)
        set(component_options)
        if(component STREQUAL "server")
            set(component_dir "${smb_src}")
            set(component_package .)
            set(component_name rs4a-smb-server)
            set(component_deps ${smb_sources} "${smb_src}/go.mod" "${smb_src}/go.sum"
                "${smb_src}/server-dep/go.mod" "${smb_src}/server-dep/go.sum")
        elseif(component STREQUAL "loopback")
            set(component_dir "${smb_src}")
            set(component_package ./loopback)
            set(component_name rs4a-smb-loopback)
            set(component_deps ${smb_sources} "${smb_src}/go.mod" "${smb_src}/go.sum")
        else()
            set(component_dir "${smb_src}/diskclient")
            set(component_package .)
            set(component_name rs4a-diskclient)
            file(GLOB_RECURSE component_deps CONFIGURE_DEPENDS
                "${component_dir}/*.go" "${component_dir}/go.*")
            list(APPEND component_deps "${diskclient_modfile}")
            list(APPEND component_options "-modfile=${diskclient_modfile}")
        endif()
        set(binary "${smb_output}/${component_name}-${abi}")
        add_custom_command(
            OUTPUT "${binary}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}"
            COMMAND "${CMAKE_COMMAND}" -E env GOOS=linux "GOARCH=${go_arch}"
                    GOARM=7 GOAMD64=v1 GOARM64=v8.0 CGO_ENABLED=0
                    "${RS4A_GO_EXECUTABLE}" build -mod=readonly ${component_options} -trimpath -o "${binary}" "${component_package}"
            DEPENDS ${component_deps}
            WORKING_DIRECTORY "${component_dir}"
            COMMENT "Building Android ${component_name} (${abi})"
            VERBATIM)
        list(APPEND android_payloads "${binary}")
    endforeach()
endforeach()

add_custom_command(
    OUTPUT "${smb_proxy}" "${smb_pc_host}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}"
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=windows GOARCH=amd64 GOAMD64=v1 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_proxy}" ./proxy
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=windows GOARCH=amd64 GOAMD64=v1 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_pc_host}" ./pchost
    DEPENDS ${smb_sources} "${smb_src}/go.mod" "${smb_src}/go.sum"
            "${smb_src}/server-dep/go.mod" "${smb_src}/server-dep/go.sum"
    WORKING_DIRECTORY "${smb_src}"
    VERBATIM)

set(disk_host "${smb_output}/rs4a-diskhost.exe")
set(volume_jar "${smb_output}/rs4a-volume.jar")
find_package(Java REQUIRED COMPONENTS Development)
find_program(RS4A_ADB_FOR_SDK NAMES adb)
get_filename_component(platform_tools "${RS4A_ADB_FOR_SDK}" DIRECTORY)
get_filename_component(adb_sdk "${platform_tools}" DIRECTORY)
foreach(sdk IN ITEMS "$ENV{ANDROID_HOME}" "$ENV{ANDROID_SDK_ROOT}" "${adb_sdk}")
    if(IS_DIRECTORY "${sdk}/build-tools")
        file(GLOB build_tools LIST_DIRECTORIES true "${sdk}/build-tools/*")
        list(SORT build_tools COMPARE NATURAL ORDER DESCENDING)
        find_program(RS4A_D8 NAMES d8.bat HINTS ${build_tools})
        if(RS4A_D8)
            break()
        endif()
    endif()
endforeach()
find_program(RS4A_D8 NAMES d8.bat REQUIRED)
get_filename_component(rs4a_build_tools_dir "${RS4A_D8}" DIRECTORY)
get_filename_component(rs4a_android_sdk "${rs4a_build_tools_dir}/../.." ABSOLUTE)
file(GLOB rs4a_android_platforms "${rs4a_android_sdk}/platforms/*/android.jar")
list(SORT rs4a_android_platforms COMPARE NATURAL ORDER DESCENDING)
list(GET rs4a_android_platforms 0 RS4A_NOTIFICATION_ANDROID_JAR)

add_custom_command(
    OUTPUT "${volume_jar}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}/classes"
    COMMAND "${Java_JAVAC_EXECUTABLE}" --release 8 -classpath "${RS4A_NOTIFICATION_ANDROID_JAR}" -d "${smb_output}/classes"
            "${smb_src}/diskvolume/Rs4aVolume.java"
            "${smb_src}/diskvolume/Rs4aVolumeState.java"
            "${PROJECT_SOURCE_DIR}/notifications/Rs4aNotifications.java"
    COMMAND cmd /c call "${RS4A_D8}" --min-api 26 --output "${volume_jar}"
            "${smb_output}/classes/Rs4aVolume.class"
            "${smb_output}/classes/Rs4aVolumeState.class"
            "${smb_output}/classes/Rs4aNotifications.class"
    DEPENDS "${PROJECT_SOURCE_DIR}/notifications/Rs4aNotifications.java" "${smb_src}/diskvolume/Rs4aVolume.java" "${smb_src}/diskvolume/Rs4aVolumeState.java"
    VERBATIM
)
file(GLOB_RECURSE disk_host_sources CONFIGURE_DEPENDS
    "${smb_src}/diskhost/*.go" "${smb_src}/diskhost/go.*")
add_custom_command(
    OUTPUT "${disk_host}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}"
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=windows GOARCH=amd64 GOAMD64=v1 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${disk_host}" .
    DEPENDS ${disk_host_sources}
    WORKING_DIRECTORY "${smb_src}/diskhost"
    VERBATIM)
set(disk_payload "${volume_jar}" "${disk_host}")
file(GLOB disk_licenses CONFIGURE_DEPENDS "${smb_src}/diskclient/licenses/*" "${smb_src}/diskhost/licenses/*")
list(APPEND disk_licenses "${smb_src}/licenses/x-crypto-LICENSE")
set(smb_destination "$<TARGET_FILE_DIR:rs4a>/smb")
add_custom_target(rs4a_smb_payload
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_destination}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${android_payloads} "${smb_proxy}" "${smb_pc_host}" ${disk_payload} ${disk_licenses} "${smb_destination}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${smb_license}" "${smb_destination}/go-smb-server.LICENSE"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${smb_launcher}" "${smb_destination}"
    DEPENDS ${disk_payload} ${disk_licenses} ${android_payloads} "${smb_proxy}" "${smb_pc_host}" "${smb_license}" "${smb_launcher}"
    VERBATIM
)
add_dependencies(rs4a rs4a_smb_payload)
add_test(NAME android_payloads
    COMMAND "${CMAKE_COMMAND}" "-DPAYLOAD_DIR=${smb_destination}"
            -P "${PROJECT_SOURCE_DIR}/tests/android_payloads/check.cmake")

install(FILES ${disk_payload} ${disk_licenses} ${android_payloads} "${smb_proxy}" "${smb_pc_host}" "${smb_launcher}"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/smb")
install(FILES "${smb_license}" DESTINATION "${CMAKE_INSTALL_BINDIR}/smb" RENAME go-smb-server.LICENSE)

add_test(NAME stub_volume_api
    COMMAND "${CMAKE_COMMAND}" "-DJAVAC=${Java_JAVAC_EXECUTABLE}" "-DJAVA=${Java_JAVA_EXECUTABLE}"
            "-DSOURCE=${smb_src}/diskvolume" "-DTEST_OUTPUT=${PROJECT_BINARY_DIR}/volume-api-test"
            -P "${PROJECT_SOURCE_DIR}/tests/android_payloads/volume-api.cmake")
