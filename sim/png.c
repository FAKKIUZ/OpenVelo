/* SPDX-License-Identifier: GPL-3.0-or-later
 * Minimal PNG writer (stored deflate blocks) so the simulator needs no image library. */
#include "png.h"
#include <stdio.h>
#include <stdlib.h>

uint32_t sim_crc32(uint32_t crc, const void *data, size_t len)
{
    static uint32_t table[256]; static int init;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        init = 1;
    }
    const uint8_t *p = data; crc = ~crc;
    while (len--) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

static void be32(uint8_t *d, uint32_t v) { d[0] = v >> 24; d[1] = v >> 16; d[2] = v >> 8; d[3] = v; }

static int chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
    uint8_t h[8]; be32(h, len); for (int i = 0; i < 4; i++) h[4 + i] = type[i];
    uint32_t crc = sim_crc32(0, h + 4, 4); crc = sim_crc32(crc, data, len);
    uint8_t c[4]; be32(c, crc);
    return fwrite(h, 1, 8, f) == 8 && (len == 0 || fwrite(data, 1, len, f) == len) && fwrite(c, 1, 4, f) == 4 ? 0 : -1;
}

int sim_write_png_rgb565(const char *path, const uint16_t *px, int w, int h)
{
    size_t row = 1 + (size_t)w * 3, raw_len = row * h;
    uint8_t *raw = malloc(raw_len); if (!raw) return -1;
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + y * row; *r++ = 0;                       /* filter: none */
        for (int x = 0; x < w; x++) {
            uint16_t v = px[(size_t)y * w + x];
            uint8_t r5 = v >> 11, g6 = (v >> 5) & 63, b5 = v & 31;
            *r++ = (r5 << 3) | (r5 >> 2); *r++ = (g6 << 2) | (g6 >> 4); *r++ = (b5 << 3) | (b5 >> 2);
        }
    }
    size_t nblocks = (raw_len + 65534) / 65535, z_len = 2 + raw_len + nblocks * 5 + 4;
    uint8_t *z = malloc(z_len); if (!z) { free(raw); return -1; }
    size_t o = 0; z[o++] = 0x78; z[o++] = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_len; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t off = 0; off < raw_len; off += 65535) {
        size_t n = raw_len - off < 65535 ? raw_len - off : 65535;
        z[o++] = off + n >= raw_len; z[o++] = n & 0xFF; z[o++] = n >> 8; z[o++] = ~n & 0xFF; z[o++] = (~n >> 8) & 0xFF;
        for (size_t i = 0; i < n; i++) z[o++] = raw[off + i];
    }
    be32(z + o, (b << 16) | a); o += 4;
    FILE *f = fopen(path, "wb"); int rc = -1;
    if (f) {
        static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
        uint8_t ihdr[13]; be32(ihdr, w); be32(ihdr + 4, h); ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = ihdr[11] = ihdr[12] = 0;
        rc = fwrite(sig, 1, 8, f) == 8 && !chunk(f, "IHDR", ihdr, 13) && !chunk(f, "IDAT", z, o) && !chunk(f, "IEND", NULL, 0) ? 0 : -1;
        if (fclose(f) != 0) rc = -1;
    }
    free(raw); free(z);
    return rc;
}
