# Live climb detection without a route (T1.8a)

Status: **approved on 2026-12-07 as an experimental PC spike only**, **not** as an algorithm ready for the firmware. No C port and no firmware integration: integration is **suspended** until the original firmware and the hardware have been surveyed. Results and remaining limits: [climb-live-results.md](climb-live-results.md). Every value is **provisional**. This document authorises no device operation. The region catalogue `.ovclimbs` (T1.8b) is not covered.

It builds on [climb-detection.md](climb-detection.md) (T1.7), whose implementation is unchanged.

## 1. Scope
During a ride with no loaded route, report the climb **in progress**: distance and net gain so far, current, average and maximum gradient, VAM. The summit, the remaining distance and the remaining ascent are unknown, so `climb.distance_remaining` and `climb.ascent_remaining` stay invalid. There is no look-ahead.

## 2. Inputs
| Input | Source | Use | Rate (reported by c606-oss, unverified) |
|---|---|---|---|
| Pressure | barometer behind the nRF | altitude, primary | about 5 Hz |
| GNSS altitude, fix type | GNSS | altitude, degraded fallback | about 2 Hz |
| Ground speed, position | GNSS | distance, motion, jump check | about 2 Hz |
| Wheel speed | ANT+ sensor, if paired | distance and motion, preferred over GNSS | about 4 Hz |
| Monotonic time | `esp_timer` | ages, VAM, gaps | |
| Recording paused | recorder | pauses | |

- Units are SI: Pa, m, m/s, s; a gradient is a ratio.
- Barometric altitude: `h = 44330 * (1 - (p / 101325)^0.190263)`. Only **differences** are used, so no sea-level calibration is needed. Temperature is not used.
- Distance: integral of wheel speed if live, otherwise of GNSS speed with a 2D or 3D fix. Positions are not summed.
- **GNSS fallback:** 3D fix only, `smoothing_window_m` 200 (total) and `gradient_window_m` 200, output marked *degraded*, maximum gradient not updated.

### 2.1 Altitude references and changes of source
Positions below are ride distances, common to both sources.

**What is kept**
For each source `s` (barometer, GNSS), from the same nodes (time median, 10 m intervals, spike rejection, stop and step corrections of section 7):

| Series | Definition | Used for |
|---|---|---|
| `a_s(x)` | **smoothed** with the source's own window: barometer 50 m, GNSS 200 m (total) | detection, gain, gradient, VAM |
| `c_s(x)` | **smoothed with one common window for both sources**: 200 m total, using only the positions where **both** have a node | the offset between sources, nothing else |

Neither raw nor only time-filtered altitude is ever compared between sources. GNSS series are built all the time; barometric ones whenever the barometer delivers. For GNSS, `c` and `a` have the same width.

One **working altitude** `z = a_s + K_s` is kept, `s` being the source in use. `K` is 0 for the first source after the history is cleared. Foot, top, recent history, gain and drop are stored and compared in `z`.

**Change from source A to source B**
Two positions are involved:
- **calibration position `x_c`:** the latest position where `c_A` and `c_B` have a full common window;
- **handover position `x_h`:** the last position processed with A. Up to `x_h` values come from A, after it from B.

`K_B = K_A + c_A(x_c) - c_B(x_c)`

`K` is set once per change, not ramped and not updated afterwards; at the next change it is computed anew, not restored. After a change `z` can differ from the absolute altitude of the source in use; only its differences are used. Values of two sources are never averaged.

**Which positions each source processes**
`x_c` and `x_h` are **positions on the road**, not instants. Both are fixed at the same moment, the moment of the change, from data already collected. `x_c` is never ahead of `x_h`.

| Change | `x_c` | `x_h` | Processed by the new source at the change |
|---|---|---|---|
| barometer to GNSS (`L` = last barometric node) | about `L` - 100 m | about `L` - 25 m | every position after `x_h` up to 105..115 m behind the rider (about 125 m of road after a 200 m trigger; possibly none yet after a time trigger) |
| GNSS to barometer | about 105..115 m behind the rider | the same | every position after `x_h` up to 35..45 m behind the rider (about 70 m of road) |

- Each position is processed **once, by one source**, in increasing order: up to and including `x_h` by the old one, after it by the new one. Later positions follow as their window completes.
- Barometric nodes between `x_h` and `L` exist but were never processed; GNSS covers those positions.
- `x_c` only serves to compute `K`. Reading it again processes nothing.

