/* Origin: HighwayStar/c606-oss @ ec9f1ee6ef88bda847091ef94180399831e63f87, main/datapage.c
 * Copyright (C) Vitalii Tomin (HighwayStar) and contributors. GPL-3.0-or-later.
 * Modified by openvelo (LVGL 9.2 include; flat grid and bold digits of the design canvas; widgets on the 2 x 5 grid); see UPSTREAM.md. */
#include <string.h>
#include "ov_ride.h"
#include "lvgl_compat.h"
#include "datapage.h"
#include "fields.h"
#include "theme.h"
#include "ui_fonts.h"
#include "l10n.h"
#include "ov_fonts.h"
#include "ov_grid.h"

#define C_HL (theme_colors()->sel)

#define NAME_H 23   /* openvelo: PAD_V, the 12 px name (15 high) and 4 px of air before the value */
#define PAD_V 4    /* free space under the value, as above the name */
#define PAD_H 6    /* and at the two sides */
#define VAL_PAD 10 /* openvelo: air at the two sides of the value */

static void cell_click_cb(lv_event_t *e)
{
    datapage_t *dp = lv_event_get_user_data(e);
    lv_obj_t *box = lv_event_get_target(e);
    for (int i = 0; i < dp->ncells; i++) {
        if (dp->cell[i].box == box && dp->click_cb) {
            /* a widget: its index; a free cell of the grid: -(1 + row * GRID_COLS + col) */
            dp->click_cb(dp, i < dp->nwidgets ? i : -1 - (dp->cell[i].row * GRID_COLS + dp->cell[i].col), dp->click_ctx);
            return;
        }
    }
}

/* Flat grid as on the design canvas: a line to the right and below each cell, none on the page edges. */
static lv_border_side_t cell_sides(const datapage_t *dp, int i)
{
    lv_border_side_t s = LV_BORDER_SIDE_NONE;
    if (dp->cell[i].x + dp->cell[i].w < dp->w) s |= LV_BORDER_SIDE_RIGHT;
    if (dp->cell[i].y + dp->cell[i].h < dp->h) s |= LV_BORDER_SIDE_BOTTOM;
    return s;
}

/* Largest font that fits the cell with the unit beside it. Numbers use the bold digits of the canvas,
 * anything else (a compass point, "--") the text font. */
