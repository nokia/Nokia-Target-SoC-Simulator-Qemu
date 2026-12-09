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
 * @file virt-tss-common.h
 * @brief Common functions for "virt" based machine types enhancements
 * @authors Jari L Makinen
 */

#ifndef VIRT_TSS_COMMON_H
#define VIRT_TSS_COMMON_H

#define MAX_DEVICES_IN_UIO_GROUP 256

#include <stdint.h>
#include <stdbool.h>

#include "exec/hwaddr.h"
#include "qemu/typedefs.h"

struct HostMemoryBackend;

void create_tss_shm_ram_fdt_memory_nodes(hwaddr base, HostMemoryBackend *backend, const char *backend_id, void *fdt);
void create_tss_shm_rom_fdt_memory_nodes(hwaddr base, HostMemoryBackend *backend, const char *backend_id, void *fdt);

void create_tss_shm_ram_fdt_memory_uio(hwaddr base, int uio_group, const char *backend_id, void *fdt);

void create_tss_shm_ram_fdt_memory_uiodevice(char **tss_memory_backends,
                                             hwaddr base, int uio_group,
                                             const char *backend_id, void *fdt);

#endif // VIRT_TSS_COMMON_H
