*** Settings ***
Library    SSHLibrary   300 seconds
Library    Process
Library    String
Library    OperatingSystem

*** Keywords ***
Setup Common Variables
    ${SHARED_DIR_NAME}=    Get Environment Variable    SHARED_DIR_NAME
    Set Suite Variable    ${SHARED_DIR_NAME}
    ${LOG_DIR}=            Get Environment Variable    LOG_DIR
    Set Suite Variable    ${LOG_DIR}
    ${QEMU_STDOUT_LOG}=    Get Environment Variable    QEMU_STDOUT_LOG
    Set Suite Variable    ${QEMU_STDOUT_LOG}
    ${QEMU_SERIAL_LOG}=    Get Environment Variable    QEMU_SERIAL_LOG
    Set Suite Variable    ${QEMU_SERIAL_LOG}
    ${QEMU_DEBUG_LOG}=     Get Environment Variable    QEMU_DEBUG_LOG
    Set Suite Variable    ${QEMU_DEBUG_LOG}
    ${QEMU_SSH_PORT}=      Get Environment Variable    QEMU_SSH_PORT
    Set Suite Variable    ${QEMU_SSH_PORT}
    ${TSS_SERVER_LOG}=     Get Environment Variable    TSS_SERVER_LOG
    Set Suite Variable    ${TSS_SERVER_LOG}
    ${TEST_EP_DIR}=        Get Environment Variable    TEST_EP_DIR
    Set Suite Variable    ${TEST_EP_DIR}
    
    Set Suite Variable    ${COMMAND_GEN_SCRIPT}         ${CURDIR}/generate_devmem_commands.py
    Set Suite Variable    ${HOST_SCRIPT_INSTALL_DIR}    ${OUTPUT DIR}/${SHARED_DIR_NAME}/test-scripts
    Set Suite Variable    ${GUEST_SCRIPT_INSTALL_DIR}   /${SHARED_DIR_NAME}/test-scripts
    Set Suite Variable    ${ENDPOINT_OUTPUT_FILE}       ${OUTPUT DIR}/devmem-output.txt
    Set Suite Variable    ${ENDPOINT_READ_VALUE_FILE}   ${OUTPUT DIR}/read-values.txt

Check Script Output
    [Arguments]  ${output}
    Should Not Contain    ${output}    No such file or directory  ignore_case=True
    Should Not Contain    ${output}    ERROR                      ignore_case=True
    Should Not Contain    ${output}    WARNING                    ignore_case=True
    Should Not Contain    ${output}    Bus error                  ignore_case=True

Check QEMU Serial Log
    ${log_content} =  OperatingSystem.Get File  ${QEMU_SERIAL_LOG}
    Should Not Contain  ${log_content}  exception  ignore_case=True

Check TSS Server Log
    ${log_content} =  OperatingSystem.Get File  ${TSS_SERVER_LOG}
    Should Not Contain  ${log_content}  stuck  ignore_case=True
    Should Not Contain  ${log_content}  timeout  ignore_case=True

Check QEMU Debug Log
    ${log_content} =  OperatingSystem.Get File  ${QEMU_DEBUG_LOG}
    Should Not Contain    ${log_content}    ERROR                      ignore_case=True
    Should Not Contain    ${log_content}    WARNING                    ignore_case=True
    Should Not Contain    ${log_content}    Bus error                  ignore_case=True

Check Test Endpoint Log
    [Arguments]  ${log_file}
    ${log_content} =  OperatingSystem.Get File  ${log_file}
    Should Not Contain    ${log_content}    ERROR                      ignore_case=True
    Should Not Contain    ${log_content}    failed                     ignore_case=True
    Should Not Contain    ${log_content}    No such file or directory  ignore_case=True

Compare Files
    [Arguments]  ${file1}  ${file2}
    ${file1_str} =  OperatingSystem.Get File  ${file1}
    ${file2_str} =  OperatingSystem.Get File  ${file2}
    Should Be Equal As Strings  ${file1_str}  ${file2_str}