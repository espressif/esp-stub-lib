/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <esp-stub-lib/bit_utils.h>

#include "reg_base.h"

/* ICache control: bus shut bits per core (IBUS0 = core0, IBUS1 = core1) */
#define CACHE_L1_ICACHE_CTRL_REG            (DR_REG_CACHE_BASE + 0x000)
#define CACHE_L1_ICACHE_SHUT_IBUS0          BIT(0)
#define CACHE_L1_ICACHE_SHUT_IBUS1          BIT(1)
#define CACHE_L1_ICACHE_BUS_MASK            0x3U

/* DCache control: bus shut bits per core (DBUS0 = core0, DBUS1 = core1) */
#define CACHE_L1_DCACHE_CTRL_REG            (DR_REG_CACHE_BASE + 0x004)
#define CACHE_L1_DCACHE_SHUT_DBUS0          BIT(0)
#define CACHE_L1_DCACHE_SHUT_DBUS1          BIT(1)
#define CACHE_L1_DCACHE_BUS_MASK            0x3U

#define CACHE_SYNC_CTRL_REG                 (DR_REG_CACHE_BASE + 0x9c)
#define CACHE_WRITEBACK_ENA                 BIT(2)
#define CACHE_SYNC_DONE                     BIT(4)

#define CACHE_SYNC_MAP_REG                  (DR_REG_CACHE_BASE + 0xa0)
#define CACHE_SYNC_ADDR_REG                 (DR_REG_CACHE_BASE + 0xa4)
#define CACHE_SYNC_SIZE_REG                 (DR_REG_CACHE_BASE + 0xa8)

/* Cache map bits; CACHE_MAP_FLASH_CACHE is the DCache. */
#define CACHE_MAP_ICACHE0                   BIT(0)
#define CACHE_MAP_ICACHE1                   BIT(1)
#define CACHE_MAP_FLASH_CACHE               BIT(4)
#define CACHE_MAP_ALL                       (CACHE_MAP_ICACHE0 | CACHE_MAP_ICACHE1 | CACHE_MAP_FLASH_CACHE)
#define MIN_CACHE_LINE_SIZE                 32

#define CACHE_L1_ICACHE0_AUTOLOAD_CTRL_REG  (DR_REG_CACHE_BASE + 0x0e8)
#define CACHE_L1_ICACHE0_AUTOLOAD_ENA       BIT(0)

#define CACHE_L1_ICACHE1_AUTOLOAD_CTRL_REG  (DR_REG_CACHE_BASE + 0x0fc)
#define CACHE_L1_ICACHE1_AUTOLOAD_ENA       BIT(0)

#define CACHE_L1_DCACHE_AUTOLOAD_CTRL_REG   (DR_REG_CACHE_BASE + 0x138)
#define CACHE_L1_DCACHE_AUTOLOAD_ENA        BIT(0)
