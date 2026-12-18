/* openvelo: see ov_mapfiles.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "ov_mapfiles.h"

static const char *base(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

static void scan(char *path, const char *ext, int depth, char out[][OV_MAPFILE_PATH], int *n, int max)
{
    DIR *d = opendir(path);
    if (!d) return;
    size_t len = strlen(path), el = strlen(ext);
    struct dirent *e;
    while (*n < max && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        size_t nl = strlen(e->d_name);
        if (len + 1 + nl >= OV_MAPFILE_PATH) continue;
        path[len] = '/';
        memcpy(path + len + 1, e->d_name, nl + 1);
        struct stat st;
        if (stat(path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                if (depth > 0) scan(path, ext, depth - 1, out, n, max);
            } else if (nl > el && !strcasecmp(e->d_name + nl - el, ext)) {
                strcpy(out[(*n)++], path);
            }
        }
        path[len] = 0;
    }
    closedir(d);
}

static int level(const char *p)
{
    int k = 0;
    for (; *p; p++) k += *p == '/';
    return k;
}

bool ov_mapfile_covers(const char *path, int32_t lat_ud, int32_t lon_ud)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t h[60];
    bool ok = fread(h, 1, sizeof h, f) == sizeof h && !memcmp(h, "mapsforge binary OSM", 20);
    fclose(f);
    if (!ok) return false;
    int32_t b[4];   /* min lat, min lon, max lat, max lon, big endian */
    for (int i = 0; i < 4; i++) {
        const uint8_t *p = h + 44 + 4 * i;
        b[i] = (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
    }
    return lat_ud >= b[0] && lat_ud <= b[2] && lon_ud >= b[1] && lon_ud <= b[3];
}

int ov_mapfiles_list_all(const char *root, const char *ext, char out[][OV_MAPFILE_PATH], int max)
{
    char path[OV_MAPFILE_PATH];
    if ((size_t)snprintf(path, sizeof path, "%s", root) >= sizeof path) return 0;
    int n = 0, top = level(root) + 1;
    scan(path, ext, 3, out, &n, max);
    for (int i = 1; i < n; i++)
        for (int k = i; k > 0; k--) {
            bool loose = level(out[k]) == top, before = level(out[k - 1]) == top;
            if (loose == before ? strcmp(out[k - 1], out[k]) <= 0 : loose) break;
            strcpy(path, out[k]);
            strcpy(out[k], out[k - 1]);
            strcpy(out[k - 1], path);
        }
    return n;
}

int ov_mapfiles_list(const char *root, const char *ext, char out[][OV_MAPFILE_PATH], int max)
{
    int n = ov_mapfiles_list_all(root, ext, out, max);
    int kept = 0;
    for (int i = 0; i < n; i++) {
        bool dup = false;
        for (int k = 0; k < kept && !dup; k++) dup = !strcasecmp(base(out[k]), base(out[i]));
        if (!dup) { if (kept != i) strcpy(out[kept], out[i]); kept++; }
    }
    return kept;
}
