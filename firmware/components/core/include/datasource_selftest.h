/* SPDX-License-Identifier: GPL-3.0-or-later
 * Power-on self-test of the data-source registry. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Checks the table, id lookup, and a publish/read round trip for each value type with the target's own time base and
 * critical sections. It RESETS the registry before and after: call it only before any producer or consumer starts.
 * On failure returns false and writes the reason to err. */
bool ds_selftest(char *err, size_t err_len);
