/**
 *  ######  #####  #####
 *    ##    ##     ##
 *    ##    #####  #####
 *    ##       ##     ##
 *    ##    #####  #####
 *
 *          NOKIA
 *   Target SoC Simulator
 *
 * (C) 2025 Nokia
 * Licensed under the GNU General Public License v2.0 only
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * @file tss-bridge.c
 * @brief Nokia TSS QEMU I/O Bridge
 * @authors Panu-Kristian Poiksalo, Jari L Makinen, Oskari Heinonen
 */

#include "qemu/osdep.h"
#include "hw/hw.h"
#include "hw/sysbus.h"
#include "sysemu/dma.h"
#include "qapi/error.h"
#include "qapi/visitor.h"
#include "qapi/qapi-commands-machine.h"
#include "qemu/memfd.h"

#include "tss-bridge-common.h"
#include "tss-bridge.h"
#include "tss-log.h"
#include "tss-dtb-util.h"
#include <tssunsafe.h>

#include "include/qemu/typedefs.h"
#include "hw/qdev-properties.h"

#include "qemu/osdep.h"
#include "qapi/error.h"
#include "hw/sysbus.h"
#include "hw/ssi/ssi.h"
#include "hw/arm/boot.h"
#include "qemu/timer.h"
#include "hw/i2c/i2c.h"
#include "net/net.h"
#include "hw/boards.h"
#include "qemu/log.h"
#include "exec/address-spaces.h"
#include "sysemu/sysemu.h"
#include "hw/arm/armv7m.h"
#include "hw/char/pl011.h"
#include "hw/irq.h"
#include "hw/watchdog/cmsdk-apb-watchdog.h"
#include "migration/vmstate.h"
#include "hw/misc/unimp.h"
#include "hw/qdev-clock.h"
#include "qom/object.h"
#include "sysemu/cpu-timers.h"

#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/types.h>
#include <dirent.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <signal.h>

// Pointer to reusable blocking transaction
_Thread_local TssUnsafeTransaction *trb = NULL;

_Thread_local int tss_bus_error_flag = 0;

// State of a possible ongoing wide (128-bit) transaction
_Thread_local WideTrCtx wide_tr_ctx;

// place for optimization
// currently two methods have been identified
// #0  go through all CPUs and find matching thread and return CPU index
//     this fails if QEMU CPUs share in one thread (in -icount mode)
// #1  use value from current_cpu->cpu_index 

#define GET_CPU_ID_METHOD 1

static int get_cpuId(void) {
#if GET_CPU_ID_METHOD == 0 
    CpuInfoFastList *cpu_list, *cpu;
    pid_t tid = qemu_get_thread_id();
    int cpu_id = 0xFF;

    cpu_list = qmp_query_cpus_fast(NULL);

    for (cpu = cpu_list; cpu; cpu = cpu->next) {
//        int active = ' ';
//
//        if (cpu->value->cpu_index == monitor_get_cpu_index(mon)) {
//            active = '*';
//        }
//
//        monitor_printf(mon, "%c CPU #%" PRId64 ":", active,
//                       cpu->value->cpu_index);
//        monitor_printf(mon, " thread_id=%" PRId64 "\n", cpu->value->thread_id);
//
        if(cpu->value->thread_id == tid) {
            cpu_id = cpu->value->cpu_index;
            break;
        }
    }

    qapi_free_CpuInfoFastList(cpu_list);

    if(current_cpu->cpu_index != cpu_id) {
        tss_log_dev(s, TSS_LOG_UNEXPECTED, "current_cpu->cpu_index = %d vs cpu_id = %d\n", current_cpu->cpu_index, cpu_id);
    }

    return cpu_id;
#else
    if(NULL == current_cpu) {
        return 0;
    }
    return current_cpu->cpu_index;
#endif
}


static void tss_bridge_reset(DeviceState *dev)
{
    TSSBridgeState *s = TSS_BRIDGE(dev);
    tss_log_dev(s, TSS_LOG_DEBUG, "tss_bridge_reset\n");
    tss_bus_error_flag = 0;
    wide_tr_ctx.stage = NOT_WIDE;
    wide_tr_ctx.initial_time = 0;
    wide_tr_ctx.first_value = 0;
    wide_tr_ctx.initial_offset = 0;
}


