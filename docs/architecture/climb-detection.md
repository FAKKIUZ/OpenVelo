# Climb detection on a route (T1.7)

Status: implemented on the PC (`tools/ovroute.py`, generator 1.2.0), **approved and completed** (2026-12-07). Parameter values are **provisional**: tried on synthetic profiles and on a small set of public activities. C port with the default parameters: `firmware/components/nav/src/ovclimb.c` (2026-12-08, same results as the Python on synthetic profiles, `test/nav/test_climb_c.py`), used by `app/` for the loaded GPX; never run on a device. This document authorises no device operation. The `.ovroute` format is unchanged ([ovroute-format.md](ovroute-format.md), section 4.4). Live detection without a route is T1.8.

## 1. Input and climb profile
Per track segment, the points **before simplification** (input and inserted, with their cumulative distance), elevation with missing values interpolated (format section 7.4, step 1). Each stretch of known elevation is searched on its own **climb profile**; a climb never crosses a segment break or unknown elevation. Where several points share one distance, the first counts. Integer arithmetic only.

- **Positions:** the input points, with every longer piece cut at most 10 m apart.
- **Value:** the exact mean, **weighted by distance**, of the polyline through the input points over `smoothing_window_m` centred on the position; one rounding. At the ends of the stretch the window shortens symmetrically, so a straight ramp keeps its values. A window of 0 leaves the interpolated elevation.

This smoothing is used **for climbs only**. The route smoothing (mean of the points in the window, format section 7.4), the stored elevations and the ascent totals of T1.6 are unchanged. The earlier point-average smoothing depended on point spacing: on unevenly spaced tracks it raised maximum gradients and moved climb ends.

## 2. Parameters
Optional object `climbs` of `openvelo.profile`; a missing field takes the default. `ovroute.py build ... --profile FILE` applies it. Values are SI, a gradient is a ratio.

| Field | Default (provisional) | Range |
|---|---|---|
| `min_length_m` | 500 | 100..100000 |
| `min_average_gradient` | 0.03 | 0.01..0.3 |
| `merge_gap_min_m` | 200 | 0..5000 |
| `merge_gap_max_m` | 500 | 0..5000, not below the minimum |
| `merge_gap_ratio` | 0.5 | 0..1 |
| `merge_max_drop_m` | 10 | 0..200 |
| `gradient_window_m` | 100 | 20..1000 |
| `smoothing_window_m` | 50 | 0..1000 |
| `main_min_ascent_m` | 35 | 0..1000 |
| `main_min_average_gradient` | 0.06 | 0..0.3 |
| `category_scores` | 8000, 16000, 32000, 64000, 80000 | five increasing integers |

`merge_max_gap_m` of the earlier draft is removed (incompatible change, allowed before the first release).

## 3. Algorithm
1. **Uphill windows.** Take every window of `gradient_window_m` that starts at a position, ends at a position, or touches an end of the stretch. A window is uphill if its gradient is at least `min_average_gradient`.
2. **Candidates.** Widen each uphill window to the surrounding positions; overlapping or touching ranges become one.
3. **Trim.** The end is the first highest point of the range; the start is the last lowest point before it.
4. **Merge** neighbours. A pair can be merged only if **all** hold:
   - distance from the first top to the second start <= `merge_gap_ratio` x length of the **shorter** of the two, but not less than `merge_gap_min_m` nor more than `merge_gap_max_m`;
   - drop from the first top to the lowest point between them <= `merge_max_drop_m`;
   - the second top is higher than the first;
   - the average gradient of the merged climb is still >= `min_average_gradient`.

   The pair with the **shortest gap** is merged first (of equal gaps, the first along the route), then the pairs are examined again. Merging from the left could join a climb to the first part of the next one and lose the rest.
5. **Filter.** Keep climbs of length >= `min_length_m` and average gradient >= `min_average_gradient`. Merging comes first, so short pieces can form one climb.

### 3.1 Effect of smoothing on start, end and gap
Start, end, gap and drop are measured on the **climb profile**, not on the raw track. Smoothing rounds each corner, so a top or a foot can move by up to about half the window (25 m with the default): next to a flat stretch the measured gap is **shorter** than in the input, next to a steep descent **longer**.

Measured on the PC: two 800 m climbs at 6 % (gap limit about 400 m), points about every 10 m, gap tried in steps of 10 m, `merge_max_drop_m` raised to 50 so that only the gap decides.

| Slope in the gap | Largest merged input gap |
|---|---|
| 0 % | 460 m |
| -9 % | 380 m |

## 4. Record values
| Field | Definition |
|---|---|
| `ascent_cm` | **net** gain on the climb profile, top minus foot. Dips inside a merged climb are not added |
| `average_gradient` | net gain / length, 0.01 % |
| `maximum_gradient` | highest window gradient entirely inside the climb; the average if the climb is shorter than the window |
| `score` | length in metres x average gradient in percent. This is the net gain in centimetres, so `score` = `ascent_cm` |
| `name_ref` | none |

The score therefore depends on the net gain only: 8000 is 80 m of gain, 80000 is 800 m, whatever the length.

| `category` code | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|---|
| Meaning | none | 4 | 3 | 2 | 1 | HC |
| Lowest score (default) | | 8000 | 16000 | 32000 | 64000 | 80000 |

