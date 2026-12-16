/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <stdbool.h>
#include <stdint.h>

#include <esp-stub-lib/bit_utils.h>
#include <esp-stub-lib/soc_utils.h>

#include <target/clock.h>

#include <soc/efuse_reg.h>
#include <soc/regi2c_dig_reg.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/system_reg.h>
#include <soc/timer_group_reg.h>

extern void esp_rom_set_cpu_ticks_per_us(uint32_t ticks_per_us);
extern uint32_t esp_rom_get_cpu_ticks_per_us(void);
extern void esp_rom_delay_us(uint32_t us);
extern void
esp_rom_regi2c_write_mask(uint8_t block, uint8_t host_id, uint8_t reg_add, uint8_t msb, uint8_t lsb, uint8_t data);

/* ESP-IDF's set_rtc_dig_dbias(): defaults for chips without eFuse PVT data. */
#define DIG_DBIAS_DEFAULT       26U
#define RTC_DBIAS_DEFAULT       31U

/*
 * ESP-IDF's get_rtc_dbias_by_efuse(). The eFuse holds offsets from these
 * nominal regulator voltages (in mV) at the named dbias points. The
 * digital and RTC voltages are each a line through two of the points.
 */
#define DIG_SLP_DBIAS2_MV       705
#define DIG_SLP_DBIAS26_STEP_MV 502
#define DIG_ACT_DBIAS26_STEP_MV 10
#define RTC_SLP_DBIAS29_MV      1160
#define RTC_SLP_DBIAS31_STEP_MV 37
#define RTC_ACT_DBIAS31_STEP_MV 8
#define RTC_ACT_DBIAS13_MV      860

#define DBIAS_MIN               15U
#define DBIAS_MAX               31U
#define DBIAS_SETTLE_US         40

/*
 * The TIMG0 calibration unit measures XTAL frequency by counting XTAL clock
 * edges that occur during N_SLOW_CYCLES cycles of the RC_FAST/256 clock:
 *
 *   xtal_hz = cal_val * (RC_FAST_HZ / 256) / N_SLOW_CYCLES
 *
 * RC_FAST_HZ is the nominal value (17.5 MHz). The actual per-chip frequency
 * varies with silicon and can reach ~20 MHz, causing xtal_mhz to read ~12%
 * lower than the true value (e.g. 40 MHz crystal measures as ~35 MHz).
 * Snapping to the correct discrete ESP32-C2 XTAL option (26 or 40 MHz)
 * tolerates this error as long as the measurement stays on the correct side
 * of the midpoint (33 MHz).
 *
 * N_SLOW_CYCLES = 10 gives a ~128 µs measurement window at 20 MHz RC_FAST.
 * TIMEOUT_THRES = N_SLOW_CYCLES << 12 = 40960 XTAL cycles ≈ 1 ms at 40 MHz,
 * roughly 7× the expected window — ample margin before declaring failure.
 */
#define RC_FAST_HZ              17500000UL
#define N_SLOW_CYCLES           10u
#define TIMEOUT_THRES           (N_SLOW_CYCLES << 12)

static uint32_t s_cpu_freq = 0;
static uint32_t s_crystal_freq = 0;

/*
 * Estimate the XTAL frequency using the TIMG0 hardware calibration unit.
 * Returns 26 or 40 MHz in Hz. Falls back to 40 MHz on hardware timeout.
 */