static void tss_bridge_iowrite(void *opaque, hwaddr addr,
                               uint64_t val, unsigned size)
{
    TSSBridgeState *s = opaque;
    tss_bus_error_flag = 0;

    tss_log_dev(s, TSS_LOG_DEBUG, "iowrite: 0x%lx val: 0x%lx\n", addr, val);

    if(trb == NULL) {
        trb = TssUnsafeCreateTransaction();
    }

    // Normal width transaction
    if(wide_tr_ctx.stage == NOT_WIDE || !s->atomic_wide) {
        trb->addressSpace = s->ioaddr_space;
        trb->baseAddress = s->ioaddr;
        trb->offset = addr;
        trb->lengthBytes = size;
        trb->initialTime = TssGetCurrentTime();
        trb->value[0] = val;
        trb->o.flags = TSS_PRESENT | TSS_OPEN | TSS_WRITABLE;


        tss_log_dev(s, TSS_LOG_DEBUG, "Post normal write transaction\n");
        tss_log_dev(s, TSS_LOG_DEBUG, "%ld  0x%lx 0x%lx %ld 0x%lx\n",
                  trb->addressSpace, trb->baseAddress, trb->offset, trb->lengthBytes, trb->value[0]);

        trb->axi_id = (uint16_t)get_cpuId();
        tss_devmem_output(trb->baseAddress + trb->offset, trb->lengthBytes, trb->value[0]);

        if(TssUnsafePostTransaction(trb, TSS_BLOCKING) != S_OK) {
            if(TssIsTimeoutBusErrorEnabled()) {
                tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:W Raise Bus Error @4\n");
                tss_bus_error_flag = 1;
            }
            return;
        }

        if(TSS_UNSAFE_IS_ERROR_ACTIVE(trb)) {
            tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:W Raise Bus Error @5\n");
            tss_bus_error_flag = 1;
            return;
        }

        return;
    }
    // Second half of 128-bit memory write
    else if (wide_tr_ctx.stage == SECOND_MEMORY_ACCESS) {
        tss_log_dev(s, TSS_LOG_DEBUG, "Second half of 128-bit memory write: %u, 0x%lx, 0x%lx\n", size, addr, val);
        trb->value[1] = 0UL;
        // Low bytes first
        trb->value[0] = wide_tr_ctx.first_value;

        // Cast into byte array
        uint8_t* value_bytes = (uint8_t*)trb->value;

        // Copy high bytes right after low bytes
        memcpy(&value_bytes[size], (uint8_t*)&val, size);

        // This must be set here so that the next call will be for the first half
        // NOT_WIDE is set in do_st16_mmio_leN after all transactions are done
        wide_tr_ctx.stage = FIRST_MEMORY_ACCESS;

        trb->addressSpace = s->ioaddr_space;
        trb->baseAddress = s->ioaddr;
        trb->offset = wide_tr_ctx.initial_offset;
        trb->lengthBytes = size * 2;
        trb->initialTime = wide_tr_ctx.initial_time;
        trb->o.flags = TSS_PRESENT | TSS_OPEN | TSS_WRITABLE;

        tss_log_dev(s, TSS_LOG_DEBUG, "Post wide write transaction\n");
        tss_log_dev(s, TSS_LOG_DEBUG, "%ld  0x%lx 0x%lx %ld 0x%lx_%lx\n",
                  trb->addressSpace, trb->baseAddress, wide_tr_ctx.initial_offset, trb->lengthBytes,
                  trb->value[0], trb->value[1]);

        trb->axi_id = (uint16_t)get_cpuId();
        // Use the values which qemu called this function with
        tss_devmem_output(s->ioaddr + addr, size, val);

        if(TssUnsafePostTransaction(trb, TSS_BLOCKING) != S_OK) {
            if(TssIsTimeoutBusErrorEnabled()) {
                tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:W Raise Bus Error @4\n");
                tss_bus_error_flag = 1;
            }
            return;
        }

        if(TSS_UNSAFE_IS_ERROR_ACTIVE(trb)) {
            tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:W Raise Bus Error @5\n");
            tss_bus_error_flag = 1;
            return;
        }

        return;
    }
    // First half of 128-bit memory write
    else {
        tss_log_dev(s, TSS_LOG_DEBUG, "First half of 128-bit memory write: %u, 0x%lx, 0x%lx\n", size, addr, val);
        wide_tr_ctx.initial_time = TssGetCurrentTime();
        wide_tr_ctx.first_value = val;
        wide_tr_ctx.initial_offset = addr;

        // Next call will be for the second half
        wide_tr_ctx.stage = SECOND_MEMORY_ACCESS;

        tss_devmem_output(s->ioaddr + addr, size, val);

        return;
    }

}

