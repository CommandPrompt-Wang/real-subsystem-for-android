# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 CommandPrompt-Wang

# go-fuse v2.12.1 assumes syscall.Splice returns int64 on every Linux ABI.
# It returns int on 386/arm; infer that result and widen it in a local wrapper.
# Apply the compatibility fix to a build-local copy, never the shared Go cache.
execute_process(
    COMMAND "${GO}" mod download -json github.com/hanwen/go-fuse/v2
    WORKING_DIRECTORY "${SOURCE}"
    OUTPUT_VARIABLE module_json ERROR_VARIABLE failure RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Cannot locate go-fuse: ${failure}")
endif()
string(JSON module_dir GET "${module_json}" Dir)
string(JSON module_version GET "${module_json}" Version)
if(NOT module_version STREQUAL "v2.12.1")
    message(FATAL_ERROR "Recheck the go-fuse splice fix for ${module_version}")
endif()
set(staged "${OUTPUT}/go-fuse-v2.12.1")
file(COPY "${module_dir}/" DESTINATION "${staged}"
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
    DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(pair "${staged}/splice/pair_linux.go")
file(READ "${pair}" content)
string(REGEX MATCHALL "syscall[.]Splice[(]" matches "${content}")
list(LENGTH matches count)
if(NOT count EQUAL 5)
    message(FATAL_ERROR "Unexpected go-fuse splice source; recheck the compatibility fix")
endif()
string(REPLACE "syscall.Splice(" "rs4aSplice(" content "${content}")
string(APPEND content "\n// RSA: normalize the architecture-dependent syscall result width.\nfunc rs4aSplice(rfd int, roff *int64, wfd int, woff *int64, size int, flags int) (int64, error) {\n    n, err := syscall.Splice(rfd, roff, wfd, woff, size, flags)\n    return int64(n), err\n}\n")
file(WRITE "${pair}" "${content}")
file(READ "${SOURCE}/go.mod" module)
file(WRITE "${OUTPUT}/diskclient.go.mod" "${module}\nreplace github.com/hanwen/go-fuse/v2 => \"${staged}\"\n")
configure_file("${SOURCE}/go.sum" "${OUTPUT}/diskclient.go.sum" COPYONLY)
