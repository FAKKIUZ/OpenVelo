/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "datasource_selftest.h"
#include <stdio.h>
#include <string.h>
#include "datasource.h"

static bool round_trip(ds_id_t id)
{
    ds_sample_t s;
    bool sent = false, same = false;
    switch (ds_info(id)->type) {
    case DS_TYPE_NUMBER: sent = ds_publish_number(id, 1.5); break;
    case DS_TYPE_BOOL:   sent = ds_publish_bool(id, true);  break;
    case DS_TYPE_ENUM:   sent = ds_publish_enum(id, 0);     break;
    case DS_TYPE_TEXT:   sent = ds_publish_text(id, "ok");  break;
    default: break;
    }
    if (!sent || !ds_read(id, &s) || s.state != DS_VALID) return false;
    switch (ds_info(id)->type) {
    case DS_TYPE_NUMBER: same = s.value.number == 1.5;           break;
    case DS_TYPE_BOOL:   same = s.value.boolean;                 break;
    case DS_TYPE_ENUM:   same = s.value.enum_index == 0;         break;
    case DS_TYPE_TEXT:   same = strcmp(s.value.text, "ok") == 0; break;
    default: break;
    }
    ds_invalidate(id);
    return same && ds_read(id, &s) && s.state == DS_INVALID;
}

bool ds_selftest(char *err, size_t err_len)
{
    if (!ds_table_check(ds_table(), DS_COUNT, err, err_len)) return false;
    ds_reset();
    bool tried[DS_TYPE_COUNT] = { false };
    for (int i = 0; i < DS_COUNT; i++) {
        const ds_info_t *d = ds_info((ds_id_t)i);
        ds_sample_t s;
        const char *why = NULL;
        if (ds_find(d->id) != i) why = "lookup";
        else if (!ds_read((ds_id_t)i, &s) || s.state != DS_INVALID) why = "initial state";
        else if (!tried[d->type]) {
            tried[d->type] = true;
            if (!round_trip((ds_id_t)i)) why = "round trip";
        }
        if (why) {
            if (err && err_len) snprintf(err, err_len, "%s: %s failed", d->id, why);
            ds_reset();
            return false;
        }
    }
    ds_reset();
    return true;
}
