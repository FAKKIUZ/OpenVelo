# OpenVelo: vision and overall architecture

Status: **draft for review** (before Phase 1). Working name; nothing here has been run on a device.
Conventions: **[verified]** = checked in this project (code read, built, tested on the host); **[reported]** = taken from upstream or third-party notes, not verified on a device; **[assumption]** = design assumption to be tested; **[open]** = undecided.

## 1. Vision

OpenVelo is an open ecosystem around the GEOID CC700 Pro:

- **OpenVelo Firmware**: an independent firmware that makes the bike computer autonomous for everything essential: recording, maps, navigation, climbs, training data, sensors.
- **OpenVelo Desktop**: the management centre on a PC: install and update the firmware, back up and restore the original one, manage regional maps, routes, screens and widgets, profiles, bikes, activities.
- **OpenVelo Data**: versioned data packages (regional maps, optional routing data) built by a public pipeline and published in a catalogue.
- **OpenVelo Flasher** (web): a guided, browser-based installer for people who want nothing but to install.

### Principles (decided by the project lead)
1. The device is autonomous in its essential functions; phone or PC are conveniences, never requirements during a ride.
2. Desktop is the place where maps, routes, screens, widgets, profiles, bikes, activities and updates are managed.
3. Maps are per region, updatable, independent of the firmware.
4. Screens, widgets, themes and profiles are **data**, changeable without recompiling.
5. New features must not require rewriting the system (versioned schemas, registries, capability negotiation).
6. Autonomous routing on the device: **feasibility first** (memory, speed). Stability and UI fluidity are never traded for it.
7. The ecosystem is designed to be extended from day one.

### Inviolable constraint
Backup and restore of the original GEOID firmware and **all** data on the device (see [device-safety-and-recovery.md](device-safety-and-recovery.md)). No tool modifies a device without a verified complete backup, a verified restore procedure and explicit owner authorisation.

### Non-goals (for now)
No phone companion app. No cloud account. No social or upload features. No scripting engine on the device. No support for other devices (the HAL boundary keeps the door open).

## 2. The product in use

| Moment | What the user does | Where |
|---|---|---|
| First install | Opens the web flasher; it identifies the device, checks compatibility, makes and verifies the full backup, installs, explains the way back | Browser or Desktop |
| Preparing | Downloads regional maps, imports a GPX (Komoot or any), previews climbs, designs screens and profiles for road/MTB/gravel | Desktop |
| Riding | Navigates, sees climbs, records; phone and PC absent | Device |
| After | Copies activities to the PC, reviews, exports FIT/GPX, logs bike maintenance | Desktop |
| Updating | Desktop shows new firmware and new map versions; installs them with the same backup/verify rules | Desktop |
| Field tweak | Edits a screen on the touch panel; the result is the same JSON files Desktop edits | Device |

## 3. System overview

```mermaid
flowchart LR
  subgraph PC["OpenVelo Desktop (and web Flasher)"]
    DM[Device manager]:::m --- INS[Installer / Backup / Restore]:::m
    MM[Map manager]:::m
    RM[Route manager + routing engine]:::m
    UE[Screen / widget editor + preview]:::m
    AM[Activities / bikes]:::m
    UM[Update manager]:::m
  end
  CAT[(Catalogue: maps, firmware, indexes, signatures)]
  PIPE[Data pipeline in CI: OSM to regional maps]
  subgraph DEV["CC700 Pro"]
    FW[OpenVelo Firmware]
    EMMC[(eMMC: openvelo/ data)]
    FLASH[(Flash: firmware slot)]
  end
  PIPE --> CAT --> UM
  UM --> MM
  MM -- USB mass storage --> EMMC
  RM -- USB mass storage --> EMMC
  UE -- USB mass storage --> EMMC
  INS -- USB serial (ROM loader) --> FLASH
  DM -. later: link protocol over USB .-> FW
  FW --- EMMC
  classDef m fill:#eef,stroke:#88a
```

Key decision: **the eMMC file tree is the integration surface.** Everything Desktop manages ends up as files with versioned formats; the firmware reads them. This keeps Desktop and Firmware loosely coupled: either can be updated alone, and a user without Desktop can still copy files by hand.

## 4. Firmware architecture

