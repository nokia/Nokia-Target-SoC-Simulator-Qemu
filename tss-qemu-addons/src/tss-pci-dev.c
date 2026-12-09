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
 * @file tss-pci-dev.c
 * @brief TSS PCI Device
 * @author Jari L Makinen, Hans Akerlund
 */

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
#include "qemu/log.h"

#include "tss-bridge-common.h"
#include "tss-bridge.h"
#include <tssunsafe.h>
#include "tss-pci-util.h"
#include "tss-log.h"
#include "hw/pci/pcie_aer.h"

#define TSS_MMIO_MSIX_PARAMS 8
#define TSS_PCI_MSIX_SIZE    (1024 * KiB)
#define TSS_PCI_MSIX_TABLE  0x0000
#define TSS_PCI_MSIX_PBA    0x8000

// default settings
#define TSS_VENDOR_ID 0x13B8  // == Nokia
#define TSS_DEVICE_ID 0x0755  // == TSS
#define TSS_REVISION_ID 0x00
#define TSS_PCI_CLASS_ID PCI_CLASS_OTHERS;
#define TSS_PCIE_CAP_OFFSET 0x60   // Start of PCIe Capability space
#define TSS_PCIE_AER_OFFSET 0x100  // Start of PCIe Extended Capability space; AER must be in extended config space (offset >= 0x100)


static PCIDeviceClass *k_ptr;

_Thread_local TssUnsafeTransaction *tr_pci = NULL;

typedef enum {
  TSS_BAR_TYPE_NONE,
  TSS_BAR_TYPE_32,
  TSS_BAR_TYPE_64,
  TSS_BAR_TYPE_64_RESERVED,
  TSS_BAR_TYPE_PIO,
} TSSBarType;

typedef enum {
    TSS_PCI_NONE,
    TSS_PCI_MMIO32,
    TSS_PCI_PIO,
    TSS_PCI_MSIX32,
    TSS_PCI_MMIO64,
    TSS_PCI_MSIX64,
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

#define REGION_NAME_SIZE 50
typedef struct TSSMemoryRegion {
    TSSMemoryRegionType type;
    MemoryRegion region;
    char region_name[REGION_NAME_SIZE];
    uint64_t ioaddr_space;
    uint64_t ioaddr;
    uint64_t mapaddr;
    uint64_t iosize;
    uint64_t start_addr;
} TSSMemoryRegion;

#define NUM_SUBREGIONS 3
typedef struct TSSParentRegion {
    TSSBarType bar_type;
    MemoryRegion region;
    TSSMemoryRegion subregion[NUM_SUBREGIONS];
    uint64_t num_subregions;
    uint64_t total_size;
    char region_name[REGION_NAME_SIZE];
} TSSParentRegion;

typedef struct TssIrqConf {
    TSSPCIIRQType irq;
    uint64_t addr_space;
    uint64_t base_addr;
    uint64_t num_vectors;
    uint64_t msix_region_size;
} TssIrqConf;

#define DMA_TO_DEVICE   0
#define DMA_FROM_DEVICE 1
#define DMA_DIR(cmd) ((cmd) & DMA_FROM_DEVICE)

#define DMA_RUN   (1<<29)
#define DMA_ERROR (1<<30)
#define DMA_DONE  (1<<31)
typedef struct DmaTransaction {
    uint64_t direction;
    uint64_t iova;
    char buffer_name[sizeof(uint64_t)];
    uint64_t buffer_offset;
    uint64_t size;
} DmaTransaction;

typedef struct DmaState {
  dma_addr_t iova;
  dma_addr_t buffer_addr;
  dma_addr_t count;
  dma_addr_t cmd;
} DmaState;

typedef struct TssDmaConf {
  uint64_t addr_space;
  uint64_t base_addr;
  pthread_t thread;
  DmaState state;
} TssDmaConf;

typedef struct TSSPCIDevState TSSPCIDevState;

typedef struct {
  TSSPCIDevState *dev;
  int bar_idx;
  int subregion_idx;
} TSSPCIDevBARIoContext;

#define NUM_BARS 6
typedef struct TSSPCIDevState {
    /*< private >*/
    PCIDevice parent_obj;
    /*< public >*/

    TSSParentRegion BAR[NUM_BARS];
    TSSPCIDevBARIoContext *bar_io_ctx[NUM_BARS][NUM_SUBREGIONS];

    uint64_t debug;
    TssIrqConf irq;
    TssDmaConf *dma;

    pthread_t thread;

    char name[256];
} TSSPCIDevState;

#define NOT_ADDED_TO_TSSAPI 1

#define TYPE_TSS_PCI_DEV "tss-pci-dev"

OBJECT_DECLARE_SIMPLE_TYPE(TSSPCIDevState, TSS_PCI_DEV)

    ;  // for emacs indentation

static void
tss_mark_all_vectors_used(TSSPCIDevState *s, int num_vectors)
{
    int i;
    for (i = 0; i < num_vectors; i++) {
        msix_vector_use(PCI_DEVICE(s), i);
    }
}

static void *tss_pci_irq_be_wait(void *ptr ) {
    TSSPCIDevState *s = (TSSPCIDevState *)ptr;
    _Thread_local static TssEndpoint *tss_irq_be_ep = NULL;
    uint64_t irq_value;
    while(1) {
        if(tss == NULL) {
            sleep(1);
            continue;
        }
        if(tss_irq_be_ep == NULL && s->irq.irq > 0) {
            tss_irq_be_ep = TssCreateEndpoint(s->irq.addr_space,
                               s->irq.base_addr,
                               2,
                               TSS_PRESENT | TSS_WRITABLE | TSS_NOTIFICATIONS);
            tss_log_dev(s, TSS_LOG_DEBUG, "Creating IRQ endpoint\n");
        }

        if(tss_irq_be_ep != NULL) {
            TssTransaction *irq_t = TssWaitAndGetTransaction(tss_irq_be_ep);

            if(irq_t != NULL) {
                tss_log_dev(s, TSS_LOG_DEBUG, "Got IRQ!\n");
                tss_log_dev(s, TSS_LOG_DEBUG, "  Base Addr: 0x%lx\n", irq_t->baseAddress);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Offset: 0x%lx\n", irq_t->offset);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Size: %ld\n", irq_t->lengthBytes);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Value[0]: 0x%lx\n", irq_t->value[0]);
                irq_value = irq_t->value[0];
                TssTargetEndTransaction(irq_t);
            } else {
                continue;
            }

            if(irq_value) {
                tss_log_dev(s, TSS_LOG_DEBUG, "raise IRQ\n");
                bql_lock();
                pci_set_irq(&s->parent_obj, 1);
                bql_unlock();
            } else {
                tss_log_dev(s, TSS_LOG_DEBUG, "lower IRQ\n");
                bql_lock();
                pci_set_irq(&s->parent_obj, 0);
                bql_unlock();
            }
        }
    }
    return NULL;
}



