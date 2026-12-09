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
 * @file tss-pci-util.h
 * @brief Utility functions used in tss-pci-dev
 * @author Hans Akerlund
 */

#ifndef TSS_PCI_UTIL_H
#define TSS_PCI_UTIL_H

#include <stddef.h>

/// @brief Normalizes a BAR region configuration tag.
///
/// Given a string that starts with a BAR tag (e.g., "MMIO=" or "MSI-X="),
/// this function rewrites it to use the standardized form of the tag.
/// If the tag is already normalized or unknown, a copy of the original
/// string is returned.
///
/// The returned string is dynamically allocated and must be freed by the caller.
///
/// @param bar_region_conf The input BAR region configuration string.
/// @return A newly allocated string with the normalized tag, or NULL on failure.

char *normalize_bar_tag(const char *bar_region_conf);

/// @brief Rounds up a value to the next power of two.
///
/// This function returns the smallest power of two that is greater than or equal to `x`.
/// If `x` is already a power of two, it returns `x` unchanged.
/// If `x` is 0, the function returns 1.
///
/// This implementation uses bitwise operations and works correctly for 64-bit `size_t` values.
///
/// @param x The input value.
/// @return The next power of two greater than or equal to `x`.
size_t round_up_power_of_two(size_t x);


#endif // TSS_PCI_UTIL_H