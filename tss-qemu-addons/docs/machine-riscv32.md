# Machine type: RISC-V virt-tss

Nokia Target SoC Simulator QEMU exposes the RISC-V `virt-tss` machine in
`qemu-system-riscv32` and `qemu-system-riscv64`.

The machine is defined in [`tss-qemu-addons/src/riscv/virt-tss.c`](../src/riscv/virt-tss.c)
and shares the upstream RISC-V `virt` memory layout with TSS-specific extensions.

## Memory map

Static device regions match upstream `virt` with one additional region for the
TSS IRQ backend:

| Region | Base | Size |
|--------|------|------|
| TSS IRQ backend (`VIRT_TSS_IRQ_BE`) | `0x090c0000` | `0x1000` |
| DRAM (`VIRT_DRAM`) | `0x80000000` | RAM size |

See [`tss-irq-be.md`](tss-irq-be.md) for IRQ backend details.

## RV32 vs RV64

`virt-tss` supports both RV32 and RV64 CPUs. Width is selected at runtime via
the CPU type (for example `-cpu rv32` on `qemu-system-riscv32`).

| Aspect | RV32 | RV64 |
|--------|------|------|
| MMU mode in FDT | `sv32` | `sv39` / `sv48` (CPU dependent) |
| High PCIe MMIO | Fixed at `0x300000000`, 4 GiB | 16 GiB window placed above RAM |
| Physical address limit | 34 bits (16 GiB) | 56 bits |
| RAM cap (64-bit host) | 10 GiB | No special cap |

TSS shared-memory backends on RV32 must map within the 34-bit physical address
space. Addresses such as `0x860000000000` used in ARM examples are not valid on
RV32; use addresses below `0x400000000` (16 GiB) instead.

## PLIC and TSS IRQ lines

Unlike upstream `virt` (96 PLIC sources), `virt-tss` provides 224 sources so
that PLIC lines 96–223 can be used by the TSS IRQ backend:

- Platform bus IRQs: 64–95
- TSS IRQ backend: 96–223 (`TSS_RISCV_PLIC_IRQ_BASE`)

The TSS IRQ backend is created when `aia=none` (PLIC mode, the default).

## Example launch command

Boot an RV32 guest with OpenSBI firmware (bundled with QEMU):

```bash
qemu-system-riscv32 \
  -machine virt-tss \
  -cpu rv32 \
  -m 256M \
  -nographic
```

With TSS shared memory mapped in the RV32 physical address space:

```bash
qemu-system-riscv32 \
  -machine virt-tss,tss-shm-be=testram \
  -cpu rv32 \
  -m 256M \
  -object memory-backend-tss-shm,id=testram,size=1M,qemu-address=0x90000000
```

With a TSS bridge device:

```bash
qemu-system-riscv32 \
  -machine virt-tss \
  -cpu rv32 \
  -m 256M \
  -device tss-bridge,name="test",io-addr=0x10000000,io-size=0x1000
```

Configure the TSS address space for bridge transactions according to your TSS
platform definition (the device default targets the ARM address space).

## Related documentation

- [memory-backend-tss-shm.md](memory-backend-tss-shm.md) — shared memory backends
- [tss-bridge.md](tss-bridge.md) — MMIO bridge device
- [tss-irq-be.md](tss-irq-be.md) — IRQ backend (RISC-V PLIC mode)
