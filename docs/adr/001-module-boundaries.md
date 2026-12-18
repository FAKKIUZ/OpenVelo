# ADR 001: Module boundaries and the HAL rule

Status: accepted (Phase 0)

## Context
The upstream code base (c606-oss) works on real hardware but couples modules strongly: `main.c` includes almost every module, `config_get()` returns a global binary struct used at 129 call sites, and UI code is wired to fixed pages. That blocks a free widget system and host testing.

## Decision
- Components under `firmware/components/`, each with a public `include/` directory.
- Logic components (`core`, `activity`, `geo`, `config`, `nav`, `climb`, `ui_engine`) include **no ESP-IDF driver headers**. They may use `hal_api` and a thin platform compatibility set (`esp_err`, `esp_log`, `esp_timer`, `esp_heap_caps`, FreeRTOS critical sections) that the simulator also provides as shims in `sim/shim/`. The shim set is the allowed list: adding to it needs a reason in the commit message.
- `hal_esp32s3` is the only component that includes ESP-IDF drivers.
- Dependencies point downwards only (see overview).
- Components get their configuration injected; no global configuration singleton.

## Consequences
- Logic compiles and is tested on the host.
- Imported upstream modules must be decoupled before they can be used by logic components.
- Some upstream code is copied with modifications; provenance is tracked in UPSTREAM.md.
