/* openvelo: see ov_update_write.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "ov_update_write.h"

enum { S = OV_UPDATE_SECTOR, TRIES = 3 };

/* sector `n` of the image into buf, the end of the last one padded as erased flash */
static void take(uint8_t *buf, const uint8_t *image, uint32_t len, uint32_t n)
{
    uint32_t at = n * S, have = len - at < S ? len - at : S;
    memcpy(buf, image + at, have);
    for (uint32_t i = have; i < S; i++) buf[i] = 0xFF;
}

static bool blank(const uint8_t *p)
{
    for (uint32_t i = 0; i < S; i++)
        if (p[i] != 0xFF) return false;
    return true;
}

static bool erased(const ov_update_flash_t *f, uint32_t addr, uint8_t *check)
{
    return f->erase(addr, S) && f->read(addr, check, S) && blank(check);
}

static bool put(const ov_update_flash_t *f, uint32_t addr, const uint8_t *buf, uint8_t *check)
{
    for (int t = 0; t < TRIES; t++)
        if (erased(f, addr, check) && f->write(addr, buf, S) && f->read(addr, check, S) && !memcmp(buf, check, S)) return true;
    return false;
}

ov_update_write_t ov_update_write(const ov_update_flash_t *f, uint32_t base, uint32_t slot,
                                  const uint8_t *image, uint32_t len, uint8_t *buf, uint8_t *check)
{
    /* every address used below is base + n * S with n * S < len <= slot */
    if (!base || base % S || !slot || slot % S || base + slot < base) return OV_UPDATE_WRITE_UNTOUCHED;
    if (len < S || len > slot || image[0] != 0xE9) return OV_UPDATE_WRITE_UNTOUCHED;
    /* what is there must look like an application, read with the same driver that is about to erase it */
    if (!f->read(base, buf, S) || buf[0] != 0xE9) return OV_UPDATE_WRITE_UNTOUCHED;

    bool gone = false;
    for (int t = 0; t < TRIES && !gone; t++) gone = erased(f, base, check);
    if (!gone)   /* a write-protected chip ends here, with nothing changed */
        return f->read(base, check, S) && !memcmp(buf, check, S) ? OV_UPDATE_WRITE_UNTOUCHED : OV_UPDATE_WRITE_BROKEN;

    uint32_t sectors = (len + S - 1) / S;
    for (uint32_t n = 1; n < sectors; n++) {
        take(buf, image, len, n);
        if (!put(f, base + n * S, buf, check)) return OV_UPDATE_WRITE_BROKEN;
    }
    take(buf, image, len, 0);
    if (put(f, base, buf, check)) return OV_UPDATE_WRITE_OK;
    for (int t = 0; t < TRIES; t++)   /* do not leave half a header behind */
        if (erased(f, base, check)) break;
    return OV_UPDATE_WRITE_BROKEN;
}
