# TSS IRQ Backend (tss-irq-be)
Allows to trigger interrupts in QEMU with TSS transactions.
Creates an IRQ listener endpoint inside QEMU in `tss-irq-as` address space where TSS transactions can be sent to trigger interrupts.
On the arm `virt-tss` machine it supports 128 IRQs, which start from the machine's IRQ 128, so IRQs 128...255 are connected to tss-irq-be. On RISC-V the IRQ numbering differs (see [machine-riscv32.md](machine-riscv32.md)).
In TSS address space however, the first IRQ is 0, so to raise IRQ 128, you need to send a transaction with base address and offset 0 in the configured address space. Note that Linux also has different IRQ numbering. For example QEMU IRQ 128 (TSS IRQ 0) might be number 22 in Linux.

## Properties
Since tss-irq-be is always present in the system, it does not have a `-device` option. Instead, it is configured through the machine options.
It connects to the emulated ARM GIC (Generic Interrupt Controller), version 2 and 3 should work.

On the RISC-V `virt-tss` machines the backend is instead connected to PLIC lines 96–223; see [machine-riscv32.md](machine-riscv32.md).

```sh
-machine virt-tss, gic-version=3,
             tss-irq-as=<addressSpace>
             [,tss-irq-autoclear=<timeout>]
```

### tss-irq-as=`<addressSpace>`
TSS address space where the tss-irq-be listener endpoint is receiving transactions.
If `0`, the endpoint will not be created and tss-irq-be will not be functional. Default is `0`.

### tss-irq-autoclear=`<timeout>` (optional)
If set, the IRQ will be automatically cleared if software hasn't done so, after the specified timeout in milliseconds. If set to `0`, the IRQ will not be cleared automatically. Default is `0`.


## Registers
The tss-irq-be device has 1-byte registers mapped at address `0x90c0000` in the virt-tss machine.
They are the interrupt line states for IRQs 128...255 (TSS IRQs).

| Offset | Width (bytes)  | IRQ Number (QEMU) | Description                     |
|--------|-------|-------------------|---------------------------------|
| 0x00  | 1     | 128               | IRQ line state for IRQ 128      |
| 0x01  | 1     | 129               | IRQ line state for IRQ 129      |
| ...    | 1     | ...               | ...                             |
| 0x7F  | 1     | 255               | IRQ line state for IRQ 255      |

Writing to these register will assert (1) or clear (0) the corresponding IRQ line in the GIC.
This can be used by software in testing, but in reality your software should be unaware of this device.

It also has a single component code register at offset 0xFFC:

| Offset | Width (bytes)  | Value | Description                     |
|--------|-------|-------|-------------------------------------|
| 0xFFC  | 4     | 0x07550002 | Component code register         |


## Example Usage
```sh
qemu-system-aarch64 \
  -machine virt-tss,gic-version=3,tss-irq-as=42,tss-irq-autoclear=100 \
  ...
```

To send IRQ 10 to QEMU, you can use a transaction like this in TSS:
```c
TssTransaction tr = TssCreateTransaction();
tr->addressSpace = 42; // Your tss-irq-as
tr->baseAddress = 0  // Always 0 for IRQs
tr->offset = 10; // TSS IRQ number
tr->lengthBytes = 8; // 64-bit transaction
tr->value[0] = 1; // 1 to raise the IRQ line, 0 to lower
TssWrite(tr);  // Send the IRQ
```

If tss-irq-autoclear is set to zero or not set, the IRQ will remain raised until cleared by software.
Also note that the interrupt line must be set back down or another interrupt happens immediately.
This is because the interrupts are configured as level high interrupts.
If tss-irq-autoclear is set to a non-zero value, the IRQ will be automatically cleared after the specified timeout.

## Device tree node
The tss-irq-be device is represented in the device tree as follows:
```dts
tss-irq-be@90c0000 {
    compatible = "tss-irq-be";
    reg = <0x0 0x90c0000 0x0 0x1000>;
    interrupts = <...>; // All IRQs 128...255
};
```

## Usage with software
To use the TSS IRQs in softare (such as Linux), you need to have a driver that can handle the interrupts. In a real simulation, this would be the same driver as for the real hardware.
It should:
1. Initialize the interrupt line
2. Register a handler for it
3. When interrupt occurs, write to the interrupt clear register in the model to clear the interrupt.
4. Do your whatever you need to do in the handler

Your hardware model should:
1. Assert the interrupt line when needed by sending a TSS transaction with value `1` to the appropriate IRQ offset in the configured address space.
2. Have a register (exposed with a TSS endpoint) to clear the interrupt, which the driver can write to. The register needs to be mapped in QEMU address space, so you can use a tss-bridge for that.
3. Writing to the interrupt clear register should clear the interrupt line by sending a TSS transaction with value `0` to the appropriate IRQ offset in the configured IRQ address space.


## Implementation details
The tss-irq-be devide is a QEMU static sysbus device. It is part of the arm virt-tss machine and it is mapped in `tss-qemu-addons/src/arm/virt-tss.c` to:
```
...
[VIRT_TSS_IRQ_BE] = { 0x090c0000, 0x00001000 }
...
```

The number of IRQs connected to tss-irq-be is 128. This is defined with the macro `TSS_IRQ_NUM`. TSS IRQs start from IRQ 128 in the IRQ map.
There was some issues with `sysbus_connect_irq` and `qdev_get_gpio_in` in `tss-irq-be:create_tss_irq_be` when trying to add more than 200 IRQs, so 128 was chosen as a safe number. With further investigation, more IRQs should be possible.

On the RISC-V `virt-tss` machines the device is also present, mapped to the same address in `tss-qemu-addons/src/riscv/virt-tss.c`:
```
...
[VIRT_TSS_IRQ_BE] = { 0x090c0000, 0x1000 }
...
```
Instead of the GIC, the backend is connected to the PLIC. The 128 lines start from PLIC source 96 (`TSS_RISCV_PLIC_IRQ_BASE` in `tss-qemu-addons/include/riscv/virt-tss.h`), so PLIC sources 96–223 are reserved for TSS; the platform bus uses 64–95. This requires the total source count `VIRT_IRQCHIP_NUM_SOURCES` to be at least 224.

The device is only created when the PLIC is in use, i.e. with the default `aia=none`. With `aia=aplic` or `aia=aplic-imsic` there is no tss-irq-be. The device tree node also differs from ARM: `create_tss_irq_be` emits single-cell `interrupts` entries with the PLIC as `interrupt-parent`, instead of 3-cell GIC SPI entries.

