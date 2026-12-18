/* openvelo: the climb page, a data page of its own (widgets on the grid) shown as the last page while the route has climbs.
 * Every activity keeps its own in the two-slot state "climb-<id>" (id = ov_profile_t.id, never reused); one that has
 * none shows the factory page. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "config.h"

/* what a new activity starts with: four figures over the climb profile */
void ov_climbpage_factory(page_cfg_t *out);
/* false when the page is not valid: widgets that overlap or leave the grid, a field in a format it may not take */
bool ov_climbpage_valid(const page_cfg_t *in);
/* false when nothing usable is stored for this activity (or the store is not ready): `out` is then untouched */
bool ov_climbpage_load(const char *id, page_cfg_t *out);
bool ov_climbpage_save(const char *id, const page_cfg_t *in);
/* the activity was deleted: its page goes too (only our own file in openvelo/config) */
void ov_climbpage_remove(const char *id);

/* The page of the activity in use (the stored one, else the factory one); valid until the next call. */
const page_cfg_t *ov_climbpage_get(void);
/* Changes whenever the page in use does: another activity came in use, or its page was saved or removed. */
uint32_t ov_climbpage_generation(void);
