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
 * @file tss-irq-be.c
 * @brief tss_irq_be - tss_irq_backend (clone from pl031 rtc code)
 * @author Jari L Makinen
 */

#include "qemu/osdep.h"
#include "hw/boards.h"
#include "hw/irq.h"
#include "sysemu/device_tree.h"
#include "hw/qdev-properties.h"
#include "hw/sysbus.h"
#include "qemu/timer.h"
#include "sysemu/sysemu.h"
#include "sysemu/rtc.h"
#include "qemu/cutils.h"
#include "qemu/log.h"
#include "qemu/module.h"
#include "qapi/qapi-events-misc.h"
#include "qapi/visitor.h"
#include "qapi/error.h"
#include "qemu/main-loop.h"

#include "hw/arm/fdt.h"  // for GIC_FDT specific defines


#include <tssunsafe.h>

#include "tss-irq-be.h"
#include "tss-bridge-common.h"
#include "tss-log.h"


typedef struct TssIrqBEStruct {
    int irq;
    TSS_IRQ_BEState *s;
} TssIrqBEStruct;

typedef struct TssIrqInfo {
    pthread_t thread;
    void (*func)(void *);
} TssIrqInfo;

TssIrqInfo tss_irq_info;


TSS_IRQ_BEState *tss_irq_state;


void create_tss_irq_be(void *vms, hwaddr base, hwaddr size, int irq,
                       DeviceState *irqchip)
{
    tss_log_irq_be(TSS_LOG_INFO,
                   "Creating TSS IRQ Backend at 0x%" PRIx64 " size 0x%" PRIx64 " with IRQ %d\n",
                   base, size, irq);
    char *nodename;

    const char compat[] = "tss-irq-be";
    MachineState *ms = MACHINE(vms);

    DeviceState *dev;
    dev = qdev_new("tss-irq-be");
    sysbus_realize_and_unref(SYS_BUS_DEVICE(dev), &error_fatal);
    sysbus_mmio_map(SYS_BUS_DEVICE(dev), 0, base);

    for (int i = 0; i < TSS_IRQ_NUM; i++) {
        sysbus_connect_irq(SYS_BUS_DEVICE(dev), i,
                           qdev_get_gpio_in(irqchip, irq + i));
    }

    nodename = g_strdup_printf("/tss-irq-be@%" PRIx64, base);
    qemu_fdt_add_subnode(ms->fdt, nodename);
    qemu_fdt_setprop(ms->fdt, nodename, "compatible", compat, sizeof(compat));
    qemu_fdt_setprop_sized_cells(ms->fdt, nodename, "reg",
                                 2, base, 2, size);

    // writing interrupts to device tree
    switch (tss_machine_settings.irq_chip_kind) {
    case TSS_IRQ_BE_INTC_ARM_GIC:
    {
      uint32_t qdt_tmp[TSS_IRQ_NUM][3];

        for (int i = 0; i < TSS_IRQ_NUM; i++) {
            qdt_tmp[i][0] = cpu_to_be32(GIC_FDT_IRQ_TYPE_SPI);
            qdt_tmp[i][1] = cpu_to_be32(irq + i);

            // Possibilities here:
            // GIC_FDT_IRQ_FLAGS_EDGE_LO_HI
            // GIC_FDT_IRQ_FLAGS_EDGE_HI_LO
            // GIC_FDT_IRQ_FLAGS_LEVEL_HI
            // GIC_FDT_IRQ_FLAGS_LEVEL_LO // not usable because
            qdt_tmp[i][2] = cpu_to_be32(GIC_FDT_IRQ_FLAGS_LEVEL_HI);
        }
        qemu_fdt_setprop(ms->fdt, nodename, "interrupts", qdt_tmp,
                         sizeof(uint32_t) * TSS_IRQ_NUM * 3);
/*  left here if we need clocks
    qemu_fdt_setprop_cell(ms->fdt, nodename, "clocks", vms->clock_phandle);
    qemu_fdt_setprop_string(ms->fdt, nodename, "clock-names", "apb_pclk");
*/
        break;
    }
    case TSS_IRQ_BE_INTC_RISCV_PLIC:
    {
        uint32_t *intr = g_new(uint32_t, TSS_IRQ_NUM);

        qemu_fdt_setprop_cell(ms->fdt, nodename, "interrupt-parent",
                              tss_machine_settings.irq_chip_phandle);

        for (int i = 0; i < TSS_IRQ_NUM; i++) {
            intr[i] = cpu_to_be32(irq + i);
        }
        qemu_fdt_setprop(ms->fdt, nodename, "interrupts", intr,
                         sizeof(uint32_t) * TSS_IRQ_NUM);
        g_free(intr);
        break;
    }
    default:
        g_assert_not_reached();
    }

    g_free(nodename);
}


