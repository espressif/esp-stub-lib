/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <esp-stub-lib/clock.h>
#include <esp-stub-lib/rom_wrappers.h>

#include <target/clock.h>
#include <target/uart.h>

void stub_lib_clock_init(void)
{
    stub_target_clock_init();
    // Wait for the clocks to stabilize. Minimum delay is highly target-dependent
    // (e.g. ESP32-P4 ECO7 needs more than other revisions).
    stub_lib_delay_us(10000);
}

void stub_lib_clock_init_preserve_uart(uart_port_t uart_num)
{
    stub_target_uart_clock_state_t uart_state = { 0 };

    stub_target_uart_pre_clock_change(uart_num, &uart_state);
    stub_lib_clock_init();
    stub_target_uart_post_clock_change(uart_num, &uart_state);
}

void stub_lib_clock_disable_watchdogs(void)
{
    stub_target_clock_disable_watchdogs();
}

void stub_lib_clock_enable_perf_counter(void)
{
    stub_target_clock_enable_perf_counter();
}
