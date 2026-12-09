#!/bin/bash

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

set -e

ARGS="$@"
HELP=false

# Parse build directory and help from arguments
BUILD_DIR=$SCRIPT_DIR/build
while [[ $# -gt 0 ]]; do
    case $1 in
        -b|--build-dir)
            BUILD_DIR=$(realpath "$2")
            shift 2
            ;;
        -h|--help)
            # Help will be handled in configure-tss-qemu.sh
            echo "Usage $0 [options]"
            echo "Build and install script for Nokia Target SoC Simulator QEMU. All options are passed to configure-tss-qemu.sh"
            echo ""
            HELP=true
            break
            ;;
        *)
            shift
            ;;
    esac
done

$SCRIPT_DIR/configure-tss-qemu.sh $ARGS

if [ "$HELP" = true ]; then
    exit 0
fi

make -C $BUILD_DIR -j$(nproc)
make -C $BUILD_DIR install
