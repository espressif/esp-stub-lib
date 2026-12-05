/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <esp-stub-lib/bit_utils.h>
#include <esp-stub-lib/log.h>
#include <esp-stub-lib/soc_utils.h>

#include <target/cache.h>
#include <target/mmu.h>

#include <private/cache_sync.h>

#include <soc/cache_reg.h>
#include <soc/ext_mem_reg.h>
#include <soc/spi_mem_compat.h>

extern void ROM_Boot_Cache_Init(void);
extern void Cache_Invalidate_All(void);
extern int Cache_Invalidate_Addr(uint32_t addr, uint32_t size);
extern void Cache_Freeze_Enable(int mode);
extern void Cache_Freeze_Disable(void);

#define CACHE_BUS_MASK        (CACHE_L1_CACHE_SHUT_BUS0 | CACHE_L1_CACHE_SHUT_BUS1)
#define CACHE_FREEZE_ACK_BUSY 0

uint32_t stub_target_cache_get_caps(void)
{
    return STUB_CACHE_CAP_HAS_INVALIDATE_ADDR | STUB_CACHE_CAP_SHARED_IDCACHE;
}

void stub_target_cache_writeback_all(void)
{
    stub_target_cache_sync_twice(CACHE_MAP_FLASH_CACHE, 0, 0, CACHE_WRITEBACK_ENA);
}

void stub_target_cache_writeback_addr(uint32_t vaddr, uint32_t size)
{
    stub_target_cache_align_range(MIN_CACHE_LINE_SIZE, &vaddr, &size);
    stub_target_cache_sync_twice(CACHE_MAP_FLASH_CACHE, vaddr, size, CACHE_WRITEBACK_ENA);
}

void stub_target_cache_invalidate_all(void)
{
    Cache_Invalidate_All();
}

void stub_target_cache_invalidate_addr(uint32_t vaddr, uint32_t size)
{
    Cache_Invalidate_Addr(vaddr, size);
}

void stub_target_cache_stop(void)
{
    Cache_Freeze_Enable(CACHE_FREEZE_ACK_BUSY);
}

void stub_target_cache_start(void)
{
    Cache_Freeze_Disable();
}

int stub_target_cache_is_enabled(void)
{
    uint32_t ctrl = REG_READ(CACHE_L1_CACHE_CTRL_REG);
    return stub_target_mmu_has_valid_entry() && !(ctrl & CACHE_BUS_MASK);
}

void stub_target_cache_init(void *state)
{
    (void)state;

    bool cache_was_enabled = stub_target_cache_is_enabled();
    if (!cache_was_enabled) {
        STUB_LOGD("Cache not enabled, initializing for DROM\n");
        ROM_Boot_Cache_Init();
    }
}