static void *tss_pci_msix_be_wait(void *ptr ) {
    TSSPCIDevState *s = (TSSPCIDevState *)ptr;
    _Thread_local static TssEndpoint *tss_irq_be_ep = NULL;

    while(1) {
        if(tss == NULL) {
            sleep(1);
            continue;
        }
        if(tss_irq_be_ep == NULL && s->irq.irq > 0) {
            tss_irq_be_ep = TssCreateEndpoint(s->irq.addr_space,
                               s->irq.base_addr,
                               s->irq.num_vectors,
                               TSS_PRESENT | TSS_WRITABLE | TSS_NOTIFICATIONS);
            tss_log_dev(s, TSS_LOG_DEBUG, "Creating MSI-X endpoint\n");
        }

        if(tss_irq_be_ep != NULL) {
            TssTransaction *irq_t = TssWaitAndGetTransaction(tss_irq_be_ep);
            if(irq_t != NULL) {
                tss_log_dev(s, TSS_LOG_DEBUG, "Got MSI-X IRQ!\n");
                tss_log_dev(s, TSS_LOG_DEBUG, "  Base Addr: 0x%lx\n", irq_t->baseAddress);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Offset (= Vector) 0x%lx\n", irq_t->offset);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Size: %ld\n", irq_t->lengthBytes);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Value[0] (= Address): 0x%lx\n", irq_t->value[0]);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Value[1] (= Data): 0x%lx\n", irq_t->value[1]);

                msix_set_mask(&s->parent_obj, irq_t->offset, false);
                msix_notify(&s->parent_obj, irq_t->offset);

                TssTargetEndTransaction(irq_t);
            }
        }
    }
    return NULL;
}

static void *tss_pci_msi_be_wait(void *ptr ) {
    Error *err = NULL;
    TSSPCIDevState *s = (TSSPCIDevState *)ptr;
    _Thread_local static TssEndpoint *tss_irq_be_ep = NULL;

    while(1) {
        if(tss == NULL) {
            sleep(1);
            continue;
        }
        if(tss_irq_be_ep == NULL && s->irq.irq > 0) {
            tss_irq_be_ep = TssCreateEndpoint(s->irq.addr_space,
                               s->irq.base_addr,
                               0x1024,
                               TSS_PRESENT | TSS_WRITABLE | TSS_NOTIFICATIONS);
            tss_log_dev(s, TSS_LOG_DEBUG, "Creating MSI endpoint\n");
        }

        if(tss_irq_be_ep != NULL) {
            TssTransaction *irq_t = TssWaitAndGetTransaction(tss_irq_be_ep);
            if(irq_t != NULL) {
                tss_log_dev(s, TSS_LOG_DEBUG, "Got MSI IRQ!\n");
                tss_log_dev(s, TSS_LOG_DEBUG, "  Base Addr: 0x%lx\n", irq_t->baseAddress);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Offset (= Vector) 0x%lx\n", irq_t->offset);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Size: %ld\n", irq_t->lengthBytes);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Value[0] (= Address): 0x%lx\n", irq_t->value[0]);
                tss_log_dev(s, TSS_LOG_DEBUG, "  Value[1] (= Data): 0x%lx\n", irq_t->value[1]);

                msi_set_mask(&s->parent_obj, irq_t->offset, false, &err);
                msi_notify(&s->parent_obj, irq_t->offset);

                TssTargetEndTransaction(irq_t);
            }
        }
    }
    return NULL;
}

