# `.ovroute` v1: precomputed route file

Status: **approved** ([ADR 009](../adr/009-ovroute-binary-format.md), accepted). T1.6 approved and completed: PC generator, C reader and GPX fallback, tested on the PC only ([results](ovroute-test-results.md)); **not integrated in the firmware**. This document authorises no device operation.

## 1. Purpose and scope
`routes/<name>.ovroute` is the sidecar of `routes/<name>.gpx`. The PC computes it; the device reads it **in windows**, never as a whole in RAM.

| Navigation function | What the file provides |
|---|---|
| Follow the route, distance left | simplified polyline with cumulative distance |
| Off-route alert, rejoin guidance | block index with bounding boxes (section 6.2) |
| Elevation profile, ascent left | smoothed elevation per point, totals |
| Turn cues | turn list with type, street, text, source and confidence |
| Climb panel | climb list; the profile of a climb comes from its points |
| Waypoints | their own list: position, elevation, name, description, type, symbol |
| Stale sidecar detection | SHA-256 of the source GPX, generator version |

"Return along the ridden track" uses the recorded ride, not this file.

| Item | In T1.6 |
|---|---|
| Container, points, block index, breaks, strings, waypoints | specified, generated, read |
| Turn records | specified and read; **geometric turn generation is a later, dedicated task** (section 10) |
| Climb records | specified and read; detection added by T1.7 ([climb-detection.md](climb-detection.md)) |

## 2. Conventions
- All integers **little-endian**; `iN` is two's complement. No floating point in the file.
- Fields are decoded byte by byte. A reader never casts the buffer to a C struct.
- Latitude and longitude: WGS 84, `i32` in units of 1e-7 degree. Valid: latitude -900000000..900000000, longitude -1800000000..1800000000.
- Distance: `u32` centimetres along the route from its first point.
- Elevation: `i32` centimetres, -50000..900000, or `0x80000000` for unknown.
- CRC32: IEEE 802.3, reflected polynomial `0xEDB88320`, initial value and final XOR `0xFFFFFFFF` (same result as zlib `crc32`). It detects **accidental** damage only; it is not authentication.
- Reserved fields and padding: written as zero. Readers **ignore** reserved fields.

## 3. File layout
```
header (128 bytes)
section table (section_count x 32 bytes)
sections, in ascending offset order, no overlap
```
The `POINTS` offset is a multiple of 4096; every other section offset is a multiple of 4. Each section starts at the first suitably aligned offset after the previous one. The file ends where the last section ends.

### 3.1 Header
| Offset | Type | Field | Rule |
|---|---|---|---|
| 0 | u8[8] | magic | `4F 56 52 4F 55 54 45 00` (`OVROUTE\0`) |
| 8 | u16 | major | 1 |
| 10 | u16 | minor | 0 |
| 12 | u16 | header_size | 128 |
| 14 | u16 | section_count | 3..16 |
| 16 | u32 | file_size | equals the real size, <= 4194304 |
| 20 | u32 | point_count | 2..200000 |
| 24 | u32 | total_distance_cm | equals the distance of the last point |
| 28 | i32 | min_lat | route bounding box (section 6.2) |
| 32 | i32 | min_lon | |
| 36 | i32 | max_lat | |
| 40 | i32 | max_lon | |
| 44 | u32 | flags | bit 0 `HAS_ELEVATION` (at least one known elevation); other bits reserved |
| 48 | u8[32] | source_sha256 | SHA-256 of the GPX file bytes |
| 80 | u16 | generator_major | |
| 82 | u16 | generator_minor | |
| 84 | u16 | generator_patch | |
| 86 | u16 | reserved | |
| 88 | u32 | total_ascent_cm | 0 if no elevation |
| 92 | u32 | total_descent_cm | 0 if no elevation |
| 96 | u32 | simplify_h_cm | generator parameter |
| 100 | u32 | simplify_v_cm | generator parameter |
| 104 | u32 | smooth_window_cm | generator parameter |
| 108 | u32 | ascent_hysteresis_cm | generator parameter |
| 112 | u32 | name_ref | route name, string reference |
| 116 | u8[8] | reserved | |
| 124 | u32 | header_crc | CRC32 of header bytes 0..123 followed by the whole section table |

