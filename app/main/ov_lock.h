/* openvelo: touch lock for the ride. SPDX-License-Identifier: GPL-3.0-or-later
 * While locked a transparent layer swallows every touch; a tap shows "Touch bloccato", holding a finger for a second
 * unlocks (ring fills). The physical keys keep working. Call with the LVGL lock held. */
#pragma once
#include <stdbool.h>

void ov_lock_set(bool on);
bool ov_lock_active(void);
