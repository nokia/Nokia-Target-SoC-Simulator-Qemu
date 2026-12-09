# TSS PCIe Device

The TSS PCIe Device connects TSS Models to QEMU as an PCI device, that allows:

* Automatic loading of Linux kernel modules for device
* Up to 6 (5 if using MSI-X interrupts) Base Address Register (BAR) address ranges for models.
* Receiving interrupts
    * Traditional IRQ
    * MSI Interrupts
    * MSI-X interrupts

## tss-pci-dev properties
```sh
-device tss-pci-dev,bus=pcie.0,
                  [,irq="IRQ<1...4>=<addrSpace>:<baseAddr>"]
                  [,irq="MSI=<addrSpace>:<baseAddr>:<nrVectors>"]
                  [,bar<0...5>="<subregion>[;<subregion>[;<subregion>]]"]
                  [,dma="<addrSpace>:<baseAddr>"]
                  [,addr=<slot>]
                  [,vendor_id=<vendorId>]
                  [,device_id=<deviceId>]
                  [,revision_id=<revisionId>]
                  [,class_id=<classId>]
                  [,debug=0 | 1]
```

### irq="IRQ`<1...4>`=`<addrSpace>`:`<baseAddr>`"
IRQ line 1...4 settings (e.g., legacy PCI IRQ). PCI has 4 interrupt lines, but each PCI card typically uses only one of these lines. In real hardware, these interrupt lines are usually distributed across the slots in a round-robin manner, such as line 1 to slot 1, 2 to 2, 3 to 3, 4 to 4, 1 to slot 5, and so on.
<br>**Note:** only one type of interrupts may be defined for tss-pci-device instance (IRQ, MSI or MSI-X).

