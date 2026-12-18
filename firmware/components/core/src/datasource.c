/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "datasource.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"

static const ds_info_t k_table[DS_COUNT] = {
#define DS(sym, id, type, quantity, unit, decimals, stale_ms, values) \
    { id, DS_TYPE_##type, #quantity, unit, decimals, stale_ms, values },
#include "datasource_defs.h"
#undef DS
};

typedef struct {
    bool set;
    int64_t stamp_us;
    union {
        double number;
        bool boolean;
        int32_t enum_index;
        char text[DS_TEXT_MAX + 1];
    } value;
} slot_t;

static slot_t s_slot[DS_COUNT];
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static bool known(ds_id_t id) { return (unsigned)id < DS_COUNT; }

const ds_info_t *ds_table(void) { return k_table; }
const ds_info_t *ds_info(ds_id_t id) { return known(id) ? &k_table[id] : NULL; }

const char *ds_type_name(ds_type_t t)
{
    static const char *const names[DS_TYPE_COUNT] = { "number", "bool", "enum", "text" };
    return (unsigned)t < DS_TYPE_COUNT ? names[t] : NULL;
}

int ds_find(const char *id)
{
    if (!id) return -1;
    for (int i = 0; i < DS_COUNT; i++)
        if (strcmp(k_table[i].id, id) == 0) return i;
    return -1;
}

static int32_t enum_count(const char *values)
{
    int32_t n = 1;
    for (const char *p = values; *p; p++)
        if (*p == '|') n++;
    return n;
}

/* Stores under the lock; the timestamp is taken inside it so a reader never sees a stamp newer than its "now". */
static void store(ds_id_t id, const void *value, size_t len)
{
    portENTER_CRITICAL(&s_mux);
    memset(&s_slot[id].value, 0, sizeof s_slot[id].value);
    memcpy(&s_slot[id].value, value, len);
    s_slot[id].stamp_us = esp_timer_get_time();
    s_slot[id].set = true;
    portEXIT_CRITICAL(&s_mux);
}

void ds_invalidate(ds_id_t id)
{
    if (!known(id)) return;
    portENTER_CRITICAL(&s_mux);
    memset(&s_slot[id], 0, sizeof s_slot[id]);
    portEXIT_CRITICAL(&s_mux);
}

void ds_reset(void)
{
    for (int i = 0; i < DS_COUNT; i++) ds_invalidate((ds_id_t)i);
}

static bool is_type(ds_id_t id, ds_type_t t) { return known(id) && k_table[id].type == t; }

bool ds_publish_number(ds_id_t id, double v)
{
    if (!is_type(id, DS_TYPE_NUMBER)) return false;
    if (!isfinite(v)) { ds_invalidate(id); return false; }
    store(id, &v, sizeof v);
    return true;
}

bool ds_publish_bool(ds_id_t id, bool v)
{
    if (!is_type(id, DS_TYPE_BOOL)) return false;
    store(id, &v, sizeof v);
    return true;
}

bool ds_publish_enum(ds_id_t id, int32_t index)
{
    if (!is_type(id, DS_TYPE_ENUM)) return false;
    if (index < 0 || index >= enum_count(k_table[id].enum_values)) { ds_invalidate(id); return false; }
    store(id, &index, sizeof index);
    return true;
}

bool ds_publish_text(ds_id_t id, const char *utf8)
{
    if (!is_type(id, DS_TYPE_TEXT)) return false;
    if (!utf8) { ds_invalidate(id); return false; }
    char buf[DS_TEXT_MAX + 1] = { 0 };
    size_t n = strnlen(utf8, DS_TEXT_MAX + 1);
    if (n > DS_TEXT_MAX) {
        n = DS_TEXT_MAX;
        while (n > 0 && ((unsigned char)utf8[n] & 0xC0) == 0x80) n--;   /* do not split a character */
    }
    memcpy(buf, utf8, n);
    store(id, buf, sizeof buf);
    return true;
}

bool ds_read(ds_id_t id, ds_sample_t *out)
{
    memset(out, 0, sizeof *out);
    out->state = DS_INVALID;
    if (!known(id)) return false;
    portENTER_CRITICAL(&s_mux);
    slot_t s = s_slot[id];
    int64_t now_us = esp_timer_get_time();
    portEXIT_CRITICAL(&s_mux);
    if (!s.set) return true;
    int64_t age_ms = now_us > s.stamp_us ? (now_us - s.stamp_us) / 1000 : 0;
    out->age_ms = age_ms > (int64_t)UINT32_MAX ? UINT32_MAX : (uint32_t)age_ms;
    uint32_t limit = k_table[id].stale_ms;
    out->state = limit != 0 && out->age_ms >= limit ? DS_STALE : DS_VALID;
    memcpy(&out->value, &s.value, sizeof out->value);
    return true;
}

/* Segments of [a-z][a-z0-9_]* joined by dots, at least two segments. */
static bool id_ok(const char *id)
{
    size_t len = strlen(id);
    if (len == 0 || len > DS_ID_MAX) return false;
    bool start = true;
    int dots = 0;
    for (const char *p = id; *p; p++) {
        if (start) {
            if (*p < 'a' || *p > 'z') return false;
            start = false;
        } else if (*p == '.') {
            start = true;
            dots++;
        } else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) {
            return false;
        }
    }
    return !start && dots > 0;
}

/* One or more non-empty [a-z0-9_]+ values separated by '|', without duplicates. */
static bool enum_ok(const char *v)
{
    if (!v || !*v) return false;
    for (const char *a = v; a; ) {
        size_t la = strcspn(a, "|");
        if (la == 0 || strspn(a, "abcdefghijklmnopqrstuvwxyz0123456789_") != la) return false;
        for (const char *b = a[la] ? a + la + 1 : NULL; b; ) {
            size_t lb = strcspn(b, "|");
            if (la == lb && strncmp(a, b, la) == 0) return false;
            b = b[lb] ? b + lb + 1 : NULL;
        }
        a = a[la] ? a + la + 1 : NULL;
    }
    return true;
}

bool ds_table_check(const ds_info_t *table, size_t n, char *err, size_t err_len)
{
    const char *why = NULL;
    size_t i;
    for (i = 0; i < n && !why; i++) {
        const ds_info_t *d = &table[i];
        if (!d->id || !id_ok(d->id)) { why = "bad id"; break; }
        for (size_t j = 0; j < i; j++)
            if (strcmp(table[j].id, d->id) == 0) why = "duplicate id";
        if (why) break;
        if ((unsigned)d->type >= DS_TYPE_COUNT) why = "bad type";
        else if (!d->unit || !d->quantity) why = "missing unit or quantity";
        else if (d->type == DS_TYPE_NUMBER && !*d->unit) why = "missing unit";
        else if (d->type == DS_TYPE_NUMBER && (!*d->quantity || strcmp(d->quantity, "none") == 0))
            why = "missing quantity";
        else if (d->type != DS_TYPE_NUMBER && (*d->unit || strcmp(d->quantity, "none") != 0))
            why = "unit on a non-numeric source";
        else if (d->type == DS_TYPE_ENUM && !enum_ok(d->enum_values)) why = "bad enum values";
        else if (d->type != DS_TYPE_ENUM && d->enum_values) why = "enum values on a non-enum source";
        if (why) break;
    }
    if (!why) return true;
    if (err && err_len) snprintf(err, err_len, "entry %u (%s): %s", (unsigned)i, table[i].id ? table[i].id : "?", why);
    return false;
}
