/* openvelo: the order of operations that puts a new application into the slot it is running from (docs/adr/010-self-update.md).
 * No ESP code: flash access is three callbacks. On the device this file is linked into internal RAM (linker.lf), so it
 * must not call anything but the callbacks, memcpy and memcmp. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_UPDATE_SECTOR 4096u

typedef struct {
    bool (*read)(uint32_t addr, void *buf, uint32_t len);
    bool (*erase)(uint32_t addr, uint32_t len);
    bool (*write)(uint32_t addr, const void *buf, uint32_t len);
} ov_update_flash_t;

typedef enum {
    OV_UPDATE_WRITE_OK,
    OV_UPDATE_WRITE_UNTOUCHED,   /* refused or unable to start: the old application is still whole */
    OV_UPDATE_WRITE_BROKEN,      /* gave up halfway: the slot holds no valid application */
} ov_update_write_t;

/* Writes `len` bytes of `image` at `base`, inside [base, base + slot). The first sector is erased first and programmed
 * last, so that the slot starts with a valid header only if everything else is in place. Every sector is read back.
 * `buf` and `check` are OV_UPDATE_SECTOR bytes each, in memory the flash driver can use; `image` may be anywhere the CPU
 * can read between two callbacks. */
ov_update_write_t ov_update_write(const ov_update_flash_t *f, uint32_t base, uint32_t slot,
                                  const uint8_t *image, uint32_t len, uint8_t *buf, uint8_t *check);
