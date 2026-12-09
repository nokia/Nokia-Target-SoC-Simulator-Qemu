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
 * (C) 2026 Nokia
 * Licensed under the GNU General Public License v2.0 only
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * @file virt-tss-common.c
 * @brief Common functions for "virt" based machine types enhancements
 * @authors Jari L Makinen
 */

#include <stdint.h>

#include "qemu/osdep.h"
#include "qemu/datadir.h"
#include "hw/boards.h"
#include "sysemu/hostmem.h"
#include "sysemu/device_tree.h"
#include <libfdt.h>

#include "virt-tss-common.h"
#include "tss-log.h"




void create_tss_shm_ram_fdt_memory_nodes(hwaddr base, HostMemoryBackend *backend, const char *backend_id, void *fdt) {
        char *nodename = g_strdup_printf("/memory@%" PRIx64, base);
        
        qemu_fdt_add_subnode(fdt, nodename);
        qemu_fdt_setprop_string(fdt, nodename, "device_type", "memory");
        qemu_fdt_setprop_sized_cells(fdt, nodename, "reg", 
                                     2, base, 
                                     2, backend->size);
        
        tss_log_qemu(TSS_LOG_INFO,
                    "Added FDT memory node for '%s' at 0x%" PRIx64 "\n",
                    backend_id, base);
        
        g_free(nodename);
}

void create_tss_shm_rom_fdt_memory_nodes(hwaddr base, HostMemoryBackend *backend, const char *backend_id, void *fdt) {
        char *nodename = g_strdup_printf("/rom@%" PRIx64, base);
        
        qemu_fdt_add_subnode(fdt, nodename);
        qemu_fdt_setprop_string(fdt, nodename, "compatible", "mtd-rom");
        qemu_fdt_setprop_sized_cells(fdt, nodename, "reg", 
                                     2, base, 
                                     2, backend->size);
        qemu_fdt_setprop_sized_cells(fdt, nodename, "bank-width", 1, 8);
        
        tss_log_qemu(TSS_LOG_INFO,
                     "Added FDT rom node for '%s' at 0x%" PRIx64 "\n",
                     backend_id, base);
        g_free(nodename);
}


void create_tss_shm_ram_fdt_memory_uio(hwaddr base, int uio_group, const char *backend_id, void *fdt) {
    Object *memobj = object_resolve_path_component(object_get_objects_root(), backend_id);
    HostMemoryBackend *backend = MEMORY_BACKEND(memobj);
    HostMemoryBackendTssShm *tss_backend = MEMORY_BACKEND_TSS_SHM(memobj);
    
    if(fdt_path_offset(fdt, "/reserved-memory") <= 0) {
        qemu_fdt_add_subnode(fdt, "/reserved-memory");
        qemu_fdt_setprop_cell(fdt, "/reserved-memory", "#address-cells", 0x2);
        qemu_fdt_setprop_cell(fdt, "/reserved-memory", "#size-cells", 0x2);
        qemu_fdt_setprop(fdt, "/reserved-memory", "ranges", NULL, 0);

    }
    
    char *nodename = g_strdup_printf("/reserved-memory/reserved-cma@%" PRIx64, base);
    tss_backend->phandle = qemu_fdt_alloc_phandle(fdt);
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_cell(fdt, nodename, "phandle", tss_backend->phandle);
    qemu_fdt_setprop_sized_cells(fdt, nodename, "reg", 
                                 2, base, 
                                 2, backend->size);
    qemu_fdt_setprop(fdt, nodename, "no-map", NULL, 0);
    g_free(nodename);
}


void create_tss_shm_ram_fdt_memory_uiodevice(char **tss_memory_backends,
                                             hwaddr base, int uio_group,
                                             const char *backend_id, void *fdt)
{
    Object *memobj = object_resolve_path_component(object_get_objects_root(), backend_id);
    HostMemoryBackendTssShm *tss_backend = MEMORY_BACKEND_TSS_SHM(memobj);

    if(tss_backend->uio_device_created) return;

    char *nodename = g_strdup_printf("/tss-uio-device@%" PRIx64, base);
    qemu_fdt_add_subnode(fdt, nodename);
    qemu_fdt_setprop_string(fdt, nodename, "compatible", "tss-memory-backend");
    qemu_fdt_setprop_string(fdt, nodename, "status", "okay");
    qemu_fdt_setprop_cells(fdt, nodename, "memory-region",
                           tss_backend->phandle);
    
    // create reg for this
    uint32_t tmp_regs[MAX_DEVICES_IN_UIO_GROUP][4];
    size_t k=0;

    // find all members of this UIO group and set registers
    for (int j = 0; tss_memory_backends[j] != NULL; j++) {
        const char *tmp_backend_id = tss_memory_backends[j];
        Object *tmp_memobj
            = object_resolve_path_component(object_get_objects_root(),
                                            tmp_backend_id);
        HostMemoryBackend *tmp_backend = MEMORY_BACKEND(tmp_memobj);
        HostMemoryBackendTssShm *tmp_tss_backend
            = MEMORY_BACKEND_TSS_SHM(tmp_memobj);
        if(!tmp_tss_backend->uio_access) continue;
        if(tmp_tss_backend->uio_group != uio_group) continue;
        if(tmp_tss_backend->uio_device_created) continue;
        
        tmp_tss_backend->uio_device_created = true;
        tmp_regs[k][0] = cpu_to_be32(tmp_tss_backend->map_address >> 32);
        tmp_regs[k][1] = cpu_to_be32(tmp_tss_backend->map_address & 0xFFFFFFFF);
        tmp_regs[k][2] = cpu_to_be32(tmp_backend->size >> 32);
        tmp_regs[k][3] = cpu_to_be32(tmp_backend->size & 0xFFFFFFFF);
        k++;
        if(k > MAX_DEVICES_IN_UIO_GROUP-1) {
            tss_log_qemu(TSS_LOG_ERROR,
                         "Too many memory regions in one uio group (max: %d)\n",
                         MAX_DEVICES_IN_UIO_GROUP-1);
            exit(1);
        }
    }
    
    qemu_fdt_setprop(fdt, nodename, "reg", tmp_regs,
                     k*4*sizeof(uint32_t));
    g_free(nodename);
}

