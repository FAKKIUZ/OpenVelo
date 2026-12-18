/* openvelo: the network side of ov_mapdl.h on the device. Wi-Fi must be connected. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "ov_mapdl.h"

/* for ov_mapdl_net_t.get (ctx unused) */
bool ov_mapdl_esp_get(void *ctx, const char *url, uint32_t from,
                      bool (*begin)(void *arg, bool partial), bool (*data)(void *arg, const void *p, size_t n), void *arg);
