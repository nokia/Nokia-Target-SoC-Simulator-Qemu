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
 * @file tss-dtb-util.c
 * @brief Utility functions for parsing and formatting DTB properties in QEMU.
 * @author Oskari Heinonen
 */

#include "qemu/osdep.h"
#include "qemu/bswap.h"
#include "sysemu/device_tree.h"
#include "tss-dtb-util.h"
#include "tss-log.h"

char* strip_str(const char* str)
{
    char* str_tmp = (char*)str;
    char* stripped_str = g_strdup(str);
    char* stripped_str_tmp = stripped_str;

    while (*str_tmp) {
        if (!isspace(*str_tmp)) {
            *stripped_str_tmp = *str_tmp;
            stripped_str_tmp++;
        }
        str_tmp++;
    }
    *stripped_str_tmp = '\0';

    stripped_str = g_realloc(stripped_str, strlen(stripped_str) + 1);

    return stripped_str;
}


uint32_t tss_dtb_parse_str_props(const char* str, DtbStrProp** props)
{
    if (!str || strlen(str) == 0) {
        return 0;
    }

    char* stripped_str = strip_str(str);
    char** parts = g_strsplit(stripped_str, ";", -1);
    g_free(stripped_str);

    if (!parts || !*parts) {
        tss_log_qemu(TSS_LOG_ERROR, "Unexpected g_strsplit error: returned empty or null string\n");
        g_strfreev(parts);
        return 0;
    }

    uint32_t num_parts = g_strv_length(parts);
    DtbStrProp* tmp_props = (DtbStrProp*)g_malloc0(num_parts * sizeof(DtbStrProp));

    for (uint32_t i = 0; i < num_parts; i++) {
        char* entry = parts[i];
        if (!entry || strlen(entry) == 0) {
            tss_log_qemu(TSS_LOG_ERROR, "Empty entry in properties string! Perhaps a trailing ';'?\n");
            g_free(tmp_props);
            g_strfreev(parts);
            return 0;
        }

        char* eq = strchr(entry, '=');
        if (eq) {
            *eq = '\0';
            tmp_props[i].name = g_strdup(entry);

            // SPECIAL CASE: for property "compatible", replace '/' with ','
            if (strcmp(tmp_props[i].name, "compatible") == 0) {
                tss_log_qemu(TSS_LOG_DEBUG, "replacing '/' with ',' in: %s\n", eq + 1);
                char* slash = strchr(eq + 1, '/');
                while (slash) {
                    *slash = ',';
                    slash = strchr(slash + 1, '/');
                }
                tss_log_qemu(TSS_LOG_DEBUG, "after replacing: %s\n", eq + 1);
            }

            tmp_props[i].values = g_strsplit(eq + 1, ":", -1);
            tmp_props[i].num = g_strv_length(tmp_props[i].values);
        } else {  // property without value (such as dma-coherent)
            tmp_props[i].name = g_strdup(entry);
            tmp_props[i].values = NULL;
            tmp_props[i].num = 0;
        }
    }

    g_strfreev(parts);
    *props = tmp_props;

    return num_parts;
}

uint32_t tss_dtb_parse_int_props(const char* str, DtbIntProp** props)
{
    if (!str || strlen(str) == 0) {
        return 0;
    }

    char* stripped_str = strip_str(str);
    char** parts = g_strsplit(stripped_str, ";", -1);
    g_free(stripped_str);

    if (!parts || !*parts) {
        tss_log_qemu(TSS_LOG_ERROR, "Unexpected g_strsplit error: returned empty or null string\n");
        g_strfreev(parts);
        return 0;
    }

    uint32_t num_parts = g_strv_length(parts);
    DtbIntProp* tmp_props = (DtbIntProp*)g_malloc0(num_parts * sizeof(DtbIntProp));
    for (uint32_t i = 0; i < num_parts; i++) {
        char* entry = parts[i];
        if (!entry || strlen(entry) == 0) {
            tss_log_qemu(TSS_LOG_ERROR, "Empty entry in properties string! Perhaps a trailing ';'?\n");
            g_free(tmp_props);
            g_strfreev(parts);
            return 0;
        }

        char* eq = strchr(entry, '=');
        if (eq) {
            *eq = '\0';
            tmp_props[i].name = g_strdup(entry);
            char** values_str = g_strsplit(eq + 1, ":", -1);
            tmp_props[i].num = g_strv_length(values_str);
            tmp_props[i].values = (uint32_t*)g_malloc(tmp_props[i].num * sizeof(uint32_t));

            for (uint32_t j = 0; j < tmp_props[i].num; j++) {
                tmp_props[i].values[j] = strtoul(values_str[j], NULL, 0);
            }
            g_strfreev(values_str);
        } else {  // property without value
            tmp_props[i].name = g_strdup(entry);
            tmp_props[i].values = NULL;
            tmp_props[i].num = 0;
        }
    }

    g_strfreev(parts);
    *props = tmp_props;

    return num_parts;
}


char* format_str_values_for_dtb(const char** values, uint32_t num_values, size_t* formatted_size_bytes)
{
    if (!values || num_values == 0) {
        return NULL;
    }

    size_t total_size = 0;
    for (uint32_t i = 0; i < num_values; i++) {
        total_size += strlen(values[i]) + 1;  // +1 for the \0 separator
    }
    *formatted_size_bytes = total_size;

    char* formatted_values = g_malloc(total_size);
    if (!formatted_values) {
        return NULL;
    }

    char* current_ptr = formatted_values;
    for (uint32_t i = 0; i < num_values; i++)
    {
        size_t current_val_len = strlen(values[i]);
        memcpy(current_ptr, values[i], current_val_len + 1);  // Copy with the null terminator
        current_ptr += current_val_len + 1;  // Move pointer to the next position
    }

    return formatted_values;
}

