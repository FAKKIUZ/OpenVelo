/* openvelo: looks for the Wi-Fi networks nearby. The radio is on only while looking. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include "ov_wifi.h"

#define OV_SCAN_MAX 12

bool ov_scan_start(void);        /* false: the radio is in use, or no memory */
bool ov_scan_busy(void);
bool ov_scan_failed(void);       /* the last search did not run to its end */
int  ov_scan_count(void);        /* of the last search, strongest first; 0 while busy */
const ov_wifi_seen_t *ov_scan_get(int i);
