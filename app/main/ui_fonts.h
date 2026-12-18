/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/ui_fonts.h
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Imported unmodified by openvelo; see UPSTREAM.md. */
#pragma once
#include "lvgl.h"

/* Initialize once before starting LVGL tasks. Latin/icons retain the
 * upstream fonts; only missing Cyrillic/punctuation uses DejaVu Sans. */
void ui_fonts_init(void);
const lv_font_t *ui_font(const lv_font_t *base);
