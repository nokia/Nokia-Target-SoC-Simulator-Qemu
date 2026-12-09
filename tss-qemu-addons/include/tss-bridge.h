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
 * @file tss-bridge.h
 * @brief Nokia TSS QEMU I/O Bridge
 * @authors Panu-Kristian Poiksalo, Jari L Makinen, Oskari Heinonen
 */

#ifndef TSS_BRIDGE_H
#define TSS_BRIDGE_H

#include "hw/sysbus.h"
#include "tss-dtb-util.h"

typedef struct TSSBridgeState {
  /* < private > */
    SysBusDevice parent_obj;
  /* < public > */
    MemoryRegion iomem1;
    uint64_t ioaddr;
    uint64_t ioaddr_space;
    uint64_t mapaddr;
    uint64_t iosize;
    uint64_t debug;
    char name[256];
    uint64_t generate_dtb;
    DtbProps dtb_props;
    bool atomic_wide;
} TSSBridgeState;

#define TYPE_TSS_BRIDGE "tss-bridge"
#define TSS_BRIDGE(obj) OBJECT_CHECK(TSSBridgeState, (obj), TYPE_TSS_BRIDGE)

#define TSS_BRIDGE_DEFAULT_DTB_COMPAT "nokia,tss_bridge"

typedef enum {
    NOT_WIDE,
    FIRST_MEMORY_ACCESS,
    SECOND_MEMORY_ACCESS,
} WideTrStage;

// Struct to store the state of a wide transaction over multiple calls to iowrite/ioread
typedef struct WideTrCtx {
    WideTrStage stage;
    uint64_t first_value;
    uint64_t initial_offset;
    uint64_t initial_time;
} WideTrCtx;

extern _Thread_local int tss_bus_error_flag;

extern _Thread_local WideTrCtx wide_tr_ctx;

#endif // TSS_BRIDGE_H
