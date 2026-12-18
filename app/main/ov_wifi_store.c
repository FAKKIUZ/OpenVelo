/* openvelo: the saved Wi-Fi set on the card (firmware and simulator only; the list logic is in ov_wifi.c). SPDX-License-Identifier: GPL-3.0-or-later */
#include "ov_wifi.h"
#include "ov_store.h"

static ov_wifi_set_t s_set;
static bool s_loaded;

static void load(void)
{
    if (s_loaded) return;
    s_loaded = true;
    ov_wifi_set_t t;
    if (ov_store_load("wifi", &t, sizeof t) == sizeof t && ov_wifi_set_valid(&t)) s_set = t;
    else ov_wifi_set_init(&s_set);
}

int ov_wifi_count(void) { load(); return s_set.n; }

const ov_wifi_net_t *ov_wifi_get(int i)
{
    load();
    return i >= 0 && i < s_set.n ? &s_set.net[i] : 0;
}

bool ov_wifi_add(const char *ssid, const char *pass)
{
    load();
    ov_wifi_set_t t = s_set;
    if (!ov_wifi_set_add(&t, ssid, pass)) return false;
    if (!ov_store_save("wifi", &t, sizeof t)) return false;
    s_set = t;
    return true;
}

void ov_wifi_remove(int i)
{
    load();
    ov_wifi_set_t t = s_set;
    ov_wifi_set_remove(&t, i);
    if (ov_store_save("wifi", &t, sizeof t)) s_set = t;
}
