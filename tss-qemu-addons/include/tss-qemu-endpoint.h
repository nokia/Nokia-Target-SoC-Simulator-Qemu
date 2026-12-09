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
 * @file tss-qemu-endpoint.h
 * @brief Functions for creating TSS endpoint threads in QEMU.
 * @author Jari L Makinen, Oskari Heinonen
 */


#ifndef TSS_QEMU_ENDPOINT_H
#define TSS_QEMU_ENDPOINT_H


/**
 * @brief Creates an enpoint thread from a string representation of the endpoint addresses
 *        such as: 0:0x25000000:0x1000:0x16000000
 *
 * @param ep The endpoint address in string format.
 * @return S_OK on success, or an error code on failure.
 * @note Exits the whole program if parsing fails.
 */
int tss_qemu_endpoint_create(char *ep);

#endif
