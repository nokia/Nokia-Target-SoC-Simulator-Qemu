# TSS Bridge Device
* Creates a memory-mapped I/O (MMIO) device in QEMU
* Reading and writing on this device will generate appropriate TSS transactions

## Overview

The TSS Bridge creates a memory window in QEMU's address space that maps to a corresponding memory region in a TSS model. When QEMU performs reads or writes to this memory window, the operations are translated into TSS transactions that access the model's memory.

## Properties

```sh
-device tss-bridge,name="<name>"
                  ,io-addr=<baseAddr>
                  ,io-size=<size>
                 [,map-addr=<baseAddr>]
                 [,io-addr-space=<addrSpace>]
                 [,debug=0 | 1 | 2 ]
                 [,dtb-int="<propname>[=<value>:<value>:...;<propname>[=<value>:...]]"]
                 [,dtb-str="<propname>=<value>:<value>:...[;<propname>=<value>:...]"]
                 [,generate-dtb=0 | 1]
                 [,atomic-wide=off | on]
```


The device can be configured through the following properties:

### io-addr=`<baseAddr>`
Base address of the bridge in TSS memory space

### io-size=`<size>`
Size of the bridge memory window in bytes

### name=`<name>`
Name for the tss-bridge instance

### map-addr=`<baseAddr>` (optional)
Base address where to map in QEMU's memory space. Same as io-addr if not specified

### io-addr-space=`<addrSpace>` (optional)
Address space TSS. If not specified, defaults to 0, which is the default CPU address space in TSS.

### debug=`<level>` (optional)

| level | description |
|-------|-------------|
| 0 (default)     | no debug log messages |
| 1     | debug log messages |
| 2     | debug & trace log messages |

### generate-dtb=`<0 | 1>` (optional)
If set to `1`, if you want to create a devicetree node for the tss-bridge. Default is `0`, which means that a devicetree node won't be created at all and other dtb-properties will not be used. The node will be `/<name>@<io-addr|map-addr>`.

### dtb-int=`"<propname>[=<value>:<value>:...;<propname>=<value>:...]` (optional)
Sets an integer type properies in the devicetree node of the tss-bridge device.
A single property can have multiple values, separated by colon `:`. Properties without a value are also allowed. Properties are separated by semicolon `;`.
- `<propname>` is the name of the property
- `<value>` is the value of `<propname>`, 32-bit unsigned integer (normal endianness)


### dtb-str=`"<propname>[=<value>:<value>:...;<propname>=<value>:...]"` (optional)
Sets a string type propety to the devicetree node of the tss-bridge device.
A single property can have multiple values, separated by colon `:`. Properties are separated by semicolon `;`. Properties without a value are NOT allowed, put them in in `dtb-int` instead.
- `<propname>` is the name of the property
- `<value>` is the value of `<propname>`, a string

There is a special case if `<propname>=compatible`, where `vendor,model` pair is separated by `/` instead of `,`: `vendor/model`. This is because QEMU does not allow commas in the command line parameters. If `compatible` is not specified, the default compatibility string will be `"nokia,tss-bridge"`.

### atomic-wide=`off | on` (optional)
Generate 'atomic' 128-bit transactions on memory accesses to `tss-bridge` with LDP/STP instructions.
By default, QEMU handles this by splitting the access into two 8-byte chuncks, but with this option tss-bridge will combine them to generate one 16-byte transaction. Proper alignment for LDP and STP instructions is the element size just the combined size, so 8 bytes in this case. The combining will only happen if the alignment is correct.


## Example Usage

The device is created with `-device` in QEMU the startup command:

```
-device tss-bridge,io-addr=0x22000000,io-size=0x1000,name="test"
```

This creates a bridge that maps 4KB of memory starting at address 0x22000000.

To map the TSS memory region to a specific address in QEMU's memory space, use the `map-addr` property:

```
-device tss-bridge,io-addr=0x22000000,map-addr=0x17000000,io-size=0x1000,name="test"
```

This command maps 4KB of memory starting at `0x22000000` from TSS point of view, but in QEMU address space it will be mapped to `0x17000000`.

To generate a devicetree node for the tss-bridge device, set `generate-dtb=1` and give the `dtb-int` and `dtb-str` properties of your choice:
```
-device tss-bridge,io-addr=0x22000000,io-size=0x1000,name="test",generate-dtb=1,dtb-int="interrupts=0x00:0x32:0x02;dma-coherent",dtb-str="compatible=nokia/testmodel"
```
This command will generate the following devicetree node under `/`:
```dts
test@22000000 {
        dma-coherent;
        interrupts = <0x00 0x32 0x02>;
        reg = <0x00 0x22000000 0x00 0x1000>;
        compatible = "nokia,testmodel";
};
```


## Memory access
Features:
- 8, 16, 32, 64, and 128-bit access sizes supported
- Everything is little-endian
- Transactions are blocking

When a memory access occurs:
1. QEMU calls a read/write callback implemented by tss-bridge
2. The bridge creates a TSS transaction with appropriate parameters
3. The transaction is posted to TSS
4. For reads, the returned data is passed back to QEMU after waiting for the model to end the transaction
5. For writes, QEMU also waits for model to end the transaction before proceeding

### Alignment
In real ARM CPUs, unaligned accesses to device-type memory will always result in an alignment fault. QEMU 9.2 -> emulates this and a bus error will be raised if trying to perform a memory access that is not aligned naturally.
https://developer.arm.com/documentation/102376/0200/Alignment-and-endianness/Alignment