### 4.1 Layers (see ADR 001)
```
 main            wiring, boot, safe mode
 ui_engine       screens, widgets, profiles, themes, editor     (reads data sources, config)
 nav, climb      route following, turns, climbs                  (publish data sources/events)
 activity        FIT writer/reader, laps, history, bikes
 geo             map reader, renderer, GPX, projections
 sensors         ANT+ (later BLE) behind one interface
 config          versioned JSON store, migration, validation
 core            data-source registry, event bus, ride state machine, scheduler
 hal_api         display, input, clock, storage, radio, power
 hal_esp32s3 | sim   implementations
```
Rule: a layer includes only layers below it; only `hal_esp32s3` includes ESP-IDF drivers. **[verified]** host tests and the simulator already build this way; the ESP-IDF build compiles the same components.

### 4.2 Data-source registry and events (ADR 002)
Every value (speed, HR, gradient, distance to turn, climb remaining...) is a registered *data source* with a stable string id, unit, decimals, validity and age. Discrete things (lap, off-route, climb start) are *events*. The registry is generated into `datasources.json` at build time, so Desktop's editor never hard-codes the list.

### 4.3 Capability manifest
At build time the firmware publishes `caps.json`: supported schema versions, widget types, data sources, fonts, map style version, limits (objects per screen, screens per profile). Desktop reads it from the device (or from the firmware package) and adapts what it offers and validates against it. This is the main tool against Desktop/Firmware version skew.

### 4.4 Declarative UI: what can and cannot be data
Four tiers of extensibility:

| Tier | Needs | Examples | Status |
|---|---|---|---|
| 1. Data | JSON only | screens, widget placement, colours, fonts from the shipped set, profiles, map style, units | core of Phase 2 |
| 2. Composite widgets | JSON only | a widget assembled from primitives (text, number, bar, icon, shape, graph) with bindings to data sources | Phase 2, [open] expression syntax |
| 3. Native widgets / modules | new firmware release | map, elevation profile, climb panel, compass | normal development |
| 4. Scripting (Lua/WASM) | engine on device | user logic | **not planned**; revisit only with a measured memory budget |

Bindings use a deliberately small, side-effect-free expression language (arithmetic, comparison, conditional, formatting), evaluated by the firmware. Anything needing loops or state is tier 3.

### 4.5 Screen model
`profile` (road, MTB, gravel, touring, training, user-made) -> ordered `screens` -> `widgets` with a position/size on a grid, bindings, style references. Profiles also select sensors, bike, alerts and auto-lap rules. Validation limits (max objects per screen, max screens) live in `caps.json` and are enforced by Desktop and again by the device (the device never trusts files).

### 4.6 Tasks and resources **[assumption: to be measured at gate H2/H4]**
- UI task: LVGL, never blocks on I/O.
- Map task: renders tiles into a back buffer; the UI only blits the finished buffer.
- Recording task: GNSS, sensors, FIT; highest reliability priority, independent of the UI.
- I/O: eMMC reads (6.9 MB/s measured upstream on a C606, writes about 2 MB/s [reported]) never on the UI task.
- Memory: 512 KB internal SRAM shared by LVGL, DMA buffers, FATFS, stacks, radio stacks; 8 MB PSRAM for big buffers. A written budget per component (Phase 1 deliverable) is required before Phase 2 code.

### 4.7 Safe mode and recovery inside the firmware
- On boot the firmware first restores the USB PHY routing so that the ROM download path is always reachable (see criticality C2).
- Boot-loop counter: after N failed boots in a row the firmware starts in a minimal safe mode (no config loading, no map, USB available).
- Config load failure falls back to built-in defaults and keeps the bad file for diagnosis; the volume is never formatted.

## 5. Data formats

All formats carry `format` (name) and `version` (integer, additive minor rules defined per format). All JSON has a published JSON Schema in `schemas/`. Binary formats have a written spec and a reference reader.