| Parameter    | Description |
|-------------|------------|
| `<addrSpace>` | Defines the address space of the TSS endpoint that waits for interrupt transactions. |
| `<baseAddr>`  | Defines the base address of the TSS endpoint that waits for interrupt transactions. |
[How to send legacy interrupts](#sending-legacy-interrupts)


### irq="MSI=`<addrSpace>`:`<baseAddr>`:`<nrVectors>`"
Message Signaled Interrupt settings.
<br>**Note:** only one type of interrupts may be defined for tss-pci-device instance (IRQ, MSI or MSI-X).

| Parameter    | Description |
|-------------|------------|
| `<addrSpace>` | Defines the address space of the endpoint that waits for interrupt transactions. |
| `<baseAddr>`  | Defines the base address of the endpoint that waits for interrupt transactions. |
| `<nrVectors>`  | Defines the number of MSI vectors (1, 2, 4, 8, 16 or 32).
[How to send MSI/MSI-X interupts](#sending-msimsi-x-interrupts)


#### Other properties explained

| Property     | Description |
|--------------|-------------|
| bar`<0...5>`="`<subregion>[;<subregion>[;<subregion>]]`"  | Defines a Base Address Register (BAR) with up to 3 subregions.<br>See chapter [BAR subregion types](#bar-subregion-types) below |
| dma="`<addrSpace>`:`<baseAddr>`" | Defines TSS endpoint to receive DMA commands.<br>[How to send DMA transactions](#sending-dma-command) |
| id=`<name>`  | Name of the device, seen on memory map etc. |
| addr=`<name>` | PCIe slot number where the device should be attached on the given PCIe bus. |
| vendor_id=`<vendorId>` | Vendor id for PCIe device. Default 0x13B8 == Nokia. |
| device_id=`<deviceId>` | Device id for PCIe device. Default 0x0755. |
| revision_id=`<revisionId>` | Revision id for PCIe device. Default 0x00. |
| class_id=`<classId>` | Class id for PCIe device. Default 0x00ff == `PCI_CLASS_OTHERS`. |
| debug=`0 \| 1` | Enable/disable debug messages. |

### dma="`<addrSpace>`:`<baseAddr>`"
Defines TSS endpoint to receice DMA commands. [How to send DMA command](#sending-dma-command)

#### BAR subregion types
Each subregion can be one of the following:

| Type | Syntax | Description |
|------|--------|-------------|
| MMIO 32bit | MMIO32=`<addrSpace>`:`<baseAddr>`:`<size>` | BAR subregion is used for 32bit memory-mapped I/O. See [param description](#mmiopio-subregion-params).<br>This option defines how a PCI BAR physical memory region is mapped to the TSS bridge. |
| MMIO 64bit | MMIO64=`<addrSpace>`:`<baseAddr>`:`<size>` | BAR subregion is used for 64bit memory-mapped I/O. See [param description](#mmiopio-subregion-params).<br>This option defines how a PCI BAR physical memory region is mapped to the TSS bridge. |
| PIO | PIO=`<addrSpace>`:`<baseAddr>`:`<size>` | BAR subregion is user for 32bit Peripherial I/O. See [param description](#mmiopio-subregion-params).<br>This option defines how a PCI BAR physical memory region is mapped to the TSS bridge. |
| MSI-X 32bit | MSI-X32=`<addrSpace>`:`<baseAddr>`:`<nrVectors>` | BAR subregion is used for MSI-X interrupts. Defines TSS endpoint to receice device interrupts. See [param description](#msi-x-subregion-params).<br>**Note:** only one type of interrupts may be defined for tss-pci-device instance (IRQ, MSI or MSI-X). |
| MSI-X 64bit | MSI-X64=`<addrSpace>`:`<baseAddr>`:`<nrVectors>` | see above |

**NOTE:** A single BAR must not mix 32-bit and 64-bit subregions.
For example, PIO and MMIO64 cannot coexist in the same BAR.

**NOTE:** A 64-bit BAR occupies two consecutive BARs.
  - If a 64-bit BAR is assigned to BAR0, the next available BAR will be BAR2.
  - If a 64-bit BAR is assigned to any odd-numbered BAR (e.g., BAR1), it will also occupy the next BAR (e.g., BAR2), making the following available BAR BAR3.
  - **Important:** Because BAR5 is the last available BAR, it cannot be used as the start of a 64-bit BAR.

#### MMIO/PIO subregion params

| Parameter    | Description |
|-------------|------------|
| `<addrSpace>` | Tss address space of the BAR memory region in the TSS bridge. |
| `<baseAddr>`  | The base address of the BAR memory region in the TSS bridge. |
| `<size>`  | The size of the memory region being mapped to TSS bridge. |

#### MSI-X subregion params

| Parameter    | Description |
|-------------|------------|
| `<addrSpace>` | Defines the address space of the TSS endpoint that waits for interrupt transactions. |
| `<baseAddr>`  | Defines the base address of the TSS endpoint that waits for interrupt transactions. |
| `<nrVectors>`  | Defines the max number of MSI-X vectors that the device support (max 2048). |
[How to send MSI/MSI-X interupts](#sending-msimsi-x-interrupts)



## Sending legacy interrupts
TssTransaction fields when sending legacy interrupt:

| Field        | Description |
|--------------|-------------|
| addressSpace | Same address space as defined for IRQ. |
| baseAddress  | Same base address as defined for IRQ. |
| offset       | 0 |
| value[0]     | 1 = Assert (raise) the interrupt.<br> 0 = Deassert (lower) the interrupt. |
## Sending MSI/MSI-X interrupts
TssTransaction fields when sending MSIX interrupt:

| Field        | Description |
|--------------|-------------|
| addressSpace | Same address space as defined for MSI/MSI-X. |
| baseAddress  | Same base address as defined for MSI/MSI-X. |
| offset       | MSI-X vector number. |

## Sending DMA command
TssTransaction fields when sending DMA command:

| Field        | Description |
|--------------|-------------|
| addressSpace | Same address space as defined by `dma` property. |
| baseAddress  | Same base address as defined by `dma` property. |
| offset       | 0 |
| value[0]     | direction (**0** = from Linux app *to device*, **1** = *from device* to Linux app)  |
| value[1]     | iova (DMA buffer allocated by Linux application) |
| value[2]     | name of TSS sharedmem (represents device memory)<br>(max length 7) |
| value[3]     | offset from beginning of TSS sharedmem |
| value[4]     | transfer size (bytes) |

DMA functionality transfers data between **iova** and **TSS shared memory**.

## PCIe Advanced Error Reporting (AER) Support

The TSS PCIe device includes full PCIe Advanced Error Reporting (AER) capability, allowing:
- Error injection and testing
- Correctable and uncorrectable error reporting
- Integration with Linux AER driver
    - The device works with the Linux kernel's built-in AER driver
    - Error statistics appear in sysfs (`/sys/devices/.../aer_*` files)
    - The kernel can automatically handle errors (reset device, log messages, etc.)
    - Allows using standard Linux tools like `lspci` and `setpci` to inspect/configure AER

## PCI Device in QEMU Memory Maps

Press `Ctrl + a`, then press `c` to enter QEMU monitor.

```
(qemu) info mtree
```

The QEMU prints out its memory trees.

In these examples the machine type is **virt-tss**, other machine types have PCI memory regions in different addresses

**gpex_ioport_window = IOPORT Regions**

```
    000000003eff0000-000000003effffff (prio 0, i/o): gpex_ioport_window
      000000003eff0000-000000003effffff (prio 0, i/o): gpex_ioport
        000000003eff1000-000000003eff1fff (prio 1, i/o): alias pci_bridge_io @pci_bridge_io 0000000000001000-0000000000001fff
        000000003eff2000-000000003eff23ff (prio 1, i/o): tss-pci-dev-1_pio_1
        000000003eff2400-000000003eff27ff (prio 1, i/o): tss-pci-dev-1-pio_3
        000000003eff2800-000000003eff2bff (prio 1, i/o): tss-pci-dev-2-pio_1
        000000003eff2c00-000000003eff2fff (prio 1, i/o): tss-pci-dev-2-pio_3
        000000003eff3000-000000003eff33ff (prio 1, i/o): tss-pci-dev-3-pio_1
        000000003eff3400-000000003eff37ff (prio 1, i/o): tss-pci-dev-3-pio_3
```

**gpex_mmio_window = MMIO Regions**

```
memory-region: gpex_mmio_window
  0000000000000000-ffffffffffffffff (prio 0, i/o): gpex_mmio_window
    0000000000000000-ffffffffffffffff (prio 0, i/o): gpex_mmio
      0000000010000000-00000000101fffff (prio 1, i/o): alias pci_bridge_mem @pci_bridge_pci 0000000010000000-00000000101fffff
      0000000010200000-0000000010203fff (prio 1, i/o): tss-pci-dev-3_msix32_5
        0000000010200000-000000001020003f (prio 0, i/o): msix-table
        0000000010202000-0000000010202007 (prio 0, i/o): msix-pba
      0000000010204000-0000000010204fff (prio 1, i/o): pcie-root-port-msix
        0000000010204000-000000001020400f (prio 0, i/o): msix-table
        0000000010204800-0000000010204807 (prio 0, i/o): msix-pba
      0000000010205000-00000000102053ff (prio 1, i/o): tss-pci-dev-1-mmio32_0
      0000000010205400-00000000102057ff (prio 1, i/o): tss-pci-dev-1-mmio32_2
      0000000010205800-0000000010205bff (prio 1, i/o): tss-pci-dev-1-mmio64_4
      0000000010205c00-0000000010205fff (prio 1, i/o): tss-pci-dev-2-mmio32_0
      0000000010206000-00000000102063ff (prio 1, i/o): tss-pci-dev-2-mmio32_2
      0000000010206400-00000000102067ff (prio 1, i/o): tss-pci-dev-2-mmio64_4
      0000000010206800-0000000010206bff (prio 1, i/o): tss-pci-dev-3-mmio32_0
      0000000010206c00-0000000010206fff (prio 1, i/o): tss-pci-dev-3-mmio32_2
      0000000010207000-00000000102073ff (prio 1, i/o): tss-pci-dev-3-mmio32_4
```

## Kernel Module

Rather basic example of kernel module for tss-pci-device is provided with tss_linux.

 
