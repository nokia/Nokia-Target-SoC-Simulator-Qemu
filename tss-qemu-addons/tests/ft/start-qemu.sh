#!/bin/bash

set -e

if [ "$#" -lt 3 ]; then
    echo "Usage: $0 <qemu-bin> <kernel-image> <rootfs-image>"
    exit 1
fi

QEMU_BIN=$(realpath $1)
KERNEL_IMAGE=$(realpath $2)
ROOTFS=$(realpath $3)

# Following env variables are expected to be set by the caller
for var in QEMU_STDOUT_LOG QEMU_SERIAL_LOG QEMU_DEBUG_LOG SHARED_DIR QEMU_SSH_PORT; do
    if [ -z "${!var}" ]; then
        echo "Error: Environment variable $var is not set."
        exit 1
    fi
done

cd "$(dirname "$0")"

"$QEMU_BIN" -m 1024 -cpu max -smp cores=8 \
    -machine virt-tss,tss-irq-as=9,gic-version=3 \
    -nographic -serial file:${QEMU_SERIAL_LOG} -D $QEMU_DEBUG_LOG \
    -d tss \
    -kernel "$KERNEL_IMAGE" \
    -append 'root=/dev/vda rw rootwait console=ttyAMA0,38400n8 tss_pci_driver.tss_mod_debug=1' \
    -drive if=none,id=image,file="$ROOTFS" \
    -device virtio-blk-device,drive=image \
    -device virtio-net-device,netdev=net0 \
    -netdev user,id=net0,hostfwd=tcp::$QEMU_SSH_PORT-:22 \
    -fsdev local,id=host0,path=$SHARED_DIR,security_model=none \
    -device virtio-9p-pci,fsdev=host0,mount_tag=dropbox \
    -device tss-bridge,name=test-bridge,io-addr=0x25000000,io-size=0x100,atomic-wide=on,debug=1 \
    -device tss-pci-dev,bus=pcie.0,addr=0x4,id=test-pci-dev,bar0="MMIO32=4:0x10000000:0x100",bar1="MMIO64=8:0x8000000000:0x100",debug=1 \
    > "$QEMU_STDOUT_LOG" 2>&1 &