**No recalculation, no double counting**
- Values already computed for positions up to `x_h` are **not recalculated**: not with the new source, not with the new `K`.
- **Distance** comes from wheel or GNSS speed and does not depend on the altitude source. A change of source adds, removes and repeats none of it.
- **Gain** is the difference `z(p) - z(foot)`, not a running sum of increments, so a position cannot be counted twice.
- The displayed ascent and average **can jump**, although nothing is duplicated: when several positions are processed at once they advance by that stretch of road in one update, and the residual step below is included once. Rules are still applied position by position, in order.
- Not caused by a change of source: when a climb ends, its distance and ascent are cut back to the top, and detection reads the stored values after the top again to find a following climb (section 6).

**What continuity is guaranteed**
- **Altitude:** the offset between sources is removed. A step can be left at `x_h`: `a_B(x_h) + K_B - (a_A(x_h) + K_A)`. **No maximum is guaranteed for it.**
  - Without noise, on a slope constant over the whole 200 m window around `x_h`, it is zero.
  - Where the slope changes, the 50 m and 200 m windows differ. For **one isolated, sharp change of slope exactly at `x_h`**, no noise, the difference calculated from the window widths is (change of slope) x 18.75 m: about 1.1 m from 6 % to flat, 2.3 m from +6 % to -6 %, 3.8 m from +10 % to -10 %. These are calculated examples, **not measurements and not bounds**: several changes of slope close together give other values.
  - GNSS noise and drift between `x_c` and `x_h`, and barometric error at `x_c`, add to it. Their size on the real device is unknown.
  - The step is not hidden or spread out.
- **Gain:** `z(p) - z(foot)`, so it carries the same residual step once and no sensor offset. The step alone can never confirm a climb (confirmation also needs 500 m and an uphill last 100 m), but it counts in the drop and top rules like any other change of `z`.
- **Gradient and VAM:** each is a difference of two values `a_s` of the **same** source, so `K` and the step never enter them. They can still change value at the handover because the window changes from 100 m to 200 m, or back.

**Short history:** if the common window cannot be 200 m (history just cleared, barometer lost early), it is shortened symmetrically, **equally for both**, down to 50 m. Below that, close.

**Barometer to GNSS**
- Trigger: the barometric gap exceeds the limits of section 7.1. Shorter outages are gaps, not changes.
- `x_h` is about 25 m before the last barometric node `L`; `x_c` is about 100 m before `L`. If GNSS has a gap at these positions, close.

**Waiting for the GNSS window**
A GNSS value for position `p` exists only after the rider has reached `p` + 100 m. The live end of the history is **never** shortened, extrapolated or padded to get it sooner.

- The wait is visible when the change is triggered by time at low speed: GNSS may not yet reach beyond `x_h`. After a trigger by distance (200 m) it already does, and the positions available are processed in order at once.
- While waiting, as in a gap:

| Value | During the wait |
|---|---|
| speed, ride distance, position, climb distance | **live**, not delayed |
| climb ascent, average and maximum gradient | last value, marked **stale** |
| current gradient, VAM | invalid |
| `climb.active`, confirmation flag | held |
| start, confirmation, cancellation, top and end decisions | none taken |

**While GNSS is in use: a lasting delay of 105 to 115 m**
The rider is at `r`, altitude results refer to `p`, 105 to 115 m behind `r` (barometer: 35 to 45 m). The delay is half the smoothing window, plus half the node interval, plus the wait for the next interval to be complete.

| Value | State |
|---|---|
| speed, ride distance, position, climb distance | live (`r`) |
| climb ascent | valid, as at `p`, marked *degraded* |
| average gradient | ascent at `p` divided by (`p` - foot). A delayed ascent is never divided by the live distance |
| current gradient | valid once its 200 m GNSS window exists; it describes `p` - 200 m to `p`, that is about 105 to 315 m behind the rider |
| VAM | the 60 s of moving time ending when the rider passed `p` (about 22 s ago at 5 m/s) |
| maximum gradient | not updated |
| confirmation, top, end | decided on positions up to `p`, hence 105 to 115 m of riding later than the road (barometer: 35 to 45 m) |

