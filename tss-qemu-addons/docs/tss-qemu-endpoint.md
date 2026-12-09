# Nokia TSS QEMU Endpoint

Exposes QEMU physical memory as a TSS endpoint for others to access.

## General Description

QEMU memory can be accessed from models (DMA kind of access) when QEMU memory regions have been shared as endpoints for transactions. QEMU memory endpoint works same way as models does. The endpoint can be defined to any address space and address and if wanted, the endpoint address can be different from actual QEMU memory address.

Reads and writes are done using QEMU built in functions.

**Warning:**

The endpoint can be defined to addresses where there is no memory, devices, roms etc. and accessing those may result unpredicted results. With suitable settings is also possible to launch transaction loops which launch transactions indefinetely. Be warned.

These loops and overlaps are not automatically detected.

QEMU memory tree can be examined in the QEMU console by pressing Ctrl-A + C in the QEMU window and typing ```info mtree```.

## Setting Nokia TSS QEMU endpoint

The QEMU endpoints are set on QEMU command line with ```tss-endpoints=``` in the machine settings, for example:

<pre>
./qemu-system-aarch64 -m 1024 -cpu cortex-a57 -smp cores=8 \
-machine virt-tss,gic-version=2,<b>tss-endpoints="0:0x50000000:0x40000000;0:0x32000000:0x200:0x14000000"</b>
</pre>

The endpoint definitions are separated using the ";" character.

The endpoint definition has 3 or 4 parameters:
```<address-space>:<base-address>:<size>[:map-address]```

The mapAddress is optional and is the start address where the endpoint is mapped in QEMU physical memory. If the start address is not defined, then endpoint baseAddress will be used as QEMU start address.

For each endpoint a listening thread is created and may be accessed parallely. On the other hand, each thread consumes computer resources.

## Using QEMU endpoint

After QEMU endpoint has been set, using it is similar than all other endpoints, like for example rising interrupts.

Transaction width is maximum that TSS allows, so currently 1024 bit wide transactions can be made.
