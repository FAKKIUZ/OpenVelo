/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "proto.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static uint32_t crc32(const uint8_t *p, size_t n)       /* zlib compatible */
{
    static const uint32_t t[16] = { 0, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158,
        0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C };
    uint32_t c = 0xFFFFFFFF;
    while (n--) {
        c ^= *p++;
        c = t[c & 15] ^ (c >> 4);
        c = t[c & 15] ^ (c >> 4);
    }
    return ~c;
}

static void say(const dump_io_t *io, const char *text) { io->send(io->ctx, text, strlen(text)); }

void dump_command(const dump_io_t *io, const char *line, uint8_t *buf)
{
    char head[64];
    uint32_t start, count;
    char extra;
    if (!strcmp(line, "I")) {
        snprintf(head, sizeof head, "OK %" PRIu32 " %d\n", io->sectors, DUMP_SECTOR);
        say(io, head);
        return;
    }
    if (sscanf(line, "R %" SCNu32 " %" SCNu32 "%c", &start, &count, &extra) != 2) { say(io, "E command\n"); return; }
    if (!count || count > DUMP_MAX_COUNT || start >= io->sectors || count > io->sectors - start) {
        say(io, "E range\n");
        return;
    }
    if (!io->read(io->ctx, start, count, buf)) { say(io, "E read\n"); return; }
    size_t len = (size_t)count * DUMP_SECTOR, i = 0;
    while (i < len && !buf[i]) i++;
    snprintf(head, sizeof head, "D %" PRIu32 " %" PRIu32 " %08" PRIx32 " %c\n", start, count, crc32(buf, len),
             i == len ? 'z' : 'r');
    say(io, head);
    if (i != len) io->send(io->ctx, buf, len);
}
