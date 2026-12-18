# Architecture overview

Status: Phase 0 draft. Components marked *(stub)* are empty placeholders.

## Principles

1. **Logic never includes hardware drivers.** Application logic depends on `hal_api` only. The simulator and the ESP32-S3 target implement it.
2. **Data-driven where users customise.** Screens, widgets, profiles, themes and map styles are JSON documents validated by schemas in `schemas/`, not code.
3. **Modular at build time.** One firmware image, components with narrow public headers. Individual features are not hot-swappable; **data** (maps, DEM, config, styles) is updated independently of the image.
4. **Safe by default.** See [device-safety-and-recovery.md](device-safety-and-recovery.md).
5. **Host first.** Anything that can run on a PC is tested on a PC; hardware time is for what only hardware can answer.

## Layers

```
 main/                    start-up wiring only
 ui_engine (stub)         screens, widgets, profiles, themes   -> reads data sources
 nav (stub)  climb (stub) route matching, turns, climbs        -> publish data sources
 activity                 FIT writer/reader, tracklog, history
 geo                      Mapsforge reader, GPX, projections, zoom policy
 sensors (stub)           ANT+ (later BLE) behind one interface
 config (stub)            versioned JSON store, migration
 core                     data-source registry, event bus, session statistics, ride state
 hal_api                  interfaces: display, input, clock, storage root, ...
 hal_esp32s3              drivers (display, touch, nRF link, GNSS, eMMC, USB) - adapted from c606-oss
 sim                      host implementation of hal_api
```

Dependency rule: a layer may include only layers below it. `hal_esp32s3` is the only place that includes ESP-IDF drivers.

## Data sources (core)

Every measured or computed value (speed, HR, gradient, distance to next turn, ...) is a *data source* with an id, unit, formatting hint and validity/age. Producers publish; widgets subscribe. This replaces the fixed field table and the global configuration singleton of the upstream code (129 `config_get()` call sites), which cannot support free widget composition.

## Storage layout on the eMMC (planned)

The firmware writes only under its own directory, never formats the volume, and leaves vendor directories untouched.

```
<emmc>/openvelo/
  config/      settings.json, profiles/, screens/, themes/
  maps/        <region>.map  + manifest
  dem/         tiles + manifest
  routes/      GPX + sidecar (climbs, turns)
  rides/       FIT
  bikes/       bike and maintenance records
  logs/
```

Vendor `MAP/*.map` files remain readable as an additional map source.

## What we reuse from c606-oss

See [UPSTREAM.md](../../UPSTREAM.md) for the file-level list. Summary: hardware drivers and protocol knowledge are reused; configuration, UI, field catalogue, menus and glue are rewritten.

## Not in scope of Phase 0

Widget engine, navigation, ClimbPro, BLE, routing, installer, desktop application. Each has an empty directory so that boundaries are visible from the start.
