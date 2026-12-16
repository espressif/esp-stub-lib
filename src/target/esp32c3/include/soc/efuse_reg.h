/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <soc/reg_base.h>

#define EFUSE_RD_MAC_SPI_SYS_3_REG       (DR_REG_EFUSE_BASE + 0x50)
#define EFUSE_RD_MAC_SPI_SYS_4_REG       (DR_REG_EFUSE_BASE + 0x54)
#define EFUSE_RD_MAC_SPI_SYS_5_REG       (DR_REG_EFUSE_BASE + 0x58)

#define EFUSE_WAFER_VERSION_MINOR_LO_V   0x7U
#define EFUSE_WAFER_VERSION_MINOR_LO_S   18

#define EFUSE_K_RTC_LDO_V                0x7FU
#define EFUSE_K_RTC_LDO_S                7

#define EFUSE_K_DIG_LDO_V                0x7FU
#define EFUSE_K_DIG_LDO_S                14

#define EFUSE_V_RTC_DBIAS20_V            0xFFU
#define EFUSE_V_RTC_DBIAS20_S            21

#define EFUSE_V_DIG_DBIAS20_V            0x7U
#define EFUSE_V_DIG_DBIAS20_S            29

#define EFUSE_V_DIG_DBIAS20_1_V          0x1FU
#define EFUSE_V_DIG_DBIAS20_1_S          0

#define EFUSE_DIG_DBIAS_HVT_V            0x1FU
#define EFUSE_DIG_DBIAS_HVT_S            5

#define EFUSE_WAFER_VERSION_MINOR_HI_V   0x1U
#define EFUSE_WAFER_VERSION_MINOR_HI_S   23

#define EFUSE_WAFER_VERSION_MAJOR_V      0x3U
#define EFUSE_WAFER_VERSION_MAJOR_S      24
