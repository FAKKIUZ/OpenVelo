/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
uint32_t sim_crc32(uint32_t crc, const void *data, size_t len);
/* Writes an RGB565 frame as an 8-bit RGB PNG (uncompressed deflate; no external library). 0 on success. */
int sim_write_png_rgb565(const char *path, const uint16_t *px, int w, int h);
