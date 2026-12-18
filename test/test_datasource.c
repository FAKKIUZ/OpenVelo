/* SPDX-License-Identifier: GPL-3.0-or-later
 * Data-source registry on the deterministic simulator clock. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "datasource.h"
#include "datasource_selftest.h"
#include "esp_timer.h"

static ds_sample_t rd(ds_id_t id)
{
    ds_sample_t s;
    assert(ds_read(id, &s));
    return s;
}

static void rejects(const ds_info_t *t, size_t n, const char *reason)
{
    char err[128] = "";
    assert(!ds_table_check(t, n, err, sizeof err));
    assert(strstr(err, reason));
}

static void test_table(void)
{
    char err[128];
    assert(ds_table_check(ds_table(), DS_COUNT, err, sizeof err));
    for (int i = 0; i < DS_COUNT; i++) assert(ds_find(ds_info((ds_id_t)i)->id) == i);
    assert(ds_find("no.such") == -1 && ds_find(NULL) == -1);
    assert(!ds_info(DS_COUNT) && !ds_info((ds_id_t)-1));

    const ds_info_t ok = { "a.b", DS_TYPE_NUMBER, "speed", "m/s", 1, 0, NULL };
    ds_info_t t[2] = { ok, ok };
    rejects(t, 2, "duplicate id");
    t[0].unit = "";                                  rejects(t, 1, "missing unit");
    t[0] = ok; t[0].unit = NULL;                     rejects(t, 1, "missing unit");
    t[0] = ok; t[0].quantity = "none";               rejects(t, 1, "missing quantity");
    t[0] = ok; t[0].type = DS_TYPE_BOOL;             rejects(t, 1, "unit on a non-numeric");
    t[0] = ok; t[0].enum_values = "a";               rejects(t, 1, "enum values on");
    const ds_info_t en = { "a.e", DS_TYPE_ENUM, "none", "", 0, 0, "x|y" };
    assert(ds_table_check(&en, 1, err, sizeof err));
    const char *bad_enum[] = { NULL, "", "x|", "|x", "x||y", "x|x", "X" };
    for (size_t i = 0; i < sizeof bad_enum / sizeof *bad_enum; i++) {
        t[0] = en; t[0].enum_values = bad_enum[i];   rejects(t, 1, "bad enum");
    }
    const char *bad_id[] = { NULL, "", "a", "A.b", "a..b", "a.", ".a", "a.1b", "a-b.c",
                             "a.bcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstu" };
    for (size_t i = 0; i < sizeof bad_id / sizeof *bad_id; i++) {
        t[0] = ok; t[0].id = bad_id[i];              rejects(t, 1, "bad id");
    }
}

static void test_values(void)
{
    sim_clock_set_us(1000000);
    ds_reset();
    ds_sample_t s = rd(DS_SPEED_CURRENT);
    assert(s.state == DS_INVALID && s.age_ms == 0 && s.value.number == 0);

    assert(ds_publish_number(DS_SPEED_CURRENT, 8.25));
    s = rd(DS_SPEED_CURRENT);
    assert(s.state == DS_VALID && s.age_ms == 0 && s.value.number == 8.25);

    /* double precision survives (about a millimetre of latitude) */
    assert(ds_publish_number(DS_POSITION_LATITUDE, 0.7853981633974483));
    assert(rd(DS_POSITION_LATITUDE).value.number == 0.7853981633974483);

    /* staleness boundary: stale when age >= stale_ms */
    uint32_t limit = ds_info(DS_SPEED_CURRENT)->stale_ms;
    sim_clock_advance_ms(limit - 1);
    assert(rd(DS_SPEED_CURRENT).state == DS_VALID);
    sim_clock_advance_ms(1);
    s = rd(DS_SPEED_CURRENT);
    assert(s.state == DS_STALE && s.age_ms == limit && s.value.number == 8.25);
    assert(ds_publish_number(DS_SPEED_CURRENT, 9.0));
    assert(rd(DS_SPEED_CURRENT).state == DS_VALID);

    /* stale_ms == 0 never goes stale; a very large age saturates */
    assert(ds_publish_number(DS_DISTANCE_TOTAL, 12.0));
    sim_clock_advance_ms((int64_t)UINT32_MAX + 1000);
    s = rd(DS_DISTANCE_TOTAL);
    assert(s.state == DS_VALID && s.age_ms == UINT32_MAX);

    /* a clock behind the stamp (cannot happen with a monotonic source) yields age 0, not a huge number */
    sim_clock_set_us(5000000);
    assert(ds_publish_number(DS_SPEED_CURRENT, 1.0));
    sim_clock_set_us(4000000);
    assert(rd(DS_SPEED_CURRENT).age_ms == 0);

    /* unrepresentable values invalidate */
    const double bad[] = { NAN, INFINITY, -INFINITY };
    for (size_t i = 0; i < 3; i++) {
        assert(ds_publish_number(DS_SPEED_CURRENT, 2.0));
        assert(!ds_publish_number(DS_SPEED_CURRENT, bad[i]));
        assert(rd(DS_SPEED_CURRENT).state == DS_INVALID);
    }

    assert(ds_publish_bool(DS_NAV_OFF_ROUTE, true) && rd(DS_NAV_OFF_ROUTE).value.boolean);
    assert(ds_publish_enum(DS_GNSS_FIX, 2) && rd(DS_GNSS_FIX).value.enum_index == 2);
    assert(!ds_publish_enum(DS_GNSS_FIX, 3) && rd(DS_GNSS_FIX).state == DS_INVALID);
    assert(!ds_publish_enum(DS_GNSS_FIX, -1));

    assert(ds_publish_text(DS_NAV_TURN_STREET, "Via Roma"));
    assert(strcmp(rd(DS_NAV_TURN_STREET).value.text, "Via Roma") == 0);
    /* 46 ASCII bytes + a 2-byte character: the character does not fit and is dropped whole */
    char longtext[64];
    memset(longtext, 'a', 46);
    strcpy(longtext + 46, "\xC3\xA9tail");
    assert(ds_publish_text(DS_NAV_TURN_STREET, longtext));
    assert(strlen(rd(DS_NAV_TURN_STREET).value.text) == 46);
    assert(!ds_publish_text(DS_NAV_TURN_STREET, NULL) && rd(DS_NAV_TURN_STREET).state == DS_INVALID);

    /* type mismatch and unknown id change nothing */
    assert(ds_publish_number(DS_SPEED_CURRENT, 3.0));
    assert(!ds_publish_bool(DS_SPEED_CURRENT, true));
    assert(!ds_publish_enum(DS_SPEED_CURRENT, 0));
    assert(!ds_publish_text(DS_SPEED_CURRENT, "x"));
    assert(rd(DS_SPEED_CURRENT).value.number == 3.0);
    assert(!ds_publish_number(DS_COUNT, 1.0));
    assert(!ds_read(DS_COUNT, &s) && s.state == DS_INVALID);
    ds_invalidate(DS_COUNT);

    ds_invalidate(DS_SPEED_CURRENT);
    assert(rd(DS_SPEED_CURRENT).state == DS_INVALID);
    assert(ds_publish_number(DS_SPEED_CURRENT, 3.0));
    ds_reset();
    for (int i = 0; i < DS_COUNT; i++) assert(rd((ds_id_t)i).state == DS_INVALID);
}

int main(void)
{
    test_table();
    test_values();
    char err[96] = "";
    assert(ds_publish_number(DS_SPEED_CURRENT, 1.0));
    assert(ds_selftest(err, sizeof err));
    assert(rd(DS_SPEED_CURRENT).state == DS_INVALID);   /* the self-test leaves the registry empty */
    printf("test_datasource: ok (%d sources)\n", DS_COUNT);
    return 0;
}
