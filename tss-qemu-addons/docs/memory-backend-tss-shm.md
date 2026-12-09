# TSS Shared Memory Backend for QEMU
A custom QEMU memory backend that allows using TSS shared memory objects as RAM/ROM inside QEMU. This allows more
accurate modeling of normal memory behaviour compared to using an MMIO device (such as tss-bridge).

## Configuration
The configuration consists of three parts:
1. Define a regular TSS shared memory object for your simulation
2. Define a QEMU memory backend of type `memory-backend-tss-shm` with matching configuration
3. Configure the machine to use this memory backend as RAM


### TSS shared memory
You need a pre-existing TSS shared memory before starting QEMU, created for example at TSS startup.

```
# Example TSS RAM definition in the startup script
RAM testram 0 0x970000000000 1G
```

If you want to use read-only memory:
```
# Example TSS ROM definition in the startup script
ROM testrom 0 0x980000000000 512M testrom.bin
```

### QEMU memory backend
Then, in the QEMU launch command, you need to define a memory backend that opens the shared memory object by creating a QEMU object of type `memory-backend-tss-shm` with your desired config.

The most relevant parameters for the `memory-backend-tss-shm` object are:

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `id` | string | Yes | Unique identifier in for the shared memory. Must be the same as the name of the memory given at TSS startup.  |
| `size` | size | Yes | Size of the region (can use suffixes like M, G). Must be aligned to 4 KB (0x1000) boundaries. |
| `qemu-address` | uint64 | No | Base address where to map the shared memory in QEMU physical address space. Needs 4 KB alignment. |
| `read-only` | bool | No | Whether the memory is read-only (default: false) |
| `uio-group` | uint64 | No | Creates tss_uio_driver compatible device-tree entries. |

The object has other parameters inherited from the generic memory backend object, which are currently not tested.

**Note:** Both `size` and the address must be aligned to 4 KB page boundaries. Valid sizes include 0x1000, 0x2000, 4K, 8K, etc. Values like 0x1100 or 0x20010 are not allowed.

Below is an example of mapping the TSS shared memory `testram` presented in the previous section:
```bash
-object memory-backend-tss-shm,id=testram,size=1G
```
This will map the TSS shared memory `testram` to QEMU physical address `0x970000000000` as that is the address given in the TSS startup command for the memory.

To map the memory to a different address in QEMU, you can specify the `qemu-address` parameter:
```bash
-object memory-backend-tss-shm,id=testram,size=0x1000,qemu-address=0x860000000000
```

If your TSS shared memory is read-only, you can set the `read-only` parameter:
```bash
-object memory-backend-tss-shm,id=testram,size=1M,read-only=on
```

### Configuring the machine
Finally, you need to tell the machine to use this memory backend as RAM. This is done by setting the
`tss-shm-be` property of the machine to the `id` of the memory backend you created:

```bash
-machine virt-tss,tss-shm-be=testram
```

If you have multiple TSS shared memory backends, you can provide a semicolon-separated list of backend IDs in quotes:
```bash
-machine virt-tss,tss-shm-be="ram1;ram2"
```

**NOTE:** Currently only the `virt-tss` machine type supports this property.

#### RV32 physical address space

On RISC-V 32-bit (`qemu-system-riscv32` or `-cpu rv32`), the guest physical
address space is 34 bits (16 GiB). Map TSS shared memory within that range.
Example for a 1 MiB region below DRAM:

```bash
-object memory-backend-tss-shm,id=testram,size=1M,qemu-address=0x90000000
```

Addresses such as `0x860000000000` or `0x970000000000` are valid on AArch64
`virt-tss` but exceed the RV32 limit and are rejected at machine init.

### Device tree and Linux
With the `virt-tss` machine type, QEMU generates a device tree automatically based on the devices present, unless you provide your own.
An entry for the TSS shared memory backed RAM/ROM will also be automatically added if generating the device tree, so that Linux can detect and use it as normal memory.
However, if the memory is too small or in an unsupported region, Linux might ignore it at boot. Testing with with buildroot Linux 6.12.28 showed that at least 64 KB of RAM is needed for it to be recognized.

### Example QEMU command line
```
# TSS shared memory definition at TSS startup
RAM ram1 1 0xABCDEF000000 1M
```

