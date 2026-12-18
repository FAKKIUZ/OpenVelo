/* Host test of app/main/ov_update_write.c on a pretend flash chip: power cut at every operation, a locked chip, bad
 * sectors, and nothing touched outside the slot. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "ov_update_write.h"

enum { S = OV_UPDATE_SECTOR, BASE = 2 * S, SLOT = 8 * S, FLASH = 12 * S, LEN = 5 * S + 123 };
static uint8_t flash[FLASH], before[FLASH], image[LEN], buf[S], check[S];
static int ops, cut_at, locked;
static uint32_t bad_addr = ~0u;
static int bad_times;
static jmp_buf power;

static void in_slot(uint32_t addr, uint32_t len) { assert(addr >= BASE && addr + len <= BASE + SLOT); }

static bool rd(uint32_t addr, void *out, uint32_t len)
{
    in_slot(addr, len);
    memcpy(out, flash + addr, len);
    return true;
}

static bool er(uint32_t addr, uint32_t len)
{
    in_slot(addr, len);
    assert(addr % S == 0 && len == S);
    if (++ops == cut_at) { memset(flash + addr, 0xFF, len / 2); longjmp(power, 1); }   /* half erased */
    if (!locked) memset(flash + addr, 0xFF, len);
    return true;
}

static bool wr(uint32_t addr, const void *p, uint32_t len)
{
    in_slot(addr, len);
    const uint8_t *b = p;
    bool torn = ++ops == cut_at;
    uint32_t n = torn ? len / 2 : len;
    if (!locked) for (uint32_t i = 0; i < n; i++) flash[addr + i] &= b[i];   /* programming only clears bits */
    if (torn) longjmp(power, 1);
    if (addr == bad_addr && bad_times > 0) { bad_times--; flash[addr + 7] ^= 0xFF; }
    return true;
}

static const ov_update_flash_t chip = { rd, er, wr };

static void reset(void)
{
    for (int i = 0; i < FLASH; i++) flash[i] = (uint8_t)(i * 13 + 5);
    flash[BASE] = 0xE9;
    memcpy(before, flash, FLASH);
    ops = cut_at = locked = bad_times = 0;
    bad_addr = ~0u;
}

static ov_update_write_t run(void) { return ov_update_write(&chip, BASE, SLOT, image, LEN, buf, check); }

static void outside_is_intact(void)
{
    assert(!memcmp(flash, before, BASE));
    assert(!memcmp(flash + BASE + SLOT, before + BASE + SLOT, FLASH - BASE - SLOT));
}

int main(void)
{
    for (int i = 0; i < LEN; i++) image[i] = (uint8_t)(i * 7 + 1);
    image[0] = 0xE9;

    reset();
    assert(run() == OV_UPDATE_WRITE_OK);
    assert(!memcmp(flash + BASE, image, LEN));
    outside_is_intact();
    int total = ops;

    /* power lost during each erase and each write: either no header, or the whole new image */
    for (int k = 1; k <= total; k++) {
        reset();
        cut_at = k;
        if (!setjmp(power)) { run(); assert(!"the cut did not happen"); }
        outside_is_intact();
        if (k == 1) continue;   /* cut inside the very first erase: see below */
        if (k < total) assert(flash[BASE] == 0xFF);
        else assert(flash[BASE] == 0xE9 || flash[BASE] == 0xFF);   /* the header itself, half programmed */
    }

    reset();
    locked = 1;
    assert(run() == OV_UPDATE_WRITE_UNTOUCHED && !memcmp(flash, before, FLASH));

    reset();   /* one bad write is retried */
    bad_addr = BASE + 3 * S, bad_times = 1;
    assert(run() == OV_UPDATE_WRITE_OK && !memcmp(flash + BASE, image, LEN));

    reset();   /* a sector that never takes: give up, no header */
    bad_addr = BASE + 3 * S, bad_times = 100;
    assert(run() == OV_UPDATE_WRITE_BROKEN && flash[BASE] == 0xFF);
    outside_is_intact();

    reset();   /* the header never takes: it is erased again */
    bad_addr = BASE, bad_times = 100;
    assert(run() == OV_UPDATE_WRITE_BROKEN && flash[BASE] == 0xFF);

    /* refused before the first erase */
    reset();
    assert(ov_update_write(&chip, 0, SLOT, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, BASE + 1, SLOT, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, BASE, 0, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, BASE, SLOT + 1, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, 0xFFFFF000u, SLOT, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, BASE, 4 * S, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);   /* does not fit */
    assert(ov_update_write(&chip, BASE, SLOT, image, 100, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ov_update_write(&chip, BASE + S, SLOT, image, LEN, buf, check) == OV_UPDATE_WRITE_UNTOUCHED);   /* no application there */
    image[0] = 0;
    assert(run() == OV_UPDATE_WRITE_UNTOUCHED);
    assert(ops == 0 && !memcmp(flash, before, FLASH));

    printf("ov_update_write: ok (power cut at each of %d operations)\n", total);
    return 0;
}
