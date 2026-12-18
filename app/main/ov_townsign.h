/* openvelo: the town sign shown when entering a municipality. SPDX-License-Identifier: GPL-3.0-or-later
 * Data: one <area>.ovtowns per map area under openvelo/maps/, plus the older comuni.ovtowns (read only). All calls with the LVGL lock held. */
#pragma once
#include <stdbool.h>

void ov_townsign_start(void);        /* once, after the UI exists */
void ov_townsign_stop(void);         /* before the card is unmounted: waits for a read under way, starts no other */
void ov_townsign_resume(void);       /* reads again, if the card stayed after all */
bool ov_townsign_enabled(void);
void ov_townsign_enable(bool on);    /* stored when the card allows it */