static uint64_t tss_bridge_ioread(void *opaque, hwaddr addr,
                                  unsigned size)
{
    TSSBridgeState *s = opaque;
    tss_bus_error_flag = 0;

    tss_log_dev(s, TSS_LOG_DEBUG, "ioread: 0x%lx \n", addr);

    if(trb == NULL) {
        trb = TssUnsafeCreateTransaction();
    }

    // Normal width transaction
    if(wide_tr_ctx.stage == NOT_WIDE || !s->atomic_wide) {
        trb->addressSpace = s->ioaddr_space;
        trb->baseAddress = s->ioaddr;
        trb->lengthBytes = size;
        trb->offset = addr;
        trb->o.flags = TSS_PRESENT | TSS_OPEN | TSS_READABLE;

        tss_log_dev(s, TSS_LOG_TRACE, "TRANSACTION:R Post normal read transaction\n");
        tss_log_dev(s, TSS_LOG_TRACE, "TRANSACTION:R  %ld  0x%lx 0x%lx %ld\n", trb->addressSpace,
                  trb->baseAddress, trb->offset, trb->lengthBytes);

        trb->axi_id = (uint16_t)get_cpuId();

        int ret_val = TssUnsafePostTransaction(trb, TSS_BLOCKING);
        tss_log_dev(s, TSS_LOG_TRACE, "TRANSACTION:R  Value: 0x%lx\n", trb->value[0]);

        if(TSS_UNSAFE_IS_ERROR_ACTIVE(trb) || (ret_val != S_OK)) {
            if(TssIsTimeoutBusErrorEnabled()) {
                tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:R Raise Bus Error @1\n");
                tss_bus_error_flag = 1;  // RAISE BUS ERROR
            }
            return trb->value[0];
        }

        return trb->value[0];
    }
    // First half of 128-bit memory read
    else if (wide_tr_ctx.stage == FIRST_MEMORY_ACCESS) {
        trb->addressSpace = s->ioaddr_space;
        trb->baseAddress = s->ioaddr;
        trb->lengthBytes = size * 2;
        trb->offset = addr;
        trb->o.flags = TSS_PRESENT | TSS_OPEN | TSS_READABLE;

        tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:R Post wide read transaction\n");
        tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:R  %ld  0x%lx 0x%lx %ld\n", trb->addressSpace,
                    trb->baseAddress, trb->offset, trb->lengthBytes);

        wide_tr_ctx.stage = SECOND_MEMORY_ACCESS;

        trb->axi_id = (uint16_t)get_cpuId();

        int ret_val = TssUnsafePostTransaction(trb, TSS_BLOCKING);
        tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:R  Value: 0x%lx\n", trb->value[0]);

        if(TSS_UNSAFE_IS_ERROR_ACTIVE(trb) || (ret_val != S_OK)) {
            if(TssIsTimeoutBusErrorEnabled()) {
                tss_log_dev(s, TSS_LOG_DEBUG, "TRANSACTION:R Raise Bus Error @1\n");
                tss_bus_error_flag = 1;  // RAISE BUS ERROR
            }
            return trb->value[0];
        }

        return trb->value[0];
    }
    // Second half of 128-bit memory read
    else {
        uint64_t retval = 0;
        // Copy bytes after the first value to retval
        memcpy((uint8_t*)&retval , &((uint8_t*)trb->value)[size], size);

        // This must be set here so that the next call will be for the first half
        // NOT_WIDE is set in do_ld16_mmio_beN after all transactions are done
        wide_tr_ctx.stage = FIRST_MEMORY_ACCESS;
        return retval;
    }

    return 0;
}


static void
tss_bridge_ioaddr_set(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }
    s->ioaddr = value;

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_ioaddrSpace_set(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }
    s->ioaddr_space = value;
    tss_log_dev(s, TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
 out:
    error_propagate(errp, local_err);
}


static void
tss_bridge_mapaddr_set(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }
    s->mapaddr = value;

 out:
    error_propagate(errp, local_err);
}


static void
tss_bridge_iosize_set(Object *obj, Visitor *v, const char *name,
                             void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->iosize = value;

 out:
    error_propagate(errp, local_err);
}


