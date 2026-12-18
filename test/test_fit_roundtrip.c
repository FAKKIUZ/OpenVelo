/* SPDX-License-Identifier: GPL-3.0-or-later
 * Writes a FIT file with fit.c, checks the container (header, CRCs), then reads it back with fitread.c. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fit.h"
#include "fitread.h"

typedef struct __attribute__((packed)) {
    uint32_t timestamp; int32_t lat, lon; uint16_t alt; uint8_t hr;
} rec_t;
static const fit_field_t k_rec_fields[] = {
    { 253, 4, FIT_UINT32 }, { 0, 4, FIT_SINT32 }, { 1, 4, FIT_SINT32 }, { 2, 2, FIT_UINT16 }, { 3, 1, FIT_UINT8 },
};
static const fit_mesg_t k_rec = { 20, 5, k_rec_fields };

static int n_cb; static double last_lat, last_lon; static float last_alt; static int last_hr;
static void on_rec(const fit_rec_t *r, void *ctx)
{
    (void)ctx; n_cb++;
    if (r->has_pos) { last_lat = r->lat; last_lon = r->lon; }
    if (r->has_alt) last_alt = r->alt_m;
    last_hr = r->hr;
}

int main(void)
{
    char path[] = "/tmp/openvelo_fit_test_XXXXXX";
    int fd = mkstemp(path); assert(fd >= 0); close(fd);

    fit_writer_t w = {0};
    assert(fit_open(&w, path) == ESP_OK);
    const double lat = 45.4642, lon = 9.1900;     /* Milano */
    for (int i = 0; i < 5; i++) {
        rec_t r = { FIT_TS(1800000000u + i), (int32_t)(lat * (2147483648.0 / 180.0)),
                    (int32_t)(lon * (2147483648.0 / 180.0)), (uint16_t)((120 + i + 500) * 5), (uint8_t)(100 + i) };
        assert(fit_write(&w, 0, &k_rec, &r, sizeof r) == ESP_OK);
    }
    uint8_t bad[3] = {0};
    assert(fit_write(&w, 0, &k_rec, bad, sizeof bad) == ESP_ERR_INVALID_SIZE);   /* wrong payload size is refused */
    assert(fit_close(&w) == ESP_OK);

    /* container checks */
    FILE *f = fopen(path, "rb"); assert(f);
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(size); assert(fread(b, 1, size, f) == (size_t)size); fclose(f);
    assert(b[0] == 14 && memcmp(b + 8, ".FIT", 4) == 0);
    uint32_t data_size = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24;
    assert((long)(14 + data_size + 2) == size);
    uint16_t hcrc = b[12] | b[13] << 8;
    assert(hcrc == 0 || hcrc == fit_crc(0, b, 12));
    uint16_t fcrc = b[size - 2] | b[size - 1] << 8;
    assert(fcrc == fit_crc(0, b, size - 2));
    assert(fit_crc(0, b, size) == 0);                /* CRC over data plus its own CRC is zero */
    free(b);

    /* read back */
    fit_summary_t sum;
    assert(fitread_file(path, on_rec, NULL, &sum) == ESP_OK);
    assert(n_cb == 5 && sum.records == 5);
    assert(fabs(last_lat - lat) < 1e-5 && fabs(last_lon - lon) < 1e-5);
    assert(fabsf(last_alt - 124.0f) < 0.3f && last_hr == 104);

    assert(fitread_file("/nonexistent/file.fit", NULL, NULL, NULL) != ESP_OK);
    unlink(path);
    puts("PASS: fit write/read round trip, CRCs, size check");
    return 0;
}
