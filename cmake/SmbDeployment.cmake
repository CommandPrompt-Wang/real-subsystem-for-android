option(RS4A_BUILD_SMB "Build and package the Android SMB payload" ${WIN32})
if(NOT RS4A_BUILD_SMB)
    return()
endif()
if(NOT WIN32)
    message(FATAL_ERROR "The SMB payload currently targets Windows and Android ARM64.")
endif()

find_program(RS4A_GO_EXECUTABLE NAMES go REQUIRED)
set(smb_src "${PROJECT_SOURCE_DIR}/smb")
set(smb_output "${CMAKE_CURRENT_BINARY_DIR}/rs4a-smb-payload")
set(smb_server "${smb_output}/rs4a-smb-server-arm64")
set(smb_proxy "${smb_output}/rs4a-smb-proxy.exe")
set(smb_pc_host "${smb_output}/rs4a-pc-smb.exe")
set(smb_loopback "${smb_output}/rs4a-smb-loopback-arm64")
set(smb_launcher "${smb_src}/mount-session.ps1")
set(smb_license "${smb_src}/server-dep/LICENSE")
file(GLOB_RECURSE smb_sources CONFIGURE_DEPENDS "${smb_src}/server-dep/*.go" "${smb_src}/proxy/*.go" "${smb_src}/loopback/*.go" "${smb_src}/pchost/*.go")
list(APPEND smb_sources "${smb_src}/main.go")

add_custom_command(
    OUTPUT "${smb_server}" "${smb_proxy}" "${smb_loopback}" "${smb_pc_host}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}"
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=linux GOARCH=arm64 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_server}" .
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=windows GOARCH=amd64 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_proxy}" ./proxy
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=linux GOARCH=arm64 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_loopback}" ./loopback
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=windows GOARCH=amd64 CGO_ENABLED=0
            "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${smb_pc_host}" ./pchost
    DEPENDS ${smb_sources}
            "${smb_src}/go.mod" "${smb_src}/go.sum"
            "${smb_src}/server-dep/go.mod" "${smb_src}/server-dep/go.sum"
    WORKING_DIRECTORY "${smb_src}"
    COMMENT "Building Android SMB server and Windows proxy"
    VERBATIM
)

set(disk_host "${smb_output}/rs4a-diskhost.exe")
set(disk_client "${smb_output}/rs4a-diskclient-arm64")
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
add_custom_command(
    OUTPUT "${volume_jar}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}/classes"
    COMMAND "${Java_JAVAC_EXECUTABLE}" --release 8 -d "${smb_output}/classes"
            "${smb_src}/diskvolume/Rs4aVolume.java"
            "${smb_src}/diskvolume/Rs4aVolumeState.java"
    COMMAND cmd /c call "${RS4A_D8}" --min-api 26 --output "${volume_jar}"
            "${smb_output}/classes/Rs4aVolume.class"
            "${smb_output}/classes/Rs4aVolumeState.class"
    DEPENDS "${smb_src}/diskvolume/Rs4aVolume.java" "${smb_src}/diskvolume/Rs4aVolumeState.java"
    VERBATIM
)
foreach(component IN ITEMS diskhost diskclient)
    if(component STREQUAL "diskhost")
        set(go_target windows)
        set(go_arch amd64)
        set(binary "${disk_host}")
    else()
        set(go_target linux)
        set(go_arch arm64)
        set(binary "${disk_client}")
    endif()
    file(GLOB_RECURSE component_sources CONFIGURE_DEPENDS
        "${smb_src}/${component}/*.go" "${smb_src}/${component}/go.*")
    add_custom_command(
        OUTPUT "${binary}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_output}"
        COMMAND "${CMAKE_COMMAND}" -E env "GOOS=${go_target}" "GOARCH=${go_arch}" CGO_ENABLED=0
                "${RS4A_GO_EXECUTABLE}" build -mod=readonly -trimpath -o "${binary}" .
        DEPENDS ${component_sources}
        WORKING_DIRECTORY "${smb_src}/${component}"
        VERBATIM
    )
endforeach()
set(disk_payload "${volume_jar}" "${disk_host}" "${disk_client}")
file(GLOB disk_licenses CONFIGURE_DEPENDS "${smb_src}/diskclient/licenses/*" "${smb_src}/diskhost/licenses/*")
list(APPEND disk_licenses "${smb_src}/licenses/x-crypto-LICENSE")
set(smb_destination "$<TARGET_FILE_DIR:rs4a>/smb")
add_custom_target(rs4a_smb_payload
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${smb_destination}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${smb_server}" "${smb_proxy}" "${smb_loopback}" "${smb_pc_host}" ${disk_payload} ${disk_licenses} "${smb_destination}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${smb_license}" "${smb_destination}/go-smb-server.LICENSE"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${smb_launcher}" "${smb_destination}"
    DEPENDS ${disk_payload} ${disk_licenses} "${smb_server}" "${smb_proxy}" "${smb_loopback}" "${smb_pc_host}" "${smb_license}" "${smb_launcher}"
    VERBATIM
)
add_dependencies(rs4a rs4a_smb_payload)

install(FILES ${disk_payload} ${disk_licenses} "${smb_server}" "${smb_proxy}" "${smb_loopback}" "${smb_pc_host}" "${smb_launcher}"
    DESTINATION "${CMAKE_INSTALL_BINDIR}/smb")
install(FILES "${smb_license}" DESTINATION "${CMAKE_INSTALL_BINDIR}/smb" RENAME go-smb-server.LICENSE)