1 MB of TSS SHM called `ram1` at `1:0xABCDEF000000` mapped to QEMU physical address `0x970000000000`:
```bash
qemu-system-aarch64 \
-cpu max \
-smp 8 \
-m 2G \
-machine virt-tss,tss-shm-be=ram1 \
-object memory-backend-tss-shm,id=ram1,size=1M,qemu-address=0x970000000000 \
```

## QEMU Memory Map
In the physical memory map of QEMU, the TSS shared memory regions will appear as normal RAM/ROM regions.
You can verify this by using the QEMU monitor command `info mtree`:
```
(qemu) info mtree
...
0000000018000000-00000000180fffff (prio 0, ram): testram        <- RAM region backed by TSS SHM Backend
0000000019000000-00000000190fffff (prio 0, rom): testrom        <- ROM region backed by TSS SHM Backend
0000000020000000-0000000020000fff (prio 0, i/o): tss_bridge_io. <- Dummy tss-bridge MMIO
0000000050000000-0000000057ffffff (prio 0, ram): mach-virt.ram  <- virt-tss machine main RAM
...
```
There you should see that a region corresponding to your TSS shared memories is listed as `ram` or `rom` type memory. If you add for example a `tss-bridge` device into your config, it should show up as `i/o` type.


## Device-tree entries

QEMU creates device tree entries for memory backend automatically.

### Memory - type entry

If `uio-group` parameter has not been given, QEMU creates this kind of device tree entries for each memory.

For writable memory:


```
        memory@260000000000 {
                reg = <0x2600 0x00 0x02 0x00>;
                device_type = "memory";
        };
```

For read-only memory:


```
        rom@980000000000 {
                bank-width = <0x08>;
                compatible = "mtd-rom";
                reg = <0x9800 0x00 0x00 0x1000>;
        };
```

That memory may be used through /dev/mem from Linux.

### UIO - type entry

If `uio-group` parameter has been given, for example `uio-group=1`, QEMU creates different kind of entries:

```
        tss-uio-device@240000000000 {
                reg = <0x2400 0x00 0x02 0x00>;
                memory-region = <0x8010>;
                status = "okay";
                compatible = "tss-memory-backend";
        };

        reserved-memory {
                ranges;
                #size-cells = <0x02>;
                #address-cells = <0x02>;

                reserved-cma@240000000000 {
                        no-map;
                        reg = <0x2400 0x00 0x02 0x00>;
                        phandle = <0x8010>;
                };
        };

```

The grouping allows multiple memory regions be grouped under same /dev/uioX
device.

In this example two memory-backends have different uio-groups. This will yield two /dev/uioX devices (/dev/uio0 and /dev/uio1), each with its own memory region:

```
        tss-uio-device@260000000000 {
                reg = <0x2600 0x00 0x02 0x00>;
                memory-region = <0x8011>;
                status = "okay";
                compatible = "tss-memory-backend";
        };

        tss-uio-device@240000000000 {
                reg = <0x2400 0x00 0x02 0x00>;
                memory-region = <0x8010>;
                status = "okay";
                compatible = "tss-memory-backend";
        };

        reserved-memory {
                ranges;
                #size-cells = <0x02>;
                #address-cells = <0x02>;

                reserved-cma@260000000000 {
                        no-map;
                        reg = <0x2600 0x00 0x02 0x00>;
                        phandle = <0x8011>;
                };

                reserved-cma@240000000000 {
                        no-map;
                        reg = <0x2400 0x00 0x02 0x00>;
                        phandle = <0x8010>;
                };
        };
```

If both have same uio-group, then the result is one /dev/uio device with two memory regions. And device-tree looks like this:

```
        tss-uio-device@240000000000 {
                reg = <0x2400 0x00 0x02 0x00 0x2600 0x00 0x02 0x00>;
                memory-region = <0x8010>;
                status = "okay";
                compatible = "tss-memory-backend";
        };

        reserved-memory {
                ranges;
                #size-cells = <0x02>;
                #address-cells = <0x02>;

                reserved-cma@260000000000 {
                        no-map;
                        reg = <0x2600 0x00 0x02 0x00>;
                        phandle = <0x8011>;
                };

                reserved-cma@240000000000 {
                        no-map;
                        reg = <0x2400 0x00 0x02 0x00>;
                        phandle = <0x8010>;
                };
        };

```






