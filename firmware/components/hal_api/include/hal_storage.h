/* SPDX-License-Identifier: GPL-3.0-or-later
 * hal_api: persistent storage root. Draft interface (Phase 0).
 * All application files live under "<root>/openvelo/". The firmware never formats the volume
 * (see docs/architecture/device-safety-and-recovery.md). */
#pragma once

/* Mount point of the data volume (the eMMC on the device, a host directory in the simulator). NULL if unavailable. */
const char *hal_storage_root(void);