static void tss_irq_be_update(TSS_IRQ_BEState *s, int irq, uint32_t value, const char *caller);


// Callback called when IRQ autoclear timer expires
static void irq_1_timeout(void *opaque) {
    TssIrqBEStruct *tis = (TssIrqBEStruct *)opaque;
    tss_log_irq_be(TSS_LOG_DEBUG, "TSS_IRQ_DEBUG: IRQ %d Clear\n", tis->irq);
    tss_log_irq_be(TSS_LOG_DEBUG, "TSS_IRQ_DEBUG: Now Pointer %p\n", tis->s);

    // probably locking bql is not needed here
    tss_irq_be_update(tis->s, tis->irq, 0, "irq_1timeout");

    free(tis);
}

static void *tss_irq_be_wait1(void *ptr ) {
    TssIrqBEStruct *tis = (TssIrqBEStruct *)ptr;
    _Thread_local static TssEndpoint *tss_irq_be_ep = NULL;
    uint32_t value;
    uint64_t offset;

    while(1) {
        if(tss == NULL) {
            sleep(1);
            continue;
        }
        if(tss_irq_be_ep == NULL && tss_machine_settings.irq_as > 0) {
            tss_log_irq_be(TSS_LOG_DEBUG, "Creating endpoint\n");
            tss_irq_be_ep = TssCreateEndpoint(tss_machine_settings.irq_as, 0, 1024, TSS_PRESENT | TSS_WRITABLE | TSS_NOTIFICATIONS);
            tss_log_irq_be(TSS_LOG_DEBUG, "TSS_IRQ_EP created\n");
            sleep(1);
        }

        if(tss_irq_be_ep != NULL) {
            TssTransaction *irq_t = TssWaitAndGetTransaction(tss_irq_be_ep);
            if(irq_t == NULL) {
                tss_log_irq_be(TSS_LOG_DEBUG, "NULL transaction received, sleeping for a second\n");
                sleep(1);
                continue;    
            }
            tss_log_irq_be(TSS_LOG_DEBUG, "Got IRQ!\n");
            tss_log_irq_be(TSS_LOG_DEBUG, " Base Addr: 0x%lx\n", irq_t->baseAddress);
            tss_log_irq_be(TSS_LOG_DEBUG, " Offset: 0x%lx\n", irq_t->offset);
            tss_log_irq_be(TSS_LOG_DEBUG, " Size: %ld\n", irq_t->lengthBytes);
            tss_log_irq_be(TSS_LOG_DEBUG, " Value0: 0x%lx\n", irq_t->value[0]);

            if(irq_t->value[0]) {
                value = 1;
                tis->s->irq_reg[irq_t->offset] = 1;
            } else {
                value = 0;
                tis->s->irq_reg[irq_t->offset] = 0;
            }
            offset = irq_t->offset;
            irq_t->deltaTime = TssGetCurrentTime() - irq_t->initialTime;
            TssTargetEndTransaction(irq_t);
            irq_t = NULL;

            // bql locking is needed here
            bql_lock();
            tss_irq_be_update(tis->s, offset, value, "tss_irq_be_wait1");
            bql_unlock();

            // Autoclear starts here
            if(tss_machine_settings.irq_autoclear) {
                TssIrqBEStruct *tis2 = (TssIrqBEStruct *)malloc(sizeof(TssIrqBEStruct));
                tis2->s =  tis->s;
                tis2->irq = offset;

                tss_log_irq_be(TSS_LOG_DEBUG, "Autoclear in %ld ms\n", tss_machine_settings.irq_autoclear);
                tss_log_irq_be(TSS_LOG_DEBUG, "Pointer %p\n", tis->s);

                QEMUTimer *irq1_timer = timer_new_ms(QEMU_CLOCK_VIRTUAL, irq_1_timeout, tis2);
                int64_t now = qemu_clock_get_ms(QEMU_CLOCK_VIRTUAL);
                timer_mod(irq1_timer, now + tss_machine_settings.irq_autoclear);
            } else {
                tss_log_irq_be(TSS_LOG_DEBUG, "NO Autoclear\n");
            }
        }
    }
    return NULL;
}