### 3.2 Section table entry
| Offset | Type | Field |
|---|---|---|
| 0 | u32 | type |
| 4 | u32 | flags: bit 0 `REQUIRED` |
| 8 | u32 | offset from the start of the file |
| 12 | u32 | length in bytes |
| 16 | u32 | count of records |
| 20 | u16 | record_size |
| 22 | u16 | reserved |
| 24 | u32 | crc32 of the section bytes |
| 28 | u32 | reserved |

| Type | Name | Presence | record_size | Maximum count | Maximum length |
|---|---|---|---|---|---|
| 1 | `POINTS` | mandatory | 16 | 200000 | 3200000 |
| 2 | `BLOCKS` | mandatory | 24 | 782 | 18768 |
| 3 | `TURNS` | optional | 24 | 8192 | 196608 |
| 4 | `CLIMBS` | optional | 40 | 512 | 20480 |
| 5 | `STRINGS` | optional | 1 | 524288 | 524288 |
| 6 | `BREAKS` | optional | 4 | 4096 | 16384 |
| 7 | `WAYPOINTS` | mandatory | 32 | 4096 | 131072 |

For `TURNS` and `CLIMBS`, **absent** means "not computed" and **present with count 0** means "computed, none found". The device must keep the two cases apart. `WAYPOINTS` is always present: count 0 means the GPX has no waypoint.

### 3.3 Size budget
Overall limits: file <= 4194304 bytes, `section_count` <= 16. The per-section limits are those of the table above. **All known sections fit at their maximum at the same time:**

| Part | Offset | Length | End |
|---|---|---|---|
| Header and table (up to 640), padding | 0 | 4096 | 4096 |
| `POINTS` | 4096 | 3200000 | 3204096 |
| `BLOCKS` | 3204096 | 18768 | 3222864 |
| `TURNS` | 3222864 | 196608 | 3419472 |
| `CLIMBS` | 3419472 | 20480 | 3439952 |
| `STRINGS` | 3439952 | 524288 | 3964240 |
| `BREAKS` | 3964240 | 16384 | 3980624 |
| `WAYPOINTS` | 3980624 | 131072 | 4111696 |

Margin: 4194304 - 4111696 = **82608 bytes**, the room guaranteed to sections added by a later minor when every v1 section is full. All lengths above are multiples of 4, so no further padding occurs; a shorter `STRINGS` adds at most 3 bytes of padding and stays below these ends.

## 4. Records

### 4.1 Point (16 bytes)
| Offset | Type | Field |
|---|---|---|
| 0 | i32 | lat |
| 4 | i32 | lon |
| 8 | u32 | distance_cm |
| 12 | i32 | elevation_cm |

The first point has distance 0. Distance never decreases. A segment joins points `i-1` and `i` unless `i` is a break; across a break the distance does not change.

### 4.2 Block (24 bytes)
Points are grouped in blocks of **256** (4096 bytes); the last block may be shorter. `count` equals `ceil(point_count / 256)`.

| Offset | Type | Field |
|---|---|---|
| 0 | i32 | min_lat |
| 4 | i32 | min_lon |
| 8 | i32 | max_lat |
| 12 | i32 | max_lon |
| 16 | u32 | start_distance_cm (distance of the first point of the block) |
| 20 | u32 | crc32 of the point bytes of this block |

The box covers the points of the block and, unless it is a break, the first point of the next block, so that every segment lies inside one box.

