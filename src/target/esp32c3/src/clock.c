/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <stdint.h>

#include <esp-stub-lib/bit_utils.h>
#include <esp-stub-lib/rom_wrappers.h>
#include <esp-stub-lib/soc_utils.h>

#include <target/clock.h>

#include <soc/efuse_reg.h>
#include <soc/regi2c_dig_reg.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/soc.h>
#include <soc/system_reg.h>
#include <soc/uart_reg.h>

#define CPU_FREQ_MHZ                160

/* ESP-IDF's set_rtc_dig_dbias(): defaults for chips without eFuse PVT data. */
#define DIG_DBIAS_DEFAULT           28U
#define RTC_DBIAS_DEFAULT           28U
#define DIG_DBIAS_PVT_MARGIN        4U
/* Chip revisions before v0.3 have no PVT dbias in eFuse. */
#define DBIAS_PVT_MIN_CHIP_REVISION 3U

/* ESP-IDF's nominal C3 LDO calibration values, scaled by 10000. */
#define K_RTC_MID_MUL10000          215
#define K_DIG_MID_MUL10000          213
#define V_RTC_MID_MUL10000          10800
#define V_DIG_MID_MUL10000          10860

#define DBIAS_MIN                   15U
#define DBIAS_MAX                   31U
#define DBIAS_RTC_TOLERANCE         250
#define DBIAS_CALIBRATION_DIVISOR   500
#define DBIAS_SETTLE_US             40
#define PLL_STEP_FREQ_MHZ           80
#define PLL_STEP_SETTLE_US          100

extern uint32_t esp_rom_get_xtal_freq(void);
extern void esp_rom_set_cpu_ticks_per_us(uint32_t ticks_per_us);
extern uint32_t esp_rom_get_apb_freq(void);
extern uint32_t esp_rom_get_cpu_ticks_per_us(void);
extern void
esp_rom_regi2c_write_mask(uint8_t block, uint8_t host_id, uint8_t reg_add, uint8_t msb, uint8_t lsb, uint8_t data);

static uint32_t s_cpu_freq = 0;

static uint32_t efuse_field(uint32_t reg, uint32_t mask, unsigned shift)
{
    return (REG_READ(reg) >> shift) & mask;
}

static int32_t sign_magnitude(uint32_t value, uint32_t sign_bit, uint32_t magnitude_mask)
{
    return (value & sign_bit) ? -(int32_t)(value & magnitude_mask) : (int32_t)value;
}

static uint32_t get_chip_revision(void)
{
    uint32_t major = efuse_field(EFUSE_RD_MAC_SPI_SYS_5_REG, EFUSE_WAFER_VERSION_MAJOR_V, EFUSE_WAFER_VERSION_MAJOR_S);
    uint32_t minor_hi =
        efuse_field(EFUSE_RD_MAC_SPI_SYS_5_REG, EFUSE_WAFER_VERSION_MINOR_HI_V, EFUSE_WAFER_VERSION_MINOR_HI_S);
    uint32_t minor_lo =
        efuse_field(EFUSE_RD_MAC_SPI_SYS_3_REG, EFUSE_WAFER_VERSION_MINOR_LO_V, EFUSE_WAFER_VERSION_MINOR_LO_S);

    return major * 100U + ((minor_hi << 3) | minor_lo);
}

static int32_t get_k_rtc_ldo(void)
{
    uint32_t raw = efuse_field(EFUSE_RD_MAC_SPI_SYS_4_REG, EFUSE_K_RTC_LDO_V, EFUSE_K_RTC_LDO_S);
    return sign_magnitude(raw, BIT(6), 0x3FU);
}

static int32_t get_k_dig_ldo(void)
{
    uint32_t raw = efuse_field(EFUSE_RD_MAC_SPI_SYS_4_REG, EFUSE_K_DIG_LDO_V, EFUSE_K_DIG_LDO_S);
    return sign_magnitude(raw, BIT(6), 0x3FU);
}

static int32_t get_v_rtc_dbias20(void)
{
    uint32_t raw = efuse_field(EFUSE_RD_MAC_SPI_SYS_4_REG, EFUSE_V_RTC_DBIAS20_V, EFUSE_V_RTC_DBIAS20_S);
    return sign_magnitude(raw, BIT(7), 0x7FU);
}

static int32_t get_v_dig_dbias20(void)
{
    uint32_t low = efuse_field(EFUSE_RD_MAC_SPI_SYS_4_REG, EFUSE_V_DIG_DBIAS20_V, EFUSE_V_DIG_DBIAS20_S);
    uint32_t high = efuse_field(EFUSE_RD_MAC_SPI_SYS_5_REG, EFUSE_V_DIG_DBIAS20_1_V, EFUSE_V_DIG_DBIAS20_1_S);
    return sign_magnitude((high << 3) | low, BIT(7), 0x7FU);
}

/* ESP-IDF's get_rtc_dbias_by_efuse(): lowest RTC dbias close enough to the digital voltage. */
static uint32_t get_rtc_dbias(uint32_t dig_dbias)
{
    int32_t rtc_voltage_at_20 = V_RTC_MID_MUL10000 + get_v_rtc_dbias20() * 10000 / DBIAS_CALIBRATION_DIVISOR;
    int32_t dig_voltage_at_20 = V_DIG_MID_MUL10000 + get_v_dig_dbias20() * 10000 / DBIAS_CALIBRATION_DIVISOR;
    int32_t rtc_slope = K_RTC_MID_MUL10000 + get_k_rtc_ldo();
    int32_t dig_slope = K_DIG_MID_MUL10000 + get_k_dig_ldo();
    int32_t dig_voltage = dig_voltage_at_20 + dig_slope * ((int32_t)dig_dbias - 20);

    for (uint32_t dbias = DBIAS_MIN; dbias < DBIAS_MAX; ++dbias) {
        int32_t rtc_voltage = rtc_voltage_at_20 + rtc_slope * ((int32_t)dbias - 20);
        if (rtc_voltage >= dig_voltage - DBIAS_RTC_TOLERANCE) {
            return dbias;
        }
    }
    return DBIAS_MAX;
}

