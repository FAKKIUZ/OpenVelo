/* openvelo: reads back a ride file left open by a power cut. SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <string.h>
#include <strings.h>
#include "ov_recover.h"

#define HDR 14
#define MESG_SESSION  18
#define MESG_LAP      19
#define MESG_RECORD   20
#define MESG_ACTIVITY 34
#define LAP_TRIGGER_FIELD 24
#define LAP_TRIGGER_END   7   /* written only when a ride is closed */
#define MAX_FIELDS 40
#define MAX_DATA   255

static uint32_t le(const uint8_t *p, int n)
{
    uint32_t v = 0;
    for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i];
    return v;
}

bool ov_recover_is_open(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t h[HDR + 1];
    bool open = fread(h, 1, sizeof h, f) == sizeof h && h[0] == HDR && !memcmp(h + 8, ".FIT", 4) && !le(h + 4, 4);
    fclose(f);
    return open;
}

bool ov_recover_find(const char *dir, char *out, size_t size)
{
    DIR *d = opendir(dir);
    if (!d) return false;
    char best[64] = "", path[320];
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        size_t l = strlen(e->d_name);
        if (l < 5 || l >= sizeof best || strcasecmp(e->d_name + l - 4, ".fit") || strcmp(e->d_name, best) <= 0) continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (ov_recover_is_open(path)) strcpy(best, e->d_name);
    }
    closedir(d);
    return best[0] && (size_t)snprintf(out, size, "%s/%s", dir, best) < size;
}

typedef struct {
    uint16_t global;
    uint8_t n;        /* 0 = this local number has no definition */
    uint16_t len;
    struct { uint8_t num, size; } f[MAX_FIELDS];
} def_t;

/* the field's bytes inside a data message, NULL when the definition has no such field of that size */
static const uint8_t *field(const def_t *d, const uint8_t *data, uint8_t num, uint8_t size)
{
    size_t at = 0;
    for (int i = 0; i < d->n; i++) {
        if (d->f[i].num == num && d->f[i].size == size) return data + at;
        at += d->f[i].size;
    }
    return NULL;
}

static uint32_t value(const def_t *d, const uint8_t *data, uint8_t num, uint8_t size, uint32_t invalid)
{
    const uint8_t *p = field(d, data, num, size);
    return p ? le(p, size) : invalid;
}

size_t ov_recover_scan(FILE *f, ov_rec_cb_t rec, ov_lap_cb_t lap, void *ctx)
{
    uint8_t h[HDR];
    if (fseek(f, 0, SEEK_SET) || fread(h, 1, HDR, f) != HDR || h[0] != HDR || memcmp(h + 8, ".FIT", 4)) return 0;
    def_t def[16];
    memset(def, 0, sizeof def);
    size_t good = HDR;
    uint32_t last_ts = 0;
    for (;;) {
        int c = fgetc(f);
        if (c == EOF || (c & 0xB0)) break;   /* compressed timestamp, developer data, reserved bit */
        def_t *d = &def[c & 0x0F];
        if (c & 0x40) {
            uint8_t m[5], fl[MAX_FIELDS * 3];
            if (fread(m, 1, sizeof m, f) != sizeof m || m[1] != 0 || !m[4] || m[4] > MAX_FIELDS) break;
            if (fread(fl, 3, m[4], f) != m[4]) break;
            d->global = (uint16_t)le(m + 2, 2);
            d->n = m[4];
            d->len = 0;
            for (int i = 0; i < d->n; i++) {
                d->f[i].num = fl[i * 3];
                d->f[i].size = fl[i * 3 + 1];
                d->len += fl[i * 3 + 1];
            }
            if (!d->len || d->len > MAX_DATA) break;
        } else {
            uint8_t data[MAX_DATA];
            if (!d->n || fread(data, 1, d->len, f) != d->len) break;
            if (d->global == MESG_SESSION || d->global == MESG_ACTIVITY) break;
            if (d->global == MESG_LAP) {
                if (value(d, data, LAP_TRIGGER_FIELD, 1, 0) == LAP_TRIGGER_END) break;
                if (lap) lap(value(d, data, 253, 4, last_ts), ctx);
            } else if (d->global == MESG_RECORD) {
                ov_rec_t r = {
                    .timestamp = value(d, data, 253, 4, 0), .distance = value(d, data, 5, 4, 0xFFFFFFFFu),
                    .lat = (int32_t)value(d, data, 0, 4, 0x7FFFFFFF), .lon = (int32_t)value(d, data, 1, 4, 0x7FFFFFFF),
                    .altitude = value(d, data, 2, 2, 0xFFFF), .speed = value(d, data, 6, 2, 0xFFFF),
                    .power = value(d, data, 7, 2, 0xFFFF), .calories = value(d, data, 33, 2, 0xFFFF),
                    .grade = value(d, data, 9, 2, 0x7FFF), .heart_rate = value(d, data, 3, 1, 0xFF),
                    .cadence = value(d, data, 4, 1, 0xFF), .temperature = (int8_t)value(d, data, 13, 1, 0x7F),
                };
                if (!r.timestamp || r.timestamp < last_ts) break;   /* not a record of this ride */
                last_ts = r.timestamp;
                if (rec) rec(&r, ctx);
            }
        }
        long at = ftell(f);
        if (at < 0) break;
        good = (size_t)at;
    }
    return good;
}