| Format | Content | Producer -> consumer | Notes |
|---|---|---|---|
| `settings.json` | global settings, units, language | Desktop/device -> device | |
| `profiles/*.json` | profile: screens list, sensors, bike, alerts, auto-lap | Desktop/device -> device | |
| `screens/*.json` | screen layout and widgets | Desktop/device -> device | validated against `caps.json` |
| `themes/*.json` | colours, fonts, spacing | Desktop -> device | |
| `fonts/*.bin` | pre-rendered bitmap fonts packed by Desktop | Desktop -> device | [open] vs shipped set only |
| `bikes/*.json`, `maintenance.jsonl` | bikes, wheel size, service log | both | append-only log |
| `maps/<region>.map` + `maps/<region>.json` | Mapsforge file (v5) + manifest: region id, bbox, data date, size, sha256, licence/attribution, tag-set version | pipeline -> Desktop -> device | [reported] reader supports v3-v5 |
| `styles/<name>.json` | rendering rules: tag -> colour/width/priority/zoom | Desktop -> device | replaces hard-coded table of upstream |
| `routes/<name>.gpx` + `<name>.ovroute` | track plus precomputed sidecar: decimated polyline, cumulative distance, smoothed elevation, climbs, turn list with text, source hash, generator version | Desktop -> device | device can compute a degraded version from raw GPX |
| `rides/*.fit` + `*.ovmeta.json` | activity + metadata (bike, profile, notes) | device -> Desktop | FIT is the standard, never replaced |
| `catalog.json` (+ signature) | list of packages and versions | catalogue -> Desktop | ed25519-signed [open: scheme] |
| `firmware package` | image + manifest: version, board, minimum/maximum vendor version, min nRF version, sha256, signature | CI -> installer | |
| `backup bundle` | manifest + artefacts, one entry per memory holder | installer -> user | see recovery doc inventory |
| routing graph tiles (future) | per-region cycling graph | pipeline -> Desktop -> device | [open], gated by the feasibility spike |

DEM data is **not** a device format in the first design: elevation enters through `.ovroute` (computed on the PC). That avoids shipping hundreds of MB to the device. Size reference: Italy is about 301,000 km^2; at 30 m a 16-bit grid is about 670 MB raw, at 10 m about 6 GB, at about 90 m about 75 MB. The eMMC is about 3.6 GB shared with vendor data [reported].

## 6. Firmware <-> Desktop communication

| Channel | Use | Notes |
|---|---|---|
| **USB mass storage** (eMMC as a removable disk) | all file exchange in the first versions | Exclusive access: while the host has the volume, the device must not write. Upstream solves it with a USB-storage mode that unmounts and reboots afterwards [reported]. Simple, robust, works without Desktop. |
| **USB serial (ROM loader)** | install, backup, restore | esptool-compatible; works over the same USB-C port when the PHY is routed to USB-Serial-JTAG [reported]. |
| **Link protocol over USB serial** ("OVLink", later) | device identity, caps, live edit, screenshots, time/RTC set, file transfer without mode switch | Transport-agnostic request/response, versioned, CBOR or JSON [open]. The firmware already has a developer console of this kind upstream. |
| Wi-Fi (later) | wireless sync, time/ephemeris assistance, weather | adds TLS memory cost; same OVLink over a socket. [open] |
| BLE | sensors; not a Desktop transport | |

The Desktop-side device detection uses USB IDs and, when available, OVLink identity; it never relies on a vendor-specific protocol.

## 7. OpenVelo Desktop

Modules: **Device manager** (detect, identity, compatibility), **Installer** (backup, verify, install, restore; shared with the web Flasher), **Map manager** (catalogue, download, verify, install, update per region), **Route manager** (GPX import, DEM processing, climb detection, turn generation, routing engine), **Layout editor** (screens/widgets/profiles with live preview), **Activity manager** (FIT, stats, GPX/FIT export), **Bike manager**, **Update manager**.

Technology **[open, decided by an ADR after a spike]**: recommendation is a Rust + web-UI desktop shell (Tauri) because it gives Windows/macOS/Linux, a small footprint, a Rust ecosystem for serial/flash (`serialport`, `espflash`), and lets the web Flasher and Desktop share one installer implementation (esptool-js / WebSerial on the web side). WebSerial works in Chromium-based browsers only; this must be stated in the install guide.

**Pixel-accurate preview [assumption]:** compile `ui_engine` and LVGL to WebAssembly and render the same layout in Desktop that the device renders. The host simulator already renders deterministic frames (golden CRCs) **[verified]**; the WASM build is untested.

