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
 * @file tss-pci-dev.h
 * @brief TSS PCI Device
 * @author Jari L Makinen, Hans Akerlund
 */

#ifndef TSS_PCI_DEV_H
#define TSS_PCI_DEV_H

#include "qemu/osdep.h"
#include "hw/pci/pci_device.h"
#include "hw/qdev-properties.h"
#include "qemu/event_notifier.h"
#include "qemu/module.h"
#include "sysemu/kvm.h"
#include "qom/object.h"  // KiB

#include "qapi/visitor.h"
#include "qapi/error.h"
#include "hw/core/cpu.h"
#include "qemu/units.h"
#include "hw/pci/msi.h"
#include "hw/pci/msix.h"

#include "tss-bridge-common.h"
#include "tss-bridge.h"
#include <tssunsafe.h>

#define TSS_PCI_MSIX_SIZE   (16 * KiB) // * 2 * 2
#define TSS_PCI_MSIX_TABLE  0x0000
#define TSS_PCI_MSIX_PBA    0x2000 // * 2 * 2

// default settings
#define TSS_VENDOR_ID 0x13B8  // == Nokia
#define TSS_DEVICE_ID 0x0755  // == TSS
#define TSS_REVISION_ID 0x00
#define TSS_PCI_CLASS_ID PCI_CLASS_OTHERS;

#define TSS_BIT_BAR_TYPE_32  0
#define TSS_BIT_BAR_TYPE_64  1
#define TSS_BIT_BAR_TYPE_PIO 2

#define TSS_BAR_TYPE_32 TSS_BIT(TSS_BIT_BAR_TYPE_32)
#define TSS_BAR_TYPE_64 TSS_BIT(TSS_BIT_BAR_TYPE_64)
#define TSS_BAR_TYPE_PIO TSS_BIT(TSS_BIT_BAR_TYPE_PIO)


// For IRQ Listener Thread
typedef struct TssPCIIrqInfo {
    pthread_t thread;
    void (*func)(void *);
} TssPCIIrqInfo;


typedef enum {
    TSS_PCI_NONE,
    TSS_PCI_MMIO32,
    TSS_PCI_PIO,
    TSS_PCI_MSIX32,
    TSS_PCI_MMIO64,
    TSS_PCI_MSIX64,
    TSS_PCI_GAP,
} TSSMemoryRegionType;

typedef enum {
    TSS_IRQ_NONE = 0,
    TSS_IRQ_1,
    TSS_IRQ_2,
    TSS_IRQ_3,
    TSS_IRQ_4,
    TSS_IRQ_MSI = 100,
    TSS_IRQ_MSIX = 101,
} TSSPCIIRQType;

typedef struct TSSMemoryRegion {
    TSSMemoryRegionType type; //  = TSS_PCI_NONE;
    uint64_t ioaddr_space;
    uint64_t ioaddr;
    uint64_t mapaddr;
    uint64_t iosize;
    uint64_t gap;             // = extra space between TSS address and next bar
                              // iosize + gap = region size;
    uint64_t totalSize;
    uint64_t startaddr;
    char epbases[256];
    uint64_t vectors;

    MemoryRegion region;
} TSSMemoryRegion;

typedef struct TSSPCIDevState {
    /*< private >*/
    PCIDevice parent_obj;
    /*< public >*/
    MemoryRegion BAR[6];
    TSSMemoryRegion sBAR[6][3];
    uint64_t sBARsize[6];
    int num_regions[6];

    int current;

    uint64_t membar_size;

    uint64_t debug;
// IRQ
    TSSPCIIRQType irq;
    uint64_t irq_as;
    uint64_t irq_baseAddr;
    uint64_t irq_vectors;  // MSI-X vectors

    pthread_t thread;
} TSSPCIDevState;

typedef struct TssPCIIrqBEStruct {
    TSSPCIIRQType irq;
    uint64_t irq_as;
    uint64_t irq_baseAddr;
    TSSPCIDevState *s;
} TssPCIIrqBEStruct;


#define TYPE_TSS_PCI_DEV "tss-pci-dev"

OBJECT_DECLARE_SIMPLE_TYPE(TSSPCIDevState, TSS_PCI_DEV)

    ;  // for emacs indentation


#endif // TSS_PCI_DEV_H