So the displayed climb distance and ascent do not refer to the same point; the *degraded* mark covers this. A stop leaves the last 105 to 115 m pending until the rider moves again. If the ride ends or the climb is closed, pending positions stay unprocessed.

**GNSS back to barometer**
- GNSS stays the source in use, and drives every value and rule, until the **barometer** has delivered **60 s of continuous data** in moving time. The 60 s are counted on barometric data, not on GNSS data.
- Continuous means no gap (two or more missing nodes) and no unexplained step. Either one restarts the count from zero. A stop pauses the count.
- Meanwhile barometric values are collected and smoothed in the background and change nothing on screen or in the climb.
- Then change with the same formula (A = GNSS, B = barometer): `x_c` is the latest position with a full common window, so the barometer needs 200 m of continuous nodes around it; at low speed this can take more than 60 s and the change waits. `x_h` is the last position processed with GNSS, 105 to 115 m behind the rider; the barometer is already available up to 35 to 45 m behind, and those positions are processed in order. No wait in the output, and the delay falls accordingly.
- If GNSS is lost beyond the gap limits while the barometer is still coming back (before the change is made), the climb is **closed** (section 7.1). No change is forced.

With no barometer at all, GNSS is used from the start; a barometer appearing later follows the same 60 s rule. A climb that used GNSS stays *degraded* in its summary. The change removes the offset between sources, not the GNSS error at `x_c` or the GNSS drift while it is in use.

## 3. Processing chain
1. **Sample filter (time):** median of the altitude samples of the last **3 s** (provisional; it removes disturbances shorter than about 1.5 s). On a steady slope the filtered altitude is about 1.4 s old, so positions are shifted forward by about speed x 1.4 s (7 m at 5 m/s, 21 m at 15 m/s). This is in addition to the delays of section 2.1.
2. **Distance grid:** an interval every 10 m of ride distance. Its node is the mean of the filtered samples inside it, placed at the middle of the interval. An interval without samples has **no node**; none is interpolated.
3. **Spike and step:** a node differing from the previous one by more than the step threshold (barometer **4 m**, GNSS **10 m**, provisional) is held back. If the next node returns within the threshold, the held node was a spike and is dropped. Otherwise it is **one step event**, even when it is spread over two consecutive nodes (a 10 m interval that contains the change has an in-between value):
   - the step is measured from the last unaffected node to the node **after** the held one, minus the slope of the three intervals before;
   - if the last accepted node already departs from that slope by more than a quarter of the threshold, it is the in-between node: it is dropped and the measure starts one node earlier;
   - the held node is kept, corrected, only if it then fits the slope within the same quarter; otherwise it is dropped.
   The step is removed as in section 7. A descent of a road stays far below the threshold (20 % is 2 m per node) and is not touched.
4. **Distance smoothing:** the distance-weighted mean of the polyline through the nodes over a window of **`smoothing_window_m` = 50 m in total, that is 25 m before and 25 m after** the position (not 50 m on each side), as in T1.7. The value therefore needs 25 m of later road; with the node interval it is available 35 to 45 m late. Next to a gap the window shortens symmetrically. The live end of the history is not shortened: the value waits.

**One missing node** (dropped spike, empty interval) is simply left out: the polyline joins its neighbours. **Two or more in a row are a gap** (section 7.1).

All later steps use these smoothed values, as integers in centimetres, so a replay gives the same result on any machine.

The time median acts before the distance smoothing and has no T1.7 equivalent.

## 4. Quantities
| Quantity | Definition |
|---|---|
| current gradient | altitude difference over the last `gradient_window_m` (100 m) of one source, divided by the window. Invalid until the window is full and free of gaps |
| climb distance | latest node distance minus foot distance |
| climb ascent | **net** gain, latest node minus foot (as `ascent_cm` in T1.7); can fall in a dip |
| average gradient | climb ascent / climb distance |
| maximum gradient | highest 100 m barometric window entirely inside the climb and free of gaps |
| VAM, current (`ascent.rate`) | altitude change over the last 60 s of **moving** time, divided by that time; at least 30 s, free of gaps, otherwise invalid. Stored in m/s, shown in m/h; negative values allowed |
| VAM, climb | net gain / moving time since the foot |

With the barometer the current gradient describes the road about 35 to 145 m behind the rider, plus the shift of the time filter.