static void fire_dma(TSSPCIDevState *pcidmadev)
{
    MemTxResult result= MEMTX_ERROR;
    DmaState *dma = &pcidmadev->dma->state;
    dma->cmd &= ~(DMA_DONE | DMA_ERROR);

    if(dma->cmd & DMA_RUN) {
        if(DMA_DIR(dma->cmd) == DMA_FROM_DEVICE) {
            tss_log_dev(pcidmadev, TSS_LOG_TRACE, "Transfer Data from EP to RC\n");
            tss_log_dev(pcidmadev, TSS_LOG_TRACE, "pci_dma_write: src: %lx, dst: %lx, cnt: %ld, cmd: %lx\n", dma->buffer_addr, dma->iova, dma->count, dma->cmd);
            result = pci_dma_write(&pcidmadev->parent_obj,
                                  dma->iova,
                                  (void*)dma->buffer_addr,
                                  dma->count);
        } else {
            tss_log_dev(pcidmadev, TSS_LOG_TRACE, "Transfer Data from RC to EP\n");
            tss_log_dev(pcidmadev, TSS_LOG_TRACE, "pci_dma_read: src: %lx, dst: %lx, cnt: %ld, cmd: %lx\n", dma->iova, dma->buffer_addr, dma->count, dma->cmd);
            result = pci_dma_read(&pcidmadev->parent_obj,
                                  dma->iova,
                                  (void*)dma->buffer_addr,
                                  dma->count);
        }
        dma->cmd &= ~(DMA_RUN);
    }

    if(result != MEMTX_OK) {
      dma->cmd |= (DMA_ERROR);
    }
    dma->cmd |= (DMA_DONE);
}

static void *tss_dma_thread_entry(void *ptr) {
    uint64_t device_addr = 0;
    TSSPCIDevState *s = (TSSPCIDevState *)ptr;
    DmaState *dma = &s->dma->state;
    tss_log_dev(s, TSS_LOG_DEBUG, "DMA thread STARTED!\n");

    while(!TssIsConnected()) {
        tss_log_dev(s, TSS_LOG_DEBUG, "Waiting for TSS bridge to open...\n");
        sleep(1);
    }

    TssEndpoint *tss_endpoint = TssCreateEndpoint(s->dma->addr_space,
                                                  s->dma->base_addr,
                                                  1,
                                                  TSS_WRITABLE | TSS_NOTIFICATIONS);
    if(tss_endpoint == NULL) {
        return NULL;
    }

    while(1) {
        device_addr = 0;
        TssTransaction *tss_transaction = TssWaitAndGetTransaction(tss_endpoint);
        DmaTransaction *dma_transaction = (DmaTransaction*)tss_transaction->value;
        char *mem_name = (char*)&dma_transaction->buffer_name;
        tss_log_dev(s, TSS_LOG_TRACE, "DmaTransaction\n"       \
                         "--direction: %lu (%s)\n"\
                         "--iova: 0x%lx\n"        \
                         "--device mem: %s\n"     \
                         "--device offset: %lu\n" \
                         "--size: %lu\n", dma_transaction->direction, dma_transaction->direction&DMA_FROM_DEVICE ? "from device" : "to device", dma_transaction->iova, mem_name, dma_transaction->buffer_offset, dma_transaction->size);

        if(mem_name) {
            device_addr = (uint64_t)TssGetSharedMemoryPtrByName(mem_name);
        }

        if(device_addr) {
            dma->count = dma_transaction->size;
            dma->iova = dma_transaction->iova;
            dma->buffer_addr = device_addr + dma_transaction->buffer_offset;
            dma->cmd = DMA_RUN | dma_transaction->direction;
            fire_dma(s);
        }
        if(dma->cmd & DMA_ERROR || !device_addr) {
            TssSetTransactionError(tss_transaction, 0);
        }
        TssTargetEndTransaction(tss_transaction);
    }
    return NULL;
}

static void
tss_pcidev_reset(TSSPCIDevState *s)
{
    // placeholder for reset functionality
}


static uint64_t
tss_pcidev_mmio_read_any(void *opaque, hwaddr addr, unsigned size)
{
    TSSPCIDevBARIoContext *bar_io_ctx = (TSSPCIDevBARIoContext*)opaque;
    TSSPCIDevState *s = bar_io_ctx->dev;

    TSSMemoryRegion* subregion = &s->BAR[bar_io_ctx->bar_idx].subregion[bar_io_ctx->subregion_idx];

    tss_log_dev(s, TSS_LOG_DEBUG, "%s: %ld 0x%lx : %d\n", __PRETTY_FUNCTION__,
            subregion->ioaddr_space, subregion->ioaddr + addr, size);

    if(!tr_pci) {
        tr_pci = TssUnsafeCreateTransaction();
    }

    tr_pci->addressSpace = subregion->ioaddr_space;
    tr_pci->baseAddress = subregion->ioaddr;
    tr_pci->lengthBytes = size;
    tr_pci->offset = addr;
    tr_pci->o.flags = TSS_PRESENT | TSS_OPEN | TSS_READABLE;
    tr_pci->axi_id = current_cpu->cpu_index;
    tss_log_dev(s, TSS_LOG_DEBUG, "AddressSpace: %ld\n", tr_pci->addressSpace);
    tss_log_dev(s, TSS_LOG_DEBUG, " BaseAddress: 0x%lx\n", tr_pci->baseAddress);
    tss_log_dev(s, TSS_LOG_DEBUG, "      Offset: 0x%lx\n", tr_pci->offset);
    tss_log_dev(s, TSS_LOG_DEBUG, " LengthBytes: 0x%lx\n", tr_pci->lengthBytes);

    int ret_val = TssUnsafePostTransaction(tr_pci, TSS_BLOCKING);

    if((tr_pci->o.flags & (1 << TSS_BIT_ERROR)) || (ret_val != S_OK)) {
        tss_bus_error_flag = 1;
    }

    return tr_pci->value[0];
}

