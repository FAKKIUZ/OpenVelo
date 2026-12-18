/* Host shim: controllable clock so tests are deterministic. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
int64_t esp_timer_get_time(void);          /* microseconds */
void sim_clock_set_us(int64_t us);
void sim_clock_advance_ms(int64_t ms);
