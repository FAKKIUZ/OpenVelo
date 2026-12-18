/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/map_header.h
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Imported unmodified by the openvelo project; see UPSTREAM.md. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Two ASCII lines, <= 9 characters per line (including hemisphere).
 * Four decimal places, about 11 m latitude resolution. No render statistics. */
void map_header_format(char *out, size_t size, double lat, double lon, bool valid);
