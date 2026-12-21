/*
 * SPDX-FileCopyrightText: 2025-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct stub_lib_flash_config {
    uint32_t flash_id;
    uint32_t flash_size;
    uint32_t block_size;
    uint32_t sector_size;
    uint32_t page_size;
    uint32_t status_mask;
} stub_lib_flash_config_t;

typedef enum {
    STUB_LIB_FLASH_ATTACH_ALWAYS = 0,
    STUB_LIB_FLASH_ATTACH_IF_NEEDED,
} stub_lib_flash_attach_policy_t;

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

/**
 * @brief Update SPI Flash configuration.
 *
 * @param config Flash configuration
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_FAIL
 * - STUB_LIB_ERR_INVALID_ARG
 */
int stub_lib_flash_update_config(stub_lib_flash_config_t *config);

/**
 * @brief Attach SPI Flash to the hardware.
 *
 * @param ishspi SPI Flash configuration
 * @param legacy Legacy mode - disable quad mode
 */
void stub_lib_flash_attach(uint32_t ishspi, bool legacy);

/**
 * @brief Raise the SPI1 flash clock and use fast reads.
 *
 * Sets the SPI1 clock to at most 48 MHz and makes stub_lib_flash_read_buff()
 * use fast read (0x0B), or dual output (0x3B) where supported, instead of
 * the slow read (0x03) the ROM attach leaves.
 *
 * Not called by stub_lib_flash_init() or stub_lib_flash_attach(), and not
 * undone by stub_lib_flash_deinit(). Call after init, and again after
 * attach, as the ROM attach sets its own clock.
 */
void stub_lib_flash_enable_fast_read(void);

/**
 * @brief Return the size in bytes of the target-specific flash state buffer.
 *
 * The caller must allocate at least this many bytes, aligned to uint32_t, and
 * pass the buffer to stub_lib_flash_init() / stub_lib_flash_init_ex().
 * Returns 0 if the target does not require any state save/restore.
 */
size_t stub_lib_flash_state_size(void) __attribute__((const));

/**
 * @brief Initialize SPI Flash before any use.
 *
 * Configure SPI, Flash ID, flash size, and the internal ROM's config.
 *
 * @param state Pre-allocated buffer of at least stub_lib_flash_state_size()
 *              bytes, or NULL if no state save is needed.
 *
 * @return Error code:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_UNKNOWN_FLASH_ID
 */
int stub_lib_flash_init(void *state);

/**
 * @brief Initialize SPI Flash before any use with explicit attach policy.
 *
 * Configure SPI, Flash ID, flash size, and the internal ROM's config.
 *
 * @param state Pre-allocated buffer of at least stub_lib_flash_state_size()
 *              bytes, or NULL if no state save is needed.
 * @param attach_policy Whether to always perform ROM flash attach or skip it when not needed.
 * @param enable_4byte_cache_mode If true and flash size exceeds 16MB, reconfigure the
 *              SPI0 cache for 32-bit addressing so MMU-mapped reads work above 16MB.
 *              Set to false when the caller does not perform cache/MMU reads
 *
 * @return Error code:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_UNKNOWN_FLASH_ID
 */
int stub_lib_flash_init_ex(void *state, stub_lib_flash_attach_policy_t attach_policy, bool enable_4byte_cache_mode);

/**
 * @brief Restore flash state at the end of the stub.
 *
 * @param state If non-NULL, the state is restored from the state that was saved by stub_lib_flash_init().
 */
void stub_lib_flash_deinit(const void *state);

/**
 * @brief Retrieve SPI Flash information.
 *
 * @param[out] info Pointer to receive the result.
 */
void stub_lib_flash_get_config(stub_lib_flash_config_t *config);

/**
 * @brief Read data from SPI flash into a buffer.
 *
 * @param addr Address to read from. Should be 4 bytes aligned.
 * @param buffer Destination buffer
 * @param size Number of bytes to read. Should be 4 bytes aligned.
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_FLASH_READ_UNALIGNED
 * - STUB_LIB_ERR_FLASH_READ
 */
int stub_lib_flash_read_buff(uint32_t addr, void *buffer, uint32_t size);

/**
 * @brief Write data to SPI flash from a buffer.
 *
 * @param addr Address to write to. Unencrypted writes may use any offset; partial words use 0xFF padding. Encrypted
 *             writes require a 16-byte aligned address.
 * @param buffer Source buffer
 * @param size Number of bytes to write. Unencrypted writes may use any length; the tail is padded to a word with 0xFF.
 *             Encrypted writes require a 16-byte aligned size.
 * @param encrypt Whether to use encrypted write
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_FLASH_WRITE_UNALIGNED
 * - STUB_LIB_ERR_FLASH_WRITE
 */
int stub_lib_flash_write_buff(uint32_t addr, const void *buffer, uint32_t size, bool encrypt);

/**
 * @brief Erase a region of flash.
 *
 * @param addr Address to start erasing from. Must be sector-aligned (4KB).
 * @param size Number of bytes to erase. Must be sector-aligned (4KB).
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_INVALID_ARG if addr or size is not sector-aligned
 * - STUB_LIB_ERR_TIMEOUT if flash erase does not complete in time
 */
int stub_lib_flash_erase_area(uint32_t addr, uint32_t size);

/**
 * @brief ROM SPIEraseArea path for a flash region
 *
 * For internal flash <= 16MB only. Callers that need the ROM routine explicitly
 * can use this API. For > 16MB flash, returns STUB_LIB_ERR_NOT_SUPPORTED
 * and stub_lib_flash_erase_area must be used instead.
 *
 * @param addr Sector-aligned start address.
 * @param size Sector-aligned size.
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_INVALID_ARG
 * - STUB_LIB_ERR_NOT_SUPPORTED (large-flash / 4-byte mode)
 * - STUB_LIB_FAIL if ROM erase fails
 */
int stub_lib_flash_rom_erase_area(uint32_t addr, uint32_t size);

/**
 * @brief Erase the entire flash chip.
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_FAIL
 */
int stub_lib_flash_erase_chip(void);

/**
 * @brief Wait for SPI flash to become ready or timeout
 *
 * Polls stub_target_flash_is_busy() and counts elapsed time using stub_lib_delay_us(1).
 * Use timeout_us 0 for a single non-blocking check (returns STUB_LIB_ERR_TIMEOUT if busy).
 *
 * @param timeout_us Maximum time to wait in microseconds
 * @return Result:
 * - STUB_LIB_OK if flash is ready
 * - STUB_LIB_ERR_TIMEOUT
 */
int stub_lib_flash_wait_ready(uint64_t timeout_us);

/**
 * @brief Start erasing the next sector or block (async)
 *
 * This function initiates an erase operation and returns immediately without
 * waiting for completion. It determines whether to erase a 4KB sector or
 * 64KB block based on alignment and remaining size.
 *
 * @param next_erase_addr Pointer to the next address to erase (will be updated)
 * @param remaining_size Pointer to remaining bytes to erase (will be updated)
 * @param timeout_us Maximum time to wait in microseconds
 *
 * @return Result:
 * - STUB_LIB_OK
 * - STUB_LIB_ERR_INVALID_ARG
 * - STUB_LIB_ERR_TIMEOUT if flash is busy
 */
int stub_lib_flash_start_next_erase(uint32_t *next_erase_addr, uint32_t *remaining_size, uint32_t timeout_us);

#ifdef __cplusplus
}
#endif // __cplusplus
