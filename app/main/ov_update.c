/* openvelo: see ov_update.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "ov_update.h"
#include "ov_mapfiles.h"
#include "ov_sha256.h"

static bool version_read(const char *s, int out[3])
{
    for (int i = 0; i < 3; i++) {
        int n = 0, digits = 0;
        for (; *s >= '0' && *s <= '9'; s++, digits++) {
            if (digits == 3 || (digits == 1 && n == 0)) return false;   /* too long, or a leading zero */
            n = n * 10 + (*s - '0');
        }
        if (!digits || *s != (i < 2 ? '.' : 0)) return false;
        if (i < 2) s++;
        out[i] = n;
    }
    return true;
}

int ov_update_cmp(const char *a, const char *b)
{
    int x[3], y[3];
    bool va = version_read(a, x), vb = version_read(b, y);
    if (!va || !vb) return va - vb;
    for (int i = 0; i < 3; i++)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

static bool text(const cJSON *o, const char *key, char *out, size_t size)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    if (!cJSON_IsString(v) || !v->valuestring[0] || strlen(v->valuestring) >= size) return false;
    strcpy(out, v->valuestring);
    return true;
}

static bool notes(const cJSON *o, const char *lang, char *out)
{
    if (!cJSON_GetObjectItemCaseSensitive(o, lang)) return true;
    if (!text(o, lang, out, OV_UPDATE_NOTES_MAX)) return false;
    for (const char *c = out; *c; c++)
        if ((unsigned char)*c < 0x20 && *c != '\n') return false;
    return true;
}

bool ov_update_parse(const char *json, size_t len, ov_update_t *out)
{
    memset(out, 0, sizeof *out);
    cJSON *root = cJSON_ParseWithLength(json, len);
    const cJSON *format = cJSON_GetObjectItemCaseSensitive(root, "format");
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(root, "size");
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(root, "notes");
    char board[16], name[64];
    int v[3];
    bool ok = cJSON_IsNumber(format) && format->valuedouble == 1 &&
              text(root, "version", out->version, sizeof out->version) && version_read(out->version, v) &&
              text(root, "board", board, sizeof board) && !strcmp(board, OV_UPDATE_BOARD) &&
              cJSON_IsNumber(size) && size->valuedouble >= 1 && size->valuedouble <= 16777216.0 &&
              text(root, "sha256", out->file.sha256, sizeof out->file.sha256) &&
              strspn(out->file.sha256, "0123456789abcdef") == 64 &&
              text(root, "file", out->file.name, sizeof out->file.name) &&
              notes(n, "it", out->notes_it) && notes(n, "en", out->notes_en) && notes(n, "ru", out->notes_ru) &&
              out->notes_en[0];
    if (ok) {   /* one possible name: nothing in the manifest chooses a path on the card or an address */
        snprintf(name, sizeof name, "openvelo-" OV_UPDATE_BOARD "-%s.bin", out->version);
        ok = !strcmp(name, out->file.name);
        out->file.size = (uint32_t)size->valuedouble;
    }
    cJSON_Delete(root);
    return ok;
}

/* a small file into memory */
typedef struct {
    char *p;
    size_t size, n;
} mem_t;

static bool mem_begin(void *arg, bool partial)
{
    ((mem_t *)arg)->n = 0;
    return true;
}

static bool mem_data(void *arg, const void *p, size_t n)
{
    mem_t *m = arg;
    if (n > m->size - m->n) return false;
    memcpy(m->p + m->n, p, n);
    m->n += n;
    return true;
}

ov_update_check_t ov_update_check(const ov_mapdl_net_t *net, ov_update_verify_t verify, const char *installed, ov_update_t *out)
{
    char *json = malloc(OV_UPDATE_MANIFEST_MAX), sig[OV_UPDATE_SIG_MAX];   /* not on the stack: a small task, under TLS */
    if (!json) return OV_UPDATE_NET;
    mem_t m = { json, OV_UPDATE_MANIFEST_MAX, 0 }, s = { sig, sizeof sig, 0 };
    ov_update_check_t r = OV_UPDATE_AVAILABLE;
    if (!net->get(net->ctx, OV_UPDATE_URL, 0, mem_begin, mem_data, &m) ||
        !net->get(net->ctx, OV_UPDATE_URL ".sig", 0, mem_begin, mem_data, &s)) r = OV_UPDATE_NET;
    else if (!verify(json, m.n, sig, s.n)) r = OV_UPDATE_BAD_SIG;
    else if (!ov_update_parse(json, m.n, out)) r = OV_UPDATE_BAD;
    free(json);
    if (r != OV_UPDATE_AVAILABLE) return r;
    return ov_update_cmp(out->version, installed) > 0 ? OV_UPDATE_AVAILABLE : OV_UPDATE_NONE;
}

ov_mapdl_err_t ov_update_fetch(const char *root, const ov_update_t *u, const ov_mapdl_net_t *net)
{
    char base[128];
    snprintf(base, sizeof base, OV_UPDATE_REPO "/download/v%s/", u->version);
    ov_mapdl_area_t a = { .path = "update", .n = 1, .file = { u->file } };
    return ov_mapdl_fetch(root, base, &a, net);
}

static uint32_t le(const uint8_t *p, int bytes)
{
    uint32_t v = 0;
    while (bytes--) v = v << 8 | p[bytes];
    return v;
}

bool ov_update_image_ok(const void *image, const ov_update_t *u, uint32_t max)
{
    const uint8_t *p = image;
    if (u->file.size < 80 || u->file.size > max) return false;
    ov_sha256_t h;
    uint8_t d[32];
    char hex[65];
    ov_sha256_init(&h);
    ov_sha256_update(&h, p, u->file.size);
    ov_sha256_finish(&h, d);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
    if (strcmp(hex, u->file.sha256)) return false;
    /* ESP-IDF image header (24 bytes), first segment header (8), then esp_app_desc_t with the version at +16 */
    if (p[0] != 0xE9 || le(p + 12, 2) != 9 /* ESP32-S3 */ || le(p + 32, 4) != 0xABCD5432) return false;
    char version[33] = "";
    memcpy(version, p + 48, 32);
    return !strcmp(version, u->version);
}

ov_mapdl_err_t ov_update_load(const char *root, const ov_update_t *u, void *buf, uint32_t max)
{
    if (u->file.size > max) return OV_MAPDL_BAD;
    char path[OV_MAPFILE_PATH], sha[OV_MAPFILE_PATH];
    if (snprintf(path, sizeof path, "%s/update/%s.new", root, u->file.name) >= (int)sizeof path ||
        snprintf(sha, sizeof sha, "%s/update/%s.sha", root, u->file.name) >= (int)sizeof sha) return OV_MAPDL_DISK;
    FILE *f = fopen(path, "rb");
    if (!f) return OV_MAPDL_DISK;
    size_t n = fread(buf, 1, u->file.size, f);
    bool more = n == u->file.size && fgetc(f) != EOF;
    bool read_error = ferror(f);
    fclose(f);
    if (read_error) return OV_MAPDL_DISK;   /* says nothing about the file */
    if (n == u->file.size && !more && ov_update_image_ok(buf, u, max)) return OV_MAPDL_OK;
    remove(sha);
    remove(path);
    return OV_MAPDL_BAD;
}
