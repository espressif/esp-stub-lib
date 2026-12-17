/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <esp-stub-lib/uart.h>

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

/**
 * @brief Initialize clock to higher CPU frequency if possible
 */
void stub_lib_clock_init(void);

/**
 * @brief Initialize clock to higher CPU frequency while preserving UART baud rate
 *
 * On targets where the UART is clocked from APB_CLK (ESP32 and ESP32-S2), waits for
 * TX idle and rescales the hardware UART divider across the APB frequency change so
 * any ROM-autobauded baud rate is preserved. On targets whose UART runs from XTAL_CLK,
 * this behaves identically to stub_lib_clock_init().
 *
 * @param uart_num UART port whose baud rate should be preserved
 */
void stub_lib_clock_init_preserve_uart(uart_port_t uart_num);

/**
 * @brief Disable watchdogs
 *
 * This function disables the watchdogs to prevent the device from resetting.
 * By default watchdog is disabled after chip reset, but second stage bootloader may enable it again,
 * and if application does not disable it, it will reset the device.
 */
void stub_lib_clock_disable_watchdogs(void);

/**
 * @brief Enable the CPU performance counter used by ROM delay functions
 *
 * The ROM start code enables this counter, but a debugger can halt the CPU at the
 * reset vector before that code runs. ROM delays then wait forever on a stopped counter.
 * Call it once at stub entry, before anything that may use a ROM delay.
 */
void stub_lib_clock_enable_perf_counter(void);

#ifdef __cplusplus
}
#endif // __cplusplus
