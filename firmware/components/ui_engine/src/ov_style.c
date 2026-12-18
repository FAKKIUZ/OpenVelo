/* SPDX-License-Identifier: GPL-3.0-or-later
 * Shared colour styles and the two drawing helpers of the screens. Used by ov_ui.c (PC preview) and by app/. */
#include "ov_ui_priv.h"

ov_styles_t ov_st;
static bool s_night;

const ov_palette_t *ov_palette(void) { return s_night ? &ov_palette_night : &ov_palette_day; }
bool ov_ui_night(void) { return s_night; }

static void styles_paint(void)
{
    const ov_palette_t *p = ov_palette();
    lv_style_set_bg_color(&ov_st.screen, lv_color_hex(p->bg));
    lv_style_set_bg_color(&ov_st.surface, lv_color_hex(p->surface));
    lv_style_set_bg_color(&ov_st.fill_surface, lv_color_hex(p->surface));
    lv_style_set_bg_color(&ov_st.line, lv_color_hex(p->line));
    lv_style_set_border_color(&ov_st.line, lv_color_hex(p->line));
    lv_style_set_text_color(&ov_st.text, lv_color_hex(p->text));
    lv_style_set_text_color(&ov_st.muted, lv_color_hex(p->muted));
    lv_style_set_text_color(&ov_st.speed, lv_color_hex(p->speed));
    lv_style_set_text_color(&ov_st.nav, lv_color_hex(p->nav));
    lv_style_set_text_color(&ov_st.sensor, lv_color_hex(p->sensor));
    lv_style_set_text_color(&ov_st.warn, lv_color_hex(p->warn));
    lv_style_set_bg_color(&ov_st.fill_accent, lv_color_hex(p->speed));
    lv_style_set_bg_color(&ov_st.fill_warn, lv_color_hex(p->warn));
    lv_style_set_text_color(&ov_st.on_accent, lv_color_hex(p->on_accent));
    lv_style_set_line_color(&ov_st.line_nav, lv_color_hex(p->nav));
}

void ov_style_init(void)
{
    lv_style_t *all = (lv_style_t *)&ov_st;
    for (size_t i = 0; i < sizeof ov_st / sizeof *all; i++) lv_style_init(&all[i]);
    lv_style_t *const filled[] = { &ov_st.screen, &ov_st.surface, &ov_st.line, &ov_st.fill_surface,
                                   &ov_st.fill_accent, &ov_st.fill_warn };
    for (size_t i = 0; i < sizeof filled / sizeof *filled; i++) lv_style_set_bg_opa(filled[i], LV_OPA_COVER);
    lv_style_set_radius(&ov_st.fill_surface, 8);
    lv_style_set_radius(&ov_st.fill_accent, 8);
    styles_paint();
}

void ov_style_set_night(bool night)
{
    if (night == s_night) return;
    s_night = night;
    styles_paint();
    lv_obj_report_style_change(NULL);
}

lv_obj_t *ov_label(lv_obj_t *parent, const lv_font_t *font, lv_style_t *color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_add_style(l, color, 0);
    lv_label_set_text(l, text);
    return l;
}

lv_obj_t *ov_box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