static uint32_t detected_crystal_freq(void)
{
    /* Enable TIMG0 peripheral clock and release it from reset. */
    SET_PERI_REG_MASK(SYSTEM_PERIP_CLK_EN0_REG, SYSTEM_TIMERGROUP_CLK_EN);
    CLEAR_PERI_REG_MASK(SYSTEM_PERIP_RST_EN0_REG, SYSTEM_TIMERGROUP_RST);

    /* Snapshot the clock config so we can restore it afterwards. */
    uint32_t saved_clk_conf = READ_PERI_REG(RTC_CNTL_CLK_CONF_REG);
    int rc_fast_was_on = !(saved_clk_conf & RTC_CNTL_ENB_CK8M);
    int d256_was_on = !(saved_clk_conf & RTC_CNTL_ENB_CK8M_DIV);
    int d256_digi_was = (saved_clk_conf & RTC_CNTL_DIG_CLK8M_D256_EN);

    /* Enable RC_FAST oscillator and its /256 divider, then wait for the
     * oscillator to stabilise (datasheet recommends ≥50 µs). CK8M_WAIT=5
     * mirrors the value IDF uses in clk_ll_rc_fast_enable(). */
    CLEAR_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_ENB_CK8M);
    REG_SET_FIELD(RTC_CNTL_TIMER1_REG, RTC_CNTL_CK8M_WAIT, 5u);
    CLEAR_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_ENB_CK8M_DIV);
    esp_rom_delay_us(50);

    /* Route the RC_FAST/256 signal onto the digital bus that feeds TIMG. */
    SET_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_DIG_CLK8M_D256_EN);

    /* If cycling calibration is already running, force a quick timeout so
     * we can safely reconfigure the calibration registers. */
    if (GET_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_START_CYCLING)) {
        REG_SET_FIELD(TIMG_RTCCALICFG2_REG(0), TIMG_RTC_CALI_TIMEOUT_THRES, 1u);
        while (!GET_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_RDY) &&
               !GET_PERI_REG_MASK(TIMG_RTCCALICFG2_REG(0), TIMG_RTC_CALI_TIMEOUT))
            ;
    }

    /* Configure one-shot calibration: source = RC_FAST/256 (CLK_SEL=1),
     * count N_SLOW_CYCLES slow-clock cycles, set the timeout guard. */
    REG_SET_FIELD(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_CLK_SEL, 1u);
    CLEAR_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_START_CYCLING);
    REG_SET_FIELD(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_MAX, N_SLOW_CYCLES);
    REG_SET_FIELD(TIMG_RTCCALICFG2_REG(0), TIMG_RTC_CALI_TIMEOUT_THRES, TIMEOUT_THRES);

    /* Rising edge on CALI_START launches the measurement and simultaneously
     * clears the CALI_RDY and CALI_TIMEOUT flags from any previous run. */
    CLEAR_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_START);
    SET_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_START);

    uint32_t cal_val = 0;
    while (1) {
        if (GET_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_RDY)) {
            cal_val = REG_GET_FIELD(TIMG_RTCCALICFG1_REG(0), TIMG_RTC_CALI_VALUE);
            break;
        }
        if (GET_PERI_REG_MASK(TIMG_RTCCALICFG2_REG(0), TIMG_RTC_CALI_TIMEOUT)) {
            break;
        }
    }
    CLEAR_PERI_REG_MASK(TIMG_RTCCALICFG_REG(0), TIMG_RTC_CALI_START);

    /* Restore clock config to whatever it was before we touched it. */
    if (!d256_digi_was) {
        CLEAR_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_DIG_CLK8M_D256_EN);
    }
    if (!rc_fast_was_on) {
        SET_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_ENB_CK8M);
        REG_SET_FIELD(RTC_CNTL_TIMER1_REG, RTC_CNTL_CK8M_WAIT, 20u);
    }
    if (!d256_was_on) {
        SET_PERI_REG_MASK(RTC_CNTL_CLK_CONF_REG, RTC_CNTL_ENB_CK8M_DIV);
    }

    if (cal_val == 0) {
        return 40 * MHZ;
    }

    /* Convert the raw edge count to MHz. The 64-bit intermediate prevents
     * overflow (cal_val × RC_FAST_HZ can exceed 2^32 at the values involved). */
    uint32_t xtal_mhz = (uint32_t)((uint64_t)cal_val * RC_FAST_HZ / (256UL * N_SLOW_CYCLES * 1000000UL));

    /* Snap to 26 or 40 MHz — the only two crystals used on ESP32-C2.
     * Threshold is the midpoint (33 MHz). Even with RC_FAST running ~14%
     * above nominal, a 26 MHz crystal measures ~22 MHz and a 40 MHz crystal
     * measures ~35 MHz, both comfortably on the correct side of 33 MHz. */
    return (xtal_mhz < 33) ? 26 * MHZ : 40 * MHZ;
}

