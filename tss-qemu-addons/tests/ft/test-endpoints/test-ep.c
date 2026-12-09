/*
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
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdint.h>

#include "tss.h"


static bool append_write_transaction_to_file(const char* filename, TssTransaction* tr, uint64_t override_base_addr) {
    FILE* file = fopen(filename, "a");
    if (file == NULL) {
        perror("Failed to open output file");
        return false;
    }

    uint64_t base_addr;
    if (override_base_addr != 0) {
        base_addr= override_base_addr;
    }
    else {
        base_addr = tr->baseAddress;
    }

    char value_str[128];
    sprintf(value_str, "0x%016lx", tr->value[0]);
    if (tr->lengthBytes > 8) {
        sprintf(value_str + strlen(value_str), " 0x%016lx", tr->value[1]);
        fprintf(file, "devmem128 0x%016lx %s\n", base_addr + tr->offset, value_str);
    } else {
        fprintf(file, "devmem 0x%016lx %lu %s\n",
                base_addr + tr->offset, tr->lengthBytes * 8, value_str);
    }


    fclose(file);

    return true;
}

static bool append_read_transaction_to_files(const char* devmem_filename, const char* read_value_filename, TssTransaction* tr, uint64_t override_base_addr) {
    FILE* devmem_file = fopen(devmem_filename, "a");
    if (devmem_file == NULL) {
        perror("Failed to open devmem output file");
        return false;
    }

    uint64_t base_addr;
    if (override_base_addr != 0) {
        base_addr = override_base_addr;
    }
    else {
        base_addr = tr->baseAddress;
    }

    if (tr->lengthBytes > 8) {
        fprintf(devmem_file, "devmem128 0x%016lx\n",
                base_addr + tr->offset);
    }
    else {
        fprintf(devmem_file, "devmem 0x%016lx %lu\n",
                base_addr + tr->offset, tr->lengthBytes * 8);
    }
    fclose(devmem_file);

    FILE* read_value_file = fopen(read_value_filename, "a");
    if (read_value_file == NULL) {
        perror("Failed to open read value output file");
        return false;
    }


    // Match devmem output format
    switch (tr->lengthBytes) {
        case 1:
            fprintf(read_value_file, "0x%02lx", tr->value[0]);
            break;
        case 2:
            fprintf(read_value_file, "0x%04lx", tr->value[0]);
            break;
        case 4:
            fprintf(read_value_file, "0x%08lx", tr->value[0]);
            break;
        case 8:
            fprintf(read_value_file, "0x%016lx", tr->value[0]);
            break;
        case 16:
            fprintf(read_value_file, "0x%016lx_%016lx", tr->value[0], tr->value[1]);
            break;
    }

    fprintf(read_value_file, "\n");
    fclose(read_value_file);

    return true;
}

// TODO: genrate read values here and write them to a file instaead of genrating them in the python file

int main(int argc, char* argv[]) {
    uint64_t addrSpace = TSS_ARM_ADDRESS_SPACE;
    uint64_t baseAddr = 0;
    uint64_t size = 0;
    uint64_t qemu_mapaddress = 0; // QEMU map address, if specified
    char* name = NULL;
    char* outputFile = NULL;
    char rw;
    char* readValuesFile = NULL;

    if (argc != 6) {
        printf("Usage: %s [r|w] epbases=\"<address_space>:<base_address>:<size>[:qemu_mapaddress]\" [endpoint_name] [transaction_output_file] [read_values_file]\n", argv[0]);
        return EXIT_FAILURE;
    }

    rw = argv[1][0];
    TssParseEpbasesExtra(argc, argv, &addrSpace, &baseAddr, &size, &qemu_mapaddress, NULL, NULL);
    name = argv[3];
    outputFile = argv[4];
    readValuesFile = argv[5];

    printf("Endpoint type: %c\n", rw);
    printf("Address Space: %lu\n", addrSpace);
    printf("Base Address: 0x%lx\n", baseAddr);
    printf("Size: 0x%lx\n", size);
    printf("QEMU Map Address: 0x%lx\n", qemu_mapaddress);
    printf("Name: %s\n", name ? name : "NULL");
    printf("Output File: %s\n", outputFile ? outputFile : "NULL");
    printf("Read values file: %s\n", readValuesFile ? readValuesFile : "NULL");


    if (size == 0) {
        perror("Error: Size must be specified and greater than 0.\n");
        return EXIT_FAILURE;
    }
    if (baseAddr == 0) {
        perror("Error: Base address must be specified and greater than 0.\n");
        return EXIT_FAILURE;
    }
    if (name == NULL) {
        perror("Error: Name must be specified.\n");
        return EXIT_FAILURE;
    }
    if (outputFile == NULL || strlen(outputFile) == 0 || readValuesFile == NULL || strlen(readValuesFile) == 0) {
        perror("Error: Files must be specified.\n");
        return EXIT_FAILURE;
    }

    if (TssConnect(name) != S_OK) {
        perror("Error: Failed to open TSS bridge.\n");
        return EXIT_FAILURE;
    }

    TssEndpoint* ep = NULL;
    if (rw == 'r') {
        ep = TssCreateEndpoint(addrSpace, baseAddr, size, TSS_NOTIFICATIONS | TSS_READABLE);
    }
    else if (rw == 'w') {
        ep = TssCreateEndpoint(addrSpace, baseAddr, size, TSS_NOTIFICATIONS | TSS_WRITABLE);
    } else {
        perror("Error: Invalid operation type. Use 'r' for read or 'w' for write.\n");
        return EXIT_FAILURE;
    }

    if (ep == NULL) {
        perror("Error: Failed to create TSS endpoint.\n");
        return EXIT_FAILURE;
    }
    TssJoinSimulation();

    size_t tr_count = 0;

    while (1) {
        TssTransaction* transaction = TssWaitAndGetTransaction(ep);
        if (transaction == NULL) {
            perror("Error: NULL transaction\n");
            return EXIT_FAILURE;
        }
        printf("got tr\n");
        if (transaction->lengthBytes > 16) {
            perror("Expected max 16-byte transaction!\n");
            return EXIT_FAILURE;
        }

        if (rw == 'w') {
            if (!TssIsWriteTransaction(transaction)) {
                perror("Error: Transaction is not a write transaction.\n");
                TssTargetEndTransaction(transaction);
                return EXIT_FAILURE;
            }
            if (!append_write_transaction_to_file(outputFile, transaction, qemu_mapaddress)) {
                perror("Error: Failed to append write transaction to file.\n");
                TssTargetEndTransaction(transaction);
                return EXIT_FAILURE;
            }
        }

        if (rw == 'r') {
            if (!TssIsReadTransaction(transaction)) {
                perror("Error: Transaction is not a read transaction.\n");
                TssTargetEndTransaction(transaction);
                return EXIT_FAILURE;
            }

            uint64_t len_bytes = transaction->lengthBytes;
            if (len_bytes <= 8) {
                uint64_t mask = ~0UL >> (64 - (len_bytes * 8UL));
                printf("Mask for read value: 0x%016lx\n", mask);
                transaction->value[0] = (((uint64_t)rand() << 32) | rand()) & mask;
                printf("Generated read value: 0x%016lx\n", transaction->value[0]);
            }
            else {
                uint64_t mask = ~0UL >> (64 - ((len_bytes - 8) * 8UL)); // mask only upper 8 bytes
                transaction->value[0] = ((uint64_t)rand() << 32) | rand();
                transaction->value[1] = (((uint64_t)rand() << 32) | rand()) & mask;
                printf("Generated read value: 0x%016lx%016lx\n", transaction->value[0], transaction->value[1]);
            }

            if (!append_read_transaction_to_files(outputFile, readValuesFile, transaction, qemu_mapaddress)) {
                perror("Error: Failed to append read transaction to file.\n");
                TssTargetEndTransaction(transaction);
                return EXIT_FAILURE;
            }
        }

        tr_count++;
        TssTargetEndTransaction(transaction);
    }
}
