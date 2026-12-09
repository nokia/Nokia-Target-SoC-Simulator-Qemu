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
 * @file tss-qemu-endpoint.c
 * @brief Functions for creating and handling TSS endpoint threads in QEMU.
 * @author Jari L Makinen, Oskari Heinonen
 */

#include "qemu/osdep.h"
#include "exec/cpu-common.h"
#include "qemu/log.h"

#include "tss.h"

#include "tss-qemu-endpoint.h"
#include "tss-bridge-common.h"
#include "tss-log.h"


/// @brief Parameters for TSS endpoint.
 typedef struct TssEpParams {
    uint64_t addressSpace;
    uint64_t baseAddress;
    uint64_t epSize;
    uint64_t qemuBaseAddress;
} TssEpParams;

/// @brief Information about a TSS endpoint thread.
typedef struct TssEpInfo {
    pthread_t thread;
    TssEpParams* params;
} TssEpInfo;


 TssEpInfo endpoint_threads[256];


/**
 * @brief Thread function for listening to TSS transactions on an endpoint.
 *
 * @param ptr Pointer to TssEpParams structure containing endpoint parameters.
 */
static void *tss_endpoint_listener(void *ptr) {
    TssEpParams *params = (TssEpParams *)ptr;
    TssEndpoint *ep = NULL;
    uint64_t trans = 0U;

    while(1) {
        if(!TssIsConnected()) {
            sleep(1);
            continue;
        }

        if(ep == NULL) {
            ep = TssCreateEndpoint(params->addressSpace, params->baseAddress, params->epSize,
                                   TSS_READABLE | TSS_WRITABLE | TSS_NOTIFICATIONS);
        }

        if(ep == NULL) {
            continue;
        }

        TssTransaction *tr = TssWaitAndGetTransaction(ep);
        trans++;
        if(!tr) {
            tss_log_ep(TSS_LOG_DEBUG, "NULL transaction received, sleeping for a second\n");
            sleep(1);
            continue;
        }

        tss_log_ep(TSS_LOG_DEBUG, "Got a transaction # %lu\n", trans);
        tss_log_ep(TSS_LOG_DEBUG, "0x%lx -> 0x%lx\n", tr->baseAddress + tr->offset,
                                                             params->qemuBaseAddress + tr->offset);

        if (TssIsWriteTransaction(tr)) { // Write
            uint64_t target_address = params->qemuBaseAddress + tr->offset;
            tss_log_ep(TSS_LOG_DEBUG, "Writing to 0x%lx value 0x%lx...\n",
                       target_address, tr->value[0]);
            cpu_physical_memory_rw(target_address, tr->value, tr->lengthBytes, 1);

            // Readback if debug logging on endpoint enabled
            if (qemu_loglevel_mask(LOG_TSS_ENDPOINT)) {
                uint64_t mem_value;
                cpu_physical_memory_rw(target_address, &mem_value, 8, 0);
                tss_log_ep(TSS_LOG_DEBUG, "Reading back: 0x%lx\n", mem_value);
            }
        }
        else if (TssIsReadTransaction(tr)) { // Read
            uint64_t target_address = params->qemuBaseAddress + tr->offset;
            tss_log_ep(TSS_LOG_DEBUG, "Reading from 0x%lx\n", target_address);
            cpu_physical_memory_rw(target_address, tr->value, tr->lengthBytes, 0);
            tss_log_ep(TSS_LOG_DEBUG, "... Read done\n");
        }
        else {
            tss_log_ep(TSS_LOG_ERROR, "Transaction wasn't read or write\n");
        }

        TssTargetEndTransaction(tr);
        tr = NULL;
    }
    return NULL;
}


int tss_qemu_endpoint_create(char *ep) {
    static int ep_threads = 0;

    char address_info[256];
    char *ai = address_info;
    sprintf(address_info, "epbases=%s", ep);
    tss_log_ep(TSS_LOG_INFO, "Creating endpoint : %s\n", address_info);

    tss_bridge_startup();

    uint64_t addressSpace = 0ULL;
    uint64_t baseAddress = 0ULL;
    uint64_t epSize = 0ULL;
    uint64_t qemuBaseAddress = 0ULL;
    int addressParameters = 0;

    if((addressParameters = TssParseEpbasesExtra(1, &ai, &addressSpace, &baseAddress,
                                                 &epSize, &qemuBaseAddress, NULL, NULL)) == 0)
    {
        tss_log_ep(TSS_LOG_ERROR, "Please provide address information\n");
        exit(1);
    }
    if((addressParameters < 2) || (addressParameters > 4)) {
        tss_log_ep(TSS_LOG_ERROR, "QEMU Endpoint address parameter count incorrect: %d\n", addressParameters);
        exit(1);
    }
    tss_log_ep(TSS_LOG_INFO, "Creating TSS endpoint:\n");
    tss_log_ep(TSS_LOG_INFO, "  AddressSpace: %ld\n", addressSpace);
    tss_log_ep(TSS_LOG_INFO, "  BaseAddress: 0x%lx\n", baseAddress);
    tss_log_ep(TSS_LOG_INFO, "  Size: 0x%lx\n", epSize);
    if(addressParameters > 3) {
        tss_log_ep(TSS_LOG_INFO, "  QEMU BaseAddress: 0x%lx\n", qemuBaseAddress);
    } else {
        qemuBaseAddress = baseAddress;
    }

    TssEpParams *params = (TssEpParams *)malloc(sizeof(TssEpParams));

    params->addressSpace = addressSpace;
    params->baseAddress = baseAddress;
    params->epSize = epSize;
    params->qemuBaseAddress = qemuBaseAddress;

    endpoint_threads[ep_threads].params = params;

    pthread_create(&endpoint_threads[ep_threads].thread, NULL, tss_endpoint_listener, (void *) params);
    ep_threads++;

    return S_OK;
}