static void
tss_pcidev_mmio_write_any(void *opaque, hwaddr addr, uint64_t val, unsigned size)
{
    TSSPCIDevBARIoContext *bar_io_ctx = (TSSPCIDevBARIoContext*)opaque;
    TSSPCIDevState *s = bar_io_ctx->dev;
    int bar_idx =bar_io_ctx->bar_idx;
    int subregion_idx = bar_io_ctx->subregion_idx;
    TSSMemoryRegion* subregion = &s->BAR[bar_idx].subregion[subregion_idx];

    tss_log_dev(s, TSS_LOG_DEBUG, "%s: %ld 0x%lx : %d  -> 0x%lx\n", __PRETTY_FUNCTION__,
            subregion->ioaddr_space, subregion->ioaddr + addr, size, val);

    if(!tr_pci) {
        tr_pci = TssUnsafeCreateTransaction();
    }

    tr_pci->addressSpace = subregion->ioaddr_space;
    tr_pci->baseAddress = subregion->ioaddr;
    tr_pci->lengthBytes = size;
    tr_pci->offset = addr;
    tr_pci->o.flags = TSS_PRESENT | TSS_OPEN | TSS_WRITABLE;
    tr_pci->axi_id = current_cpu->cpu_index;
    tr_pci->value[0] = val;

    int ret_val = TssUnsafePostTransaction(tr_pci, TSS_BLOCKING);

    if((tr_pci->o.flags & (1 << TSS_BIT_ERROR)) || (ret_val != S_OK)) {
       tss_bus_error_flag = 1;
    }
}

// MMIO can do up to 64-bit accesses
static const MemoryRegionOps mmio_ops = {
  .read = tss_pcidev_mmio_read_any,
  .write = tss_pcidev_mmio_write_any,
  .endianness = DEVICE_LITTLE_ENDIAN,
  .impl = {
    .min_access_size = 1,
    .max_access_size = 8,
  },
  .valid = {
    .min_access_size = 1,
    .max_access_size = 8,
  },
};

// ARM64 doesn't have PIO, as far as I know, in x86 PIO can do up to 32-bit accesses
// So, limit PIO accesses to 32-bit
static const MemoryRegionOps pio_ops = {
  .read = tss_pcidev_mmio_read_any,
  .write = tss_pcidev_mmio_write_any,
  .endianness = DEVICE_LITTLE_ENDIAN,
  .impl = {
    .min_access_size = 1,
    .max_access_size = 8,
  },
  .valid = {
    .min_access_size = 1,
    .max_access_size = 4,
  },
};