**Routing engine on the PC [open]:** candidates BRouter, Valhalla, GraphHopper; their licences, offline operation and regional data needs to be evaluated before choosing. Round trips and alternatives are produced here first.

## 8. Maps and data pipeline

CI builds regional Mapsforge maps from OSM extracts (clip per region, writer tag configuration that **keeps** the cycling-relevant tags: highway classes, cycleway, surface, tracktype, mtb:scale, bicycle access, contours if included). Each package has a manifest with the data date, ODbL attribution and sha256. Updates replace one region file; nothing else changes. Hosting, bandwidth and rebuild cadence are a real cost (C9). Contours and hill-shading are optional, costed per region.

## 9. Navigation and climbs

1. **Follow a route** (always available, no graph needed): projection on the polyline, distance left, off-route alert, rejoin guidance, return along the ridden track.
2. **Turn cues**: from the `.ovroute` list (Desktop computed from geometry and, where available, from router instructions); fallback computed on the device.
3. **ClimbPro-like**: climbs precomputed in `.ovroute`; live gradient from barometer/GNSS; ahead-of-time climb list only with a route. In free riding only the climb in progress is known.
4. **Autonomous routing** (destination, reroute, loops, alternatives): see section 10.

## 10. Autonomous routing on the device: feasibility plan

Not a promise; a gated investigation.

**Hypothesis [assumption]:** a per-region cycling graph, pre-processed on the PC (junction nodes, edges with cost for each profile, geometry reference, names, turn angles), stored as tiles on the eMMC and searched with a windowed A* (or ALT) in PSRAM may be possible within a few MB of RAM.

**Spike (host first, before any device work):**
1. Build the graph for one real region (suggested: a mid-sized Italian region) and measure size on disk and per-tile size.
2. Run reference queries (5, 20, 50 km; reroute after a missed turn) on the host with a memory model and counted node expansions, and scale cost to ESP32-S3 using a benchmark of the same algorithm on an equivalent core model [assumption, then confirmed at gate H4].
3. Measure the RAM working set and the eMMC reads per query.

**Go/no-go criteria (proposed):** reroute of 20 km in <= 10 s on the target; UI frame rate unaffected (routing in its own task, time-sliced); working set <= 2 MB PSRAM and <= 64 KB internal RAM; eMMC footprint for the regions a user installs fits next to the maps. If not met: keep "route follows + PC routing", plus reroute-by-rejoining; revisit with a reduced graph (major cycling network only).

## 11. Security and integrity
- Firmware packages and catalogue are signed (ed25519 or minisign **[open]**); installer verifies against a pinned public key. The device cannot verify the very first install; later OTA-from-file is verified on the device.
- Backups contain user data, possibly Wi-Fi credentials from the vendor `WIFI` folder; the Desktop must warn and offer encryption.
- The installer never redistributes vendor firmware; restore uses the user's own backup (see C7).
- The firmware never formats the volume and writes only under `openvelo/`.

## 12. Dependencies
| Dependency | Where | Licence status |
|---|---|---|
| c606-oss hardware layer | firmware | GPL-3.0-or-later **[verified]** |
| ESP-IDF 5.4 | firmware | Apache-2.0 **[verified]** |
| LVGL 9.2 | firmware, simulator, WASM preview | MIT **[verified]** |
| Montserrat (+ Font Awesome symbols) | UI | OFL / CC BY 4.0 **[verified]**, see AUDIT |
| OSM data, Mapsforge writer | data pipeline | ODbL; writer licence [open] |
| DEM sources | Desktop | per source [open] |
| Routing engine | Desktop | [open] |
| Tauri, espflash/esptool-js | Desktop, Flasher | [open] |

## 13. Critical issues and what they ask of us

Severity: **H** blocks a goal, **M** needs a decision or measurement, **L** manage as we go.