`ascent.total` of the whole ride is **not** defined here.

## 5. Parameters
Reused from the profile object `climbs` (T1.7), same meaning and defaults: `min_length_m` 500, `min_average_gradient` 0.03, `gradient_window_m` 100, `smoothing_window_m` 50, `merge_gap_min_m` 200, `merge_gap_max_m` 500, `merge_gap_ratio` 0.5, `merge_max_drop_m` 10, `main_min_ascent_m` 35, `main_min_average_gradient` 0.06, `category_scores`.

New, **proposed constants** (not added to the schema):

| Name | Value |
|---|---|
| provisional length | 300 m |
| confirmation length | `min_length_m` (500 m) |
| stop: speed below, for | 0.5 m/s, 3 s |
| restart: speed above | 0.8 m/s |
| altitude or speed stale after | 3 s |
| longest bridged altitude gap | 200 m and 60 s of moving time |
| longest bridged distance outage | 500 m and 180 s |
| barometer healthy before returning to it | 60 s of moving time |
| largest displacement during a pause | 100 m |

## 6. Start, confirmation and end
States: **idle**, **candidate** (not shown), **provisional** (shown), **confirmed** (shown). `climb.active` is true in the last two; a separate flag tells them apart.

- **idle -> candidate:** a 100 m window has gradient >= `min_average_gradient`. The **foot** is the last lowest node of that window. A later node at or below the foot becomes the new foot.
- **candidate -> provisional:** distance from the foot >= 300 m and average gradient foot to current >= `min_average_gradient`. Values shown include the stretch since the foot.
- **provisional -> confirmed:** while the climb is **still being ridden**, all of:
  - distance ridden from the foot to the **current** position >= `min_length_m` (500 m);
  - average gradient foot to current >= `min_average_gradient`;
  - the last `gradient_window_m` (100 m) is uphill (>= `min_average_gradient`) and free of gaps. This keeps a climb that ended before 500 m from being confirmed on the flat after it.

  Confirmation does not use the top. A confirmed climb is never withdrawn and always gets a summary.
- **Late confirmation after missing data:** if since the foot there was a gap, a change of source, a removed step or a bridged distance outage, the climb can be confirmed only while the rider is at most **750 m** past the foot. Past that, it is **never confirmed**: it stays provisional, marked *confirmation not available*, ends by the normal rules without a summary, and is recorded as not available. No late confirmation and no substitute foot. A climb without such an event has no limit (a flat stretch may legitimately delay it).
- **Cancellation** of a candidate or provisional climb, **without summary**, as soon as either holds before confirmation: the average gradient foot to current falls below `min_average_gradient`, or an end rule below is met. Detection restarts from the history.
- **Top:** the highest node since the foot **among nodes that lie in an uphill window** (a 100 m window, 200 m on GNSS, with gradient >= `min_average_gradient`); of equal heights, the first. A node that no uphill window covers, for example noise on the flat after a summit, cannot become the top. As in T1.7, a final stretch below the threshold is not part of the climb. The top serves the end rules and the final summary, not the confirmation. The maximum gradient of the summary is the one accumulated up to the top.
- **End**, when any holds:
  1. altitude has fallen more than `merge_max_drop_m` below the top;
  2. the distance since the top exceeds the gap limit, `merge_gap_ratio` x (top distance minus foot distance), clamped to `merge_gap_min_m`..`merge_gap_max_m`, **and** no uphill window has started within that limit, counting a window that starts exactly at the top;
  3. an uphill stretch started within the limit but stops being uphill without passing the top;
  4. a new higher top gives a foot-to-top average below `min_average_gradient` (the climb ends at the **previous** top);
  5. a data rule of section 7.

  Rules 2 and 3 are applied only at positions that have a complete gap-free window: right after a gap it is not yet known whether the road is uphill. Rule 1 applies to every measured node.