static void tss_pcidev_realize(PCIDevice *pci_dev, Error **errp)
{
    int ret;
    uint8_t attributes = 0;
    uint8_t *pci_conf = pci_dev->config;
    TSSPCIDevState *s = TSS_PCI_DEV(pci_dev);

    const char *device_id = s->parent_obj.qdev.id;  // 'id' property from command line
    static uint32_t num_devices_created = 0;
    bool use_auto_id = false;

    tss_bridge_startup();

    if(!device_id || strlen(device_id) == 0) {
        use_auto_id = true;
        // if no id given, create a dummy unique one
        char auto_device_id[32];
        snprintf(auto_device_id, sizeof(auto_device_id), "tss-pci-dev.%u", num_devices_created++);
        
        s->parent_obj.qdev.id = g_strdup(auto_device_id);
        device_id = s->parent_obj.qdev.id;
    }
    strncpy(s->name, s->parent_obj.qdev.id, sizeof(s->name) - 1);
    s->name[sizeof(s->name) - 1] = '\0';

    if (use_auto_id) {
        tss_log_dev(s, TSS_LOG_INFO, "No 'id' property given from command line, using auto-generated id: %s\n", device_id);
    }

    // Initialize PCIe endpoint capability first (required for AER)
    ret = pcie_endpoint_cap_init(pci_dev, TSS_PCIE_CAP_OFFSET);
    if (ret < 0) {
        tss_log_dev(s, TSS_LOG_ERROR, "pcie_endpoint_cap_init failed\n");
        error_setg(errp, "Failed to initialize PCIe capability");
        return;
    }

    // Initialize device error capability
    pcie_cap_deverr_init(pci_dev);

    tss_log_dev(s, TSS_LOG_DEBUG, "Create BAR regions\n");
    for(int bar=0; bar < NUM_BARS; bar++) {
        attributes = 0;
        if(s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE) {
            tss_log_dev(s, TSS_LOG_DEBUG, "BAR %d not defined\n", bar);
            continue;
        }
        snprintf(s->BAR[bar].region_name, REGION_NAME_SIZE, "%s_%d", device_id, bar);
        tss_log_dev(s, TSS_LOG_DEBUG, "BAR %d name: '%s' size: 0x%lx\n", bar, s->BAR[bar].region_name, s->BAR[bar].total_size);
        memory_region_init(&s->BAR[bar].region,
                            OBJECT(s),
                            s->BAR[bar].region_name,
                            s->BAR[bar].total_size);

        for(int subregion_idx=0; subregion_idx < s->BAR[bar].num_subregions; subregion_idx++) {
            switch(s->BAR[bar].subregion[subregion_idx].type) {
                case TSS_PCI_NONE:
                    continue;
                    break;
                case TSS_PCI_MMIO64:
                    attributes = PCI_BASE_ADDRESS_MEM_TYPE_64;
                    // fall through
                case TSS_PCI_MMIO32:
                    snprintf(s->BAR[bar].subregion[subregion_idx].region_name, REGION_NAME_SIZE, "%s_mmio%s_%d-%d", device_id, s->BAR[bar].subregion[subregion_idx].type == TSS_PCI_MMIO32 ? "32" : "64", bar, subregion_idx);
                    attributes |= PCI_BASE_ADDRESS_SPACE_MEMORY;

                    s->bar_io_ctx[bar][subregion_idx] = g_new(TSSPCIDevBARIoContext, 1);
                    s->bar_io_ctx[bar][subregion_idx]->dev = s;
                    s->bar_io_ctx[bar][subregion_idx]->bar_idx = bar;
                    s->bar_io_ctx[bar][subregion_idx]->subregion_idx = subregion_idx;
                    memory_region_init_io(&s->BAR[bar].subregion[subregion_idx].region,
                                          OBJECT(s),
                                          &mmio_ops, s->bar_io_ctx[bar][subregion_idx],
                                          s->BAR[bar].subregion[subregion_idx].region_name,
                                          s->BAR[bar].subregion[subregion_idx].iosize);
                    memory_region_add_subregion(&s->BAR[bar].region,
                                                s->BAR[bar].subregion[subregion_idx].start_addr,
                                                &s->BAR[bar].subregion[subregion_idx].region);
                    break;
                case TSS_PCI_PIO:
                    attributes = PCI_BASE_ADDRESS_SPACE_IO;
                    snprintf(s->BAR[bar].subregion[subregion_idx].region_name, REGION_NAME_SIZE, "%s_pio_%d-%d", device_id, bar, subregion_idx);

                    s->bar_io_ctx[bar][subregion_idx] = g_new(TSSPCIDevBARIoContext, 1);
                    s->bar_io_ctx[bar][subregion_idx]->dev = s;
                    s->bar_io_ctx[bar][subregion_idx]->bar_idx = bar;
                    s->bar_io_ctx[bar][subregion_idx]->subregion_idx = subregion_idx;

                    memory_region_init_io(&s->BAR[bar].subregion[subregion_idx].region,
                                          OBJECT(s),
                                          &pio_ops, s->bar_io_ctx[bar][subregion_idx],
                                          s->BAR[bar].subregion[subregion_idx].region_name,
                                          s->BAR[bar].subregion[subregion_idx].iosize);
                    memory_region_add_subregion(&s->BAR[bar].region,
                                                s->BAR[bar].subregion[subregion_idx].start_addr,
                                                &s->BAR[bar].subregion[subregion_idx].region);
                break;

                case TSS_PCI_MSIX64:
                    attributes = PCI_BASE_ADDRESS_MEM_TYPE_64;
                    // fall through
                case TSS_PCI_MSIX32:
                    snprintf(s->BAR[bar].subregion[subregion_idx].region_name, REGION_NAME_SIZE, "%s_msix%s_%d-%d", device_id, s->BAR[bar].subregion[subregion_idx].type == TSS_PCI_MSIX32 ? "32" : "64", bar, subregion_idx);
                    attributes |= PCI_BASE_ADDRESS_SPACE_MEMORY;
                    memory_region_init(&s->BAR[bar].subregion[subregion_idx].region,
                                      OBJECT(s),
                                      s->BAR[bar].subregion[subregion_idx].region_name,
                                      s->irq.msix_region_size);
                    s->parent_obj.tss_msix_offset = s->BAR[bar].subregion[subregion_idx].start_addr;
                    int res = msix_init(PCI_DEVICE(s),
                                        s->irq.num_vectors,
                                        &s->BAR[bar].subregion[subregion_idx].region,
                                        bar,
                                        TSS_PCI_MSIX_TABLE,
                                        &s->BAR[bar].subregion[subregion_idx].region,
                                        bar,
                                        TSS_PCI_MSIX_PBA,
                                        0xA0,
                                        NULL);

                    if (res < 0) {
                        tss_log_dev(s, TSS_LOG_ERROR, "msix_init failed\n");
                    } else {
                        memory_region_add_subregion(&s->BAR[bar].region,
                                                    s->BAR[bar].subregion[subregion_idx].start_addr,
                                                    &s->BAR[bar].subregion[subregion_idx].region);
                        tss_mark_all_vectors_used(s, s->irq.num_vectors);
                    }

                    break;
                default:
                    assert(0);
                    break;
            }
            tss_log_dev(s, TSS_LOG_DEBUG, "Subregion %d name: '%s' size: 0x%lx\n", subregion_idx, s->BAR[bar].subregion[subregion_idx].region_name, s->BAR[bar].subregion[subregion_idx].iosize);
        }
        if(s->BAR[bar].num_subregions) {
            pci_register_bar(pci_dev, bar,
                            attributes,
                            &s->BAR[bar].region);
        }
    }


    switch(s->irq.irq) {
    case TSS_IRQ_1 ... TSS_IRQ_4:  // the traditional IRQs 1 to 4
        tss_log_dev(s, TSS_LOG_DEBUG, "setting IRQ line %d\n", s->irq.irq);
        pci_conf[PCI_INTERRUPT_PIN] = s->irq.irq;

        pthread_create(&s->thread, NULL, tss_pci_irq_be_wait, (void *)s);
        break;
    case TSS_IRQ_MSI:
        tss_log_dev(s, TSS_LOG_DEBUG, "setting MSI IRQ\n");
        pci_conf[PCI_INTERRUPT_PIN] = 0;
        ret = msi_init(PCI_DEVICE(s), 0, s->irq.num_vectors, true, false, NULL);
        if (ret) {
            tss_log_dev(s, TSS_LOG_ERROR, "msi_init failed\n");
        } else {
          pthread_create(&s->thread, NULL, tss_pci_msi_be_wait, (void *)s);
        }
        break;
    case TSS_IRQ_MSIX:
        tss_log_dev(s, TSS_LOG_DEBUG, "setting MSI-X IRQ\n");
        pci_conf[PCI_INTERRUPT_PIN] = 0;

        tss_log_dev(s, TSS_LOG_DEBUG, "irq_vectors = %ld\n", s->irq.num_vectors);
        pthread_create(&s->thread, NULL, tss_pci_msix_be_wait, (void *)s);

        break;
    case TSS_IRQ_NONE:
        tss_log_dev(s, TSS_LOG_DEBUG, "no IRQ\n");
        pci_conf[PCI_INTERRUPT_PIN] = 0;
        break;
    default:
        assert(0);
        break;
    }

    // Initialize PCIe AER (Advanced Error Reporting) capability
    ret = pcie_aer_init(PCI_DEVICE(s), PCI_ERR_VER, TSS_PCIE_AER_OFFSET, PCI_ERR_SIZEOF, errp);
    if (ret < 0) {
        tss_log_dev(s, TSS_LOG_ERROR, "pcie_aer_init failed\n");
    }

    if(s->dma) {
        pthread_create(&s->dma->thread, NULL, tss_dma_thread_entry, (void *)s);
    }

    tss_log_dev(s, TSS_LOG_INFO, "Device realized\n");
}

