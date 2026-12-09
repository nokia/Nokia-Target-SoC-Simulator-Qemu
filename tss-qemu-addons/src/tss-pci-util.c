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
 * @file tss-pci-util.c
 * @brief Utility functions used in tss-pci-dev
 * @author Hans Akerlund
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "tss-pci-util.h"


// Represents a mapping between an input BAR tag and its normalized form.
typedef struct {
    const char *input_tag;
    const char *normalized_tag;
} TagMapping;

// Table of known BAR tag mappings.
// This array defines how input BAR region tags should be normalized.
static const TagMapping bar_tag_mappings[] = {
    { "MSI-X=",   "MSI-X32=" },
    { "MSI-X32=", "MSI-X32=" },
    { "MSI-X64=", "MSI-X64=" },
    { "MMIO=",    "MMIO32="  },
    { "MMIO32=",  "MMIO32="  },
    { "MMIO64=",  "MMIO64="  },
};

static const size_t NUM_TAG_MAPPINGS = sizeof(bar_tag_mappings) / sizeof(bar_tag_mappings[0]);

static const TagMapping* find_tag_mapping(const char *input) {
    for (size_t i = 0; i < NUM_TAG_MAPPINGS; ++i) {
        const char *tag = bar_tag_mappings[i].input_tag;
        if (strncmp(input, tag, strlen(tag)) == 0) {
            return &bar_tag_mappings[i];
        }
    }
    return NULL;
}

char *normalize_bar_tag(const char *bar_region_conf) {
    if (!bar_region_conf) return NULL;

    const TagMapping *mapping = find_tag_mapping(bar_region_conf);
    if (!mapping) {
        return strdup(bar_region_conf);  // Unrecognized tag => no need to normalize, return a copy
    }

    // If already normalized, return a copy
    if (strcmp(mapping->input_tag, mapping->normalized_tag) == 0) {
        return strdup(bar_region_conf);
    }

    const char *suffix = bar_region_conf + strlen(mapping->input_tag);
    size_t new_length = strlen(mapping->normalized_tag) + strlen(suffix);

    char *result = malloc(new_length + 1);
    if (!result) return NULL;

    strcpy(result, mapping->normalized_tag);
    strcat(result, suffix);
    return result;
}

size_t round_up_power_of_two(size_t x) {
    if (x == 0) return 1;
    x--;
    x |= x >> 1;
    x |= x >> 2;
    x |= x >> 4;
    x |= x >> 8;
    x |= x >> 16;
    x |= x >> 32;
    return x + 1;
}
