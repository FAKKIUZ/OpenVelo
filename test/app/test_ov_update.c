/* Host test of app/main/ov_update.c, with a fake network and a fake signature check. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ov_update.h"
#include "ov_sha256.h"

static char root[] = "/tmp/ovupdateXXXXXX";
static uint8_t image[5000], buf[8192];
static char manifest[6000];
static const char *sig = "good";
static size_t cut;      /* the fake server drops after this many bytes; 0 = never */
static int down;        /* no answer at all */
static char last_url[256];

static bool get(void *ctx, const char *url, uint32_t from,
                bool (*begin)(void *, bool), bool (*data)(void *, const void *, size_t), void *arg)
{
    (void)ctx;
    if (down) return false;
    snprintf(last_url, sizeof last_url, "%s", url);
    const void *body = image;
    size_t size = sizeof image;
    if (!strcmp(url, OV_UPDATE_URL)) body = manifest, size = strlen(manifest);
    else if (!strcmp(url, OV_UPDATE_URL ".sig")) body = sig, size = strlen(sig);
    size_t at = from, sent = 0;
    if (!begin(arg, at > 0)) return false;
    while (at < size) {
        size_t n = size - at < 700 ? size - at : 700;
        if (cut && sent + n > cut) return false;
        if (!data(arg, (const char *)body + at, n)) return false;
        at += n;
        sent += n;
    }
    return true;
}

static int verified;
static bool verify(const void *msg, size_t len, const void *s, size_t sig_len)
{
    verified++;
    return len == strlen(manifest) && !memcmp(msg, manifest, len) && sig_len == 4 && !memcmp(s, "good", 4);
}

static void hash(char hex[65])
{
    ov_sha256_t s;
    uint8_t d[32];
    ov_sha256_init(&s);
    ov_sha256_update(&s, image, sizeof image);
    ov_sha256_finish(&s, d);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
}

static void make_manifest(const char *format, const char *version, const char *board, const char *file, const char *notes)
{
    char hex[65];
    hash(hex);
    snprintf(manifest, sizeof manifest, "{\"format\":%s,\"version\":\"%s\",\"board\":\"%s\",\"file\":\"%s\",\"size\":%zu,"
             "\"sha256\":\"%s\",\"notes\":%s}", format, version, board, file, sizeof image, hex, notes);
}

static void good(void)
{
    make_manifest("1", "0.2.0", "cc700pro", "openvelo-cc700pro-0.2.0.bin", "{\"it\":\"Riga uno\\nRiga due\",\"en\":\"Fixes\"}");
}

static bool parses(void)
{
    static ov_update_t u;
    return ov_update_parse(manifest, strlen(manifest), &u);
}

static bool there(const char *suffix)
{
    char p[256];
    snprintf(p, sizeof p, "%s/update/openvelo-cc700pro-0.2.0.bin%s", root, suffix);
    return access(p, F_OK) == 0;
}