static void
tss_pcidev_uninit(PCIDevice *dev)
{
    pcie_aer_exit(dev);
    msi_uninit(dev);
}

static void tss_pcidev_write_config(PCIDevice *pci_dev, uint32_t addr, uint32_t val, int len)
{
    pci_default_write_config(pci_dev, addr, val, len);
    pcie_aer_write_config(pci_dev, addr, val, len);
}

static void qdev_tss_pcidev_reset(DeviceState *dev)
{
    TSSPCIDevState *s = TSS_PCI_DEV(dev);
    tss_pcidev_reset(s);
}

#define PBA_REGION_SIZE(num_vectors) (TSS_PCI_MSIX_PBA + (QEMU_ALIGN_UP(num_vectors, 64) / 8))

static void tss_pcidev_bar_set_any(Object *obj, Visitor *v,
                                   const char *name,
                                   void *opaque, Error **errp)
{
    int bar = GPOINTER_TO_INT(opaque);
    TSSPCIDevState *s = TSS_PCI_DEV(obj);
    Error *local_err = NULL;
    char *value;
    char *subregion_conf;
    int num_subregions = 0;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }
    s->BAR[bar].num_subregions = 0;

    tss_log_dev(s, TSS_LOG_DEBUG, "'%s' BAR %d", s->parent_obj.qdev.id, bar);
    if(s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE) {
        char *value_tmp = strdup(value);
        while ((subregion_conf = strsep(&value_tmp, ";"))) {
            if(!subregion_conf) {
                continue;
            }
            tss_log_dev(s, TSS_LOG_DEBUG, "subregion_%d: %s", num_subregions, subregion_conf);
            TSSMemoryRegion *subregion = &s->BAR[bar].subregion[num_subregions];
            subregion_conf = normalize_bar_tag(subregion_conf);

            if(TssParseEpbasesUserString(1, &subregion_conf, &subregion->ioaddr_space, &subregion->ioaddr, &subregion->iosize, "MMIO32=") == 3) {
                if(subregion->type == TSS_PCI_NONE && (s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE || s->BAR[bar].bar_type == TSS_BAR_TYPE_32)) {
                  subregion->type = TSS_PCI_MMIO32;
                  s->BAR[bar].bar_type = TSS_BAR_TYPE_32;
                  tss_log_dev(s, TSS_LOG_DEBUG, "MMIO32 size = 0x%lx", subregion->iosize);
                }
            } else if(TssParseEpbasesUserString(1, &subregion_conf, &subregion->ioaddr_space, &subregion->ioaddr, &subregion->iosize, "MMIO64=") == 3) {
                // BAR must be 4 or lower (64bit BAR occupies Two Consecutive BARs)
                if(bar < NUM_BARS-1 && subregion->type == TSS_PCI_NONE && (s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE || s->BAR[bar].bar_type == TSS_BAR_TYPE_64)) {
                    subregion->type = TSS_PCI_MMIO64;
                    s->BAR[bar].bar_type = TSS_BAR_TYPE_64;
                    s->BAR[bar+1].bar_type = TSS_BAR_TYPE_64_RESERVED;
                    tss_log_dev(s, TSS_LOG_DEBUG, "MMIO64 size = 0x%lx", subregion->iosize);
                }
            } else if(TssParseEpbasesUserString(1, &subregion_conf, &subregion->ioaddr_space, &subregion->ioaddr, &subregion->iosize, "PIO=") == 3) {
                if(subregion->type == TSS_PCI_NONE && (s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE || s->BAR[bar].bar_type == TSS_BAR_TYPE_32)) {
                    subregion->type = TSS_PCI_PIO;
                    s->BAR[bar].bar_type = TSS_BAR_TYPE_32;
                    tss_log_dev(s, TSS_LOG_DEBUG, "PIO size = 0x%lx", subregion->iosize);
                }
            } else if(strstr(subregion_conf, "MSI-X32=")) {
                if(subregion->type == TSS_PCI_NONE && (s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE || s->BAR[bar].bar_type == TSS_BAR_TYPE_32)) {
                    int num_parsed = TssParseEpbasesUserStringExtra(1, &subregion_conf, &s->irq.addr_space, &s->irq.base_addr, &s->irq.num_vectors, &s->irq.msix_region_size, NULL, NULL, "MSI-X32=");
                    if(num_parsed == 3 || num_parsed == 4) {
                        if(num_parsed == 3) {
                            s->irq.msix_region_size = PBA_REGION_SIZE(s->irq.num_vectors);
                        }
                        subregion->iosize = s->irq.msix_region_size;
                        subregion->type = TSS_PCI_MSIX32;
                        s->BAR[bar].bar_type = TSS_BAR_TYPE_32;
                        s->irq.irq = TSS_IRQ_MSIX;
                        tss_log_dev(s, TSS_LOG_DEBUG, "MSIX32 size = 0x%lx", subregion->iosize);
                    }
                }
            } else if(strstr(subregion_conf, "MSI-X64=")) {
                // BAR must be 4 or lower (64bit BAR occupies Two Consecutive BARs)
                if(bar < NUM_BARS-1 && subregion->type == TSS_PCI_NONE && (s->BAR[bar].bar_type == TSS_BAR_TYPE_NONE || s->BAR[bar].bar_type == TSS_BAR_TYPE_64)) {
                    int num_parsed = TssParseEpbasesUserStringExtra(1, &subregion_conf, &s->irq.addr_space, &s->irq.base_addr, &s->irq.num_vectors, &s->irq.msix_region_size, NULL, NULL, "MSI-X64=");
                    if(num_parsed == 3 || num_parsed == 4) {
                        if(num_parsed == 3) {
                            s->irq.msix_region_size = PBA_REGION_SIZE(s->irq.num_vectors);
                        }
                        subregion->iosize = s->irq.msix_region_size;
                        subregion->type = TSS_PCI_MSIX64;
                        s->BAR[bar].bar_type = TSS_BAR_TYPE_64;
                        s->BAR[bar+1].bar_type = TSS_BAR_TYPE_64_RESERVED;
                        s->irq.irq = TSS_IRQ_MSIX;
                        tss_log_dev(s, TSS_LOG_DEBUG, "MSIX64 size = 0x%lx", subregion->iosize);
                    }
                }
            }
            s->BAR[bar].total_size += subregion->iosize;
            subregion->start_addr = num_subregions ? s->BAR[bar].subregion[num_subregions-1].start_addr + s->BAR[bar].subregion[num_subregions-1].iosize : 0;

            num_subregions++;
            free(subregion_conf);
        }
        s->BAR[bar].num_subregions = num_subregions;
        s->BAR[bar].total_size = round_up_power_of_two(s->BAR[bar].total_size);

        tss_log_dev(s, TSS_LOG_DEBUG, "BAR: %d size: 0x%lx isPow2: %s", bar, s->BAR[bar].total_size, is_power_of_2(s->BAR[bar].total_size) ? "OK" : "ERROR");
        free(value_tmp);
    } else {
        tss_log_dev(s, TSS_LOG_DEBUG, "ERROR: BAR %d reserved", bar);
    }
 out:
    error_propagate(errp, local_err);
}

