# Configuration formats

Task T1.4, approved by the project lead. Versioning rules: [schema-versioning.md](schema-versioning.md). **Specification only: it authorises no device operation.** Nothing here has run on a device.

## 1. Implementation status
| Item | Status |
|---|---|
| Schemas, example corpora, sample tree (`samples/openvelo/`) | implemented, tested on the PC |
| Cross-file checks (`tools/ovconfig_check.py`) | implemented, PC only, read-only |
| Migration chain (`tools/ovmigrate.py`) | implemented, tested on a **synthetic** two-major format only; no product migration step exists |
| Firmware reading any of these files | **not implemented** (`firmware/components/config/` is empty) |
| Widgets, themes, icons, units conversion, alerts, auto-lap, sensor selection | **specified only**, nothing renders or acts on them |
| Writing files (Desktop or device), atomic replace, manifest update | **specified only** ([emmc-file-policy.md](emmc-file-policy.md)) |
| Checking that manifest entries match files on disk (size, SHA-256) | **not implemented** |

`generated/caps.json` states this per format: `defined_majors` is what `schemas/` specifies, `supported_majors` is what the firmware handles. Only `openvelo.datasources` is supported (the registry compiles it in). A writer targets only supported majors, so today none of the configuration formats.

## 2. Files
Paths are inside `openvelo/`. A file with an `id` is named `<id>.json`; files refer to each other by `id`, never by path. `id`: `[a-z0-9][a-z0-9_-]*`, at most 32 characters.

| Format | Path | Content |
|---|---|---|
| `openvelo.settings` | `config/settings.json` | active profile, units shown, language, time format, UTC offset (no daylight-saving rule) |
| `openvelo.profile` | `config/profiles/<id>.json` | ordered screens, theme, bike, sensor kinds, auto-lap distance, alerts, climb-detection and main/secondary parameters (optional, used on the PC only) |
| `openvelo.screen` | `config/screens/<id>.json` | grid and widgets |
| `openvelo.widget` | `config/widgets/<id>.json` | reusable composite widget: own grid and parts; no nesting, no parameters |
| `openvelo.theme` | `config/themes/<id>.json` | five colours, three font sizes from the fonts the simulator ships (Montserrat 14/20/28) |
| `openvelo.bike` | `bikes/<id>.json` | kind, wheel circumference, mass |
| `openvelo.manifest` | `manifest.json` | files managed by OpenVelo |

All values are in SI units (`min`, `max`, alert thresholds use the unit of the data source: for example heart rate in Hz, battery level 0 to 1). `settings.units` only selects how they are shown.

**Left out of v1 on purpose:** binding expressions (a widget binds one source id), Wi-Fi credentials, sensor pairing identifiers, maintenance log.

## 3. Widgets
| Type | Required | Optional | Source type |
|---|---|---|---|
| `number` | `source` | `label` | number |
| `text` | exactly one of `text`, `source` | `label` | text, enum, bool |
| `bar` | `source`, `min`, `max` | `label` | number |
| `graph` | `source` | `label`, `min`, `max`, `window_s` | number |
| `icon` | `icon` | | |
| `shape` | `shape` | | |
| `composite` (screens only) | `widget` | | |

`x`, `y`, `w`, `h` are whole grid cells. A composite widget scales its own grid into the cells it is given.

## 4. Rules beyond the schemas (`ovconfig_check.py`)
- `settings.json` exists; every referenced profile, screen, theme, bike and widget exists; file name equals `id`.
- Widgets: unique id, inside the grid, no overlap, type offered by `caps.json`, fields as in section 3, known source of an allowed type, `min < max`.
- A profile lists no screen twice; an alert names a number source and has `above` or `below`; climb category scores increase and the merge gap minimum does not exceed the maximum.
- Limits from `caps.json`: profiles, screens per profile, grid size, widgets per screen **after expanding composites**.

All limits are **provisional placeholders** (4x8 grid, 8 profiles, 8 screens, 12 widgets): not measured and not derived from a model. Reviewed in T1.5 and left unchanged: host and emulator figures are not enough to change them ([budget](memory-performance-budget.md), section 9). To be confirmed on hardware (gate H2). The larger ceilings inside the schemas only bound file size.

## 5. Manifest
It describes **only** files managed by OpenVelo. Paths are relative to `openvelo/`, so a foreign file cannot be named. The schema rejects absolute paths, `..`, backslashes and names starting with a dot (`.tmp/`, `.txn/`). The checker also requires a known top directory (`config`, `maps`, `routes`, `rides`, `bikes`, `styles`, `fonts`, `logs`) or `LAYOUT`, and rejects reserved names, `.old` leftovers and case-insensitive duplicates. The manifest does not list itself.

## 6. Migration
- A major change adds `<name>.v<M+1>.schema.json`, keeps the old one with its corpus, and adds one step `M -> M+1` in `ovmigrate.STEPS`.
- The input is validated at its own major, each step output at the next one; the input is never modified.
- Refused: unknown major, missing step, downgrade, invalid input. A file with a newer `minor` that carries unknown fields is invalid for the strict schema and therefore refused, so no field is dropped silently.
- A step must state in its documentation any information it cannot carry over.
