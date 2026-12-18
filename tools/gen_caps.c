/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host generator of datasources.json and caps.json from the same table the firmware compiles.
 * Usage: gen_caps OUTDIR     (output is deterministic: no timestamps, paths or machine data)
 *
 * caps.json describes a build for a board model. It must never carry a serial number, MAC address or any other
 * per-unit or personal datum, and it makes no compatibility claim (that is compat/compat.json).
 * "defined_majors" are specified in schemas/; "supported_majors" are those the firmware really handles (it reads or
 * writes the file, or compiles in what it describes). Do not add a supported major without that code. */
#include <stdio.h>
#include <string.h>
#include "datasource.h"

#ifndef OV_FIRMWARE_VERSION
#error "OV_FIRMWARE_VERSION must be defined (the Makefile reads PROJECT_VER from firmware/CMakeLists.txt)"
#endif

static void str(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

static void datasources(FILE *f)
{
    fprintf(f, "{\n  \"format\": \"openvelo.datasources\",\n  \"version\": 1,\n  \"minor\": 0,\n  \"sources\": [\n");
    for (int i = 0; i < DS_COUNT; i++) {
        const ds_info_t *d = ds_info((ds_id_t)i);
        fprintf(f, "    {\"id\": ");
        str(f, d->id);
        fprintf(f, ", \"type\": \"%s\"", ds_type_name(d->type));
        if (d->type == DS_TYPE_NUMBER) {
            fprintf(f, ", \"quantity\": ");
            str(f, d->quantity);
            fprintf(f, ", \"unit\": ");
            str(f, d->unit);
            fprintf(f, ", \"decimals\": %u", (unsigned)d->decimals);
        }
        if (d->type == DS_TYPE_ENUM) {
            fprintf(f, ", \"values\": [\"");
            for (const char *p = d->enum_values; *p; p++) {
                if (*p == '|') fprintf(f, "\", \"");
                else fputc(*p, f);
            }
            fprintf(f, "\"]");
        }
        fprintf(f, ", \"stale_ms\": %lu}%s\n", (unsigned long)d->stale_ms, i + 1 < DS_COUNT ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
}

static void caps(FILE *f)
{
    fprintf(f,
        "{\n"
        "  \"format\": \"openvelo.caps\",\n"
        "  \"version\": 1,\n"
        "  \"minor\": 0,\n"
        "  \"board\": {\"id\": \"cc700pro\", \"chip\": \"esp32s3\", \"flash_mb\": 16, \"psram_mb\": 8},\n"
        "  \"build\": {\"firmware_version\": ");
    str(f, OV_FIRMWARE_VERSION);
    fprintf(f,
        "},\n"
        "  \"formats\": [\n"
        "    {\"format\": \"openvelo.bike\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.caps\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.datasources\", \"defined_majors\": [1], \"supported_majors\": [1]},\n"
        "    {\"format\": \"openvelo.manifest\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.profile\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.screen\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.settings\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.theme\", \"defined_majors\": [1], \"supported_majors\": []},\n"
        "    {\"format\": \"openvelo.widget\", \"defined_majors\": [1], \"supported_majors\": []}\n"
        "  ],\n"
        "  \"datasources\": {\"major\": 1, \"count\": %d},\n"
        "  \"widgets\": {\n"
        "    \"status\": \"provisional\",\n"
        "    \"types\": [\"bar\", \"climb\", \"clock\", \"graph\", \"icon\", \"map\", \"number\", \"shape\", \"text\"]\n"
        "  },\n"
        "  \"limits\": {\n"
        "    \"status\": \"provisional\",\n"
        "    \"basis\": \"placeholder, not measured; review in T1.5, confirm on hardware (gate H2)\",\n"
        "    \"max_profiles\": 8,\n"
        "    \"max_screens_per_profile\": 10,\n"
        "    \"max_widgets_per_screen\": 12,\n"
        "    \"max_grid_columns\": 4,\n"
        "    \"max_grid_rows\": 8\n"
        "  }\n"
        "}\n", DS_COUNT);
}

static int emit(const char *dir, const char *name, void (*fn)(FILE *))
{
    char path[1024];
    if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path) return 1;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return 1; }
    fn(f);
    int bad = ferror(f);
    if (fclose(f) != 0 || bad) { perror(path); return 1; }
    return 0;
}

int main(int argc, char **argv)
{
    char err[128];
    if (argc != 2) { fprintf(stderr, "usage: %s OUTDIR\n", argv[0]); return 2; }
    if (!ds_table_check(ds_table(), DS_COUNT, err, sizeof err)) {
        fprintf(stderr, "data-source table: %s\n", err);
        return 1;
    }
    return emit(argv[1], "datasources.json", datasources) | emit(argv[1], "caps.json", caps);
}