- **On end of a confirmed climb:** the summary runs from foot to top; values are cut back to the top, even if that length is then under 500 m (possible after a late dip); category, score and main/secondary as in T1.7. Detection then restarts from the history after the top, so a following climb is not lost.
- **Average gradient of the summary:** measured on the **core** of the climb, from the last node within **1 m** above the foot (searched in the first 200 m) to the first node within 1 m below the top. The 1 m is provisional and was **chosen on the synthetic data** (0.5 m left 3 of 50 noisy runs of one profile at -0.31 points). The smoothed foot and top are nearly flat and lie outside the real climb; they would lower the average. Start, end, ascent and category are **not** changed, so the average can differ from ascent / length. The live average (section 4) is still ascent / length.

  **These are two different metrics under similar names.** The live and T1.7 average is *net ascent / length*. The summary average here is the *core average*: rise over distance between the two core nodes. It must not be recomputed from the stored ascent, start and end, compared with a T1.7 value as if it were the same quantity, or shown without saying which one it is. Category and score still come from the net ascent.
- **Bounded history:** the detector keeps the last **128 positions** (1280 m); nodes and smoothed values older than that are discarded. A climb of any length needs only its foot, top and running maximum. VAM uses its own record covering the last **60 s** of moving time, because at speed 60 s span more road. If the top would fall out of the 128 positions, the climb is closed at that top.

### 6.1 Differences from T1.7 (expected, not defects)
- No future data: the gap limit uses the **first** climb only (T1.7 uses the shorter of the two), and pairs are not merged shortest-gap first.
- A provisional climb can vanish. Short pieces that T1.7 would merge are lost if the average falls below 3 % between them before confirmation.
- Confirmation looks at the distance ridden, not at foot to top: a summary can be shorter than `min_length_m`, which T1.7 never records.
- A climb may cross a bridged gap; T1.7 never crosses unknown elevation.
- Foot and top are fixed as the ride proceeds; an end is known only after the gap or drop that proves it (up to about 525 m, longer if an uphill stretch is still being followed).
- The altitude comes from a different sensor and chain than a route's elevations. Live and on-route results for one road will differ.

## 7. Pauses, signal loss, missing data
### 7.1 Gaps: nothing is interpolated
A gap is a stretch ridden without usable altitude of the current source (two or more missing nodes).

- No altitude, node, gradient or VAM is made up for it. No smoothing window, uphill window or gradient window may cross or include it, so it cannot start a climb or change the maximum.
- While in the gap: climb distance advances; climb ascent and average gradient keep the last known values, marked **stale**; current gradient and VAM are invalid.
- **Bridged** (at most 200 m **and** 60 s of moving time): the climb stays open. On return, gain is again `altitude now - altitude at foot`: two **measured** values of the same sensor. The change across the gap is thus counted only as a net difference, with no assumed shape; a rise and fall inside the gap is lost.
- On return, the end rules are checked on measured nodes only. The top is never placed inside a gap. The gap counts in the distance since the top.
- If the difference across the gap exceeds 40 % of its length, it is not believed: it is removed from the gain and the climb is marked *degraded*.
- A summary of a climb with a gap is marked *degraded*.
- A **stop inside a gap** makes drift and climbing inseparable: close.
- **Longer gap:** barometer lost with GNSS usable, change source (section 2.1). Otherwise close.

"Close" means: a confirmed climb ends at its last known top with a summary; a provisional or candidate one is cancelled; the history is cleared.

**What is processed at a closure** (also transport, second step, stop in a gap, end of ride): only positions whose window is already complete with valid data up to the closing position. No window is shortened, no later data is recovered and no value is made up. What cannot be completed is **not available**: the summary is marked *end incomplete* and records how much road was left unprocessed. Barometric data collected in the background while GNSS is in use is not processed at a closure, because no change of source takes place.

### 7.2 Stops and restart
Stopped (speed below 0.5 m/s for 3 s) or recording paused:
- no nodes, no distance, **no gain**; moving time stands still; VAM invalid; current gradient marked stale; the climb stays open, without time limit;
- the reference altitude is the filtered value at the last moving sample **before** the 3 s detection time, and the samples after it are discarded.

Restart (speed above 0.8 m/s):
- the time filter is emptied, and the altitude after restart is taken from its first full 1 s;
- the difference from the reference is removed from that source, so drift and handling during the stop add neither gain, drop nor gradient. Any real height change while below the thresholds (walking very slowly) is lost too;
- the unfinished 10 m interval keeps its distance; its samples are the moving ones only;
- VAM resumes on moving time, across the stop.

Displaced more than 100 m during the stop (transport): close.

