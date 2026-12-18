/* Host test of app/main/ov_bikes.c: a new bike is a draft until it is committed. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_bikes.h"
#include "ov_store.h"
#include "ov_tr.h"

/* a store in memory */
static bool s_ready = true, s_fail;
static unsigned char s_saved[512];
static size_t s_saved_len;
static int s_saves;

bool ov_store_ready(void) { return s_ready; }
size_t ov_store_load(const char *name, void *data, size_t size)
{
    (void)name;
    if (!s_saved_len || s_saved_len > size) return 0;
    memcpy(data, s_saved, s_saved_len);
    return s_saved_len;
}
bool ov_store_save(const char *name, const void *data, size_t len)
{
    (void)name;
    if (s_fail || len > sizeof s_saved) return false;
    memcpy(s_saved, data, len);
    s_saved_len = len;
    s_saves++;
    return true;
}
const char *ov_tr(const char *italian) { return italian; }

int main(void)
{
    assert(ov_bikes_count() == 1 && !ov_bikes_is_draft(0));

    /* leaving a new bike without saving: gone, nothing written */
    int i = ov_bikes_add();
    assert(i == 1 && ov_bikes_count() == 2 && ov_bikes_is_draft(i) && !ov_bikes_is_draft(0));
    ov_bikes_set_name(i, "Prova");
    ov_bikes_set_size(i, 2200, 85);
    assert(s_saves == 0);                      /* editing a draft never saves */
    ov_bikes_discard();
    assert(ov_bikes_count() == 1 && !ov_bikes_is_draft(1) && ov_bike(1) == NULL && s_saves == 0);
    ov_bikes_discard();                        /* no draft: nothing */
    assert(ov_bikes_count() == 1);

    /* a new bike saved: kept, and the saved list has it */
    i = ov_bikes_add();
    ov_bikes_set_name(i, "Gravel");
    assert(ov_bikes_commit() && s_saves == 1);
    assert(ov_bikes_count() == 2 && !ov_bikes_is_draft(i) && !strcmp(ov_bike(i)->name, "Gravel"));
    assert(ov_bikes_commit());                 /* no draft: true, no new save */
    assert(s_saves == 1);

    /* editing a bike that is saved while a draft exists saves the list without the draft */
    int id_saved = ov_bike(0)->id;
    i = ov_bikes_add();
    assert(i == 2 && ov_bike(i)->id != id_saved && ov_bike(i)->id != ov_bike(1)->id);
    ov_bikes_set_size(0, 2136, 95);
    assert(s_saves == 2 && s_saved[1] == 2);   /* blob: version, count (2 = without the draft) */
    ov_bikes_discard();

    /* a failed save keeps the draft so the caller can try again */
    i = ov_bikes_add();
    s_fail = true;
    assert(!ov_bikes_commit() && ov_bikes_is_draft(i) && ov_bikes_count() == 3);
    s_fail = false;
    assert(ov_bikes_commit() && !ov_bikes_is_draft(i));

    /* a second add drops the first draft; removing a draft is the same as dropping it */
    int n = ov_bikes_count();
    i = ov_bikes_add();
    assert(ov_bikes_count() == n + 1);
    int j = ov_bikes_add();
    assert(j == i && ov_bikes_count() == n + 1);
    assert(ov_bikes_remove(j) && ov_bikes_count() == n && !ov_bikes_is_draft(j));

    /* the list is full: no draft */
    while (ov_bikes_count() < OV_BIKES_MAX) { assert(ov_bikes_add() >= 0); assert(ov_bikes_commit()); }
    assert(ov_bikes_add() == -1 && ov_bikes_count() == OV_BIKES_MAX);

    /* the store is not ready: no draft either */
    s_ready = false;
    assert(ov_bikes_add() == -1);
    s_ready = true;

    puts("test_ov_bikes: ok");
    return 0;
}
