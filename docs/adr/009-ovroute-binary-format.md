# ADR 009: `.ovroute` is a binary format

Status: **accepted** (T1.6, approved by the project lead). Specification: [ovroute-format.md](../architecture/ovroute-format.md). Implemented on the PC ([test results](../architecture/ovroute-test-results.md)), not integrated in the firmware. Authorises no device operation.

## Context
The route sidecar holds up to hundreds of thousands of points. The device must navigate on it with little memory, without loading it whole, and must treat it as untrusted. [ADR 007](007-schema-framework.md) covers the declarative JSON formats; the architecture document already states that binary formats have a written spec and a reference reader.

## Decision
1. `.ovroute` v1 is a **little-endian binary** file: fixed header, section table, fixed-size records.
2. **Exception limited to this format.** JSON Schema and ADR 007 stay in force for all the other formats. `.ovroute` is governed by its specification, a reference writer and reader, and a test corpus.
3. Identity and versions: magic, `major`, `minor`; additive minors through new optional sections and reserved fields.
4. **Windowed access:** points in blocks of 256 (4096 bytes), each with bounding box and CRC32.
5. **Hostile input:** fixed limits on file, sections, counts, strings and indices; overflow-safe bounds checks; semantic validation independent of CRC.
6. Initial limits of an **`.ovroute` file**: **200000 points**, 4 MiB, plus a limit for each section; all sections fit at their maximum together (specification 3.3). The generator **refuses explicitly** a route that needs more than 200000 points in the file. The GPX fallback has its own, distinct limit (item 11). Raising a limit needs a new review, and a major version if older readers would refuse the files.
7. **Determinism:** the generator uses integer arithmetic only; same input, parameters and version give identical bytes. Simplification and smoothing parameters are configurable and provisional.
8. **Turns:** records are specified and read now; generation from geometry is a separate later task. Absent section ("not computed") differs from empty section ("none"). No planned navigation function is dropped.
9. **GPX waypoints are part of v1**, in their own section, distinct from turns and climbs.
10. **No gap length is refused:** long gaps are subdivided and the distance function stays within 64 bits for any valid pair of points.
11. **No GPX cache on the eMMC.** The fallback indexes the GPX in PSRAM and re-reads it in windows. It writes no `.ovroute` file and its limit is **2000000 points in total**, including those inserted by subdivision. A cache needs a verified compatibility with the safety and recovery policy and a new decision.
12. CRC32 detects accidental damage only. **No signature:** these files are produced by the user's own PC.

## Alternatives
| Alternative | Why not |
|---|---|
| JSON with a JSON Schema | needs a streaming parser and text-to-number conversion on the device; no direct access by index; larger |
| CBOR or similar | still sequential and variable-length; adds a parser or a dependency |
| FlatBuffers, Protocol Buffers | new dependency and code generator; verification and windowed reads less direct |
| SQLite | large for the firmware; writes journals; hard to bound on hostile files |
| GPX only, all computed on the device | no DEM, smoothing and climbs on the device; contradicts the approved direction |

## Consequences
- A C reader and a Python writer must be kept in step by shared vectors and golden files.
- The file is not readable or editable by hand; the GPX stays the source and the sidecar can always be rebuilt.
- Point data cannot gain fields within major 1; extra data goes in a new section.
- Sparse GPX routes gain inserted points. They count towards the limit in force: 200000 in an `.ovroute` file, 2000000 in the GPX fallback.
- The firmware needs a defensive GPX parser besides the `.ovroute` reader.
- The fallback re-parses the GPX at every load and during the ride; its time is not measured.

## Follow-up task in the Phase 1 plan
T1.15 is entered in the Phase 1 plan, before Review R2, depending on T1.6. Its text:

> **T1.15 Turn generation from geometry** (M). Depends on: T1.6. Generate the `TURNS` records of `.ovroute` from the route geometry on the PC, with source and confidence; read GPX route instructions where present; specify the on-device fallback cues. Accepted when: expected turns are found on synthetic routes with stated tolerances and results on approved public tracks are shown for review.
