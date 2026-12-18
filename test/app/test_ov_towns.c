/* Host test of app/main/ov_towns.c on two synthetic square towns. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_towns.h"

static unsigned char buf[512];
static size_t n;
static void put16(unsigned v) { buf[n++] = v & 255; buf[n++] = v >> 8; }
static void put32(int32_t v) { put16((uint32_t)v & 0xffff); put16((uint32_t)v >> 16); }

static void town(const char *name, int32_t w, int32_t e)
{
    int32_t s = 45000000, no = 45010000;
    put32(s); put32(w); put32(no); put32(e);
    memset(buf + n, 0, OV_TOWN_NAME);
    strcpy((char *)buf + n, name);
    n += OV_TOWN_NAME;
    put16(1);
    put16(5);
    int32_t p[5][2] = { { s, w }, { s, e }, { no, e }, { no, w }, { s, w } };
    for (int i = 0; i < 5; i++) { put32(p[i][0]); put32(p[i][1]); }
}

/* three area files: 0 = Ovest, 1 = Est, 2 = not readable */
static unsigned char file[2][256];
static size_t file_len[2];
static int loads;
static unsigned wanted = 7;
static bool want_file(void *ctx, int i) { (void)ctx; return wanted >> i & 1; }
static bool load_file(void *ctx, int i, ov_towns_t *t)
{
    (void)ctx;
    loads++;
    memset(t, 0, sizeof *t);
    return i < 2 && ov_towns_open(t, file[i], file_len[i]);
}

static void pick(void)
{
    for (int i = 0; i < 2; i++) {
        memcpy(buf, "OVTN", 4);
        n = 4;
        put16(1);
        put16(1);
        if (i) town("Est", 9010000, 9020000); else town("Ovest", 9000000, 9010000);
        memcpy(file[i], buf, n);
        file_len[i] = n;
    }
    ov_towns_t t = { 0 };
    int32_t lat = 45005000, west = 9005000, east = 9015000, out = 45050000;
    assert(ov_towns_find(-1, false, &t, 3, want_file, load_file, NULL, lat, east) == 1);   /* found in the second */
    assert(strcmp(ov_towns_at(&t, lat, east, NULL), "Est") == 0);
    assert(ov_towns_find(1, false, &t, 3, want_file, load_file, NULL, lat, west) == 0);    /* over the border */
    loads = 0;
    assert(ov_towns_find(0, true, &t, 3, want_file, load_file, NULL, lat, west) == 0 && loads == 1);   /* read again, still there */
    assert(ov_towns_find(0, true, &t, 3, want_file, load_file, NULL, lat, east) == 1);     /* read again, but it is the other one */
    assert(ov_towns_find(0, true, &t, 3, want_file, load_file, NULL, out, west) == 0 && t.data == file[0]);   /* nowhere: the same file, read again */
    assert(ov_towns_find(0, false, &t, 3, want_file, load_file, NULL, out, west) == -1);   /* nowhere, and what is in use is fresh */
    wanted = 1;   /* nothing else worth reading here: nothing is read at all */
    loads = 0;
    assert(ov_towns_find(0, false, &t, 3, want_file, load_file, NULL, out, west) == -1 && loads == 0);
    wanted = 7;
    assert(ov_towns_find(-1, false, &t, 0, want_file, load_file, NULL, lat, west) == -1);
}

static size_t window(const unsigned char *data, size_t len, int32_t lat, int32_t lon, void *out, size_t cap)
{
    FILE *f = tmpfile();
    assert(f && fwrite(data, 1, len, f) == len);
    size_t got = ov_towns_window(f, lat, lon, out, cap);
    fclose(f);
    return got;
}

