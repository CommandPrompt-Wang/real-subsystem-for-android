file(MAKE_DIRECTORY "${TEST_OUTPUT}")
execute_process(COMMAND "${JAVAC}" --release 8 -d "${TEST_OUTPUT}"
    "${SOURCE}/Rs4aVolume.java" "${SOURCE}/Rs4aVolumeState.java" "${SOURCE}/Rs4aVolumeApiTest.java"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Volume API test compilation failed: ${output}${error}")
endif()
execute_process(COMMAND "${JAVA}" -cp "${TEST_OUTPUT}" Rs4aVolumeApiTest
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Volume API test failed: ${output}${error}")
endif()
message(STATUS "${output}")