### 4.1 Main and secondary climbs
A climb is **main** if it has a category, or if `ascent_cm` >= `main_min_ascent_m` **and** `average_gradient` >= `main_min_average_gradient`; otherwise **secondary**. It is derived from the record (`is_main_climb`), **not stored**, and no climb is removed. What an interface does with the distinction is a later task.

## 5. In the file
- A climb end between two input points is **added** as a point, position and elevation interpolated by distance, after route smoothing and totals. It is always kept and counts towards the point limits.
- Climb ends are kept by simplification, so the set of other kept points can differ from that of a file built without climbs. Stored elevations at the positions both keep, and the route totals, are the same.
- The elevations of the two end points use the route smoothing: their difference can differ slightly from `ascent_cm`.
- `CLIMBS` is present (possibly with count 0) when the route has any elevation; absent ("not computed") when it has none.
- More than 512 climbs: the generator fails; none is dropped.
- The header does **not** record the climb parameters. A file built with other parameters cannot be told apart by its header.

## 6. Tests and tolerances
Synthetic GPX in `test/fixtures/route/climb_*.gpx`, a point about every 10 m.

| Profile | Expected |
|---|---|
| flat, 3 km | no climb |
| ramp: 2 km at 5 % | one climb, 1000..3000 m, +100 m, category 4 |
| double: 1 km at 6 %, 800 m at -4 %, 1.5 km at 7 % | two climbs: +60 m (none) and +105 m (category 4) |
| noisy: 2 km at 5 % between flats, uniform noise +/-1.5 m (fixed seed) | one climb, +100 m, category 4 |

| Tolerance | Clean | Noisy |
|---|---|---|
| start and end distance | 60 m | 150 m |
| net gain | 3 m | 5 m |
| average gradient (percentage points) | 0.3 | 0.5 |
| maximum gradient (percentage points) | 0.5 | 2.0 |

The clean tolerance of the average was raised from 0.2 to 0.3 (project lead's decision, clean synthetic profiles only): the rounded foot of a climb can be found 25 m early, on the flat, which gives 5.77 % on the first climb of "double" instead of 6 %.

Also tested: the gap limit to the centimetre (half of the shorter climb, floor, ceiling); the merge order; the table of section 3.1; equal climbs from sparse and dense sampling of one road; main and secondary; route elevations and totals unchanged by climbs; drop limit, short and gentle slopes, category limits, unknown elevation, ends kept under coarse simplification, C reader equal to Python, profile parameters and their rejection.

## 7. Public activities
Source: GoldenCheetah OpenData (<https://osf.io/6hfpz/>, CC0 1.0). Seven outdoor rides of three athletes. The published data has distance and altitude but **no GPS**: GPX files with artificial coordinates were built from them, used only to test climbs, never navigation. Distance within 1 cm was **verified on rides 1 to 4 only**. Exact altitude is **not guaranteed**: samples at an unchanged distance are merged and the first one is kept, with elevation changes of up to 1.4 m lost in the four rides measured. The GPX files are not in the repository. The origin of the altitude (barometer or other) is unknown.

| Ride | Chosen as | Climbs before -> after | Main / secondary | Climbs after (net gain m, category) |
|---|---|---|---|---|
| 1 | regular climb | 2 -> 2 | 2 / 0 | 371 (2), 661 (1) |
| 2 | long climb | 2 -> 1 | 1 / 0 | 1078 (HC) |
| 3 | close climbs | 6 -> 4 | 3 / 1 | 309 (3), 200 (3), 182 (3), 33 |
| 4 | irregular profile | 13 -> 12 | 7 / 5 | 49, 139 (4), 26, 129 (4), 75, 26, 129 (4), 18, 39, 19, 52, 110 (4) |
| 5 | control | 4 -> 4 | 2 / 2 | 48, 133 (4), 25, 96 (4) |
| 6 | control | 4 -> 2 | 2 / 0 | 1057 (HC), 837 (HC) |
| 7 | control | 5 -> 5 | 0 / 5 | 24, 37, 18, 26, 52 |

"Before" is the first version of T1.7 (point-average smoothing, fixed gap of 200 m). There is no ground truth: whether two neighbouring pieces are one climb was **decided by the project lead** from the profiles, and the rules were chosen on these same data (rides 5 to 7 were drawn afterwards, with a fixed seed). The control is **weak**: rides 5 and 6 seem to repeat roads of rides 4 and 2; only ride 7 comes from an athlete not used before.

## 8. Known weaknesses
The effects of resampling described below for the pairs of rides 3 and 4 (P2 and P4 in the review) were **measured on the prototype** and **not repeated on the final code**.

- **A pair of ride 4 stays two climbs by 2 cm** (drop 10.02 m against 10 m). Resampling the track makes it one; so could any change of rounding.
- **A merged climb of ride 3 becomes two when the track is resampled**: a stretch lies on the 3 % limit and one piece ends about 500 m earlier or later. Distance-weighted smoothing does not cure this.
- Rides 2 and 6 seem to contain the same climb (correlation of the gradient every 100 m: 0.96), judged **one** climb in both. Identity **could not be verified**, there being no GPS.
- Gentle final stretches below 3 % are not part of a climb.
- Real GPS and DEM noise, tunnels and bridges are not covered. Run time on very large tracks is not measured.

## 9. Runs (PC, 2026-12-07)
| Run | Result |
|---|---|
| `make check` | pass: C tests, 38 route tests, 126 policy tests, 97/97 schema examples, simulator golden |
| `make san` | pass, including `tsan` |

Golden files were rewritten for generator 1.2.0.
