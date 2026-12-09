#!/bin/bash

set -e

SCRIPT_DIR=$(dirname "$(realpath "$0")")

QEMU_BUILD_DIR=$1
TSS_INSTALL_DIR=$2
KERNEL_IMAGE=$3
ROOTFS_IMAGE=$4
OUTPUT_DIR=$5

if [ -z "$QEMU_BUILD_DIR" ] || [ -z $TSS_INSTALL_DIR ] || [ -z "$KERNEL_IMAGE" ] || [ -z "$ROOTFS_IMAGE" ]; then
    echo "Usage: $0 <qemu-build-dir> <tss-install-dir> <kernel-image> <rootfs-image> [output-dir]"
    echo "Test output directory is optional, default is $PWD/output"
    exit 1
fi

# Convert to absolute paths
QEMU_BUILD_DIR=$(realpath "$QEMU_BUILD_DIR")
TSS_INSTALL_DIR=$(realpath "$TSS_INSTALL_DIR")
KERNEL_IMAGE=$(realpath "$KERNEL_IMAGE")
ROOTFS_IMAGE=$(realpath "$ROOTFS_IMAGE")

find_free_port() {
    local base_port=$1
    local increment=${2:-1}
    local port=$base_port
    
    if command -v netstat &> /dev/null; then
        local isfree=$(netstat -taln | grep $port)
        while [[ -n "$isfree" ]]; do
            port=$((port+increment))
            isfree=$(netstat -taln | grep $port)
        done
    elif command -v ss &> /dev/null; then
        local isfree=$(ss -taln | grep $port)
        while [[ -n "$isfree" ]]; do
            port=$((port+increment))
            isfree=$(ss -taln | grep $port)
        done
    else
        echo "Error: Neither netstat nor ss command found" >&2
        return 1
    fi
    
    echo "$port"
}

TSS_SERVER=$TSS_INSTALL_DIR/bin/tss-server
TSS_API_DIR="$TSS_INSTALL_DIR/lib"

QEMU_BIN="$QEMU_BUILD_DIR/qemu-system-aarch64"

if [ -z $OUTPUT_DIR ]; then
    OUTPUT_DIR="$PWD/ft-output"
    echo "Output directory not specified, using default: $OUTPUT_DIR"
fi
OUTPUT_DIR=$(realpath "$OUTPUT_DIR")

# Export these for robot framework and QEMU startup script
export SHARED_DIR_NAME="dropbox"
export SHARED_DIR="$OUTPUT_DIR/$SHARED_DIR_NAME"

export LOG_DIR="$OUTPUT_DIR/logs"
export TSS_SERVER_LOG="$LOG_DIR/tss-server.log"
export QEMU_SERIAL_LOG="$LOG_DIR/qemu_serial.log"
export QEMU_DEBUG_LOG="$LOG_DIR/qemu_debug.log"
export QEMU_STDOUT_LOG="$LOG_DIR/qemu_stdout.log"
export TEST_EP_DIR="$QEMU_BUILD_DIR/tss-qemu-addons"

export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:$TSS_API_DIR"

source $QEMU_BUILD_DIR/pyvenv/bin/activate
pip install -r $SCRIPT_DIR/requirements.txt

rm -rf "$OUTPUT_DIR" || true
mkdir -p "$OUTPUT_DIR"
mkdir -p "$LOG_DIR"
mkdir -p "$SHARED_DIR"

# Start server and QEMU
$TSS_SERVER > "$TSS_SERVER_LOG" 2>&1 &

export QEMU_SSH_PORT=$(find_free_port 10022 1)
echo "Using SSH port: $QEMU_SSH_PORT"

# Robot ssh connection fails with host key changes, remove old key if exists
ssh-keygen -f ~/.ssh/known_hosts -R '[localhost]:'"$QEMU_SSH_PORT"
# Note: Set 'PermitRootLogin yes' in guest /etc/ssh/sshd_config

$SCRIPT_DIR/start-qemu.sh "$QEMU_BIN" $KERNEL_IMAGE "$ROOTFS_IMAGE"

set +e

robot --outputdir "$OUTPUT_DIR" $SCRIPT_DIR/tss-bridge.robot
ROBOT_EXIT_CODE=$?

robot --outputdir "$OUTPUT_DIR" $SCRIPT_DIR/tss-pci-dev.robot
ROBOT_EXIT_CODE=$((ROBOT_EXIT_CODE + $?))

pkill tss-server
pkill qemu-system-aar

find /dev/shm -user $(whoami) -name "tss*" -delete
find /dev/mqueue -user $(whoami) -name "tss*" -delete

set -e

if [ $ROBOT_EXIT_CODE -ne 0 ]; then
    echo -e "Tests \033[0;31mFAILED\033[0m"
    exit 1
fi

exit 0