static void tss_irq_be_update(TSS_IRQ_BEState *s, int irq, uint32_t value, const char *caller)
{
    tss_log_irq_be(TSS_LOG_DEBUG, "qemu_set_irq called by %s: %d %d\n", caller, irq, value);
    tss_log_irq_be(TSS_LOG_DEBUG, "QEMU IRQ num: %d\n", s->irq[irq]->n);
    qemu_set_irq(s->irq[irq], value);
}


static uint64_t tss_irq_be_read(void *opaque, hwaddr offset,
                           unsigned size)
{
    TSS_IRQ_BEState *s = (TSS_IRQ_BEState *)opaque;

    // return "component code"
    if(offset == 0xFFC)
        return 0x07550002;

    if(offset > TSS_IRQ_NUM) {
        return 0;
    }

    return s->irq_reg[offset];
}

static void tss_irq_be_write(void * opaque, hwaddr offset,
                        uint64_t value, unsigned size)
{
    TSS_IRQ_BEState *s = (TSS_IRQ_BEState *)opaque;

    if(offset > TSS_IRQ_NUM) {
        return;
    }

    if(value) {
        s->irq_reg[offset] = 1;
    } else {
        s->irq_reg[offset] = 0;
    }

    tss_irq_be_update(s, offset, value, "tss_irq_be_write");
}

static const MemoryRegionOps tss_irq_be_ops = {
    .read = tss_irq_be_read,
    .write = tss_irq_be_write,
    .endianness = DEVICE_NATIVE_ENDIAN,
};

static void tss_irq_be_init(Object *obj)
{
    TSS_IRQ_BEState *s = TSS_IRQ_BE(obj);

    tss_irq_state = TSS_IRQ_BE(obj);

    SysBusDevice *dev = SYS_BUS_DEVICE(obj);

    memory_region_init_io(&s->iomem, obj, &tss_irq_be_ops, s, "tss-irq-be", 0x1000);
    sysbus_init_mmio(dev, &s->iomem);
    for(int i=0; i< TSS_IRQ_NUM; i++) {
        sysbus_init_irq(dev, &s->irq[i]);
    }

    tss_log_irq_be(TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
}


static void tss_irq_be_realizefn(DeviceState *dev, Error **errp)
{
    TssIrqBEStruct *params = (TssIrqBEStruct *)malloc(sizeof(TssIrqBEStruct));

    params->s = TSS_IRQ_BE(dev);

    if(tss_machine_settings.irq_as > 0) {
        tss_bridge_startup();
        pthread_create(&tss_irq_info.thread, NULL, tss_irq_be_wait1, (void *) params);
    }
    else {
        tss_log_irq_be(TSS_LOG_WARNING, "TSS IRQ Backend not started: tss-irq-as was 0\n");
    }

    tss_log_irq_be(TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
}

static void tss_irq_be_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = &tss_irq_be_realizefn;

    tss_log_irq_be(TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
}

static const TypeInfo tss_irq_be_info = {
    .name          = TYPE_TSS_IRQ_BE,
    .parent        = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(TSS_IRQ_BEState),
    .instance_init = tss_irq_be_init,
    .class_init    = tss_irq_be_class_init,
};

static void tss_irq_be_register_types(void)
{
    type_register_static(&tss_irq_be_info);
    tss_log_irq_be(TSS_LOG_INFO, "%s done\n", __PRETTY_FUNCTION__);
}

type_init(tss_irq_be_register_types)
