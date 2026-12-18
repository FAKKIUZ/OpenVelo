/* openvelo: see ov_totals.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "lvgl.h"
#include "board.h"
#include "fitread.h"
#include "ov_home.h"
#include "ov_totals.h"
#include "tracklog.h"

#define MAX_RIDES 256   /* as many as the history looks at */
#define STEP_MS   120

typedef struct {
    char name[24];
    long size;          /* a recovered ride keeps its name: read again when the size changes */
    float metres;
    uint32_t ms;
    bool seen, read, vendor;   /* vendor: the maker's FITS/FIT folder */
} ride_t;

static ride_t *s_ride;   /* MAX_RIDES entries, PSRAM, taken on first update (10 KB less internal .bss) */
static int s_n;
static lv_timer_t *s_timer;

static bool is_fit(const char *n)
{
    size_t l = strlen(n);
    return l > 4 && !strcasecmp(n + l - 4, ".fit");
}

static void show(void)
{
    double m = 0;
    uint64_t ms = 0;
    for (int i = 0; i < s_n; i++) { m += s_ride[i].metres; ms += s_ride[i].ms; }
    ov_home_set_totals((uint32_t)(m / 1000), (uint32_t)(ms / 60000));
    ov_home_set_history(s_n);
}

static void step_cb(lv_timer_t *t)
{
    for (int i = 0; i < s_n; i++) {
        ride_t *r = &s_ride[i];
        if (r->read) continue;
        char path[300];
        snprintf(path, sizeof path, "%s/%s", r->vendor ? SD_MOUNT_POINT "/FITS/FIT" : TRACKLOG_DIR, r->name);
        fit_summary_t sum;
        r->metres = 0;
        r->ms = 0;
        if ((r->vendor ? fitread_vendor_summary(path, &sum) : fitread_file(path, NULL, NULL, &sum)) == ESP_OK) {
            if (sum.distance_m > 0) r->metres = sum.distance_m;
            r->ms = sum.timer_ms ? sum.timer_ms : sum.elapsed_ms;
        }
        r->read = true;
        return;
    }
    show();
    lv_timer_pause(t);
}

static void scan_dir(const char *dir, bool vendor, const char *rec)
{
    struct dirent *e;
    DIR *d = opendir(dir);
    while (d && (e = readdir(d)) != NULL) {
        if (!is_fit(e->d_name) || strlen(e->d_name) >= sizeof s_ride[0].name) continue;
        if (rec && !strcmp(e->d_name, rec + 1)) continue;
        char path[300];
        struct stat st;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (stat(path, &st)) continue;
        int i = 0;
        while (i < s_n && (s_ride[i].vendor != vendor || strcmp(s_ride[i].name, e->d_name))) i++;
        if (i == s_n) {
            if (s_n == MAX_RIDES) continue;
            memset(&s_ride[s_n], 0, sizeof s_ride[0]);
            s_ride[s_n].vendor = vendor;
            strcpy(s_ride[s_n++].name, e->d_name);
        }
        if (s_ride[i].size != (long)st.st_size) s_ride[i].read = false;
        s_ride[i].size = (long)st.st_size;
        s_ride[i].seen = true;
    }
    if (d) closedir(d);
}

void ov_totals_update(void)
{
    if (!s_ride) s_ride = calloc(MAX_RIDES, sizeof *s_ride);
    if (!s_ride) return;
    const char *rec = tracklog_active() ? strrchr(tracklog_filename(), '/') : NULL;
    for (int i = 0; i < s_n; i++) s_ride[i].seen = false;
    scan_dir(TRACKLOG_DIR, false, rec);
    scan_dir(SD_MOUNT_POINT "/FITS/FIT", true, NULL);
    int n = 0;
    for (int i = 0; i < s_n; i++) if (s_ride[i].seen) s_ride[n++] = s_ride[i];
    s_n = n;
    if (!s_timer) s_timer = lv_timer_create(step_cb, STEP_MS, NULL);
    lv_timer_resume(s_timer);
}
