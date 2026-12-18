/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/ui_fonts.c
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Modified by openvelo (Unscii font replaced, Latin-1 fallback fonts); see UPSTREAM.md. */
#include "ui_fonts.h"

LV_FONT_DECLARE(font_cyrillic_8);
LV_FONT_DECLARE(font_cyrillic_14);
LV_FONT_DECLARE(font_cyrillic_20);
LV_FONT_DECLARE(font_cyrillic_28);
LV_FONT_DECLARE(font_cyrillic_48);
LV_FONT_DECLARE(font_latin_12);
LV_FONT_DECLARE(font_latin_14);
LV_FONT_DECLARE(font_latin_18);
LV_FONT_DECLARE(font_latin_20);
LV_FONT_DECLARE(font_latin_28);

#define N_FONTS 7
static const lv_font_t *const k_base[N_FONTS] = {
    &lv_font_montserrat_8, &lv_font_montserrat_12, &lv_font_montserrat_14, &lv_font_montserrat_18, &lv_font_montserrat_20,
    &lv_font_montserrat_28, &lv_font_montserrat_48,
};
static const lv_font_t *const k_cyrillic[N_FONTS] = {
    &font_cyrillic_8, &font_cyrillic_14 /* no Cyrillic 12: 14 stands in */, &font_cyrillic_14, &font_cyrillic_20, &font_cyrillic_20, &font_cyrillic_28, &font_cyrillic_48,
};
/* Latin-1 letters (accents of Italian etc.): tools/gen_latin_font.py */
static const lv_font_t *const k_latin[N_FONTS] = {
    NULL, &font_latin_12, &font_latin_14, &font_latin_18, &font_latin_20, &font_latin_28, NULL,
};
static lv_font_t s_fonts[N_FONTS], s_latin[N_FONTS];

void ui_fonts_init(void)
{
    for (unsigned i = 0; i < N_FONTS; i++) {
        s_fonts[i] = *k_base[i];
        const lv_font_t *tail = k_cyrillic[i];            /* base -> Latin-1 -> Cyrillic */
        if (k_latin[i]) {
            s_latin[i] = *k_latin[i];
            s_latin[i].fallback = tail;
            tail = &s_latin[i];
        }
        s_fonts[i].fallback = tail;
    }
}

const lv_font_t *ui_font(const lv_font_t *base)
{
    for (unsigned i = 0; i < N_FONTS; i++) if (base == k_base[i]) return &s_fonts[i];
    return base;
}
