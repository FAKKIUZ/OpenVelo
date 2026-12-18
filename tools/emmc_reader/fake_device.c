/* SPDX-License-Identifier: GPL-3.0-or-later
 * PC stand-in for the device: the same proto.c, reading a file instead of the eMMC. For tests only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "proto.h"

static bool rd(void *ctx, uint32_t start, uint32_t count, void *buf)
{
    return !fseek(ctx, (long)start * DUMP_SECTOR, SEEK_SET) && fread(buf, DUMP_SECTOR, count, ctx) == count;
}
static void tx(void *ctx, const void *d, size_t n) { fwrite(d, 1, n, stdout); }

int main(int argc, char **argv)
{
    FILE *f = argc == 2 ? fopen(argv[1], "rb") : NULL;
    if (!f || fseek(f, 0, SEEK_END)) return 2;
    dump_io_t io = { .sectors = (uint32_t)(ftell(f) / DUMP_SECTOR), .read = rd, .send = tx, .ctx = f };
    static uint8_t buf[DUMP_MAX_COUNT * DUMP_SECTOR];
    char line[48];
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = 0;
        dump_command(&io, line, buf);
        fflush(stdout);
    }
    return 0;
}
