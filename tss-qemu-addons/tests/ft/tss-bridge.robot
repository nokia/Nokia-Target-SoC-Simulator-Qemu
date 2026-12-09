*** Settings ***
Resource  tss-common.robot
Suite Setup  Setup Suite
Test Setup  Setup Test

*** Variables ***
${HOST}                       127.0.0.1
${USER}                       root


*** Keywords ***
Setup Suite
    Setup Common Variables

    Set Suite Variable    ${WRITE_ENDPOINT_LOG}         ${LOG_DIR}/bridge_endpoint_w.log
    Set Suite Variable    ${READ_ENDPOINT_LOG}          ${LOG_DIR}/bridge_endpoint_r.log

    Log To Console  ${CURDIR}
    Run Process    mkdir -p ${HOST_SCRIPT_INSTALL_DIR}  shell=True
    Empty Directory    path=${HOST_SCRIPT_INSTALL_DIR}

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w64.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  128  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w128.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  0x25000000  0x100  0   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-w-rand.sh  shell=True

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r64.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  128  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r128.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  0x25000000  0x100  0   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-bridge-r-rand.sh  shell=True

    Log To Console  Scripts generated

    Log To Console  Waiting for QEMU to boot...
    Open Connection  ${HOST}  port=${QEMU_SSH_PORT}
    Log To Console    SSH Connecion open
    Login   ${USER}  root
    ${stderr}=  Execute Command  cp /dropbox/devmem128 /usr/bin/devmem128
    Log To Console  ${stderr}
    Close Connection
    Log To Console    QEMU is ready

    Run Process   command=${TEST_EP_DIR}/test-ep w epbases="0:0x25000000:0x1000" write-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${WRITE_ENDPOINT_LOG} 2>&1 &  shell=True
    Run Process   command=${TEST_EP_DIR}/test-ep r epbases="0:0x25000000:0x1000" read-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${READ_ENDPOINT_LOG} 2>&1 &  shell=True
    Log To Console  Test endpoints started

Setup Test
    Remove File        ${ENDPOINT_OUTPUT_FILE}
    Remove File        ${ENDPOINT_READ_VALUE_FILE}

Run Standard Write Test
    [Arguments]  ${devmem_script_name}
    Open Connection  ${HOST}  port=${QEMU_SSH_PORT}
    Login    ${USER}  root

    ${stdout}  ${stderr}  ${rc}=  Execute Command  ${GUEST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  return_rc=True  return_stdout=True  return_stderr=True
    Run Keyword If    ${rc} != 0    Log    ${stderr}    level=ERROR
    Should Be Equal As Integers  ${rc}  0
    Check Script Output    ${stdout.strip()}
    Check Script Output    ${stderr.strip()}
    Check QEMU Serial Log
    Check TSS Server Log
    Check QEMU Debug Log
    Check Test Endpoint Log  ${WRITE_ENDPOINT_LOG}

    Close Connection

    Compare Files  ${HOST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  ${ENDPOINT_OUTPUT_FILE}

Run Standard Read Test
    [Arguments]  ${devmem_script_name}
    Open Connection  ${HOST}  port=${QEMU_SSH_PORT}
    Login    ${USER}  root

    ${stdout}  ${stderr}  ${rc}=  Execute Command  ${GUEST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  return_rc=True  return_stdout=True  return_stderr=True
    Should Be Equal As Integers  ${rc}  0
    Run Keyword If    ${rc} != 0    Log    ${stderr}    level=ERROR
    Check Script Output    ${stdout.strip()}
    Check Script Output    ${stderr.strip()}
    Check QEMU Serial Log
    Check TSS Server Log
    Check QEMU Debug Log
    Check Test Endpoint Log  ${READ_ENDPOINT_LOG}

    Close Connection

    Compare Files  ${HOST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  ${ENDPOINT_OUTPUT_FILE}
    ${read_val_str}=  OperatingSystem.Get File  ${ENDPOINT_READ_VALUE_FILE}
    Should Be Equal As Strings    ${read_val_str.strip()}  ${stdout.strip()}  ignore_case=True


*** Test Cases ***
Bridge Write 8
    Run Standard Write Test    tss-bridge-w8.sh

Bridge Write 16
    Run Standard Write Test    tss-bridge-w16.sh

Bridge Write 32
    Run Standard Write Test    tss-bridge-w32.sh

Bridge Write 64
    Run Standard Write Test    tss-bridge-w64.sh

Bridge Write 128
    Run Standard Write Test    tss-bridge-w128.sh

Bridge Write Randomized
    Run Standard Write Test    tss-bridge-w-rand.sh

Bridge Read 8
    Run Standard Read Test    tss-bridge-r8.sh

Bridge Read 16
    Run Standard Read Test    tss-bridge-r16.sh

Bridge Read 32
    Run Standard Read Test    tss-bridge-r32.sh

Bridge Read 64
    Run Standard Read Test    tss-bridge-r64.sh

Bridge Read 128
    Run Standard Read Test    tss-bridge-r128.sh

Bridge Read Randomized
    Run Standard Read Test    tss-bridge-r-rand.sh