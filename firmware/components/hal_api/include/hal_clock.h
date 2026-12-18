/* SPDX-License-Identifier: GPL-3.0-or-later
 * hal_api: time. Draft interface (Phase 0). */
#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Monotonic milliseconds since boot (wraps at 2^32). */
uint32_t hal_millis(void);
/* Wall-clock Unix seconds; false when the time is not known yet (no RTC value and no GNSS fix). */
bool hal_utc_seconds(int64_t *out);
