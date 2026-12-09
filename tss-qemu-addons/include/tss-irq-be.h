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
 * @file tss-irq-be.h
 * @brief tss_irq_be - tss_irq_backend (clone from pl031 rtc code)
 * @author Jari L Makinen
 */

#ifndef TSS_IRQ_BE_H
#define TSS_IRQ_BE_H

#include "hw/sysbus.h"
#include "qemu/timer.h"
#include "qom/object.h"

#include "tss-bridge-common.h"

#define TYPE_TSS_IRQ_BE "tss-irq-be"
OBJECT_DECLARE_SIMPLE_TYPE(TSS_IRQ_BEState, TSS_IRQ_BE)

#define TSS_IRQ_NUM 128    // The default number of IRQs in aarch64 virt gic is 256
#define TSS_IRQ_START 128  // TSS IRQs start from number 128

struct TSS_IRQ_BEState {
    SysBusDevice parent_obj;

    MemoryRegion iomem;
    QEMUTimer *timer;
    qemu_irq irq[TSS_IRQ_NUM];
    uint8_t  irq_reg[TSS_IRQ_NUM];
};

void create_tss_irq_be(void *vms, hwaddr base, hwaddr size, int irq,
                       DeviceState *irqchip);

#endif // TSS_IRQ_BE_H