static uint32_t efuse_field(uint32_t reg, uint32_t mask, unsigned shift)
{
    return (REG_READ(reg) >> shift) & mask;
}

static int32_t sign_magnitude(uint32_t value, uint32_t sign_bit, uint32_t magnitude_mask)
{
    return (value & sign_bit) ? -(int32_t)(value & magnitude_mask) : (int32_t)value;
}

static bool has_pvt_dbias_calibration(void)
{
    uint32_t major = efuse_field(EFUSE_RD_BLK2_DATA1_REG, EFUSE_BLK_VERSION_MAJOR_V, EFUSE_BLK_VERSION_MAJOR_S);
    uint32_t minor = efuse_field(EFUSE_RD_BLK2_DATA1_REG, EFUSE_BLK_VERSION_MINOR_V, EFUSE_BLK_VERSION_MINOR_S);

    /* Same block-version test as ESP-IDF's set_rtc_dig_dbias() (dbias scheme 1). */
    return major > 0U || minor >= 1U;
}

/* ESP-IDF's get_rtc_dbias_by_efuse(): lowest RTC dbias whose voltage reaches the digital voltage. */
static uint32_t get_rtc_dbias(uint32_t dig_dbias)
{
    int32_t dig_slp_dbias2 =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA3_REG, EFUSE_DIG_LDO_SLP_DBIAS2_V, EFUSE_DIG_LDO_SLP_DBIAS2_S),
                       BIT(6),
                       0x3FU);
    int32_t dig_slp_dbias26 =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA3_REG, EFUSE_DIG_LDO_SLP_DBIAS26_V, EFUSE_DIG_LDO_SLP_DBIAS26_S),
                       BIT(7),
                       0x7FU);
    uint32_t dig_act_dbias26_lo =
        efuse_field(EFUSE_RD_BLK2_DATA3_REG, EFUSE_DIG_LDO_ACT_DBIAS26_V, EFUSE_DIG_LDO_ACT_DBIAS26_S);
    uint32_t dig_act_dbias26_hi =
        efuse_field(EFUSE_RD_BLK2_DATA4_REG, EFUSE_DIG_LDO_ACT_DBIAS26_1_V, EFUSE_DIG_LDO_ACT_DBIAS26_1_S);
    int32_t dig_act_dbias26 = sign_magnitude((dig_act_dbias26_hi << 3) | dig_act_dbias26_lo, BIT(5), 0x1FU);
    int32_t dig_act_step =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA4_REG, EFUSE_DIG_LDO_ACT_STEPD10_V, EFUSE_DIG_LDO_ACT_STEPD10_S),
                       BIT(3),
                       0x7U);
    int32_t rtc_slp_dbias29 =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA4_REG, EFUSE_RTC_LDO_SLP_DBIAS29_V, EFUSE_RTC_LDO_SLP_DBIAS29_S),
                       BIT(8),
                       0xFFU);
    int32_t rtc_slp_dbias31 =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA4_REG, EFUSE_RTC_LDO_SLP_DBIAS31_V, EFUSE_RTC_LDO_SLP_DBIAS31_S),
                       BIT(5),
                       0x1FU);
    uint32_t rtc_act_dbias31_lo =
        efuse_field(EFUSE_RD_BLK2_DATA4_REG, EFUSE_RTC_LDO_ACT_DBIAS31_V, EFUSE_RTC_LDO_ACT_DBIAS31_S);
    uint32_t rtc_act_dbias31_hi =
        efuse_field(EFUSE_RD_BLK2_DATA5_REG, EFUSE_RTC_LDO_ACT_DBIAS31_1_V, EFUSE_RTC_LDO_ACT_DBIAS31_1_S);
    int32_t rtc_act_dbias31 = sign_magnitude((rtc_act_dbias31_hi << 3) | rtc_act_dbias31_lo, BIT(5), 0x1FU);
    int32_t rtc_act_dbias13 =
        sign_magnitude(efuse_field(EFUSE_RD_BLK2_DATA5_REG, EFUSE_RTC_LDO_ACT_DBIAS13_V, EFUSE_RTC_LDO_ACT_DBIAS13_S),
                       BIT(7),
                       0x7FU);

    /* Digital voltages at dbias 2, 9 and 26, in sleep (slp) and active (act) mode. */
    dig_slp_dbias2 += DIG_SLP_DBIAS2_MV;
    dig_slp_dbias26 += dig_slp_dbias2 + DIG_SLP_DBIAS26_STEP_MV;
    dig_act_dbias26 += dig_slp_dbias26 + DIG_ACT_DBIAS26_STEP_MV;
    int32_t dig_slp_dbias9 = dig_slp_dbias26 - (dig_slp_dbias26 - dig_slp_dbias2) * 17 / 24;
    int32_t dig_act_dbias9 = dig_slp_dbias9 + (dig_act_dbias26 - dig_slp_dbias26) - dig_act_step * 17 / 10;

    /* RTC voltages at dbias 13, 29 and 31. */
    rtc_slp_dbias29 += RTC_SLP_DBIAS29_MV;
    rtc_slp_dbias31 += rtc_slp_dbias29 + RTC_SLP_DBIAS31_STEP_MV;
    rtc_act_dbias31 += rtc_slp_dbias31 + RTC_ACT_DBIAS31_STEP_MV;
    rtc_act_dbias13 += RTC_ACT_DBIAS13_MV;

    int32_t dig_slope = (dig_act_dbias26 - dig_act_dbias9) / 17;
    int32_t dig_offset = dig_act_dbias26 - dig_slope * 26;
    int32_t dig_voltage = dig_slope * (int32_t)dig_dbias + dig_offset;

    int32_t rtc_slope = (rtc_act_dbias31 - rtc_act_dbias13) / 18;
    int32_t rtc_offset = rtc_act_dbias31 - rtc_slope * 31;

    for (uint32_t dbias = DBIAS_MIN; dbias <= DBIAS_MAX; ++dbias) {
        if (rtc_slope * (int32_t)dbias + rtc_offset >= dig_voltage) {
            return dbias;
        }
    }
    return RTC_DBIAS_DEFAULT;
}