### 4.3 Turn (24 bytes)
| Offset | Type | Field |
|---|---|---|
| 0 | u32 | point_index |
| 4 | u32 | distance_cm (equals that point's distance) |
| 8 | u8 | type |
| 9 | u8 | roundabout_exit: 1..15, 0 unknown or not a roundabout |
| 10 | u8 | source: 0 geometry, 1 router, 2 GPX instruction |
| 11 | u8 | confidence: 0..100, 255 not stated |
| 12 | u32 | street_ref |
| 16 | u32 | text_ref |
| 20 | u32 | reserved |

`type`, in the order of the `nav.turn.type` data source: 0 straight, 1 slight_left, 2 left, 3 sharp_left, 4 slight_right, 5 right, 6 sharp_right, 7 u_turn, 8 roundabout, 9 arrive. Records are ordered by `point_index`, not decreasing.

New `type` and `source` values may appear in a later minor. A reader shows an unknown type as a generic cue with its text, **never** as a known manoeuvre, and treats an unknown source as not stated.

### 4.4 Climb (40 bytes)
| Offset | Type | Field |
|---|---|---|
| 0 | u32 | start_index |
| 4 | u32 | end_index (> start_index) |
| 8 | u32 | start_distance_cm |
| 12 | u32 | end_distance_cm |
| 16 | u32 | ascent_cm |
| 20 | u32 | score ([climb-detection.md](climb-detection.md)) |
| 24 | u32 | name_ref |
| 28 | i16 | average_gradient in 0.01 % |
| 30 | i16 | maximum_gradient in 0.01 % |
| 32 | u8 | category: 0 none, 1..5 = 4, 3, 2, 1, HC |
| 33 | u8[3] | reserved |
| 36 | u32 | reserved |

Records are ordered by `start_index` and do not overlap (`start_index` >= previous `end_index`). Distances equal those of the referenced points.

### 4.5 Strings
A string reference is a `u32` byte offset into `STRINGS`; `0xFFFFFFFF` means none. At that offset: `u16` length, then that many bytes of UTF-8 without terminator. Length 1..**128**, except a waypoint description: 1..**1024**. The limit belongs to the referring field. Not allowed: invalid UTF-8 (overlong forms and surrogates included), U+0000..U+001F, U+007F..U+009F; a waypoint description may contain U+000A. Records may share a string. Strings are text to display only: never a path, a command or a format string.

### 4.6 Breaks
`u32` point indices where a new track segment starts, strictly increasing, each in 1..`point_count`-1.

### 4.7 Waypoint (32 bytes)
| Offset | Type | Field |
|---|---|---|
| 0 | i32 | lat |
| 4 | i32 | lon |
| 8 | i32 | elevation_cm, or unknown |
| 12 | u32 | name_ref |
| 16 | u32 | description_ref |
| 20 | u32 | type_ref: free text of GPX `type` |
| 24 | u32 | symbol_ref: free text of GPX `sym` |
| 28 | u32 | reserved |

Waypoints are points of interest, **not** part of the track, turns or climbs. Order: GPX document order. They may lie anywhere, also far from the route and outside the header box. Their position along the route is not stored; a reader that needs it projects them with the block index.

## 5. Versioning
The rules of [schema-versioning.md](schema-versioning.md) apply in spirit; JSON Schema does not (ADR 009).
- A reader refuses an unknown `major`.
- A **minor** may add: new section types, new flag bits, use of reserved fields, new `type` and `source` values. Record sizes, limits already given and existing meanings do not change; new per-point data goes in a new section.
- An unknown section with `REQUIRED` set: refuse the file. Without it: skip it. In both cases its table entry must pass the bounds checks of section 6.1.
- As for JSON formats, incompatible changes are allowed before the first release if reviewed and documented.
- `caps.json` will list `openvelo.route` under `defined_majors` once approved, and under `supported_majors` only when the firmware reads it.

## 6. Reader requirements

### 6.1 Validation
The file is **hostile input**. A valid CRC proves nothing about content. Every check below applies even when all CRCs match.

Arithmetic: bounds are tested as `offset <= size && length <= size - offset`, never as `offset + length <= size`. `count * record_size` is computed in 64 bits after `count` has passed its limit. No allocation size comes from the file without passing its limit first.

**At open** (any failure rejects the file):
1. Real size 128..4194304 bytes. Magic, major, header_size, section_count, file_size, point_count.
2. Table inside the file; header_crc.
3. Each entry: bounds, alignment, ascending order, no overlap with header, table or other sections. No section type twice.
4. Each known section: record_size, count within its maximum, `length == count * record_size`. `POINTS.count == point_count`. `POINTS`, `BLOCKS` and `WAYPOINTS` present with `REQUIRED`.
5. CRC of every known section except `POINTS`, read through a small fixed buffer.
6. `BLOCKS`: count; each box ordered and inside the coordinate ranges and inside the header box; start distances not decreasing, first 0, last <= total.
7. `BREAKS`: order and range.
8. `TURNS`, `CLIMBS`: indices < point_count, ordering, `distance <= total_distance_cm`, string references.
9. `WAYPOINTS`: coordinate and elevation ranges, string references.
10. Strings: `STRINGS` length >= 2 if any reference is used; every reference satisfies `ref <= length - 2`, `n <=` the field limit of section 4.5, `n <= length - ref - 2`, and the content rules.

**At each block load**, before any point of the block is used: block CRC; coordinate and elevation ranges; every point inside the block box; first distance equal to `start_distance_cm`; distances not decreasing (and unchanged at a break); last point distance <= total, equal to it in the last block. The next block's first point, needed for the joining segment, is checked the same way.

**At first use of a turn or climb:** its distance equals the referenced point's distance. A mismatch invalidates the file.

**Full verification** (PC tools, tests, and optionally the device while idle): all of the above on all blocks, plus the `POINTS` section CRC and that all unused padding is zero.

Not checked: that distances agree with the geometry, and that boxes are tight. A wrong value there gives wrong guidance, never an out-of-bounds access.

A failure **after** open (damaged block, read error) invalidates the whole route: the device says so, stops cues from it and may use the GPX fallback. Ride recording is never affected.

### 6.2 Windowed reading
The reader holds in memory only fixed-size buffers allocated at open:

| Content | Bytes |
|---|---|
| Header and table | 640 |
| Block index (may itself be paged) | <= 18768 |
| Point window, 4 blocks | 16384 |
| Turn, climb, break and waypoint windows; one string | a few KiB |

These are calculated sizes, not measurements; the T1.5 line "Loaded route" (524288 bytes, estimated) is an upper allowance, to be revised after implementation. Records are ordered by distance, so the next turn or climb is found by binary search with record reads.

Off-route and rejoin search visits blocks by increasing distance from the position to their box, and stops when no remaining box can beat the best segment found.

A box never wraps. If a block (or the route) crosses longitude 180, its box spans -1800000000..1800000000: correct, only less selective.

## 7. Reference generator
Input: one GPX file. Output: one `.ovroute`. PC, Python standard library.

### 7.1 Determinism
Same input bytes, same parameters and same generator version give **byte-identical** output on any supported platform.
- **No floating point** anywhere: not in parsing, geometry, simplification, smoothing or totals.
- No time, host name, user name, path, locale, environment or random value enters the output.
- All orders and ties are fixed by this document.
- Any change of output requires a new generator version and reviewed golden files.

"Divide and round" below means round half away from zero.

### 7.2 Input limits and parsing
| Limit | Value |
|---|---|
| GPX size | 64 MiB |
| Input track points | 2000000 |
| Track points including inserted ones (all segments together) | 2000000 |
| Attributes of one XML element (maximum, generator and fallback) | 64 |
| Input waypoints | 4096 |
| XML element depth | 32 |
| Text or attribute value | 65536 bytes |

- Reject `DOCTYPE` and any entity declaration; no external resource is ever loaded.
- The elements whose text is read (`ele` of a point or waypoint, `name` of a track, route or waypoint, `desc`, `cmt`, `type`, `sym` of a waypoint) hold text only: an element inside one rejects the input.
- Point limits count all segments together, and the input is refused as soon as one is exceeded. There are two different limits:
  - **2000000: points going in**, that is the input points plus those the generator inserts (7.3), before simplification;
  - **200000: points kept in the `.ovroute` file**, after simplification. It is not a limit on the input: a dense track that simplifies to 200000 points or fewer is accepted. Inserted points are always kept, so the generator stops as soon as inserted or kept points pass it.
- Coordinates and elevation are parsed from their decimal text `[+-]?digits[.digits]` (no exponent, NaN or infinity) and rounded to the file units. Out-of-range values reject the input.
- Points: every `trkpt` in document order; each `trkseg` is a segment. Without any `trkpt`, the `rtept` of each `rte`, one segment per route.
- Waypoints: every `wpt`, with `lat`, `lon`, `ele`, `name`, `desc` (else `cmt`), `type`, `sym` when present. None is merged or dropped.
- Consecutive identical coordinates in a segment: keep the first.
- Fewer than 2 points left: error.
- Name: first `trk/name` (else `rte/name`).
- All stored text: each control character becomes a space (a line feed is kept in waypoint descriptions); text longer than its field limit is cut at a character boundary and the generator **reports** it; empty text is stored as none.
- More waypoints, segments or string bytes than the format holds: explicit error, nothing is dropped.

### 7.3 Long gaps and distance
No distance between two consecutive points is refused: any pair of valid coordinates is accepted.

**Step 1, longitude difference** (signed 64 bit): `dlon = lon2 - lon1`; if `dlon > 1800000000` subtract 3600000000; if `dlon <= -1800000000` add 3600000000. The shorter way round is taken, across longitude 180 too.

**Step 2, subdivision.** With `n = ceil(max(|dlat|, |dlon|) / 1000000)` (0.1 degree), if `n > 1` insert points `i = 1..n-1`:
```
lat_i = lat1 + round_div(dlat * i, n)
lon_i = lon1 + round_div(dlon * i, n), brought back into -1800000000..1800000000 by +/- 3600000000
```
`n <= 1800` and `|dlat * i| < 2^42`. GPX does not define the path between two points: this takes it as linear in latitude and longitude. Inserted points are **always kept**, count towards the 200000 limit, and get their elevation by section 7.4. Without them, projection and the local plane would be poor on long chords.

**Step 3, distance** of each resulting piece:
```
c   = cos_q30(floor((lat1 + lat2) / 2))
dx  = (|dlon| * c) >> 30
s   = dx*dx + dlat*dlat
k   = largest of 16, 14, 12, ... 0 with s <= (2^64 - 1) >> k
f   = k / 2
len = isqrt(s << k)
v   = len + ((len * 480825035) >> 32)
cm  = (v + ((1 << f) >> 1)) >> f
```
`isqrt` is the exact integer floor square root. The last two lines multiply by 4775792331 / 2^32 centimetres per unit without leaving 64 bits.

Overflow bounds: after step 1, `|dlat|, |dlon| <= 1800000000`, so `s <= 6.48e18 < 2^64` even without subdivision; `len < 2^32`; `len * 480825035 < 2^61`; `cm <= 2830564629 < 2^32`. The function is therefore total over all valid coordinates. C code still asserts the shift condition and uses a checked addition for the running total (`u64`). A total above `0xFFFFFFFF` cm (about 42949 km) cannot be stored and is an explicit error.

`cos_q30(lat)`:
```
x  = (|lat| * 8048910509) >> 32          radians, Q30
x2 = (x * x) >> 30
t  = 2^30
for d in 240, 182, 132, 90, 56, 30, 12, 2:  t = 2^30 - ((x2 * t) >> 30) // d
return max(t, 0)
```
The constants correspond to a sphere of radius 6371008.8 m. All intermediates fit in unsigned 64 bits, so C and Python give the same result. Computed on the PC on samples: `cos_q30` differs from `cos` by about 2e-9 at most; the 64-bit length differs from the same formula in floating point by about 0.5 cm at most. The accuracy against the ellipsoid, near the poles and over long gaps is **not** measured.

Distances are computed on **all input and inserted points**; simplification does not shorten the route.

### 7.4 Elevation
1. Within a segment, a missing elevation between two known ones is interpolated linearly by distance (divide and round). Elsewhere it stays unknown.
2. Smoothing: each known value becomes the mean (divide and round) of the known unsmoothed values of the same segment within `smooth_window_cm / 2` of distance on each side.
3. Ascent and descent, on all smoothed points, per segment: keep a reference value, starting at the first known one; when a value differs from it by at least `ascent_hysteresis_cm`, add the difference to ascent or descent and move the reference to that value.

### 7.5 Simplification
Douglas-Peucker, iterative, on each segment cut into chunks of at most 10000 points (adjacent chunks share an end point, which is kept); the chunking bounds the worst-case run time. For an inner point between the kept ends `a` and `b`:
- horizontal error: distance to the segment `a`-`b` in a local plane (`x = dlon * cos_q30(lat_a)`, `y = dlat`);
- vertical error: difference between its smoothed elevation and the linear interpolation by distance between `a` and `b` (ignored if any is unknown).

Inserted points of section 7.3 are fixed ends, like segment ends.

The point's score is the larger of `horizontal / simplify_h_cm` and `vertical / simplify_v_cm`, compared exactly with integers. The highest score above 1 is kept and the range split; ties go to the lowest index. A point known/unknown elevation boundary is always kept.

If more than 200000 points remain, the generator **fails** and says so. It never raises a tolerance on its own.

All four parameters are **configurable** generator options, recorded in the header. The defaults are **provisional** and may change after tests on real tracks.

| Parameter | Default (provisional, not validated on tracks) | Range |
|---|---|---|
| `simplify_h_cm` | 300 | 1..10000 |
| `simplify_v_cm` | 200 | 1..10000 |
| `smooth_window_cm` | 5000 | 0..100000 |
| `ascent_hysteresis_cm` | 200 | 0..10000 |

### 7.6 Output order
Sections in type order 1..7. `POINTS`, `BLOCKS` and `WAYPOINTS` (count 0 if the GPX has none) always; `BREAKS` and `STRINGS` only if not empty; `TURNS` only when turns were supplied; `CLIMBS` only when climb detection ran. From generator 1.1.0 (T1.7) it runs on every GPX with elevation ([climb-detection.md](climb-detection.md)). From 1.2.0 a climb end between two input points is added as a point, after the smoothing and totals of 7.4, with position and elevation interpolated by distance; it is always kept. The generator writes no `TURNS` from a GPX; tests build them through an explicit input of the writer. Strings are stored once each, in order of first reference: route name, turns (street then text), climbs, waypoints (name, description, type, symbol).

The writer applies every limit of section 3 and runs the full verification on its own output.

## 8. Degraded fallback from raw GPX
Without a valid sidecar (missing, refused, or `source_sha256` different from the GPX), the device navigates on the GPX **without writing anything** to the eMMC. A GPX cache file is not part of v1: it may be reconsidered only after its compatibility with the safety and recovery policy has been verified and approved.

**In-memory index over the GPX** (not an `.ovroute` file):
1. One streaming pass applies the limits of section 7.2, with the differences listed below, and the subdivision and distance of section 7.3.
2. It keeps in PSRAM, per block of 256 points: GPX byte offset of the first point, sub-index inside a subdivided gap, bounding box, start distance and CRC32 of the GPX bytes of the block. It also keeps the segment breaks and, per waypoint, position and byte offset.
3. Navigation re-reads and re-parses only the blocks in its window. A block whose bytes no longer match its CRC invalidates the route.

Worst case, in PSRAM. **No figure is measured:** no code exists.

| Content | Bytes | Basis |
|---|---|---|
| Block index, 32 bytes x 7813 blocks (2000000 points) | 250016 | calculated |
| Breaks, 4 x 4096 | 16384 | calculated |
| Waypoint index, 16 x 4096 | 65536 | calculated |
| Point window, 4 blocks x 256 points x 16 | 16384 | calculated |
| Parser: file read buffer | 16384 | estimated |
| Parser: one text or attribute value at its limit | 65536 | estimated (size of the limit in 7.2) |
| Parser: element stack (depth 32) and state | 4096 | estimated |
| Text of the waypoint being shown (128 + 1024 + 128 + 128) | 1408 | calculated |
| **Total** | **435744** | calculated + estimated |

Against the [T1.5 budget](memory-performance-budget.md) line "Loaded route" (524288 bytes of PSRAM heap, itself **estimated**): 88544 bytes remain (about 17 %). The fallback replaces the `.ovroute` reader, so their buffers are not added. Not included: allocator overhead, task stack, and file system caches (a separate budget line). The parser figures assume our own parser with fixed buffers; another XML library would need a new estimate. Real heap use, fragmentation and PSRAM behaviour need the hardware (gate H2).

An `.ovroute` file holds at most **200000 points**. The GPX fallback accepts up to **2000000 points in total**, including those inserted by the subdivision of section 7.3. No point is removed, so the geometry is not simplified. Waypoints keep all their fields, read on demand. Elevation is used as it is, without smoothing; totals are a hysteresis sum. Turns and climbs are "not computed"; on-device turn cues remain a planned function (section 10).

**Elevation of inserted points.** A point inserted in a long gap (7.3) gets an elevation by linear interpolation by distance between the two ends of the gap, **only if both have one**; otherwise it is unknown. Missing input elevations stay unknown.

**Totals.** Ascent and descent use a **fixed hysteresis of 200 cm** (2 m), not configurable, on the input points of each segment. They are computed once, while indexing; reading blocks again does not change them. They can differ from the totals of an `.ovroute` file, which are computed on smoothed points.

**XML checks.** The fallback has its own small reader, not a complete XML parser. Besides the limits of 7.2 it refuses, as the generator does: duplicate attributes, `]]>` in character data, `--` inside a comment, an XML declaration that is not at the start, U+FFFE and U+FFFF, and invalid element or attribute names (XML 1.0, 5th edition). The fallback implements a **subset** of GPX and XML parsing and **does not guarantee that every ill-formed XML document is refused**.

**Known differences from the generator:**
| Case | Generator | Fallback |
|---|---|---|
| Repeated consecutive points | count towards the 2000000 input points | dropped and not counted: only the points it produces count |
| `rtept` read before the first `trkpt` | not used when a track exists; they count only as input points | indexed until the first `trkpt`, then discarded: a limit exceeded by them (points, segments, distance) already refuses the file |
| Non-ASCII element and attribute names | its XML parser applies older name rules and can refuse some of them | XML 1.0, 5th edition: can accept names the generator refuses |

The route logic reads points through one interface with two sources: `.ovroute` or indexed GPX. The input must be UTF-8. The cost is a full GPX pass at every route load and parsing during the ride: **not measured**. How the user is told that guidance is degraded is a UI task.

## 9. Tests required (T1.6, later steps)
- Generator to reader round trip, exact on the whole synthetic corpus; golden SHA-256 of every output; two runs byte-identical.
- Truncation at every length of small files; byte and field mutation, **with CRCs recomputed** as well as stale, under ASan/UBSan.
- Hand-built hostile files: each rule of section 6.1 violated alone; values at, below and above each limit; offsets and counts chosen to overflow 32 bits.
- Hostile GPX: DOCTYPE, entity expansion, deep nesting, huge values, bad numbers.
- Same `cos_q30` and distance results from C and Python on a vector set.
- Bounded memory of the reader on a 200000-point file.
- A file with every section at its maximum is accepted; one byte over any limit is refused.
- Distance and subdivision at the extremes (poles, longitude 180, antipodal pairs), identical in C and Python.
- Waypoint round trip with every field present, absent, cut and non-ASCII.
- The GPX fallback opens no file for writing.

## 10. Open points
- **Future task: automatic turn generation from geometry** (PC first, on-device fallback cues too). Approved as a dedicated later task; entered as **T1.15** in the Phase 1 plan, before Review R2, depending on T1.6.
- Climb parameters are not recorded in the header ([climb-detection.md](climb-detection.md), section 5).
- Route instructions carried by `rtept` are not read; they belong to the turn task.
- Default parameters of 7.5 need real tracks (sources to be approved).
- Memory use, read time, projection cost and fallback time on the ESP32-S3: **not verified on hardware**. The `nav/` sources have **never been compiled with the Xtensa toolchain**.
