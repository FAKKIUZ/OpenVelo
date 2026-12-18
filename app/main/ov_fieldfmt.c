/* openvelo: formats of the data fields, see ov_fieldfmt.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_fieldfmt.h"

#define B GRID_BIT

/* groups of formats: a plain value, a text that does not shrink, the map, the climb profile */
#define FMT_VALUE (B(GRID_1x1) | B(GRID_2x1) | B(GRID_1x2) | B(GRID_2x2) | B(GRID_2x3))
#define FMT_TEXT  (B(GRID_2x1) | B(GRID_2x2))
#define FMT_MAP   (B(GRID_1x2) | B(GRID_2x2) | B(GRID_2x3) | B(GRID_2x4) | B(GRID_2x5))   /* 1x2: to be tried */
#define FMT_PROF  (B(GRID_2x2) | B(GRID_2x3))

/* Only the fields that are not plain values. `pref` = grid_fmt_t, `unique` = one per page. */
static const struct { field_id_t id; grid_mask_t mask; uint8_t pref; bool unique; } k_special[] = {
    { FIELD_NONE,          GRID_ALL,  GRID_1x1, false },   /* a placeholder, drawn as "+" */
    { FIELD_NEXT_POINT,    FMT_TEXT,  GRID_2x1, false },   /* the name of the point is the caption: long */
    { FIELD_MAP,           FMT_MAP,   GRID_2x3, true },
    { FIELD_CLIMB_PROFILE, FMT_PROF,  GRID_2x3, true },
};
#define N_SPECIAL ((int)(sizeof k_special / sizeof k_special[0]))

static int special(field_id_t id)
{
    for (int i = 0; i < N_SPECIAL; i++) if (k_special[i].id == id) return i;
    return -1;
}

grid_mask_t field_formats(field_id_t id)
{
    int i = special(id);
    return i >= 0 ? k_special[i].mask : FMT_VALUE;
}

int field_pref_format(field_id_t id)
{
    int i = special(id);
    return i >= 0 ? k_special[i].pref : GRID_1x1;
}

bool field_unique(field_id_t id)
{
    int i = special(id);
    return i >= 0 && k_special[i].unique;
}

bool ov_pagefmt_valid(const grid_page_t *p)
{
    if (!grid_valid(p)) return false;
    for (int i = 0; i < p->n; i++) {
        if (p->w[i].field >= FIELD_COUNT || !(field_formats(p->w[i].field) & GRID_BIT(p->w[i].fmt))) return false;
        if (!field_unique(p->w[i].field)) continue;
        for (int k = 0; k < i; k++) if (p->w[k].field == p->w[i].field) return false;
    }
    return true;
}

void ov_model_apply(int model, grid_page_t *p, const uint8_t *vals, int nvals)
{
    if (!grid_model_apply(model, p, NULL, 0, FIELD_MAP, FIELD_CLIMB_PROFILE)) return;
    bool used[GRID_MAX_WIDGETS] = { false };
    if (nvals > GRID_MAX_WIDGETS) nvals = GRID_MAX_WIDGETS;
    for (int i = 0; i < p->n; i++) {
        if (p->w[i].field != FIELD_NONE) continue;   /* the map or the profile */
        for (int k = 0; k < nvals; k++) {
            if (used[k] || !(field_formats(vals[k]) & GRID_BIT(p->w[i].fmt))) continue;
            p->w[i].field = vals[k];
            used[k] = true;
            break;
        }
    }
}