static void get_dbias(uint32_t *rtc_dbias, uint32_t *dig_dbias)
{
    *rtc_dbias = RTC_DBIAS_DEFAULT;
    *dig_dbias = DIG_DBIAS_DEFAULT;

    if (!has_pvt_dbias_calibration()) {
        return;
    }

    uint32_t hvt = efuse_field(EFUSE_RD_BLK2_DATA3_REG, EFUSE_DIG_DBIAS_HVT_V, EFUSE_DIG_DBIAS_HVT_S);
    if (hvt == 0U) {
        return;
    }

    *dig_dbias = hvt;
    *rtc_dbias = get_rtc_dbias(hvt);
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
     * ESP-IDF calibrates for 120 MHz before switching the CPU to the PLL.
     */
    get_dbias(&rtc_dbias, &dig_dbias);
    set_regulator_dbias(rtc_dbias, dig_dbias);
    esp_rom_delay_us(DBIAS_SETTLE_US);

    /*
     * TODO: Increase CPU frequency to at least 80 MHz for 26 MHz crystal.
     */
    s_crystal_freq = detected_crystal_freq();
    s_cpu_freq = s_crystal_freq * 2;
    esp_rom_set_cpu_ticks_per_us(s_cpu_freq / MHZ);

    // This enables PLL which multiplies the crystal frequency by 12/6 = 2x.
    REG_SET_FIELD(SYSTEM_SYSCLK_CONF_REG, SYSTEM_SOC_CLK_SEL, 1);
    REG_SET_FIELD(SYSTEM_CPU_PER_CONF_REG, SYSTEM_PLL_FREQ_SEL, 0);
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
    // APB frequency is the same as crystal frequency.
    if (s_crystal_freq == 0) {
        s_crystal_freq = detected_crystal_freq();
    }
    return s_crystal_freq;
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
