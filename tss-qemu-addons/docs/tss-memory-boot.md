# TSS Memory Boot (tss-boot-addr)

Enables booting a kernel that has been loaded directly into guest RAM by an external component.

With this feature, QEMU reads the kernel entry address from a guest physical memory location and jumps to that address during CPU reset.

## Property
The feature is configured with the `-machine` option:

```sh
-machine <machine-type>,tss-boot-addr=<guestPhysicalAddress>
```

### tss-boot-addr=`<guestPhysicalAddress>`
Guest physical address where the kernel entry pointer is stored.

- If `0` (default), memory boot is disabled and normal kernel boot path is used.
- If non-zero, QEMU reads the entry pointer from this address during reset.

Refer to the machine type's documentation for configuration example.

## Boot sequence
Typical memory-boot flow:

1. Write the kernel image to the target guest RAM location using a suitable method.
   This can be done by the host or by the guest itself (for example, if the image is available in storage shared between host and guest).
   If the host writes the image, guest memory must be made visible to the host. The following methods provide this host access:
   - Memory backend via `memory-backend-tss-shm` (see `memory-backend-tss-shm.md`).
   - TSS shared memory mapped with `tss-bridge` (see `tss-bridge.md`).
   - `tss-endpoints` path (see `tss-qemu-endpoint.md`).
2. Write the kernel entry address to memory at `tss-boot-addr`.
3. Reset the VM.
4. On reset, QEMU reads the entry pointer from `tss-boot-addr` and boots from that address.

If the entry pointer value is still `0` at reset time, QEMU keeps using the normal entry fallback until a valid pointer value is available.
