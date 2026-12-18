/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/gps_aid_protocol.h
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Imported unmodified by openvelo; see UPSTREAM.md. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Returns complete NMEA frame length, or 0 for invalid time / small buffer. */
size_t gps_aid_time_frame(uint32_t utc, char *out, size_t capacity);
