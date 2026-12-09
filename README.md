# Nokia Target SoC Simulator QEMU

This repository is a fork of [QEMU](https://www.qemu.org/) (stable 9.2.x) with Nokia Target SoC Simulator (TSS) additions. It includes the TSS bridge and other components needed to run the emulator with Nokia TSS. This project is not affiliated with the upstream QEMU project.

QEMU emulator as a whole is licensed under the GNU General Public License v2.0 or later. <br>
SPDX-License-Identifier: GPL-2.0-or-later <br>
Some parts of QEMU are licensed under different licenses.
See [LICENSE](LICENSE) in the root of this repository for more details, as well as individual source files for specific licensing information.

Nokia Target SoC Simulator QEMU addons inside the `tss-qemu-addons/` directory are licensed under the GNU General Public License v2.0 only. <br>
SPDX-License-Identifier: GPL-2.0-only <br>
See [LICENSE](tss-qemu-addons/LICENSE) in the `tss-qemu-addons/` directory for more details.

## Trademark

**QEMU** is a trademark of Fabrice Bellard. Use of the QEMU name in this
repository describes the upstream software this fork is derived from. Nokia
Target SoC Simulator QEMU is an independent fork and is not endorsed by
Fabrice Bellard or the QEMU project. See [LICENSE](LICENSE) and
[docs/about/license.rst](docs/about/license.rst).

## 1. How to build Nokia Target SoC Simulator QEMU
Building this fork follows the regular QEMU build process, except that configuration is done with the `configure-tss-qemu.sh` script instead of the regular `configure` script. This script configures QEMU with the TSS additions and suitable settings for building Nokia Target SoC Simulator QEMU. If you use the default QEMU configure script, a normal QEMU build, without any TSS code, is produced.

### 1.1. Pre-requisites
- GCC 7.4 or later
- tss-core 1.0.0 or later
- meson 1.5.0 or later
- glib 2.66.0 or later

### 1.2. Configure
First, make sure tss-core is built. Then run `configure-tss-qemu.sh` script, passing the tss-core installation directory:
```bash
./configure-tss-qemu.sh -T /path/to/tss-core/install
```

This configures QEMU in the `build` directory (change it with the `-b`/`--build-dir` option). By default, `make install` installs to the system default prefix (typically `/usr/local`); use the `-p`/`--install-prefix` option to change it.
You can see the available options by running:
```bash
./configure-tss-qemu.sh --help
```

### 1.3. Build
After configuration, you can build with:
```bash
cd build  # Change to your build directory
make -j$(nproc)
```

### 1.4. Install
To install, run:
```bash
cd build  # Change to your build directory
make install
```

## 2. How to run Nokia Target SoC Simulator QEMU

### 2.1 Dynamic linking
Our QEMU build depends on libtssapi, which needs to be found at runtime. This is done by setting the `LD_LIBRARY_PATH` environment variable to include the path where libtssapi is located. If you haven't installed tss-core globally on your system, you need to set LD_LIBRARY_PATH to point to the tss-core library path:
```bash
export LD_LIBRARY_PATH=/path/to/tss-core/lib:$LD_LIBRARY_PATH
```
Sometimes QEMU may fail to find libslirp at startup. The TSS configure script sets the linker option rpath to look for slirp in the install prefix under `lib/x86_64-linux-gnu`. If this doesn't work, you can set the `LD_LIBRARY_PATH` to include the slirp library path.
*Note:* LD_LIBRARY_PATH will override the rpath setting

### 2.2. Basic startup command
To start the emulator, use the aarch64 virt-tss machine. Machine-wide options are passed as properties to the `-machine` option.
Devices can be added with `-device` option.
```bash
qemu-system-aarch64 -machine virt-tss,gic-version=3,tss-endpoints="0:0x25000000:0x1000"
                    -cpu max
                    -smp 8
                    -device tss-bridge,name="test",io-addr=0x22000000,io-size=0x1000
```