### 7.3 Other cases
| Case | Behaviour |
|---|---|
| Wheel speed lost, GNSS present | switch to GNSS speed, no reset |
| No distance source, position returns within 500 m and 180 s | distance = straight line between the two fixes (underestimates bends); the stretch is a gap as in 7.1, even with altitude samples; output *degraded* |
| Longer distance outage | close |
| Altitude step not explained as a spike | the step is removed from that source, climb stays open, output *degraded*; a second step within 100 m closes it |
| Power loss or reboot | state is not saved in this version; detection restarts empty |

A missing value is published as invalid or stale, never as zero.

## 8. Data sources
Existing: `climb.active`, `ascent.rate`, `gradient.current`, `altitude.current`. **Not in the registry**, needed to show the rest: climb distance, ascent, average and maximum gradient, climb VAM, confirmation and *degraded* flags. Proposed names `climb.distance`, `climb.ascent`, `climb.gradient.average`, `climb.gradient.maximum`, `climb.vam`, `climb.confirmed`, `climb.degraded`. Adding them is a later, separate change (golden id list, `make gen`).

## 9. Synthetic replay profiles and tolerances
Created in `test/nav/climb_replays.py`. The first implementation is a reference in **Python on the PC**. Time series with columns: time (ms), pressure (Pa), GNSS altitude, fix, GNSS speed, position, wheel speed, paused. Generated deterministically with a fixed seed; no real data. Base speed 5 m/s, pressure at 5 Hz, GNSS at 2 Hz.

| Id | Profile | Expected |
|---|---|---|
| L1 | flat 3 km | never provisional |
| L2 | 1 km flat, 2 km at 5 %, 1 km flat | one climb 1000..3000 m, +100 m, category 4 |
| L3 | T1.7 "double": 1 km 6 %, 800 m -4 %, 1.5 km 7 % | two climbs, +60 m and +105 m |
| L4 | L2 with uniform noise +/-1.5 m on altitude | one climb, +100 m |
| L5 | 800 m 6 %, 150 m flat, 800 m 6 % | one climb, +96 m |
| L6 | 800 m 6 %, 700 m flat, 800 m 6 % | two climbs |
| L7 | 200 m at 6 % between flats | **may be shown as provisional** (the smoothed ends lengthen it to about 300 m), then cancelled; never confirmed, no summary |
| L8 | 400 m at 6 % between flats | provisional, then cancelled, no summary |
| L9 | rolling: 100 m at +4 % and -4 %, 3 km | never provisional |
| L10 | L2 with a 10 min stop mid-climb and +2 hPa drift | one climb, +100 m; no gain and no VAM while stopped |
| L11 | flat, pressure drift 3 hPa/h for 1 h | never provisional |
| L12 | L2 with one 1 s spike of 20 m | one climb, maximum gradient unaffected |
| L13 | L2 with barometer and GNSS altitude both lost for 100 m, then for 400 m | first: one climb, *degraded*, nothing published from the gap; second: closed and a new one |
| L14 | L2 with GNSS lost 300 m, without and with wheel sensor | without: one climb, *degraded*; with: identical to L2 |
| L15 | L2 at 1 m/s and at 15 m/s | same geometry as L2 |
| L16 | L2 without barometer, GNSS altitude noise +/-5 m, **20 seeds** | in at least 19: one climb, *degraded*, start and end within 200 m, gain within 5 m; in all 20 no close caused by a step |
| L17 | L2 with the rider transported 1 km during a pause | climb closed at the pause |
| L18 | 600 m at 6 % between flats | provisional, confirmed while still climbing, summary |
| L19 | L2 with barometer lost for 800 m mid-climb, GNSS offset +30 m and noise-free | one climb, +100 m, *degraded*; confirmed within **750 m** of the foot; step in `z` at each change <= 1 m (a test criterion for this constant-slope, noise-free case only, not a general limit); current gradient within tolerance; while on GNSS the average gradient uses the delayed distance |
| L20 | L19, with the returning barometer interrupted every 30 s for a while, and offset by -15 m | stays on GNSS until 60 s are continuous; then one change, step in `z` <= 1 m; confirmed within **750 m** |

