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
 * @file tss-bridge-common.h
 * @brief Common functions for TSS Bridge in QEMU
 * @authors Panu-Kristian Poiksalo, Jari L Makinen
 */


#ifndef TSS_BRIDGE_COMMON_H
#define TSS_BRIDGE_COMMON_H

#include <stdint.h>
#include <stdbool.h>
#include <linux/limits.h>

typedef enum TssIrqBeIntcKind
{
  TSS_IRQ_BE_INTC_ARM_GIC,
  TSS_IRQ_BE_INTC_RISCV_PLIC,
} TssIrqBeIntcKind;

typedef struct TSSMachineSettings {
    uint64_t irq_as;         // TSS address space for IRQ
    uint64_t irq_autoclear;  // autoclear setting for IRQ, 0 = no autoclear, 1 = autoclear
    char tss_devmem_output_file[PATH_MAX];
    uint64_t tss_boot_addr;  // address where memorybootable kernel entry address can be read
    TssIrqBeIntcKind irq_chip_kind; // irq controller type
    uint32_t irq_chip_phandle; // devictree phandle for irq_chip
} TSSMachineSettings;

extern TSSMachineSettings tss_machine_settings;

void tss_bridge_startup(void);

int register_tss_memory_region(uint64_t ioaddr_space, uint64_t ioaddr, uint64_t iosize,
                               uint64_t map_addr, const char *name);

int tss_devmem_output(uint64_t addr, int width, uint64_t value);
void tss_devmem_output_exit(void);

#endif // TSS_BRIDGE_COMMON_H