/* a file over 2 MB: 40000 small towns in a row, 0.01 degrees each */
static void windows(void)
{
    enum { TOWNS = 40000, REC = 16 + OV_TOWN_NAME + 2 + 2 + 40 };
    static unsigned char big[8 + TOWNS * REC], out[1 << 20];
    size_t len = 8;
    memcpy(big, "OVTN\1\0", 6);
    big[6] = TOWNS & 255;
    big[7] = TOWNS >> 8;
    for (int i = 0; i < TOWNS; i++) {
        char name[16];
        snprintf(name, sizeof name, "T%d", i);
        n = 0;
        town(name, i * 10000, (i + 1) * 10000);
        memcpy(big + len, buf, n);
        len += n;
    }
    assert(len == sizeof big && len > (2u << 20));
    ov_towns_t all, near;
    assert(ov_towns_open(&all, big, len));
    for (int32_t lon = 5000; lon < TOWNS * 10000; lon += 7770000) {
        size_t got = window(big, len, 45005000, lon, out, sizeof out);
        assert(got > 8 && got < 4096 && ov_towns_open(&near, out, got));
        assert(strcmp(ov_towns_at(&near, 45005000, lon, NULL), ov_towns_at(&all, 45005000, lon, NULL)) == 0);
    }
    /* a ride of 300 km in 100 m steps, reading again only when stale: always the same town as with the whole file */
    int reads = 0;
    int32_t from = 0;
    for (int32_t lon = 5000; lon < 4000000; lon += 1270) {
        if (!reads || ov_towns_stale(45005000, from, 45005000, lon)) {
            size_t got = window(big, len, 45005000, lon, out, sizeof out);
            assert(got && ov_towns_open(&near, out, got));
            from = lon;
            reads++;
        }
        const char *a = ov_towns_at(&near, 45005000, lon, NULL);
        assert(a && strcmp(a, ov_towns_at(&all, 45005000, lon, NULL)) == 0);
    }
    assert(reads > 40 && reads < 70);
    assert(!ov_towns_stale(45000000, 9000000, 45050000, 9070000) && ov_towns_stale(45000000, 9000000, 44949999, 9000000));
    assert(window(big, len, 10000000, 5000, out, sizeof out) == 8);      /* far away: no towns, still a valid file */
    assert(ov_towns_open(&near, out, 8) && near.count == 0);
    assert(window(big, len, 45005000, 5000000, out, 200) == 0);          /* does not fit */
    assert(window(big, len - 1, 45005000, 5000000, out, sizeof out) == 0);   /* cut short */
    big[0] = 'X';
    assert(window(big, len, 45005000, 5000000, out, sizeof out) == 0);   /* not a town file */
}

int main(void)
{
    windows();
    pick();
    memcpy(buf, "OVTN", 4);
    n = 4;
    put16(1);
    put16(2);   /* one file with both towns */
    town("Ovest", 9000000, 9010000);
    town("Est", 9010000, 9020000);
    ov_towns_t t;
    assert(ov_towns_open(&t, buf, n));
    for (size_t cut = 0; cut < n; cut++) assert(!ov_towns_open(&(ov_towns_t){ 0 }, buf, cut));

    double edge;
    assert(strcmp(ov_towns_at(&t, 45005000, 9005000, &edge), "Ovest") == 0 && edge > 300 && edge < 600);
    assert(ov_towns_at(&t, 45020000, 9005000, NULL) == NULL);

    ov_town_state_t s = { 0 };
    assert(ov_towns_update(&t, &s, 45005000, 9005000) == NULL);          /* first town: silent */
    assert(ov_towns_update(&t, &s, 45005000, 9010100) == NULL);          /* 8 m inside Est */
    assert(strcmp(ov_towns_update(&t, &s, 45005000, 9011000), "Est") == 0);
    assert(ov_towns_update(&t, &s, 45005000, 9012000) == NULL);          /* announced once */
    assert(ov_towns_update(&t, &s, 45005000, 9009900) == NULL);          /* wobble on the border */
    assert(ov_towns_update(&t, &s, 45050000, 9005000) == NULL);          /* outside every town */
    assert(strcmp(ov_towns_update(&t, &s, 45005000, 9005000), "Ovest") == 0);
    puts("ok ov_towns");
    return 0;
}
