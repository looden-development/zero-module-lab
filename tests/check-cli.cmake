execute_process(
    COMMAND ${emulator} "${program}" ${argument}
    RESULT_VARIABLE status
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr
    TIMEOUT 10
)

if(NOT status STREQUAL expected_status
   OR NOT stdout MATCHES "${stdout_pattern}"
   OR NOT stderr MATCHES "${stderr_pattern}")
    message(FATAL_ERROR
        "Expected exit ${expected_status}, got ${status}\n"
        "stdout: ${stdout}\n"
        "stderr: ${stderr}")
endif()
