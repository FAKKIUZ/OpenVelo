/* openvelo: a ride file left open by a power cut is found and read back. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fit.h"
#include "ov_recover.h"

static const fit_field_t rec_f[] = { { 253, 4, FIT_UINT32 }, { 5, 4, FIT_UINT32 }, { 3, 1, FIT_UINT8 } };
static const fit_mesg_t rec_m = { 20, 3, rec_f };
static const fit_field_t lap_f[] = { { 253, 4, FIT_UINT32 }, { 24, 1, FIT_ENUM } };
static const fit_mesg_t lap_m = { 19, 2, lap_f };
typedef struct __attribute__((packed)) { uint32_t ts, dist; uint8_t hr; } rec_t;
typedef struct __attribute__((packed)) { uint32_t ts; uint8_t trigger; } lap_t;

static struct { int recs, laps; uint32_t dist; uint8_t hr; uint16_t power; } got;
static void on_rec(const ov_rec_t *r, void *ctx) { (void)ctx; got.recs++; got.dist = r->distance; got.hr = r->heart_rate; got.power = r->power; }
static void on_lap(uint32_t ts, void *ctx) { (void)ts; (void)ctx; got.laps++; }

static size_t scan(const char *path)
{
    memset(&got, 0, sizeof got);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t n = ov_recover_scan(f, on_rec, on_lap, NULL);
    fclose(f);
    return n;
}

int main(void)
{
    char dir[] = "/tmp/openvelo_recover_XXXXXX";
    assert(mkdtemp(dir));
    char path[128], found[128];
    snprintf(path, sizeof path, "%s/20261211-080000.fit", dir);
    assert(!ov_recover_find(dir, found, sizeof found));

    fit_writer_t w;
    assert(fit_open(&w, path) == ESP_OK);
    for (int i = 1; i <= 20; i++) {
        rec_t r = { 1000 + i, i * 500, 120 };
        assert(fit_write(&w, 0, &rec_m, &r, sizeof r) == ESP_OK);
        if (i == 10) {
            lap_t l = { 1010, 2 };
            assert(fit_write(&w, 1, &lap_m, &l, sizeof l) == ESP_OK);
        }
    }
    fit_sync(&w);   /* what a power cut leaves: no CRC, size 0 in the header */

    assert(ov_recover_is_open(path));
    assert(ov_recover_find(dir, found, sizeof found) && !strcmp(found, path));
    size_t whole = scan(path);
    assert(whole > 14 && got.recs == 20 && got.laps == 1 && got.dist == 10000 && got.hr == 120 && got.power == 0xFFFF);

    /* a message cut in half is left out */
    assert(truncate(path, (off_t)whole - 3) == 0);
    size_t cut = scan(path);
    assert(cut < whole - 3 && got.recs == 19);

    /* closing messages of an earlier attempt are left out too */
    assert(truncate(path, (off_t)cut) == 0);
    FILE *f = fopen(path, "ab");
    static const uint8_t end_lap[] = { 0x41, 0, 0, 19, 0, 2, 253, 4, FIT_UINT32, 24, 1, FIT_ENUM, 0x01, 1, 0, 0, 0, 7 };
    assert(f && fwrite(end_lap, 1, sizeof end_lap, f) == sizeof end_lap);
    fclose(f);
    assert(scan(path) == cut + 12 && got.laps == 1);   /* only the definition before the closing lap */
    fclose(w.f);

    /* a closed file is not offered */
    assert(fit_open(&w, path) == ESP_OK);
    rec_t r = { 1, 1, 1 };
    assert(fit_write(&w, 0, &rec_m, &r, sizeof r) == ESP_OK && fit_close(&w) == ESP_OK);
    assert(!ov_recover_is_open(path) && !ov_recover_find(dir, found, sizeof found));

    remove(path);
    rmdir(dir);
    puts("PASS: interrupted ride");
    return 0;
}
