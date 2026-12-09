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
 * @file tss-log.h
 * @brief Nokia TSS QEMU logging utility header
 * @author Oskari Heinonen
 *
 * @details
 * | Level | Usage |
 * | `TSS_LOG_ERROR` (Red) | Major errors |
 * | `TSS_LOG_UNEXPECTED` (Magenta) | Unexpected QEMU behaviour |
 * | `TSS_LOG_WARNING` (Yellow) | Potential issues or warnings |
 * | `TSS_LOG_INFO` (Green) | Normal operational events |
 * | `TSS_LOG_DEBUG` (Cyan) | Detailed debug information |
 * | `TSS_LOG_TRACE` (Blue) | Very detailed debug information |
 */


#ifndef TSS_LOG_H
#define TSS_LOG_H

#include <stdint.h>
#include <stdarg.h>
#include "qemu/log.h"

typedef enum {
    TSS_LOG_ERROR = 0,
    TSS_LOG_UNEXPECTED = 1,
    TSS_LOG_WARNING = 2,
    TSS_LOG_INFO = 3,
    TSS_LOG_DEBUG = 4,
    TSS_LOG_TRACE = 5,
} TssLogLevel;


/* Color macros for literal text */
#define COLOR_RED(text)     "\033[1;31m" text "\033[0m"
#define COLOR_MAGENTA(text) "\033[1;35m" text "\033[0m"
#define COLOR_YELLOW(text)  "\033[1;33m" text "\033[0m"
#define COLOR_GREEN(text)   "\033[1;32m" text "\033[0m"
#define COLOR_CYAN(text)    "\033[1;36m" text "\033[0m"
#define COLOR_BLUE(text)    "\033[1;34m" text "\033[0m"
#define COLOR_GRAY(text)    "\033[1;37m" text "\033[0m"

/* Color format specifiers for dynamic strings */
#define FMT_RED             "\033[1;31m%s\033[0m"
#define FMT_MAGENTA         "\033[1;35m%s\033[0m"
#define FMT_YELLOW          "\033[1;33m%s\033[0m"
#define FMT_GREEN           "\033[1;32m%s\033[0m"
#define FMT_CYAN            "\033[1;36m%s\033[0m"
#define FMT_BLUE            "\033[1;34m%s\033[0m"
#define FMT_GRAY            "\033[1;37m%s\033[0m"

static const char* TSS_LOG_LEVEL_STRINGS[] = {
    COLOR_RED("ERROR"),
    COLOR_MAGENTA("UNEXPECTED BEHAVIOR"),
    COLOR_YELLOW("WARNING"),
    COLOR_GREEN("INFO"),
    COLOR_CYAN("DEBUG"),
    COLOR_BLUE("TRACE")
};

#define TSS_DEBUG_LEVEL_OFFSET TSS_LOG_INFO
#define TSS_DEBUG_LOG_FILTER(level, setting) (((int64_t)level - TSS_DEBUG_LEVEL_OFFSET) <= (int64_t)setting)

/**
 * @brief Log a message from a TSS device at the specified log level.
 *        The format will be: [LEVEL][device_type][device_name] message
 *
 * @param state Pointer to the TSS device state, it has to be a QEMU Object
 *        with a type name that corresponds to the device type name, as well as
 *        a `name` field for the device instance name and a `debug` field
 *        for the debug level [0...2]
 * @param level The log level of the message, one of TssLogLevel enum values.
 * @param fmt The format string for the log message.
 *
 * @note If device state is not available, use `tss_log_qemu` instead.
 */
#define tss_log_dev(state, level, fmt, ...) \
    do { \
        if (TSS_DEBUG_LOG_FILTER(level, state->debug)) { \
            qemu_log("[%s]["FMT_GRAY"][%s] " fmt, TSS_LOG_LEVEL_STRINGS[level], object_get_typename(OBJECT(state)), state->name, ##__VA_ARGS__); \
        } \
    } while (0)


/**
 * @brief Log general TSS related messages at the specified log level.
 *        Debug and trace messages will be logged only if the LOG_TSS
 *        bit is enabled in QEMU log level mask.
 *        The format will be: [LEVEL][TSS] message
 *
 * @param level The log level of the message, one of TssLogLevel enum values.
 * @param fmt The format string for the log message.
 */
#define tss_log_qemu(level, fmt, ...) \
    do { \
        /* Allow debug and trace messages if LOG_TSS is enabled */ \
        if (TSS_DEBUG_LOG_FILTER(level, (qemu_loglevel_mask(LOG_TSS) ? 2 : 0) )) { \
            qemu_log("[%s][%s] " fmt, TSS_LOG_LEVEL_STRINGS[level], COLOR_GRAY("tss"), ##__VA_ARGS__); \
        } \
    } while (0)

/**
 * @brief Log messages from TSS endpoint threads at the specified log level.
 *        Debug and trace messages will be logged only if the LOG_TSS_ENDPOINT
 *        bit is enabled in QEMU log level mask.
 *        The format will be: [LEVEL][TSS EP] message
 *
 * @param level The log level of the message, one of TssLogLevel enum values.
 * @param fmt The format string for the log message.
 */
#define tss_log_ep(level, fmt, ...) \
    do { \
        if (TSS_DEBUG_LOG_FILTER(level, (qemu_loglevel_mask(LOG_TSS_ENDPOINT) ? 2 : 0))) { \
            qemu_log("[%s][%s] " fmt, TSS_LOG_LEVEL_STRINGS[level], COLOR_GRAY("tss-ep"), ##__VA_ARGS__); \
        } \
    } while (0)


#define tss_log_irq_be(level, fmt, ...) \
    do { \
        if (TSS_DEBUG_LOG_FILTER(level, (qemu_loglevel_mask(LOG_TSS_IRQ_BE) ? 2 : 0))) { \
            qemu_log("[%s][%s] " fmt, TSS_LOG_LEVEL_STRINGS[level], COLOR_GRAY("tss-irq-be"), ##__VA_ARGS__); \
        } \
    } while (0)


#define tss_trace_irq(fmt, ...) \
    do { \
        if (qemu_loglevel_mask(TRACE_TSS_IRQ)) { \
            qemu_log("[%s][%s] " fmt, TSS_LOG_LEVEL_STRINGS[TSS_LOG_TRACE], COLOR_GRAY("tss-irq"), ##__VA_ARGS__); \
        } \
    } while (0)


#endif // TSS_LOG_H