| Tolerance | Clean | Noisy (L4) |
|---|---|---|
| start and end distance of a closed climb | 60 m | 150 m |
| net gain | 3 m | 5 m |
| average gradient (percentage points) | 0.3 | 0.5 |
| maximum gradient (percentage points) | 0.5 | 2.0 |
| current gradient on a steady ramp, once the window is full (points) | 0.5 | 2.0 |
| current VAM on a steady ramp, after 60 s (m/h) | 50 | 200 |
| provisional shown, distance after the true foot | <= 400 m | <= 500 m |
| confirmed, distance after the true foot | <= 600 m | <= 700 m |

The first four rows are the T1.7 tolerances. The others are proposals. L13 and L19 gain tolerances apply to the noise-free inputs.

- **Climbs shorter than 1 km:** the average gradient has no tolerance of its own; start, end and gain are checked. The smoothed ends lengthen a short climb enough to exceed 0.3 points, also in T1.7 on the same geometry.
- **Confirmation after a gap or a change of source** (L13, L14, L19, L20): at most 750 m after the foot (section 6). Past it the expected result is *not available*, not a late confirmation.
- L16 is a regression check on uniform noise, not a statement of accuracy on the road.

Also to be checked: on L2 to L6 the closed climbs match, within the table, those of T1.7 on the same geometry; replay is repeatable; no value is published from missing data.

## 10. Limits and what cannot be verified without hardware
- Real barometer noise, resolution, rate and filtering inside the nRF; effect of wind, speed, rain, a covered port, sun and temperature.
- Real GNSS altitude and speed error, multipath, outages; wheel sensor dropouts.
- Delay and jitter between sensors and their time stamps.
- CPU time and RAM on the ESP32-S3.
- Whether lag and thresholds feel right on the road.

Synthetic noise is uniform and independent; real errors are correlated, so passing section 9 does **not** show a false-positive rate. Public recorded tracks would give weak further evidence (their altitude is already filtered) and need approval before download.

### 10.1 Not validated on real sensors
The following rules have been exercised **only on synthetic replays** and are not validated:
- **altitude steps and spikes:** thresholds (4 m, 10 m), the one-event rule over two nodes, the 3 s median;
- **distance outages:** the straight-line distance, the gap that follows, the 500 m and 180 s limits;
- **late confirmation:** the 750 m limit and the *not available* outcome;
- **closure:** every closing rule (gap, transport, second step, stop in a gap, GNSS lost on the way back, full history) and the *end incomplete* flag.

## 11. Decisions of the project lead (2026-12-07)
1. Provisional climb at 300 m with average >= 3 %; confirmed after 500 m of climbing ridden from the foot, while the climb is in progress (the top serves only the summary); cancelled without summary if the conditions fail before.
2. GNSS altitude fallback kept, clearly marked *degraded*, without abrupt changes between sources.
3. Altitude drift during stops excluded; no gain or VAM while stopped.
4. First implementation in Python on the PC, with synthetic replays.

### After the diagnostic review (2026-12-07)
5. The top is limited to stretches actually uphill.
6. Below 1 km only ends and gain are checked, not the average gradient.
7. L7 shortened to 200 m; the provisional threshold is unchanged.
8. Time median of 3 s, to be verified on L13a and the other profiles.
9. GNSS step threshold 10 m, provisional.
10. L16: at least 19 of 20 runs, gain +/-5 m, start and end +/-200 m, no close caused by a step.
11. Confirmation across a change of source: at most 750 m.
12. Fix the double count after a distance outage and the window starting exactly at the top.
13. History of 128 positions, separate 60 s record for VAM.
14. GNSS lost while the barometer is coming back: close the climb.
15. At a closure only valid barometric data with complete windows; otherwise not available.
16. Declared delays: 35 to 45 m barometer, 105 to 115 m GNSS.

### Last targeted review (2026-12-07)
17. A single step spread over two consecutive nodes is one event; a real descent is still detected.
18. After a gap or change of source no confirmation past 750 m from the foot: not available.
19. Average gradient with 0.5 m noise to be met without widening the 0.3 point tolerance (addressed by the core average of section 6).
20. L7: the provisional appearance is accepted; profile and thresholds unchanged.
21. The 3 s median stays.

### Closure of the spike (2026-12-07)
22. Approved as an experimental PC spike only. No further change of algorithm, thresholds or tolerances; no C port, firmware integration or hardware test until the original firmware and the hardware have been surveyed.
