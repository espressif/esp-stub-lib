/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <stdint.h>

#include <esp-stub-lib/bit_utils.h>
#include <esp-stub-lib/soc_utils.h>

#include <soc/cache_reg.h>

/**
 * @brief Run a cache sync operation, starting it twice
 *
 * The ROM Cache_WriteBack_* helpers start the sync only once and that start can be
 * lost, so ESP-IDF replaces them (ESP_ROM_CACHE_WRITEBACK_NEEDS_SYNC_TWICE_NO_MAP /
 * ESP_ROM_CACHE_WRITEBACK_NEEDS_SYNC_TWICE_MAP) with this register sequence.
 *
 * @param map Cache map bits (CACHE_MAP_*) to operate on
 * @param vaddr Start address, cache line aligned (0 together with size 0 for the whole cache)
 * @param size Size in bytes, cache line aligned
 * @param op Operation bit of CACHE_SYNC_CTRL_REG, e.g. CACHE_WRITEBACK_ENA
 */
static inline void stub_target_cache_sync_twice(uint32_t map, uint32_t vaddr, uint32_t size, uint32_t op)
{
    REG_WRITE(CACHE_SYNC_MAP_REG, map);
    REG_WRITE(CACHE_SYNC_ADDR_REG, vaddr);
    REG_WRITE(CACHE_SYNC_SIZE_REG, size);
    REG_WRITE(CACHE_SYNC_CTRL_REG, op);
    while (!REG_GET_BIT(CACHE_SYNC_CTRL_REG, CACHE_SYNC_DONE)) {
    }

    REG_WRITE(CACHE_SYNC_CTRL_REG, op);
    while (!REG_GET_BIT(CACHE_SYNC_CTRL_REG, CACHE_SYNC_DONE)) {
    }
}

/**
 * @brief Expand an address range to whole cache lines
 *
 * @param line_size Cache line size in bytes, a power of two
 * @param vaddr Start address, aligned down in place
 * @param size Size in bytes, updated in place to cover the original range
 */
static inline void stub_target_cache_align_range(uint32_t line_size, uint32_t *vaddr, uint32_t *size)
{
    uint32_t end = ALIGN_UP(*vaddr + *size, line_size);

    *vaddr = ALIGN_DOWN(*vaddr, line_size);
    *size = end - *vaddr;
}
