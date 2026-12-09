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
 * @file tss-dtb-util.h
 * @brief Utility functions for parsing and formatting DTB properties in QEMU.
 * @author Oskari Heinonen
 */

#ifndef TSS_DTB_UTIL_H
#define TSS_DTB_UTIL_H

#include <stdint.h>

/// Represents a DTB property with string values
typedef struct DtbStrProp {
    char* name;
    char** values;
    uint32_t num;
} DtbStrProp;

/// Represents a DTB property with integer values
typedef struct DtbIntProp {
    char* name;
    uint32_t* values;
    uint32_t num;
} DtbIntProp;

/// All supported DTB properties in one struct
typedef struct DtbProps {
    DtbStrProp* str_props;
    DtbIntProp* int_props;
    uint32_t num_str_props;
    uint32_t num_int_props;
} DtbProps;

/**
 * @brief Removes all whitespace characters from a string.
 *        Returns the string as reallocated.
 *
 * @param str The string to strip.
 * @return Reallocated string wihtout whitespaces.
 */
char* strip_str(const char* str);

/**
 * @brief Takes a string in format "propname=value1:value2;propname2=value3"
 *        (order and amount of params does not matter) and splits it into
 *        a g_malloc'd DtbStrProp* array.
 * @param str The string to parse.
 * @param props Pointer to a DtbStrProp pointer where the parsed properties will be stored.
 *              Memory is allocated for it, and the caller is responsible for freeing
 *              it with g_free(). The pointer will be unchanged if return value is 0.
 * @return The number of properties parsed. Zero if there was an error or
 *         if the string was empty or NULL.
 */
uint32_t tss_dtb_parse_str_props(const char* str, DtbStrProp** props);

/**
 * @brief Takes a string in format "propname=value1:value2;propname2=value3;value4"
 *        (order and amount of params does not matter) and splits it into
 *        a g_malloc'd DtbIntProp* array.
 * @param str The string to parse.
 * @param props Pointer to a DtbIntProp pointer where the parsed properties will be stored.
 *              Memory is allocated for it, and the caller is responsible for freeing it
 *              with g_free(). The pointer will be unchanged if return value is 0.
 * @return The number of properties parsed. Zero if there was an error or
 *         if the string was empty or NULL.
 */
uint32_t tss_dtb_parse_int_props(const char* str, DtbIntProp** props);

/**
 * @brief Formats an array of string values into a single string suitable for DTB.
 *        Each value will separated by a null terminator, and the entire
 *        string is null-terminated. Allcotes memory for the returned fromatted string.
 * @brief values The array of string values to format into one string.
 * @param num_values The number of values in the array.
 * @param formatted_size_bytes Pointer to the resulted size of the formatted string in bytes.
 *                            This will include all null terminators.
 * @note The returned string cannot be treated as a normal C string, because it
 *       might contain multiple null terminators.
 */
char* format_str_values_for_dtb(const char** values, uint32_t num_values,
                                size_t* formatted_size_bytes);

#endif // TSS_DTB_UTIL_H