int main(void)
{
    assert(ov_update_cmp("0.1.0", "0.1.0") == 0);
    assert(ov_update_cmp("0.1.1", "0.1.0") > 0 && ov_update_cmp("0.1.9", "0.1.10") < 0);
    assert(ov_update_cmp("1.0.0", "0.999.999") > 0);
    assert(ov_update_cmp("0.1.0", "poc-0.1") > 0 && ov_update_cmp("poc-0.1", "0.1.0") < 0);
    assert(ov_update_cmp("0.1", "0.0.0") < 0 && ov_update_cmp("0.1.0-rc1", "0.0.0") < 0 && ov_update_cmp("0.01.0", "0.0.0") < 0);

    for (size_t i = 0; i < sizeof image; i++) image[i] = (uint8_t)(i * 7);
    image[0] = 0xE9;
    image[12] = 9, image[13] = 0;
    memcpy(image + 32, "\x32\x54\xCD\xAB", 4);
    memset(image + 48, 0, 32);
    memcpy(image + 48, "0.2.0", 5);

    /* manifest */
    static ov_update_t u;
    good();
    assert(ov_update_parse(manifest, strlen(manifest), &u));
    assert(!strcmp(u.version, "0.2.0") && u.file.size == sizeof image);
    assert(!strcmp(u.notes_it, "Riga uno\nRiga due") && !strcmp(u.notes_en, "Fixes") && !u.notes_ru[0]);
    assert(!ov_update_parse(manifest, strlen(manifest) - 1, &u));
    const char *f = "openvelo-cc700pro-0.2.0.bin", *n = "{\"en\":\"x\"}";
    make_manifest("2", "0.2.0", "cc700pro", f, n);                               assert(!parses());
    make_manifest("1", "poc", "cc700pro", "openvelo-cc700pro-poc.bin", n);       assert(!parses());
    make_manifest("1", "0.2.0", "c606", f, n);                                   assert(!parses());
    make_manifest("1", "0.2.0", "cc700pro", "../../x.bin", n);                   assert(!parses());
    make_manifest("1", "0.2.0", "cc700pro", "openvelo-cc700pro-0.3.0.bin", n);   assert(!parses());
    make_manifest("1", "0.2.0", "cc700pro", f, "{\"it\":\"manca l'inglese\"}");  assert(!parses());
    make_manifest("1", "0.2.0", "cc700pro", f, "{\"en\":\"a\\tb\"}");            assert(!parses());
    make_manifest("1", "0.2.0", "cc700pro", f, "{\"en\":\"x\",\"ru\":5}");       assert(!parses());

    /* check */
    ov_mapdl_net_t net = { .get = get };
    good();
    assert(ov_update_check(&net, verify, "0.1.0", &u) == OV_UPDATE_AVAILABLE);
    assert(ov_update_check(&net, verify, "poc-0.1", &u) == OV_UPDATE_AVAILABLE);
    assert(ov_update_check(&net, verify, "0.2.0", &u) == OV_UPDATE_NONE);
    assert(ov_update_check(&net, verify, "0.3.0", &u) == OV_UPDATE_NONE);
    sig = "evil";
    assert(ov_update_check(&net, verify, "0.1.0", &u) == OV_UPDATE_BAD_SIG);
    sig = "good";
    strcpy(manifest, "not json");
    assert(ov_update_check(&net, verify, "0.1.0", &u) == OV_UPDATE_BAD);
    memset(manifest, ' ', OV_UPDATE_MANIFEST_MAX + 1);   /* too large: not even verified */
    manifest[OV_UPDATE_MANIFEST_MAX + 1] = 0;
    verified = 0;
    assert(ov_update_check(&net, verify, "0.1.0", &u) == OV_UPDATE_NET && !verified);
    down = 1;
    assert(ov_update_check(&net, verify, "0.1.0", &u) == OV_UPDATE_NET);
    down = 0;

    /* download, interrupted and continued */
    assert(mkdtemp(root));
    good();
    assert(ov_update_parse(manifest, strlen(manifest), &u));
    cut = 2500;
    assert(ov_update_fetch(root, &u, &net) == OV_MAPDL_NET && !there(".new"));
    cut = 0;
    assert(ov_update_fetch(root, &u, &net) == OV_MAPDL_OK && there(".new"));
    assert(!strcmp(last_url, "https://github.com/FAKKIUZ/openvelo/releases/download/v0.2.0/openvelo-cc700pro-0.2.0.bin"));

    /* image */
    assert(ov_update_load(root, &u, buf, sizeof buf) == OV_MAPDL_OK && !memcmp(buf, image, sizeof image));
    assert(ov_update_load(root, &u, buf, sizeof image - 1) == OV_MAPDL_BAD && there(".new"));   /* does not fit */
    assert(ov_update_image_ok(image, &u, sizeof image));
    image[4000] ^= 1;
    assert(!ov_update_image_ok(image, &u, sizeof image));   /* one bit off */
    image[4000] ^= 1;
    const struct { int at; uint8_t value; } wrong[] = { { 0, 0xE8 }, { 12, 5 }, { 32, 0 }, { 50, '9' } };
    for (size_t i = 0; i < 4; i++) {   /* right hash, wrong magic, chip, description or version */
        uint8_t was = image[wrong[i].at];
        image[wrong[i].at] = wrong[i].value;
        ov_update_t w = u;
        hash(w.file.sha256);
        assert(!ov_update_image_ok(image, &w, sizeof image));
        image[wrong[i].at] = was;
    }

    /* a file damaged on the card is thrown away, and the next download brings it back */
    char p[256];
    snprintf(p, sizeof p, "%s/update/%s.new", root, u.file.name);
    FILE *file = fopen(p, "r+b");
    assert(file && fputc(0, file) == 0 && fclose(file) == 0);
    assert(ov_update_load(root, &u, buf, sizeof buf) == OV_MAPDL_BAD && !there(".new") && !there(".sha"));
    assert(ov_update_fetch(root, &u, &net) == OV_MAPDL_OK);
    assert(ov_update_load(root, &u, buf, sizeof buf) == OV_MAPDL_OK);

    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -r %s", root);
    assert(system(cmd) == 0);
    puts("ov_update: ok");
    return 0;
}
