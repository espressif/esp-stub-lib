/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <stdint.h>

/**
 * @brief Wait until UART is idle
 *
 * @param uart_num UART port number
 */
void stub_target_uart_wait_idle(uint8_t uart_num);

/**
 * @brief Initialize UART
 *
 * @param uart_num UART port number
 */
void stub_target_uart_init(uint8_t uart_num);

/**
 * @brief Set UART baud rate
 *
 * @param uart_num UART port number
 * @param baudrate Baud rate
 */
void stub_target_uart_rominit_set_baudrate(uint8_t uart_num, uint32_t baudrate);

/**
 * @brief Flush any buffered transmit data.
 */
void stub_target_uart_tx_flush(uint8_t uart_no);

/**
 * @brief Configure UART RX timeout threshold and enable (SoC-specific layout).
 *
 * Default (weak): UART_TOUT_CONF_SYNC_REG + UART_REG_UPDATE_REG where present.
 * Override on targets that use MEM_CONF / CONF1 only layouts.
 *
 * @param uart_num UART port number
 * @param timeout Threshold (masked per SoC); 0 disables RX timeout.
 */
void stub_target_uart_set_rx_timeout(uint8_t uart_num, uint8_t timeout);

/**
 * @brief Wrapper for esp_rom_uart_attach
 *
 * Each target must implement this to adapt to its ROM function signature.
 * @param rxBuffer RX buffer pointer (may be ignored by some targets)
 */
void stub_target_rom_uart_attach(void *rxBuffer);

/**
 * @brief Wrapper for esp_rom_uart_init
 *
 * Each target must implement this to adapt to its ROM function signature.
 * @param uart_no UART number
 * @param clock Clock frequency (may be calculated internally by some targets)
 */
void stub_target_rom_uart_init(uint8_t uart_no, uint32_t clock);

typedef struct {
    uint32_t apb_mhz;
    uint32_t clk_div;
} stub_target_uart_clock_state_t;

/**
 * @brief Snapshot UART clock divider before a system clock change
 *
 * On targets where the UART is clocked from APB_CLK (ESP32 and ESP32-S2), waits for
 * TX idle and captures the current APB frequency and hardware divider so
 * stub_target_uart_post_clock_change() can rescale it. Weak default is a no-op.
 *
 * @param uart_num UART port number
 * @param state State filled for stub_target_uart_post_clock_change()
 */
void stub_target_uart_pre_clock_change(uint8_t uart_num, stub_target_uart_clock_state_t *state);

/**
 * @brief Rescale UART clock divider after a system clock change
 *
 * Pairs with stub_target_uart_pre_clock_change(). Weak default is a no-op.
 *
 * @param uart_num UART port number
 * @param state State captured by stub_target_uart_pre_clock_change()
 */
void stub_target_uart_post_clock_change(uint8_t uart_num, const stub_target_uart_clock_state_t *state);
