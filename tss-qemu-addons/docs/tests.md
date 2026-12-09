# Tests in Nokia Target SoC Simulator QEMU

## QEMU built-in tests

All QEMU built-in tests can be run with make from the qemu build directory
```bash
cd build
make check
```

A specific group of tests can be run with
```bash
make check-$(your_test)
```
Available tests can be listed with
```bash
make check-help
```
Some QEMU included tests are built and run with the Meson build system. Meson can be used to run individual tests as well as suites.

## Unit tests
QEMU includes unit tests that can be run with the Meson build system. These tests are located in the `tests/unit` directory. To run all unit tests, you can use:
```bash
meson test --suite qemu:unit
```

To add a new unit test:
1. Create a new source file for the test in the `tests/unit` directory, for example, `tests/unit/test-tss-foo.c`.
2. Write the test code using glib (refer to existing tests for examples).
3. Register the new test in `tests/unit/meson.build` under `if have_tss`



## QTests
QTests are aimed at testing QEMU emulated devices, such as **tss_bridge**. The QTest framwork provides an API "libqtest" to simulate memory accesses and interrupts to check that the device is working correctly. When running QTests, a QEMU guest is started but it is not really running any image/kernel, but it is communicating with the QTest framework. The tss-bridge device seems to work in this evironment, but PCI devices don't. There is a framework for testing PCI devices (see `generic-pcihost.h`) I haven't got it working.

To write a new QTest:
1. Create a new source file for the test. (More than one file can be added as necessary.) For example, tests/qtest/foo-test.c.
2. Write the test code with the glib and libqtest/libqos API. See also existing tests and the library headers for reference.
3. Register the new test in tests/qtest/meson.build. Add the test executable name to an appropriate qtests_* variable. There is one variable per architecture, plus qtests_generic for tests that can be run for all architectures. The name should be the same as the name of the tests .c file (without .c)

When running QTests, it is probably a good idea to run those that are made for the target architecture we are interested in, as they take quite a bit of time
```bash
make check-qtest-aarch64
```

Meson might be the preferred way to run QTests when developing. To run the QTest suite for example:
```bash
meson test --suite qemu:qtest-aarch64
```

You can run individual tests with:
```bash
meson test qtest-aarch64/$(name_of_test) --verbose
```

Example:
```bash
meson test qtest-aarch64/tss-bridge-test --verbose
```

To start the test under gdb:
```bash
meson test --gdb qtest-aarch64/tss-bridge-test
```
Then in gdb type ```run``` (needs more configuration to be useful)

**NOTE:** tss-server needs to be running for the tss-bridge-test to work. It can be started without any arguments.


## Functional tests
For some devices, such as tss-pci-dev, the QTest framework won't cut it. Functional
tests are needed to test the device in a real OS (Linux) environment. The tests can be run with the `run-tests.sh` script in the `tss-qemu-addons/tests/ft` directory. You need to provide the path to the QEMU build directory, tss-server, libtssapi as
well as the path to the kernel image and rootfs you wish to use in the guest.

The test script works as follows:
1. Activates QEMU Python venv
2. Installs Robot Framework packages from PIP
3. Starts tss-server and forwards the log to a file under `output/logs`
4. Starts TSS endpoints for receiving read and write transactions (one for each), forwards the output to a file under `output/logs`
5. Starts QEMU:
    - Uses provided images
    - Forwards the serial, debug and stdout to files under `output/logs`
    - Forwards port 22 to host at 10022
    - Adds devices specified in `start-qemu.sh` script
    - Mounts the directory `output/dropbox` to `/dropbox` in the guest
6. Starts Robot Framework test suites one by one:
    - Generates a devmem read/write shell scripts with `generate_devmem_commands.py`
    - Copies the devmem128 binary to /usr/bin/ in the guest
    - Runs test cases, each test case does the following:
        - Runs devmem script
        - If write, endpoint generates an equal devmem script file `devmem-output.txt` from the transactions it received
        - If read, endpoint generates an equal devmem script file `devmem-output.txt` from the transactions it received AND generates random values which stored in `read-values.txt`
        - Compares the devmem files (and read values files if reading)
        - Looks for error prints in the logs

### Running functional tests
To run the functional tests, execute the script `run-tests.sh` in the `tss-qemu-addons/tests/ft` directory.
```bash
./run-tests.sh /path/to/qemu-build /path/to/tss-server /path/to/libtssapi.so /path/to/kernel-image /path/to/rootfs
```

If you are using the [Nokia Target SoC Simulator Environment](https://github.com/nokia/Nokia-Target-SoC-Simulator-Environment) template with this repo as submodule `ext/tss-qemu`, the following command should work:
```bash
cd tss-qemu-addons/tests/ft
./run-tests.sh $TSS_ROOT_DIR/build/native/ext/tss-qemu $TSS_INSTALL_DIR $TSS_OS_DIR/TSS_Image $TSS_OS_DIR/tss_rootfs.ext4
```
Note that the OS images are not included in the template repository, so you need to provide the kernel image and rootfs in `TSS_OS_DIR` (`images/os/`) yourself first (see the template README for the expected file names).

#### Troubleshooting
The "Error reading SSH protocol banner" error might be caused by host key checking:
```
SSH Connecion open
Bridge Write 8                                                        | FAIL |
Parent suite setup failed:
SSHException: Error reading SSH protocol banner[Errno 104] Connection reset by peer
------------------------------------------------------------------------------
Bridge Write 16                                                       | FAIL |
Parent suite setup failed:
SSHException: Error reading SSH protocol banner[Errno 104] Connection reset by peer
```
You can try to connect manually with ssh to see if that is the case:
```
$ ssh root@localhost -p 10022
@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@
@    WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!     @
@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@@
IT IS POSSIBLE THAT SOMEONE IS DOING SOMETHING NASTY!
Someone could be eavesdropping on you right now (man-in-the-middle attack)!
It is also possible that a host key has just been changed.
```
If it is, you can remove the old QEMU host key with the command suggested in the error message:
```
ssh-keygen -f $HOME/.ssh/known_hosts -R '[localhost]:10022'
```