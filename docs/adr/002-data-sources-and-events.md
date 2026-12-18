# ADR 002: Data-source registry and event bus

Status: accepted (Phase 0), details to be refined in Phase 2

## Context
Widgets must display any value in any arrangement chosen by the user, per profile.

## Decision
- `core` provides a registry of **data sources**: stable string id (for example `speed.current`), unit, decimals, value, validity and age.
- Producers (GNSS, sensors, nav, climb, session statistics) publish values. Consumers (widgets, FIT writer, alerts) read or subscribe.
- Discrete **events** (lap, pause, off-route, climb start) go through a small event bus with typed payloads.
- The registry is the contract between code and the JSON widget schema: a widget names a source id, never a C symbol.
- Source ids are versioned; removing or changing one is a breaking change of the configuration schema.

## Refinement (T1.3)
The registry is a fixed compile-time table with typed values, SI units and a monotonic age; `datasources.json` is generated from it. Subscription and the event bus are not implemented yet. Rules: [data-sources-and-caps.md](../architecture/data-sources-and-caps.md).

## Consequences
- The upstream `fields.c` catalogue is replaced, not extended.
- Config files remain valid across firmware updates while ids are stable.
