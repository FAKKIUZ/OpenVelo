/* openvelo: map files in openvelo/maps/ and in its folders (europe/italy/lombardia/). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_MAPFILE_PATH 192
#define OV_MAPFILE_MAX  64   /* a whole large country in regions, with room; the lists are malloc'ed (PSRAM) */

/* Paths of the files ending in `ext` (".map", case ignored) in `root` and up to three folder levels below it, into
 * out[0..max). Files in folders come before loose ones, then by path; a file name already listed is skipped, so the
 * same map is not opened twice and a downloaded map wins over an older copy left in `root`. Hidden names and paths that
 * do not fit are skipped. Returns how many. */
/* Is the position (microdegrees) inside the rectangle of this Mapsforge .map? Reads the header only. */
bool ov_mapfile_covers(const char *path, int32_t lat_ud, int32_t lon_ud);

int ov_mapfiles_list(const char *root, const char *ext, char out[][OV_MAPFILE_PATH], int max);
/* The same, with every file: names that appear twice too. For the list of what takes space and for ".new" / ".del". */
int ov_mapfiles_list_all(const char *root, const char *ext, char out[][OV_MAPFILE_PATH], int max);
