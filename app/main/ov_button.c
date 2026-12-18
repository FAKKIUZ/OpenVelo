/* openvelo: the one button of pages and popups. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_button.h"
#include "theme.h"
#include "ui_fonts.h"
#include "ov_tr.h"

lv_obj_t *ov_button(lv_obj_t *parent, btn_kind_t kind, const lv_image_dsc_t *icon, const char *text, int h,
                    lv_event_cb_t cb, void *ud)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(b, LV_PCT(100), h);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(b, R_BTN, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_color_t fg = lv_color_white();
    if (kind == B_MAIN) {
        lv_obj_add_style(b, &theme_st_accent, 0);   /* follows a theme change while the page is open */
    } else if (kind == B_RED) {
        lv_obj_set_style_bg_color(b, theme_status(TS_RED), 0);
    } else {
        lv_obj_add_style(b, &theme_st_panel, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        fg = theme_colors()->fg;
    }
    lv_obj_set_style_opa(b, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(b, GAP_M, 0);
    if (icon) {
        lv_obj_t *i = lv_image_create(b);
        lv_image_set_src(i, icon);
        lv_obj_set_style_image_recolor(i, fg, 0);
        lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    }
    lv_obj_t *l = lv_label_create(b);
    size_t chars = 0;   /* letters, not bytes: an accented letter is two bytes */
    for (const char *c = ov_tr(text); *c; c++) chars += ((unsigned char)*c & 0xc0) != 0x80;
    lv_obj_set_style_text_font(l, ui_font(chars > 14 ? &lv_font_montserrat_14 : &lv_font_montserrat_18), 0);
    lv_obj_set_style_text_color(l, fg, 0);
    lv_label_set_text(l, text);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    return b;
}
