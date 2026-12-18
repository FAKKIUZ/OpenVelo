/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/backlight.h
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Imported unmodified by openvelo; see UPSTREAM.md. */
#pragma once
#include <stdint.h>
#include "esp_err.h"

esp_err_t backlight_init(void);
void backlight_set(uint8_t percent);
