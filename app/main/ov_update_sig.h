/* openvelo: signature check of a release manifest, with mbedtls. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* True if `sig` (ECDSA P-256, DER) is a signature of `msg` (hashed with SHA-256) by the project key. */
bool ov_update_sig_ok(const void *msg, size_t len, const void *sig, size_t sig_len);
