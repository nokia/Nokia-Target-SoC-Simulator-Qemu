#!/bin/bash

# QEMU build configuration script for TSS integration:
# 1. Enables TSS support via --enable-tss option
#    - Uses Meson's dependency() to find tssapi via CMake
#    - Sets tss_min_version constraint
#    - Optional tss_max_version for exclusive upper bound
#    - Sets have_tss variable when dependency is found
#    - Automatically links tssapi library as project dependency
# 2. Build targets:
#    - aarch64-softmmu (default, standard QEMU ARM64 system emulation),
#    - riscv32-softmmu
#    - riscv64-softmmu
# 3. Adds tss-qemu-addons/include directory for TSS-specific headers
# 4. Configures TSS library location via CMAKE_PREFIX_PATH
# 5. Disables various QEMU features (SDL, VNC, USB, RDMA, etc.)
# 6. Enables plugins, virtfs, and slirp networking
# 7. Adds installed libslirp to rpath for runtime library resolution

set -e # Exit on errors

QEMU_SOURCE_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
SCRIPT_NAME=$(basename "$0")

# Default build options
BUILD_TYPE="Release"
BUILD_DIR="$QEMU_SOURCE_DIR/build"
INSTALL_PREFIX=""
EXTRA_CONFIG_OPTIONS=""

# Variables
TSS_CORE_INSTALL_DIR=""
TSS_CORE_MIN_VERSION="1.0.0"
TARGET_LIST="aarch64-softmmu"
TSS_TARGET_LIST="aarch64-softmmu riscv32-softmmu riscv64-softmmu"

to_absolute_path() {
    local input_path="$1"

    # Check if the input path is empty
    if [ -z "$input_path" ]; then
        echo "Error: No path provided."
        return 1
    fi

    # Use realpath if available
    if command -v realpath >/dev/null 2>&1; then
        realpath "$input_path"
    else
        # Fallback: resolve manually
        echo "$(cd "$(dirname "$input_path")" && pwd)/$(basename "$input_path")"
    fi
}

validate_target_list() {
    local target
    local IFS=','
    for target in $TARGET_LIST; do
        [ -z "$target" ] && continue
        case " $TSS_TARGET_LIST " in
            *" $target "*) ;;
            *)
                echo "Error: unsupported target '$target'."
                echo "Supported TSS targets: $TSS_TARGET_LIST"
                exit 1
                ;;
        esac
    done
}

# Function to display help
show_help() {
    echo "Usage: $SCRIPT_NAME [options]"
    echo
    echo "Options:"
    echo "  -h, --help                         Show this help message and exit."
    echo "  -t, --build-type TYPE              Specify the build type (e.g., Debug, Release). Default is '${BUILD_TYPE}'."
    echo "  -b, --build-dir DIR                Specify the build directory. Default is '$BUILD_DIR'."
    echo "  -p, --install-prefix DIR           Specify the install prefix directory."
    echo "                                        Default is system's default install prefix (typically /usr/local)."
    echo "  -T, --tss-core-install DIR         Build against TSS installed in DIR. Build directory of tss-core also works"
    echo "  -l, --target-list LIST             QEMU --target-list value (comma-separated). Default is '${TARGET_LIST}'."
    echo "                                     TSS-targets: $TSS_TARGET_LIST"
    echo "  -x, --extra-config-options OPTIONS Extra qemu build options."
}

configure_qemu() {
    local config_status_file="tss-qemu-config.status"

    # Check for previous configuration
    if [ -f "$config_status_file" ]; then
        # Check if the configuration options have changed
        PREV_CONFIG_OPTIONS=$(cat "$config_status_file")
        if [ "$PREV_CONFIG_OPTIONS" == "$CONFIG_OPTIONS" ]; then
            echo "Configuration unchanged. Skipping reconfiguration."
            return 0
        fi
        echo "Configuration changed. Reconfiguring QEMU..."
    else
        echo "No previous configuration found. Configuring QEMU..."
    fi

    $QEMU_SOURCE_DIR/configure $CONFIG_OPTIONS
    echo "$CONFIG_OPTIONS" > "$config_status_file"
}

# Parse command-line arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            show_help
            exit 0
            ;;
        -t|--build-type)
            BUILD_TYPE="$2"
            shift 2
            ;;
        -p|--install-prefix)
            INSTALL_PREFIX="$2"
            shift 2
            ;;
        -b|--build-dir)
            BUILD_DIR=$(to_absolute_path "$2")
            shift 2
            ;;
        -T|--tss-core-install)
            TSS_CORE_INSTALL_DIR=$(to_absolute_path "$2")
            shift 2
            ;;
        -l|--target-list)
            TARGET_LIST="$2"
            shift 2
            ;;
        -x|--extra-config-options)
            EXTRA_CONFIG_OPTIONS="$2"
            shift 2
            ;;
        *)
            echo "Unknown option: $1"
            show_help
            exit 1
            ;;
    esac
done

validate_target_list

if [ -n "$TSS_CORE_INSTALL_DIR" ]; then
  export CMAKE_PREFIX_PATH="$TSS_CORE_INSTALL_DIR"
elif [ -n "$INSTALL_PREFIX" ]; then
  export CMAKE_PREFIX_PATH="$INSTALL_PREFIX"
fi

cd $QEMU_SOURCE_DIR
mkdir -p $BUILD_DIR

CONFIG_OPTIONS=" \
  --enable-tss \
  --tss-min-version=$TSS_CORE_MIN_VERSION \
  --disable-sdl \
  --disable-sdl-image \
  --disable-vnc \
  --disable-vnc-sasl \
  --disable-vnc-jpeg \
  --disable-libusb \
  --disable-rdma \
  --enable-plugins \
  --enable-virtfs \
  --enable-slirp \
  --target-list=$TARGET_LIST \
  --extra-cflags=-I$QEMU_SOURCE_DIR/tss-qemu-addons/include \
  --extra-ldflags=-Wl,-rpath=\$ORIGIN/../lib/x86_64-linux-gnu,-rpath=\$ORIGIN/../lib64"

if [ -n "$INSTALL_PREFIX" ]; then
  CONFIG_OPTIONS+=" --prefix=$INSTALL_PREFIX"
fi

if [ "$BUILD_TYPE" == "Release" ]; then
  CONFIG_OPTIONS+=" \
    --extra-cflags=-Wformat \
    --extra-cflags=-Wformat-y2k \
    --extra-cflags=-Wformat-security \
    --extra-cflags=-D_FORTIFY_SOURCE=2 \
    --extra-cflags=-U_FORTIFY_SOURCE"
elif [ "$BUILD_TYPE" == "Debug" ]; then
  CONFIG_OPTIONS+=" \
    --enable-debug"
elif [ "$BUILD_TYPE" == "pg" ]; then
  CONFIG_OPTIONS+=" \
    --enable-gprof \
    --enable-debug"
fi

CONFIG_OPTIONS+=" $EXTRA_CONFIG_OPTIONS"

cd $BUILD_DIR

configure_qemu

echo "Done."
