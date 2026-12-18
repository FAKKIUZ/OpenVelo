/* Host test of app/main/ov_mapfiles.c. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "ov_mapfiles.h"

static char root[] = "/tmp/ovmapfilesXXXXXX";

static void add(const char *rel, int dir)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    if (dir) { assert(mkdir(p, 0700) == 0); return; }
    FILE *f = fopen(p, "w");
    assert(f);
    fclose(f);
}

static int ends(const char *path, const char *rel)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    return strcmp(path, p) == 0;
}

int main(void)
{
    static char out[OV_MAPFILE_MAX][OV_MAPFILE_PATH];
    assert(mkdtemp(root));
    assert(ov_mapfiles_list(root, ".map", out, OV_MAPFILE_MAX) == 0);
    assert(ov_mapfiles_list("/nonexistent/openvelo", ".map", out, OV_MAPFILE_MAX) == 0);
    add("europe", 1); add("europe/italy", 1);
    add("europe/italy/veneto", 1); add("europe/italy/veneto/veneto.map", 0);
    add("europe/italy/lombardia", 1); add("europe/italy/lombardia/lombardia.map", 0);
    add("europe/italy/lombardia/lombardia.ovroads", 0);
    add("europe/italy/lombardia/bergamo.map", 0);
    add("europe/italy/lombardia/deep", 1); add("europe/italy/lombardia/deep/deep.map", 0);
    add("bergamo.map", 0); add("._bergamo.map", 0); add("upload.part", 0); add("trento.map", 0);
    /* bergamo.map is there twice: the one in the folder is used, the loose copy only shows in the full list */
    assert(ov_mapfiles_list(root, ".map", out, OV_MAPFILE_MAX) == 4);
    assert(ends(out[0], "europe/italy/lombardia/bergamo.map"));
    assert(ends(out[1], "europe/italy/lombardia/lombardia.map"));
    assert(ends(out[2], "europe/italy/veneto/veneto.map"));
    assert(ends(out[3], "trento.map"));
    assert(ov_mapfiles_list_all(root, ".map", out, OV_MAPFILE_MAX) == 5);
    assert(ends(out[3], "bergamo.map") && ends(out[4], "trento.map"));
    assert(ov_mapfiles_list(root, ".ovroads", out, OV_MAPFILE_MAX) == 1);
    assert(ends(out[0], "europe/italy/lombardia/lombardia.ovroads"));
    char head[256];
    snprintf(head, sizeof head, "%s/box.bin", root);
    unsigned char h[60] = "mapsforge binary OSM";
    const int box[4] = { 45000000, 9000000, 46000000, 10000000 };
    for (int i = 0; i < 16; i++) h[44 + i] = (unsigned char)((unsigned)box[i / 4] >> (24 - 8 * (i % 4)));
    FILE *f = fopen(head, "wb");
    assert(f && fwrite(h, 1, sizeof h, f) == sizeof h && fclose(f) == 0);
    assert(ov_mapfile_covers(head, 45500000, 9500000));
    assert(!ov_mapfile_covers(head, 44500000, 9500000));
    assert(!ov_mapfile_covers(head, 45500000, 10500000));
    assert(!ov_mapfile_covers("/nonexistent", 45500000, 9500000));
    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -r %s", root);
    assert(system(cmd) == 0);
    puts("ok ov_mapfiles");
    return 0;
}