static void get_dbias(uint32_t *rtc_dbias, uint32_t *dig_dbias)
{
    *rtc_dbias = RTC_DBIAS_DEFAULT;
    *dig_dbias = DIG_DBIAS_DEFAULT;

    if (get_chip_revision() < DBIAS_PVT_MIN_CHIP_REVISION) {
        return;
    }

    uint32_t hvt = efuse_field(EFUSE_RD_MAC_SPI_SYS_5_REG, EFUSE_DIG_DBIAS_HVT_V, EFUSE_DIG_DBIAS_HVT_S);
    if (hvt == 0U) {
        return;
    }

    *dig_dbias = MIN(hvt + DIG_DBIAS_PVT_MARGIN, DBIAS_MAX);
    *rtc_dbias = get_rtc_dbias(*dig_dbias);
}

static void set_regulator_dbias(uint32_t rtc_dbias, uint32_t dig_dbias)
{
    esp_rom_regi2c_write_mask(I2C_DIG_REG,
                              I2C_DIG_REG_HOSTID,
                              I2C_DIG_REG_EXT_RTC_DREG,
                              I2C_DIG_REG_EXT_RTC_DREG_MSB,
                              I2C_DIG_REG_EXT_RTC_DREG_LSB,
                              (uint8_t)rtc_dbias);
    esp_rom_regi2c_write_mask(I2C_DIG_REG,
                              I2C_DIG_REG_HOSTID,
                              I2C_DIG_REG_EXT_DIG_DREG,
                              I2C_DIG_REG_EXT_DIG_DREG_MSB,
                              I2C_DIG_REG_EXT_DIG_DREG_LSB,
                              (uint8_t)dig_dbias);
}

void stub_target_clock_init(void)
{
    uint32_t rtc_dbias;
    uint32_t dig_dbias;

    /*
     * The ROM leaves the regulators at their reset value. Set the voltage
     * ESP-IDF calibrates for 160 MHz before switching the CPU to the PLL.
     */
    get_dbias(&rtc_dbias, &dig_dbias);
    set_regulator_dbias(rtc_dbias, dig_dbias);
    stub_lib_delay_us(DBIAS_SETTLE_US);

    /*
     * Switch to the PLL with CPUPERIOD_SEL still at its reset value (80 MHz)
     * and let it settle before going to 160 MHz. ESP-IDF switches directly,
     * so this step may not be necessary, but it is what was tested on a
     * chip that hung over USB-Serial/JTAG without the voltage setup.
     */
    esp_rom_set_cpu_ticks_per_us(PLL_STEP_FREQ_MHZ);
    REG_SET_FIELD(SYSTEM_SYSCLK_CONF_REG, SYSTEM_SOC_CLK_SEL, 1);
    REG_SET_FIELD(SYSTEM_CPU_PER_CONF_REG, SYSTEM_PLL_FREQ_SEL, 1);
    stub_lib_delay_us(PLL_STEP_SETTLE_US);

    s_cpu_freq = CPU_FREQ_MHZ * MHZ;
    esp_rom_set_cpu_ticks_per_us(CPU_FREQ_MHZ);
    REG_SET_FIELD(SYSTEM_CPU_PER_CONF_REG, SYSTEM_CPUPERIOD_SEL, 1);
}

uint32_t stub_target_get_cpu_freq(void)
{
    if (s_cpu_freq == 0) {
        return esp_rom_get_cpu_ticks_per_us() * MHZ;
    }
    return s_cpu_freq;
}

uint32_t stub_target_get_apb_freq(void)
{
    return esp_rom_get_apb_freq();
}

#define RTC_CNTL_WDT_KEY 0x50D83AA1
#define RTC_CNTL_SWD_KEY 0x8F1D312A

void stub_target_clock_disable_watchdogs(void)
{
    // Disable RWDT (RTC Watchdog)
    REG_SET_BIT(RTC_CNTL_INT_CLR_REG, RTC_CNTL_WDT_INT_CLR);
    WRITE_PERI_REG(RTC_CNTL_WDTWPROTECT_REG, RTC_CNTL_WDT_KEY);
    WRITE_PERI_REG(RTC_CNTL_WDTCONFIG0_REG, 0x0);
    WRITE_PERI_REG(RTC_CNTL_WDTWPROTECT_REG, 0x0);

    // Configure SWD (Super Watchdog) to autofeed
    REG_SET_BIT(RTC_CNTL_INT_CLR_REG, RTC_CNTL_SWD_INT_CLR);
    WRITE_PERI_REG(RTC_CNTL_SWD_WPROTECT_REG, RTC_CNTL_SWD_KEY);
    SET_PERI_REG_MASK(RTC_CNTL_SWD_CONF_REG, RTC_CNTL_SWD_AUTO_FEED_EN);
    WRITE_PERI_REG(RTC_CNTL_SWD_WPROTECT_REG, 0x0);
}
