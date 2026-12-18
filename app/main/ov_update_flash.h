/* openvelo: replaces the running application in ota_0 with a new image and restarts (docs/adr/010-self-update.md). The
 * only code of ours that writes the internal flash. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* True if this device is in the one situation the writer accepts: running from ota_0, otadata selecting ota_0, and an
 * image of `len` bytes fitting there. Writes nothing. */
bool ov_update_flash_ready(uint32_t len);
/* Starts the installation of `image` (verified by the caller; PSRAM is fine; must stay allocated). Files must be closed
 * and the card unmounted. false: nothing was started. After true the device restarts by itself: with the new
 * application, with the old one if the flash could not be erased, or with no application in ota_0 if the write failed
 * halfway. */
bool ov_update_flash_start(const void *image, uint32_t len);
