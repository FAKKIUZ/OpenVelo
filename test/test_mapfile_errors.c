/* SPDX-License-Identifier: GPL-3.0-or-later
 * Mapsforge reader: refuses missing and non-map files without crashing.
 * With OPENVELO_TEST_MAP=/path/file.map it also opens a real map (skipped otherwise). */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mapfile.h"

int main(void)
{
    static mapfile_t mf;
    memset(&mf, 0, sizeof mf);
    assert(mapfile_open(&mf, "/nonexistent/none.map") != ESP_OK);

    char path[] = "/tmp/openvelo_map_test_XXXXXX";
    int fd = mkstemp(path); assert(fd >= 0);
    unsigned char junk[4096]; for (size_t i = 0; i < sizeof junk; i++) junk[i] = (unsigned char)(i * 31 + 7);
    assert(write(fd, junk, sizeof junk) == (ssize_t)sizeof junk); close(fd);
    memset(&mf, 0, sizeof mf);
    assert(mapfile_open(&mf, path) != ESP_OK);
    unlink(path);

    const char *real = getenv("OPENVELO_TEST_MAP");
    if (real) {
        memset(&mf, 0, sizeof mf);
        assert(mapfile_open(&mf, real) == ESP_OK);
        mapfile_close(&mf);
        puts("PASS: mapfile error paths + real map opens");
    } else {
        puts("PASS: mapfile error paths (set OPENVELO_TEST_MAP to also test a real map)");
    }
    return 0;
}
