/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <stddef.h>
#include <stdint.h>

#include <soc_utils.h>

#include <esp-stub-lib/rom_wrappers.h>

#include <target/clock.h>
#include <target/uart.h>

#include <soc/uart_reg.h>

// These functions are defined in the ROM
extern void esp_rom_uart_attach(void);
extern void esp_rom_uart_init(uint8_t uart_no, uint32_t clock);
extern void esp_rom_uart_rx_intr_handler(void *para);
extern void esp_rom_isr_attach(int int_num, void *handler, void *arg);
extern void esp_rom_isr_unmask(int int_num);
extern void esp_rom_uart_set_as_console(uint8_t uart_no);
extern void esp_rom_uart_div_modify(uint8_t uart_no, uint32_t divisor);

void stub_target_rom_uart_attach(void *rxBuffer)
{
    (void)rxBuffer; // ESP32 ROM doesn't take parameter
    esp_rom_uart_attach();
}

void stub_target_rom_uart_init(uint8_t uart_no, uint32_t clock)
{
    esp_rom_uart_init(uart_no, clock);
}

void stub_target_uart_wait_idle(uint8_t uart_num)
{
    /*
     * ESP32 ROM's uart_tx_wait_idle has a bug: after clearing TX_DONE_INT and
     * flushing the TX FIFO, it loops while TX_DONE_INT_RAW is set instead of
     * clear, so it returns while the last byte is still shifting out. That
     * corrupts the closing SLIP byte on clock or baud changes at low baud
     * rates. Wait for both the TX FIFO and TX FSM to be idle.
     */
    while ((READ_PERI_REG(UART_STATUS_REG(uart_num)) & (UART_TXFIFO_CNT_M | UART_ST_UTX_OUT_M)) != 0U) {
    }
}

void stub_target_uart_init(uint8_t uart_num)
{
    stub_target_rom_uart_attach(NULL);
    stub_target_rom_uart_init(uart_num, stub_target_get_apb_freq());
    esp_rom_uart_set_as_console(uart_num);
}

void stub_target_uart_rominit_set_baudrate(uint8_t uart_num, uint32_t baudrate)
{
    stub_lib_delay_us(5 * 1000);

    uint32_t clk_div = (stub_target_get_apb_freq() << 4) / baudrate;
    stub_target_uart_wait_idle(uart_num);
    esp_rom_uart_div_modify(uart_num, clk_div);

    stub_lib_delay_us(5 * 1000);
}

void stub_target_uart_set_rx_timeout(uint8_t uart_num, uint8_t timeout)
{
    if (timeout > 0U) {
        SET_PERI_REG_BITS(UART_CONF1_REG(uart_num), UART_RX_TOUT_THRHD_V, timeout, UART_RX_TOUT_THRHD_S);
        SET_PERI_REG_BITS(UART_CONF1_REG(uart_num), UART_RX_TOUT_EN_V, 1U, UART_RX_TOUT_EN_S);
    } else {
        SET_PERI_REG_BITS(UART_CONF1_REG(uart_num), UART_RX_TOUT_EN_V, 0U, UART_RX_TOUT_EN_S);
    }
}

void stub_target_uart_pre_clock_change(uint8_t uart_num, stub_target_uart_clock_state_t *state)
{
    state->apb_mhz = 0U;
    state->clk_div = 0U;

    /*
     * UART runs from APB_CLK when UART_TICK_REF_ALWAYS_ON is set. Snapshot
     * its hardware divider before APB changes so any ROM-autobauded baud rate
     * is preserved across the clock switch.
     */
    const uint32_t old_apb_mhz = (stub_target_get_apb_freq() + (MHZ / 2U)) / MHZ;
    if (old_apb_mhz == 0U || REG_GET_BIT(UART_CONF0_REG(uart_num), UART_TICK_REF_ALWAYS_ON) == 0U) {
        return;
    }

    stub_target_uart_wait_idle(uart_num);
    const uint32_t reg = READ_PERI_REG(UART_CLKDIV_REG(uart_num));
    state->apb_mhz = old_apb_mhz;
    state->clk_div = ((reg & UART_CLKDIV_M) << 4) | ((reg >> UART_CLKDIV_FRAG_S) & UART_CLKDIV_FRAG_V);
}

void stub_target_uart_post_clock_change(uint8_t uart_num, const stub_target_uart_clock_state_t *state)
{
    if (state->apb_mhz == 0U || state->clk_div == 0U) {
        return;
    }

    const uint32_t new_apb_mhz = (stub_target_get_apb_freq() + (MHZ / 2U)) / MHZ;
    if (new_apb_mhz == 0U || new_apb_mhz == state->apb_mhz) {
        return;
    }

    const uint32_t new_uart_div = (state->clk_div * new_apb_mhz + (state->apb_mhz / 2U)) / state->apb_mhz;
    esp_rom_uart_div_modify(uart_num, new_uart_div);
}
