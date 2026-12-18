/* openvelo: firmware updates from a GitHub Release (docs/adr/010-self-update.md). Finds, downloads and verifies an update.
 * No ESP code here and nothing touches the internal flash: the network and the signature check are callbacks.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "ov_mapdl.h"

#define OV_UPDATE_BOARD "cc700pro"
#define OV_UPDATE_REPO  "https://github.com/FAKKIUZ/openvelo/releases"
#define OV_UPDATE_URL   OV_UPDATE_REPO "/latest/download/update.json"   /* the signature is the same address + ".sig" */
#define OV_UPDATE_MANIFEST_MAX 4096
#define OV_UPDATE_SIG_MAX      72     /* ECDSA P-256, DER */
#define OV_UPDATE_NOTES_MAX    601

typedef struct {
    char version[12];                   /* "0.1.0" */
    ov_mapdl_file_t file;               /* the application image */
    char notes_it[OV_UPDATE_NOTES_MAX]; /* "" if not given */
    char notes_en[OV_UPDATE_NOTES_MAX]; /* always given */
    char notes_ru[OV_UPDATE_NOTES_MAX];
} ov_update_t;

typedef enum {
    OV_UPDATE_AVAILABLE,
    OV_UPDATE_NONE,      /* the installed version is the latest, or newer */
    OV_UPDATE_NET,
    OV_UPDATE_BAD_SIG,
    OV_UPDATE_BAD,       /* signed by us, but not a manifest for this device */
} ov_update_check_t;

/* True if `sig` is a valid signature of `msg` by the project key. */
typedef bool (*ov_update_verify_t)(const void *msg, size_t len, const void *sig, size_t sig_len);

/* -1, 0, 1. Only "X.Y.Z" with numbers up to 999 is a version; anything else (the old "poc-0.1") is older than all of them. */
int ov_update_cmp(const char *a, const char *b);
bool ov_update_parse(const char *json, size_t len, ov_update_t *out);
/* Reads the manifest of the latest release, checks its signature before looking inside, and compares versions.
 * `out` is filled for OV_UPDATE_AVAILABLE and OV_UPDATE_NONE. */
ov_update_check_t ov_update_check(const ov_mapdl_net_t *net, ov_update_verify_t verify, const char *installed, ov_update_t *out);
/* Downloads the image below `root` (".../openvelo"), in update/, resuming a partial download. */
ov_mapdl_err_t ov_update_fetch(const char *root, const ov_update_t *u, const ov_mapdl_net_t *net);
/* Is `image` (in memory, u->file.size bytes) exactly the signed release, for this chip, and no larger than `max`? */
bool ov_update_image_ok(const void *image, const ov_update_t *u, uint32_t max);
/* Reads the downloaded image into `buf` (at least `max` bytes) and verifies what was read, so that what is checked is what
 * will be installed. A file that was read and is wrong is deleted, to be downloaded again. */
ov_mapdl_err_t ov_update_load(const char *root, const ov_update_t *u, void *buf, uint32_t max);
