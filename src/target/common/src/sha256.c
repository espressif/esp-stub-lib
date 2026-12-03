/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <esp_rom_caps.h>

#include <target/sha256.h>

#if defined(ESP_ROM_SHA_ENABLE_RESETS_HMAC) && ESP_ROM_SHA_ENABLE_RESETS_HMAC
#include <esp-stub-lib/bit_utils.h>
#include <esp-stub-lib/soc_utils.h>

#include <soc/pcr_reg.h>
#include <soc/soc_caps.h>
#endif

#define SHA2_256 2

/*
 * Opaque buffer for the ROM SHA_CTX struct (not packed, 216 bytes with
 * natural alignment padding). Declared as uint32_t to match the 4-byte
 * alignment the ROM expects for its uint32_t state[] and total_bits[] fields.
 */
static uint32_t sha_ctx[54]; // 216 bytes = sizeof(SHA_CTX)

extern void ets_sha_enable(void);
extern void ets_sha_disable(void);
extern int ets_sha_init(void *ctx, int type);
extern void ets_sha_update(void *ctx, const void *data, uint32_t data_len, bool update_ctx);
extern int ets_sha_finish(void *ctx, uint8_t *digest);

#if defined(ESP_ROM_SHA_ENABLE_RESETS_HMAC) && ESP_ROM_SHA_ENABLE_RESETS_HMAC
/*
 * The ROM ets_sha_enable() on these chips also resets HMAC, which drops a JTAG
 * that was re-enabled with an HMAC token, and the debugger loses the target.
 * Enable SHA here as the ROM does, but without the HMAC reset. HMAC, DS and
 * ECDSA hold SHA in reset, so they are only taken out of reset. Only SHA itself
 * is reset.
 */
static void sha_enable(void)
{
    REG_SET_BIT(PCR_SHA_CONF_REG, PCR_SHA_CLK_EN);
    REG_CLR_BIT(PCR_HMAC_CONF_REG, PCR_HMAC_RST_EN);
#if defined(SOC_DS_SUPPORTED) && SOC_DS_SUPPORTED
    REG_CLR_BIT(PCR_DS_CONF_REG, PCR_DS_RST_EN);
#endif
    REG_CLR_BIT(PCR_ECDSA_CONF_REG, PCR_ECDSA_RST_EN);
    REG_SET_BIT(PCR_SHA_CONF_REG, PCR_SHA_RST_EN);
    REG_CLR_BIT(PCR_SHA_CONF_REG, PCR_SHA_RST_EN);

    while (!REG_GET_BIT(PCR_SHA_CONF_REG, PCR_SHA_READY)) {
    }
}
#else
static void sha_enable(void)
{
    ets_sha_enable();
}
#endif

void __attribute__((weak)) stub_target_sha256_start(void)
{
    sha_enable();
    ets_sha_init(sha_ctx, SHA2_256);
}

void __attribute__((weak)) stub_target_sha256_data(const void *data, uint32_t data_len)
{
    ets_sha_update(sha_ctx, data, data_len, false);
}

void __attribute__((weak)) stub_target_sha256_finish(uint8_t *digest)
{
    if (!digest) {
        memset(sha_ctx, 0, sizeof(sha_ctx));
        ets_sha_disable();
        return;
    }
    ets_sha_finish(sha_ctx, digest);
    ets_sha_disable();
}