static void
tss_bridge_debug_set(Object *obj, Visitor *v, const char *name,
                             void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->debug = value;

    tss_log_dev(s, TSS_LOG_INFO, "tss_bridge_debug_set: 0x%0lx\n", s->debug);

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_ioname_set(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    char *value;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    strcpy(s->name, value);

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_atomic_wide_set(Object *obj, Visitor *v, const char *name,
                           void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    bool value;

    visit_type_bool(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    if(value) {
        tss_log_dev(s, TSS_LOG_INFO, "Atomic wide (128-bit) accesses enabled\n");
        s->atomic_wide = true;
    } else {
        tss_log_dev(s, TSS_LOG_INFO, "Atomic wide (128-bit) accesses disabled\n");
        s->atomic_wide = false;
    }

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_set_generate_dtb(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_uint64(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->generate_dtb = value;

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_set_dtb_str(Object *obj, Visitor *v, const char *name,
                      void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    char *value;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->dtb_props.num_str_props = tss_dtb_parse_str_props(value, &s->dtb_props.str_props);

    if (!s->dtb_props.num_str_props) {
        tss_log_dev(s, TSS_LOG_ERROR, "tss_bridge_set_dtb_str: Failed to parse DTB string properties: %s\n", value);
        error_setg(errp, "Failed to parse DTB string properties: %s", value);
        goto out;
    }

 out:
    error_propagate(errp, local_err);
}

static void
tss_bridge_set_dtb_int(Object *obj, Visitor *v, const char *name,
                        void *opaque, Error **errp)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);
    Error *local_err = NULL;
    char *value;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->dtb_props.num_int_props = tss_dtb_parse_int_props(value, &s->dtb_props.int_props);

    if (!s->dtb_props.num_int_props) {
        tss_log_dev(s, TSS_LOG_ERROR, "tss_bridge_set_dtb_int: Failed to parse DTB integer properties: %s\n", value);
        error_setg(errp, "Failed to parse DTB integer properties: %s", value);
        goto out;
    }

    out:
        error_propagate(errp, local_err);

}


static const MemoryRegionOps tss_bridge_ioops = {
    .read = tss_bridge_ioread,
    .write = tss_bridge_iowrite,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid.min_access_size = 1,
    .valid.max_access_size = 8,
    .impl.min_access_size = 1,
    .impl.max_access_size = 8,
};

static const VMStateDescription vmstate_tss_bridge = {
    .name = "tss_bridge",
    .version_id = 3,
    .minimum_version_id = 0,
    .fields = (VMStateField[]) {
        VMSTATE_END_OF_LIST()
    }
};

static char* get_region_name(TSSBridgeState* s) {
    _Thread_local static char region_name[280];
    if (strlen(s->name) == 0) {
        snprintf(region_name, sizeof(region_name), "tss_bridge_io.%lx", s->ioaddr);
    } else {
        snprintf(region_name, sizeof(region_name), "tss_bridge_io.%s", s->name);
    }
    return region_name;
}

static bool init_io_memory(SysBusDevice *d, TSSBridgeState *s, const MemoryRegionOps *mr_ops)
{
    char* region_name = get_region_name(s);

    if((s->ioaddr || s->mapaddr) && (s->iosize)) {
        memory_region_init_io(&s->iomem1, OBJECT(s), mr_ops, s,
                              region_name, s->iosize);
        sysbus_init_mmio(d, &s->iomem1);

        if(s->mapaddr) {
            sysbus_mmio_map(d, 0, s->mapaddr);
            tss_log_dev(s, TSS_LOG_INFO, "Create io mapped io memory region: %s, map to hwaddr 0x%0lx size: 0x%0lx \n", region_name, s->mapaddr, s->iosize);
            tss_log_dev(s, TSS_LOG_INFO, "  TSS Address: 0x%lx\n", s->ioaddr);
        }
        else {
            sysbus_mmio_map(d, 0, s->ioaddr);
            tss_log_dev(s, TSS_LOG_INFO, "Create io mapped io memory region: %s, map to hwaddr 0x%0lx size: 0x%0lx \n", region_name, s->ioaddr, s->iosize);
        }

        return true;
    }
    else {
        // MAYBE ASSERT??
        tss_log_dev(s, TSS_LOG_WARNING, "Memory region was not mapped: %s, ioaddr: 0x%lx, mapaddr: 0x%lx, iosize: 0x%lx\n",
                region_name, s->ioaddr, s->mapaddr, s->iosize);
        return false;
    }
}

static void tss_bridge_realizefn(DeviceState *dev, Error **errp)
{
    SysBusDevice *d = SYS_BUS_DEVICE(dev);
    TSSBridgeState *s = TSS_BRIDGE(dev);

    tss_bridge_startup();

    init_io_memory(d, s, &tss_bridge_ioops);

    register_tss_memory_region(s->ioaddr_space, s->ioaddr, s->iosize, s->mapaddr ? s->mapaddr : s->ioaddr, get_region_name(s));

    tss_log_dev(s, TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
}

static void tss_bridge_initfn(Object *obj)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);

    s->debug = 0;
    s->mapaddr = 0;
    s->ioaddr_space = TSS_ARM_ADDRESS_SPACE;  // default addressSpace
}

static void tss_bridge_destruct(Object *obj)
{
    TSSBridgeState *s = TSS_BRIDGE(obj);

    tss_log_dev(s, TSS_LOG_INFO, "%s\n", __PRETTY_FUNCTION__);

    if (s->dtb_props.str_props) {
        for (uint32_t i = 0; i < s->dtb_props.num_str_props; ++i) {
            g_free(s->dtb_props.str_props[i].name);
            if (s->dtb_props.str_props[i].values) {
                for (uint32_t j = 0; j < s->dtb_props.str_props[i].num; ++j) {
                    if (s->dtb_props.str_props[i].values[j]) {
                        g_free(s->dtb_props.str_props[i].values[j]);
                    }
                }
                g_free(s->dtb_props.str_props[i].values);
            }
        }
        g_free(s->dtb_props.str_props);
        s->dtb_props.str_props = NULL;
        s->dtb_props.num_str_props = 0;
    }

    if (s->dtb_props.int_props) {
        for (uint32_t i = 0; i < s->dtb_props.num_int_props; ++i) {
            g_free(s->dtb_props.int_props[i].name);
            g_free(s->dtb_props.int_props[i].values);
        }
        g_free(s->dtb_props.int_props);
        s->dtb_props.int_props = NULL;
        s->dtb_props.num_int_props = 0;
    }
}

static Property tss_bridge_properties[] = {
    DEFINE_PROP_END_OF_LIST()
};

static void tss_bridge_class_init(ObjectClass *oc, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(oc);

    dc->realize = &tss_bridge_realizefn;
    device_class_set_legacy_reset(dc, tss_bridge_reset);


    device_class_set_props(dc, tss_bridge_properties);

    dc->vmsd = &vmstate_tss_bridge;
    dc->user_creatable = true;
    fflush(stdout);

    object_class_property_add(oc, "debug", "int",
                            NULL, tss_bridge_debug_set,
                            NULL, NULL);

    object_class_property_add(oc, "name", "char",
                            NULL, tss_bridge_ioname_set,
                            NULL, NULL);

    object_class_property_add(oc, "io-addr-space", "int",
                              NULL, tss_bridge_ioaddrSpace_set,
                              NULL, NULL);

    object_class_property_add(oc, "io-addr", "int",
                              NULL, tss_bridge_ioaddr_set,
                              NULL, NULL);

    object_class_property_add(oc, "map-addr", "int",
                              NULL, tss_bridge_mapaddr_set,
                              NULL, NULL);

    object_class_property_add(oc, "io-size", "int",
                              NULL, tss_bridge_iosize_set,
                              NULL, NULL);

    object_class_property_add(oc, "atomic-wide", "bool",
                              NULL, tss_bridge_atomic_wide_set,
                              NULL, NULL);

    object_class_property_add(oc, "dtb-int", "char", NULL,
                              tss_bridge_set_dtb_int,
                              NULL, NULL);

    object_class_property_add(oc, "dtb-str", "char", NULL,
                              tss_bridge_set_dtb_str,
                              NULL, NULL);

    object_class_property_add(oc, "generate-dtb", "int", NULL,
                              tss_bridge_set_generate_dtb,
                              NULL, NULL);

    tss_log_qemu(TSS_LOG_INFO, "%s class initialized\n", TYPE_TSS_BRIDGE);
}

static const TypeInfo tss_bridge_type_info = {
    .name = TYPE_TSS_BRIDGE,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(TSSBridgeState),
    .instance_init = tss_bridge_initfn,
    .instance_finalize = tss_bridge_destruct,
    .class_init = tss_bridge_class_init,
};

static void tss_bridge_register_types(void)
{
    type_register_static(&tss_bridge_type_info);

    tss_log_qemu(TSS_LOG_INFO, "%s type registered\n", TYPE_TSS_BRIDGE);
}

type_init(tss_bridge_register_types)
