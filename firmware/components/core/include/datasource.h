/* SPDX-License-Identifier: GPL-3.0-or-later
 * Data-source registry (ADR 002, docs/architecture/data-sources-and-caps.md).
 *
 * The set of sources is fixed at compile time (datasource_defs.h). Producers publish from any task, consumers read
 * snapshots. There is no subscription and no event bus here.
 *
 * Time base: esp_timer_get_time(), microseconds since boot. It is monotonic and independent of GNSS and RTC, so
 * setting or correcting the wall clock never changes an age. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DS_ID_MAX   47   /* longest id, without the terminator */
#define DS_TEXT_MAX 47   /* longest text value in bytes (UTF-8), without the terminator */

typedef enum { DS_TYPE_NUMBER, DS_TYPE_BOOL, DS_TYPE_ENUM, DS_TYPE_TEXT, DS_TYPE_COUNT } ds_type_t;

typedef enum {
#define DS(sym, ...) DS_##sym,
#include "datasource_defs.h"
#undef DS
    DS_COUNT
} ds_id_t;

typedef struct {
    const char *id;
    ds_type_t type;
    const char *quantity;     /* "none" unless type is NUMBER */
    const char *unit;         /* canonical SI unit; "1" = dimensionless ratio; "" unless type is NUMBER */
    uint8_t decimals;         /* display hint */
    uint32_t stale_ms;        /* 0 = never stale */
    const char *enum_values;  /* "a|b|c" for ENUM, else NULL */
} ds_info_t;

typedef enum {
    DS_INVALID,   /* never published, invalidated, or reset: there is no value */
    DS_VALID,     /* age < stale_ms, or stale_ms == 0 */
    DS_STALE      /* age >= stale_ms: the last value is returned but must not be shown as current */
} ds_state_t;

typedef struct {
    ds_state_t state;
    uint32_t age_ms;          /* time since the last publish, saturating at UINT32_MAX; 0 when DS_INVALID */
    union {                   /* member selected by ds_info(id)->type; zeroed when DS_INVALID */
        double number;
        bool boolean;
        int32_t enum_index;   /* position in enum_values */
        char text[DS_TEXT_MAX + 1];
    } value;
} ds_sample_t;

/* Publish functions return false and change nothing for an unknown id or a type mismatch. A value that cannot be
 * represented (non-finite number, enum index out of range, NULL text) returns false and INVALIDATES the source, so an
 * older value is not presented as current. Text longer than DS_TEXT_MAX is cut at a UTF-8 character boundary. */
bool ds_publish_number(ds_id_t id, double v);
bool ds_publish_bool(ds_id_t id, bool v);
bool ds_publish_enum(ds_id_t id, int32_t index);
bool ds_publish_text(ds_id_t id, const char *utf8);
void ds_invalidate(ds_id_t id);
void ds_reset(void);                                   /* all sources become DS_INVALID */

bool ds_read(ds_id_t id, ds_sample_t *out);            /* false for an unknown id (out is DS_INVALID) */
const ds_info_t *ds_info(ds_id_t id);                  /* NULL for an unknown id */
int ds_find(const char *id);                           /* ds_id_t, or -1 */

/* Checks a source table: id syntax and uniqueness, unit/quantity/enum consistency with the type. On failure returns
 * false and writes the reason to err. Used by the host tests and the generator. */
bool ds_table_check(const ds_info_t *table, size_t n, char *err, size_t err_len);
const ds_info_t *ds_table(void);                       /* DS_COUNT entries */
const char *ds_type_name(ds_type_t t);                 /* "number", "bool", "enum", "text" */
