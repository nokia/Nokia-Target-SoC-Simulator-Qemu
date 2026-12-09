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

    Set Suite Variable    ${BAR0_WRITE_ENDPOINT_LOG}         ${LOG_DIR}/bar0_endpoint_w.log
    Set Suite Variable    ${BAR0_READ_ENDPOINT_LOG}          ${LOG_DIR}/bar0_endpoint_r.log
    Set Suite Variable    ${BAR1_WRITE_ENDPOINT_LOG}         ${LOG_DIR}/bar1_endpoint_w.log
    Set Suite Variable    ${BAR1_READ_ENDPOINT_LOG}          ${LOG_DIR}/bar1_endpoint_r.log

    Log To Console  ${CURDIR}
    Run Process    mkdir -p ${HOST_SCRIPT_INSTALL_DIR}  shell=True
    Empty Directory    path=${HOST_SCRIPT_INSTALL_DIR}

    Log To Console  Waiting for QEMU to boot...
    Open Connection  ${HOST}  port=${QEMU_SSH_PORT}
    Login   ${USER}  root
    ${stderr}=  Execute Command  cp /dropbox/devmem128 /usr/bin/devmem128
    Log To Console  ${stderr}

    ${bar0}=  Execute Command  head -n1 /sys/bus/pci/devices/$(lspci -d 0x13b8:0x0755:0xff -D | cut -d' ' -f1)/resource | cut -d' ' -f1
    ${bar1}=  Execute Command  head -n2 /sys/bus/pci/devices/$(lspci -d 0x13b8:0x0755:0xff -D | cut -d' ' -f1)/resource | cut -d' ' -f1 | tail -n1
    Close Connection
    Log To Console    QEMU is ready
    Log To Console    BAR0: ${bar0}
    Log To Console    BAR1: ${bar1}

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar0}  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar0}  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar0}  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar0}  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w64.sh  shell=True

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar0}  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar0}  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar0}  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar0}  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r64.sh  shell=True

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar1}  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar1}  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar1}  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  w  ${bar1}  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-w64.sh  shell=True

    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar1}  0x100  8   aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r8.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar1}  0x100  16  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r16.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar1}  0x100  32  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r32.sh  shell=True
    Run Process  python3  ${COMMAND_GEN_SCRIPT}  r  ${bar1}  0x100  64  aligned  ${HOST_SCRIPT_INSTALL_DIR}/tss-pci-dev-r64.sh  shell=True

    Log To Console  Scripts generated

    Run Process    command=${TEST_EP_DIR}/test-ep w epbases="4:0x10000000:0x1000:${bar0}" pci-bar0-w-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${BAR0_WRITE_ENDPOINT_LOG} 2>&1 &  shell=True
    Run Process    command=${TEST_EP_DIR}/test-ep r epbases="4:0x10000000:0x1000:${bar0}" pci-bar0-r-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${BAR0_READ_ENDPOINT_LOG} 2>&1 &  shell=True
    Run Process    command=${TEST_EP_DIR}/test-ep w epbases="8:0x8000000000:0x1000:${bar1}" pci-bar1-w-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${BAR1_WRITE_ENDPOINT_LOG} 2>&1 &  shell=True
    Run Process    command=${TEST_EP_DIR}/test-ep r epbases="8:0x8000000000:0x1000:${bar1}" pci-bar1-r-test-ep ${ENDPOINT_OUTPUT_FILE} ${ENDPOINT_READ_VALUE_FILE} > ${BAR1_READ_ENDPOINT_LOG} 2>&1 &  shell=True
    Log To Console  Test endpoints started

Setup Test
    Remove File        ${ENDPOINT_OUTPUT_FILE}
    Remove File        ${ENDPOINT_READ_VALUE_FILE}

Run Standard Write Test
    [Arguments]  ${devmem_script_name}  ${ep_log_file}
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
    Check Test Endpoint Log  ${ep_log_file}

    Close Connection

    Compare Files  ${HOST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  ${ENDPOINT_OUTPUT_FILE}

Run Standard Read Test
    [Arguments]  ${devmem_script_name}  ${ep_log_file}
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
    Check Test Endpoint Log  ${ep_log_file}

    Close Connection

    Compare Files  ${HOST_SCRIPT_INSTALL_DIR}/${devmem_script_name}  ${ENDPOINT_OUTPUT_FILE}
    ${read_val_str}=  OperatingSystem.Get File  ${ENDPOINT_READ_VALUE_FILE}
    Should Be Equal As Strings    ${read_val_str.strip()}  ${stdout.strip()}  ignore_case=True


*** Test Cases ***
PCI Device MMIO32 BAR Write 8
    Run Standard Write Test    tss-pci-dev-w8.sh  ${BAR0_WRITE_ENDPOINT_LOG}

PCI Device MMIO32 BAR Write 16
    Run Standard Write Test    tss-pci-dev-w16.sh  ${BAR0_WRITE_ENDPOINT_LOG}

PCI Device MMIO32 BAR Write 32
    Run Standard Write Test    tss-pci-dev-w32.sh  ${BAR0_WRITE_ENDPOINT_LOG}

PCI Device MMIO32 BAR Write 64
    Run Standard Write Test    tss-pci-dev-w64.sh  ${BAR0_WRITE_ENDPOINT_LOG}

PCI Device MMIO32 BAR Read 8
    Run Standard Read Test    tss-pci-dev-r8.sh  ${BAR0_READ_ENDPOINT_LOG}

PCI Device MMIO32 BAR Read 16
    Run Standard Read Test    tss-pci-dev-r16.sh  ${BAR0_READ_ENDPOINT_LOG}

PCI Device MMIO32 BAR Read 32
    Run Standard Read Test    tss-pci-dev-r32.sh  ${BAR0_READ_ENDPOINT_LOG}

PCI Device MMIO32 BAR Read 64
    Run Standard Read Test    tss-pci-dev-r64.sh  ${BAR0_READ_ENDPOINT_LOG}

PCI Device MMIO64 BAR Write 8
    Run Standard Write Test    tss-pci-dev-w8.sh  ${BAR1_WRITE_ENDPOINT_LOG}

PCI Device MMIO64 BAR Write 16
    Run Standard Write Test    tss-pci-dev-w16.sh  ${BAR1_WRITE_ENDPOINT_LOG}

PCI Device MMIO64 BAR Write 32
    Run Standard Write Test    tss-pci-dev-w32.sh  ${BAR1_WRITE_ENDPOINT_LOG}

PCI Device MMIO64 BAR Write 64
    Run Standard Write Test    tss-pci-dev-w64.sh  ${BAR1_WRITE_ENDPOINT_LOG}

PCI Device MMIO64 BAR Read 8
    Run Standard Read Test    tss-pci-dev-r8.sh  ${BAR1_READ_ENDPOINT_LOG}

PCI Device MMIO64 BAR Read 16
    Run Standard Read Test    tss-pci-dev-r16.sh  ${BAR1_READ_ENDPOINT_LOG}

PCI Device MMIO64 BAR Read 32
    Run Standard Read Test    tss-pci-dev-r32.sh  ${BAR1_READ_ENDPOINT_LOG}

PCI Device MMIO64 BAR Read 64
    Run Standard Read Test    tss-pci-dev-r64.sh  ${BAR1_READ_ENDPOINT_LOG}