static const lv_font_t *pick_font(int w, int h, const char *text, const char *unit)
{
    bool digits = *text && strspn(text, "-./0123456789:") == strlen(text) && strcmp(text, "--");
    static const lv_font_t *const num[] = { &ov_font_num_112, &ov_font_num_72, &ov_font_num_54, &ov_font_num_36,
                                            &ov_font_num_28, &ov_font_num_22 };
    static const lv_font_t *const txt[] = { &lv_font_montserrat_48, &lv_font_montserrat_28,
                                            &lv_font_montserrat_20, &lv_font_montserrat_14 };
    int n = digits ? 6 : 4;
    lv_point_t u = { 0, 0 };
    if (*unit) lv_text_get_size(&u, unit, ui_font(&lv_font_montserrat_12), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    for (int i = 0; i < n; i++) {
        const lv_font_t *f = digits ? num[i] : ui_font(txt[i]);
        lv_point_t v;
        lv_text_get_size(&v, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (digits && v.y > h / 2) continue;   /* openvelo: digits take at most half of the cell */
        if (v.y <= h - NAME_H - PAD_V && v.x + (u.x ? u.x + 3 : 0) + 2 * VAL_PAD <= w) return f;
    }
    return digits ? &ov_font_num_22 : ui_font(&lv_font_montserrat_14);
}

void datapage_delete(datapage_t *dp)
{
    if (dp->cont) lv_obj_delete(dp->cont);
    memset(dp, 0, sizeof *dp);
    dp->hl = -1;
    dp->map_cell = -1;
}

void datapage_build(datapage_t *dp, lv_obj_t *parent, const page_cfg_t *cfg, int x, int y, int w, int h)
{
    datapage_click_cb_t cb = dp->click_cb;
    void *ctx = dp->click_ctx;
    bool edit = dp->edit;
    datapage_delete(dp);
    dp->click_cb = cb;
    dp->click_ctx = ctx;
    dp->edit = edit;
    dp->cfg = cfg;
    dp->w = w;
    dp->h = h;
    dp->x = x;
    dp->y = y;

    dp->nwidgets = cfg->n;
    dp->ncells = cfg->n;

    dp->cont = lv_obj_create(parent);
    lv_obj_remove_style_all(dp->cont);
    lv_obj_set_pos(dp->cont, x, y);
    lv_obj_set_size(dp->cont, w, h);

    /* the boxes: the widgets first, then (only to edit) one per free cell of the grid */
    for (int i = 0; i < cfg->n; i++) {
        grid_rect(&cfg->w[i], w, h, &dp->cell[i].x, &dp->cell[i].y, &dp->cell[i].w, &dp->cell[i].h);
    }
    if (dp->edit) {
        for (int r = 0; r < GRID_ROWS; r++) {
            for (int c = 0; c < GRID_COLS && dp->ncells < DATAPAGE_MAX_CELLS; c++) {
                if (grid_widget_at(cfg, c, r) >= 0) continue;
                grid_widget_t g = { FIELD_NONE, (uint8_t)c, (uint8_t)r, GRID_1x1 };
                int i = dp->ncells++;
                grid_rect(&g, w, h, &dp->cell[i].x, &dp->cell[i].y, &dp->cell[i].w, &dp->cell[i].h);
                dp->cell[i].col = (uint8_t)c;
                dp->cell[i].row = (uint8_t)r;
            }
        }
    }

    for (int i = 0; i < dp->ncells; i++) {
        int cx = dp->cell[i].x, cy = dp->cell[i].y, cw = dp->cell[i].w, ch = dp->cell[i].h;

        lv_obj_t *box = lv_obj_create(dp->cont);
        lv_obj_remove_style_all(box);
        lv_obj_set_pos(box, cx, cy);
        lv_obj_set_size(box, cw, ch);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_border_side(box, cell_sides(dp, i), 0);
        lv_obj_add_style(box, &theme_st_line, 0);
        lv_obj_add_style(box, &theme_st_bg, 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_add_event_cb(box, cell_click_cb, LV_EVENT_CLICKED, dp);
        dp->cell[i].box = box;

        field_id_t f = i < dp->nwidgets ? cfg->w[i].field : FIELD_NONE;
        if (f == FIELD_NONE) {   /* openvelo: a free cell or a placeholder: a "+" to edit, nothing in a ride */
            if (dp->edit) {
                lv_obj_t *ring = lv_obj_create(box);
                lv_obj_remove_style_all(ring);
                lv_obj_set_size(ring, 34, 34);
                lv_obj_center(ring);
                lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_border_width(ring, 2, 0);
                lv_obj_set_style_border_color(ring, theme_colors()->muted, 0);
                lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);
                lv_obj_remove_flag(ring, LV_OBJ_FLAG_CLICKABLE);   /* the click goes to the box */
                lv_obj_t *t = lv_label_create(ring);
                lv_obj_set_style_text_font(t, ui_font(&lv_font_montserrat_20), 0);
                lv_obj_add_style(t, &theme_st_muted, 0);
                lv_label_set_text(t, "+");
                lv_obj_center(t);
            }
            continue;
        }
        if (f == FIELD_MAP && dp->map_cell < 0) {   /* the map (mapview.c) is laid over this cell; the label shows in the editor */
            dp->map_cell = i;
            lv_obj_add_style(box, &theme_st_panel, 0);
            lv_obj_t *t = lv_label_create(box);
            lv_obj_set_style_text_font(t, ui_font(&lv_font_montserrat_20), 0);
            lv_obj_add_style(t, &theme_st_muted, 0);
            lv_label_set_text(t, field_name(f));
            lv_obj_center(t);
            continue;
        }
        if (f == FIELD_CLIMB_PROFILE) {   /* openvelo: the climb drawn in the cell */
            dp->cell[i].prof = ov_ride_climbprof_create(box, 0, 0, cw, ch);
            continue;
        }
        lv_obj_t *n = lv_label_create(box);
        lv_obj_set_style_text_font(n, ui_font(&lv_font_montserrat_12), 0);
        lv_obj_add_style(n, &theme_st_muted, 0);
        if (f == FIELD_NONE) lv_obj_set_style_text_opa(n, LV_OPA_50, 0);
        lv_label_set_text(n, field_name(f));
        lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
        lv_obj_set_width(n, cw - 2 * PAD_H);
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(n, LV_ALIGN_TOP_MID, 0, PAD_V);
        dp->cell[i].name = n;

        /* value + unit side by side, centred, bottom-aligned */
        lv_obj_t *row = lv_obj_create(box);
        lv_obj_remove_style_all(row);
        lv_obj_set_pos(row, 0, NAME_H);
        lv_obj_set_size(row, cw, ch - NAME_H - PAD_V);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);   /* bottoms in line */
        lv_obj_set_style_pad_column(row, 2, 0);
        lv_obj_set_clickable(row, false);

        lv_obj_t *v = lv_label_create(row);
        lv_obj_add_style(v, &theme_st_text, 0);
        lv_label_set_text(v, "");
        dp->cell[i].val = v;

        lv_obj_t *u = lv_label_create(row);
        lv_obj_set_style_text_font(u, ui_font(&lv_font_montserrat_12), 0);
        lv_obj_add_style(u, &theme_st_muted, 0);
        lv_label_set_text(u, field_unit(f));
        dp->cell[i].unit = u;

        dp->cell[i].last[0] = 0;
        dp->cell[i].font = NULL;
    }
    datapage_refresh(dp);
}

void datapage_refresh(datapage_t *dp)
{
    char buf[24];
    for (int i = 0; i < dp->nwidgets; i++) {
        if (dp->cell[i].prof) ov_ride_climbprof_update(dp->cell[i].prof);
        if (!dp->cell[i].val) continue;
        field_id_t f = dp->cfg->w[i].field;
        field_value(f, buf, sizeof buf);
        if (f == FIELD_NEXT_POINT) {   /* openvelo: the caption is the name of the point */
            const char *name;
            float m;
            if (!ov_ride_next_point(&name, &m) || !name[0]) name = field_name(f);
            if (strcmp(lv_label_get_text(dp->cell[i].name), name)) lv_label_set_text(dp->cell[i].name, name);
        }
        if (strcmp(lv_label_get_text(dp->cell[i].unit), field_unit(f))) {   /* openvelo: the units were changed in the settings */
            lv_label_set_text(dp->cell[i].unit, field_unit(f));
            dp->cell[i].last[0] = 0;
        }
        if (strcmp(buf, dp->cell[i].last) == 0) continue;
        strcpy(dp->cell[i].last, buf);
        const lv_font_t *font = pick_font(dp->cell[i].w, dp->cell[i].h, buf, field_unit(f));
        if (font != dp->cell[i].font) {
            dp->cell[i].font = font;
            lv_obj_set_style_text_font(dp->cell[i].val, font, 0);
            lv_obj_set_style_translate_y(dp->cell[i].unit, ui_font(&lv_font_montserrat_12)->base_line - font->base_line, 0);   /* same baseline */
        }
        lv_label_set_text(dp->cell[i].val, buf);
    }
}

bool datapage_map_rect(const datapage_t *dp, int *x, int *y, int *w, int *h)
{
    if (!dp->cont || dp->map_cell < 0) return false;
    *x = dp->x + dp->cell[dp->map_cell].x;
    *y = dp->y + dp->cell[dp->map_cell].y;
    *w = dp->cell[dp->map_cell].w;
    *h = dp->cell[dp->map_cell].h;
    return true;
}

void datapage_highlight(datapage_t *dp, int cell)
{
    for (int i = 0; i < dp->ncells; i++) {
        bool on = i == cell;
        lv_obj_set_style_border_width(dp->cell[i].box, on ? 3 : 1, 0);
        lv_obj_set_style_border_side(dp->cell[i].box, on ? LV_BORDER_SIDE_FULL : cell_sides(dp, i), 0);
        if (on) lv_obj_set_style_border_color(dp->cell[i].box, C_HL, 0);
        else lv_obj_remove_local_style_prop(dp->cell[i].box, LV_STYLE_BORDER_COLOR, 0);
    }
    dp->hl = cell;
}

void datapage_set_click_cb(datapage_t *dp, datapage_click_cb_t cb, void *ctx)
{
    dp->click_cb = cb;
    dp->click_ctx = ctx;
}

void datapage_set_edit(datapage_t *dp, bool on)
{
    dp->edit = on;
}