// parsing interrupt settings
static void
tss_pcidev_irq_set(Object *obj, Visitor *v, const char *name,
                   void *opaque, Error **errp)
{
    TSSPCIDevState *s = TSS_PCI_DEV(obj);
    Error *local_err = NULL;
    char *value;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    tss_log_dev(s, TSS_LOG_DEBUG, "irq: %s\n", value);
    if(TssParseEpbasesUserString(1, &value, &s->irq.addr_space, &s->irq.base_addr, NULL, "IRQ1=") == 2) {
        s->irq.irq = TSS_IRQ_1;
    } else if(TssParseEpbasesUserString(1, &value, &s->irq.addr_space, &s->irq.base_addr, NULL, "IRQ2=") == 2) {
        s->irq.irq = TSS_IRQ_2;
    } else if(TssParseEpbasesUserString(1, &value, &s->irq.addr_space, &s->irq.base_addr, NULL, "IRQ3=") == 2) {
        s->irq.irq = TSS_IRQ_3;
    } else if(TssParseEpbasesUserString(1, &value, &s->irq.addr_space, &s->irq.base_addr, NULL, "IRQ4=") == 2) {
        s->irq.irq = TSS_IRQ_4;
    } else if(TssParseEpbasesUserString(1, &value, &s->irq.addr_space, &s->irq.base_addr, &s->irq.num_vectors, "MSI=") == 3) {
        s->irq.irq = TSS_IRQ_MSI;
        tss_log_dev(s, TSS_LOG_DEBUG, "irq_vectors set %ld\n", s->irq.num_vectors);
    } else {
      assert(0);
    }
 out:
    error_propagate(errp, local_err);
}



