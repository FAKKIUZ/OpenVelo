/* openvelo: km and minutes of the recorded rides, and how many rides there are, for the Home page.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* Looks at the ride folders again and, one file at a time on an LVGL timer, reads the rides not read yet.
 * Totals count the rides of this firmware only: the vendor's files are counted by name, not read.
 * Call from the LVGL task or with the LVGL lock held. */
void ov_totals_update(void);
