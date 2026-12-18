/* SPDX-License-Identifier: GPL-3.0-or-later
 * Read-only block protocol of the eMMC dump program. Plain C, so that it is tested on the PC.
 * There is no write command: the interface below cannot express one.
 *
 *   "I\n"                 -> "OK <sectors> <sector_size>\n"
 *   "R <start> <count>\n" -> "D <start> <count> <crc32 hex> r\n" + count*512 bytes
 *                         or "D <start> <count> <crc32 hex> z\n" when every byte is zero
 *   anything else, or a failed read -> "E <reason>\n" */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DUMP_SECTOR 512
#define DUMP_MAX_COUNT 32

typedef struct {
    uint32_t sectors;
    bool (*read)(void *ctx, uint32_t start, uint32_t count, void *buf);
    void (*send)(void *ctx, const void *data, size_t len);
    void *ctx;
} dump_io_t;

/* Handles one command line (without the newline). `buf` holds DUMP_MAX_COUNT sectors. */
void dump_command(const dump_io_t *io, const char *line, uint8_t *buf);