static void
tss_pcidev_set_debug(Object *obj, Visitor *v, const char *name,
                           void *opaque, Error **errp)
{
    TSSPCIDevState *s = TSS_PCI_DEV(obj);
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->debug = value;

    return;

 out:
    error_propagate(errp, local_err);
}

static void
tss_pcidev_set_device_id(Object *obj, Visitor *v, const char *name,
                         void *opaque, Error **errp)
{
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    k_ptr->device_id = value;

    return;

 out:
    error_propagate(errp, local_err);
}

static void
tss_pcidev_set_vendor_id(Object *obj, Visitor *v, const char *name,
                         void *opaque, Error **errp)
{
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    k_ptr->vendor_id = value;

    return;

 out:
    error_propagate(errp, local_err);
}

static void
tss_pcidev_set_revision_id(Object *obj, Visitor *v, const char *name,
                         void *opaque, Error **errp)
{
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    k_ptr->revision = value;

    return;

 out:
    error_propagate(errp, local_err);
}

static void
tss_pcidev_set_class_id(Object *obj, Visitor *v, const char *name,
                            void *opaque, Error **errp)
{
    Error *local_err = NULL;
    uint64_t value;

    visit_type_size(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    k_ptr->class_id = value;

    return;

 out:
    error_propagate(errp, local_err);
}

static void tss_pcidev_dma_set(Object *obj, Visitor *v, const char *name, void *opaque, Error **errp)
{
    TSSPCIDevState *s = TSS_PCI_DEV(obj);
    Error *local_err = NULL;
    char *value;

    visit_type_str(v, name, &value, &local_err);

    if (local_err) {
        goto out;
    }

    s->dma = g_new(TssDmaConf, 1);
    if(TssParseEpbasesUserString(1, &value, &s->dma->addr_space, &s->dma->base_addr, NULL, "") != 2) {
      assert(0);
    }
 out:
    error_propagate(errp, local_err);
}


static void tss_pcidev_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);
    PCIDeviceClass *k = PCI_DEVICE_CLASS(klass);

    k_ptr = k;

    k->realize = tss_pcidev_realize;
    k->exit = tss_pcidev_uninit;
    k->config_write = tss_pcidev_write_config;
    k->vendor_id = TSS_VENDOR_ID;
    k->device_id = TSS_DEVICE_ID;
    k->revision = TSS_REVISION_ID;
    k->class_id = TSS_PCI_CLASS_ID;
    dc->desc = "TSS PCI Device";
    set_bit(DEVICE_CATEGORY_MISC, dc->categories);
    device_class_set_legacy_reset(dc, qdev_tss_pcidev_reset);

    // command line parameters
    for(int bar=0; bar<NUM_BARS; bar++) { // bar0...bar5
        char property_name[8];
        snprintf(property_name, sizeof(property_name), "bar%d", bar);
        object_class_property_add(klass, property_name, "char",
                                  NULL,
                                  tss_pcidev_bar_set_any,
                                  NULL, GINT_TO_POINTER(bar));
    }
    object_class_property_add(klass, "irq", "char",
                              NULL,
                              tss_pcidev_irq_set,
                              NULL, NULL);
    object_class_property_add(klass, "dma", "char",
                              NULL,
                              tss_pcidev_dma_set,
                              NULL, NULL);
    object_class_property_add(klass, "debug", "int",
                              NULL,
                              tss_pcidev_set_debug,
                              NULL, NULL);
    object_class_property_add(klass, "vendor_id", "int",
                              NULL,
                              tss_pcidev_set_vendor_id,
                              NULL, NULL);
    object_class_property_add(klass, "device_id", "int",
                              NULL,
                              tss_pcidev_set_device_id,
                              NULL, NULL);
    object_class_property_add(klass, "revision_id", "int",
                              NULL,
                              tss_pcidev_set_revision_id,
                              NULL, NULL);
    object_class_property_add(klass, "class_id", "int",
                              NULL,
                              tss_pcidev_set_class_id,
                              NULL, NULL);
}

static void tss_pcidev_instance_finalize(Object *obj)
{
    TSSPCIDevState *s = TSS_PCI_DEV(obj);

    for(int bar=0; bar < NUM_BARS; bar++) {
        for(int subregion=0; subregion < NUM_SUBREGIONS; subregion++) {
            g_free(s->bar_io_ctx[bar][subregion]);
        }
    }
    g_free(s->dma);
}

static const TypeInfo tss_pcidev_info = {
    .name          = TYPE_TSS_PCI_DEV,
    .parent        = TYPE_PCI_DEVICE,
    .instance_size = sizeof(TSSPCIDevState),
    .instance_finalize = tss_pcidev_instance_finalize,
    .class_init    = tss_pcidev_class_init,
    .interfaces = (InterfaceInfo[]) {
        { INTERFACE_PCIE_DEVICE },
        { },
    },
};

static void tss_pcidev_register_types(void)
{
    type_register_static(&tss_pcidev_info);
}

type_init(tss_pcidev_register_types)
