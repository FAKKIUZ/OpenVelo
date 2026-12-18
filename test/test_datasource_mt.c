/* SPDX-License-Identifier: GPL-3.0-or-later
 * Concurrent publishers, invalidation, reset, clock and readers on the registry. The host shim maps critical sections
 * to a recursive mutex. Every writer uses self-consistent patterns, so a torn sample is detectable; under
 * ThreadSanitizer (`make san`) any unprotected access is reported even if no sample happens to tear. */
#undef NDEBUG
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "datasource.h"
#include "esp_timer.h"

#define ITERATIONS 100000
#define READERS 3
#define WRITERS 3

static atomic_int s_writers_left = WRITERS;
static pthread_barrier_t s_start;

static bool done(void) { return atomic_load(&s_writers_left) == 0; }

static void *number_writer(void *arg)
{
    pthread_barrier_wait(&s_start);
    for (int i = 0; i < ITERATIONS; i++) {
        double v;
        memset(&v, 0x11 * (1 + i % 6), sizeof v);   /* all eight bytes equal */
        assert(ds_publish_number(DS_SPEED_CURRENT, v));
    }
    atomic_fetch_sub(&s_writers_left, 1);
    return NULL;
}

static void *text_writer(void *arg)
{
    pthread_barrier_wait(&s_start);
    for (int i = 0; i < ITERATIONS; i++) {
        char t[DS_TEXT_MAX + 1] = { 0 };
        int k = i % 26;
        memset(t, 'a' + k, (size_t)(8 + k));        /* length depends on the letter */
        assert(ds_publish_text(DS_NAV_TURN_STREET, t));
    }
    atomic_fetch_sub(&s_writers_left, 1);
    return NULL;
}

static void *enum_writer(void *arg)
{
    pthread_barrier_wait(&s_start);
    for (int i = 0; i < ITERATIONS; i++) {
        assert(ds_publish_enum(DS_GNSS_FIX, i % 3));
        assert(ds_publish_bool(DS_NAV_OFF_ROUTE, i & 1));
    }
    atomic_fetch_sub(&s_writers_left, 1);
    return NULL;
}

static void *disturber(void *arg)
{
    pthread_barrier_wait(&s_start);
    for (unsigned i = 0; !done(); i++) {
        sim_clock_advance_ms(1);
        if (i % 64 == 0) ds_invalidate(DS_SPEED_CURRENT);
        if (i % 1024 == 0) ds_reset();
    }
    return NULL;
}

static void check_invalid(const ds_sample_t *s)
{
    static const char zero[sizeof s->value];
    assert(s->age_ms == 0 && memcmp(&s->value, zero, sizeof zero) == 0);
}

static void *reader(void *arg)
{
    unsigned long *seen = arg;
    pthread_barrier_wait(&s_start);
    while (!done()) {
        ds_sample_t s;
        assert(ds_read(DS_SPEED_CURRENT, &s));
        if (s.state == DS_INVALID) check_invalid(&s);
        else {
            unsigned char b[sizeof(double)];
            memcpy(b, &s.value.number, sizeof b);
            assert(b[0] >= 0x11 && b[0] <= 0x66 && b[0] % 0x11 == 0);
            for (size_t i = 1; i < sizeof b; i++) assert(b[i] == b[0]);
            (*seen)++;
        }
        assert(ds_read(DS_NAV_TURN_STREET, &s));
        if (s.state == DS_INVALID) check_invalid(&s);
        else {
            char c = s.value.text[0];
            assert(c >= 'a' && c <= 'z' && strlen(s.value.text) == (size_t)(8 + c - 'a'));
            for (const char *p = s.value.text; *p; p++) assert(*p == c);
        }
        assert(ds_read(DS_GNSS_FIX, &s));
        if (s.state == DS_INVALID) check_invalid(&s);
        else assert(s.value.enum_index >= 0 && s.value.enum_index < 3);
        assert(ds_read(DS_NAV_OFF_ROUTE, &s));
        if (s.state == DS_INVALID) check_invalid(&s);
    }
    return NULL;
}

int main(void)
{
    sim_clock_set_us(1000000);
    ds_reset();
    pthread_t w[WRITERS], d, r[READERS];
    unsigned long seen[READERS] = { 0 }, total = 0;
    assert(pthread_barrier_init(&s_start, NULL, WRITERS + READERS + 1) == 0);
    void *(*writers[WRITERS])(void *) = { number_writer, text_writer, enum_writer };
    for (int i = 0; i < WRITERS; i++) assert(pthread_create(&w[i], NULL, writers[i], NULL) == 0);
    for (int i = 0; i < READERS; i++) assert(pthread_create(&r[i], NULL, reader, &seen[i]) == 0);
    assert(pthread_create(&d, NULL, disturber, NULL) == 0);
    for (int i = 0; i < WRITERS; i++) pthread_join(w[i], NULL);
    pthread_join(d, NULL);
    for (int i = 0; i < READERS; i++) { pthread_join(r[i], NULL); total += seen[i]; }
    assert(total > 0);   /* the readers really overlapped the writers */
    printf("test_datasource_mt: ok (%lu number samples read while writing)\n", total);
    return 0;
}
