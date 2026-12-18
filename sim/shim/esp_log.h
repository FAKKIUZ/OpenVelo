/* Host compatibility shim for ESP-IDF logging. Quiet by default; set OPENVELO_SIM_LOG=1 to print.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include "esp_err.h"
static inline int sim_log_enabled(void) { static int v = -1; if (v < 0) v = getenv("OPENVELO_SIM_LOG") != NULL; return v; }
#define SIM_LOG(l, t, f, ...) do { if (sim_log_enabled()) fprintf(stderr, l " %s: " f "\n", t, ##__VA_ARGS__); } while (0)
#define ESP_LOGE(t, f, ...) SIM_LOG("E", t, f, ##__VA_ARGS__)
#define ESP_LOGW(t, f, ...) SIM_LOG("W", t, f, ##__VA_ARGS__)
#define ESP_LOGI(t, f, ...) SIM_LOG("I", t, f, ##__VA_ARGS__)
#define ESP_LOGD(t, f, ...) SIM_LOG("D", t, f, ##__VA_ARGS__)
#define ESP_LOGV(t, f, ...) SIM_LOG("V", t, f, ##__VA_ARGS__)