| # | Issue | Sev | Why it matters | Proposed handling |
|---|---|---|---|---|
| C1 | **Boot and recovery facts are unknown** (otadata behaviour, `ota_1` use, rollback, crash-loop recovery, nRF firmware changes with vendor updates) | H | The whole install design depends on them; one unit only | Gate H1 read-only study first; installer refuses unknown versions; census tool for future testers |
| C2 | **USB mode and recoverability.** Mass storage/serial needs the OTG PHY; upstream notes the routing register survives a software reset and can leave esptool unreachable until power-on reset [reported] | H | A crash in USB mode could make recovery harder | Restore PHY routing first thing at boot and in the panic/shutdown path; boot-loop safe mode; test on a spare board before the unit |
| C3 | **Memory budget.** 512 KB internal SRAM shared by LVGL, DMA, FATFS, stacks, Wi-Fi/BLE/TLS | H | Wireless plus a rich UI may not fit; discovered late | Written budget per component in Phase 1; measure at H2; keep wireless features optional/modal |
| C4 | **Simulation cannot prove performance.** Rendering time, map redraw, eMMC speed, battery drain are hardware properties | H | "Fluid" is a claim until measured; map redraw reported at about 190-240 ms for a city view on a C606 [reported] | Performance budgets as tests, evaluated at H2/H4; never claim fluency before |
| C5 | **Declarative UI cost.** Building many LVGL objects from JSON at screen switch costs time and heap fragmentation | M | Slow or unstable screens | Object budgets in `caps.json`; screen caching; measure at H2 |
| C6 | **Fonts.** Bitmap fonts only; arbitrary user fonts and multilingual text are expensive | M | Customisation promise vs resources | Desktop packs pre-rendered fonts; fixed shipped set first |
| C7 | **Legal and distribution.** GPL derivation, ODbL share-alike on map files, DEM terms, trademarks, a no-licence reference project, and vendor firmware cannot be redistributed | H | A public project can be taken down or unusable for users without a backup | Licence audit before every release; trademark-safe naming; restore only from the user's own backup, documented fallback via vendor update path |
| C8 | **One unit, many revisions.** Vendor firmware, nRF firmware and board revisions vary (V1.710 to V1.906 seen in public repos) | H | "Works for everyone" is unproven | Compatibility matrix; refuse unknown; opt-in, anonymised read-only census; beta testers before any public release |
| C9 | **Project scale and hosting.** Firmware, Desktop, web flasher, data pipeline, catalogue, docs. Regional maps are large (20 regions) | M | Risk of spreading thin; bandwidth and rebuild costs | Strict phase gating; start with 2-3 regions; static catalogue and mirrors [open] |
| C10 | **Cartography fidelity.** An OpenCycleMap look is not available (proprietary style), contours inflate files, labels cost CPU | M | Expectation gap | Own cycling style; measure size and render time per feature before promising |
| C11 | **Navigation safety.** GPX usually has no instructions; geometric turn guessing can be wrong | M | Users rely on it on roads | Always show the route line; show confidence; test with real tracks |
| C12 | **Desktop/Firmware version skew** as schemas evolve | M | Broken configs after updates | Versioned schemas, `caps.json`, migration tests, desktop warns on mismatch |
| C13 | **RTC wrong (79 min on one unit) and GNSS time dependence** [reported] | L | Wrong activity timestamps | GNSS time correction, recorded flag when time unknown |
| C14 | **Battery and autonomy.** No known fuel gauge, only voltage [reported] | L | "Estimated range" feature quality | Treat as voltage-based estimate; measure at H4 |

## 14. What this means for Phase 1 (proposal, not started)

Phase 1 should be **specification and decision-making**, with minimal code:
1. Schemas: settings, profile, screen, theme, bike, manifests, `caps.json`, `datasources.json` generation.
2. `.ovroute` format spec with a reference generator and reader (host) and tests on real GPX files.
3. Memory and performance budget document (C3, C4, C5).
4. Map pipeline spike for one region: size, tags kept, writer licence check (C9, C10).
5. Routing feasibility spike on the host (section 10), reported with numbers.
6. OVLink and USB mode specification; PHY safety design (C2).
7. Desktop technology spike (Tauri + espflash/WebSerial + WASM preview) producing an ADR.
8. Licence work: routing engines, DEM sources, writer.

No device operation is required by any of these.

## 15. Decisions needed from the project lead
1. Confirm the principle that the eMMC file tree is the integration surface and USB mass storage is the first Desktop transport (OVLink later).
2. Confirm that DEM stays on the PC in the first design (route sidecar), not on the device.
3. Confirm the extensibility tiers (no scripting on the device for now).
4. Approve the proposed Phase 1 scope in section 14, or reorder it.
