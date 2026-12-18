/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "ovutil.h"

uint32_t ov_crc32(uint32_t crc, const void *data, size_t len)
{
    static const uint32_t t[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
    const uint8_t *p = data;
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        crc = (crc >> 4) ^ t[crc & 15];
        crc = (crc >> 4) ^ t[crc & 15];
    }
    return ~crc;
}

bool ov_utf8_valid(const uint8_t *s, size_t len)
{
    for (size_t i = 0; i < len;) {
        uint8_t c = s[i];
        uint32_t cp, min;
        size_t n;
        if (c < 0x80) { i++; continue; }
        if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; min = 0x80; }
        else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; min = 0x800; }
        else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; min = 0x10000; }
        else return false;
        if (n >= len - i) return false;
        for (size_t k = 1; k <= n; k++) {
            if ((s[i + k] & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (s[i + k] & 0x3F);
        }
        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        i += n + 1;
    }
    return true;
}

int64_t ov_round_div(int64_t a, int64_t b)
{
    uint64_t m = a < 0 ? (uint64_t)0 - (uint64_t)a : (uint64_t)a;
    uint64_t q = m / (uint64_t)b, rem = m % (uint64_t)b;
    if (rem >= (uint64_t)b - rem) q++;
    return a < 0 ? -(int64_t)q : (int64_t)q;
}

static int64_t wrap_dlon(int64_t d)
{
    if (d > OV_LON_MAX) return d - 2 * (int64_t)OV_LON_MAX;
    if (d <= -(int64_t)OV_LON_MAX) return d + 2 * (int64_t)OV_LON_MAX;
    return d;
}

uint32_t ov_cos_q30(int32_t lat)
{
    static const uint32_t d[8] = { 240, 182, 132, 90, 56, 30, 12, 2 };
    uint64_t a = lat < 0 ? (uint64_t)-(int64_t)lat : (uint64_t)lat;
    uint64_t x = (a * 8048910509ull) >> 32;
    uint64_t x2 = (x * x) >> 30;
    int64_t t = 1 << 30;
    for (int i = 0; i < 8; i++)   /* t stays in 0..2^30 for every |lat| <= 90 degrees, except a last step below 0 */
        t = (1 << 30) - (int64_t)(((x2 * (uint64_t)t) >> 30) / d[i]);
    return t > 0 ? (uint32_t)t : 0;
}

static uint64_t isqrt64(uint64_t v)
{
    uint64_t res = 0, bit = 1ull << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= res + bit) { v -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return res;
}

uint32_t ov_piece_cm(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    int64_t dlat = (int64_t)lat2 - lat1;
    int64_t dlon = wrap_dlon((int64_t)lon2 - lon1);
    uint64_t ay = (uint64_t)(dlat < 0 ? -dlat : dlat), ax = (uint64_t)(dlon < 0 ? -dlon : dlon);
    uint64_t dx = (ax * ov_cos_q30((int32_t)(((int64_t)lat1 + lat2) >> 1))) >> 30;
    uint64_t s = dx * dx + ay * ay;   /* <= 6.48e18 for valid coordinates */
    unsigned k = 16;
    while (s > UINT64_MAX >> k) k -= 2;
    assert(s <= UINT64_MAX >> k);
    unsigned f = k / 2;
    uint64_t len = isqrt64(s << k);
    uint64_t v = len + ((len * 480825035ull) >> 32);
    return (uint32_t)((v + ((1ull << f) >> 1)) >> f);
}

uint32_t ov_gap_pieces(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2)
{
    int64_t dlat = (int64_t)lat2 - lat1;
    int64_t dlon = wrap_dlon((int64_t)lon2 - lon1);
    int64_t a = dlat < 0 ? -dlat : dlat, b = dlon < 0 ? -dlon : dlon;
    return (uint32_t)(((a > b ? a : b) + OV_SUBDIVIDE - 1) / OV_SUBDIVIDE);
}

void ov_gap_point(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, uint32_t n, uint32_t i,
                  int32_t *lat, int32_t *lon)
{
    int64_t dlat = (int64_t)lat2 - lat1;
    int64_t dlon = wrap_dlon((int64_t)lon2 - lon1);
    int64_t x = lon1 + ov_round_div(dlon * i, n);
    if (x > OV_LON_MAX) x -= 2 * (int64_t)OV_LON_MAX;
    else if (x < -(int64_t)OV_LON_MAX) x += 2 * (int64_t)OV_LON_MAX;
    *lat = (int32_t)(lat1 + ov_round_div(dlat * i, n));
    *lon = (int32_t)x;
}
