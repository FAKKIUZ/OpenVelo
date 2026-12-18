# Live climb detection: results of the PC reference (T1.8a)

Date: 2026-12-07. **Status: T1.8(a) approved as an experimental PC spike only, not ready for the firmware.** Reference: `tools/ovclimblive.py` against [climb-live-detection.md](climb-live-detection.md). **All figures are measured on the PC with synthetic data.** Nothing ran on a device; no external data was used.

Reproduce: `python3 -B -I test/nav/climb_replays.py` (fixed cases), `... --sweep` (other seeds, instants and places, with a 1 s and a 3 s median). `test/nav/test_climb_live.py` is part of `make test`.

## 1. Fixed cases
23 cases for L1 to L20 (L13, L14, L15 have two): **all meet the specification as revised.** L7 meets it because its provisional appearance is now accepted (decision 20); the behaviour is unchanged.

| Measure | Value | Limit |
|---|---|---|
| start / end error, clean profiles | -25 / +35 m (15 m/s: -15 / +55) | 60 m |
| net gain error | within 0.7 m; L17 first part -2.6 | 3 m |
| summary **core** average gradient (not ascent / length), climbs of 1 km or more | -0.19 points at worst (L3) | 0.3 |
| provisional after the true foot | 310..330 m | 400 m |
| confirmed after the true foot | 500..600 m; L19, L20: 710 m | 600; 750 after a gap or change |
| current gradient error, steady ramp | 0.01 points (L4: 0.69) | 0.5 (2.0) |
| current VAM error | 1 m/h (L4: 49) | 50 (200) |
| delay of results | barometer 37.5 m median, GNSS up to 112.5 m | 35..45, 105..115 |
| step in `z` at a change (constant slope) | 0.01 m at most | 1 m |

L19, L20 confirm at 710 m because the 500 m are completed 10 m after `x_h`, processed only after the 200 m gap limit.

## 2. Sweeps (3 s median)
| Sweep | Result |
|---|---|
| L4, 20 seeds | all pass |
| L16, 20 seeds | 20 meet the criterion, no close caused by a step |
| flat, barometer noise 1.5 m; flat, GNSS only 5 m (20 seeds each) | no provisional, climb or close |
| L12 spike, 20 instants at 3, 5, 10, 15 m/s | all pass (with a 1 s median: 3, 8, 16, 20 fail) |
| L10, L13a, 18 positions each | all pass |
| L14a, 18 outage positions | **6 fail:** 2 climbs with no summary (confirmation not available), 2 provisional later than 400 m |
| L19, 10 loss positions | **3 fail:** provisional later than 400 m (2), current gradient 0.62 points (1) |
| L2, L3, L5, L6, L18 with barometer noise 0.5 m, 50 seeds | **5 of 250 fail:** L3 second climb ends 65 m late (limit 60); no average deviation |
| L1, L7, L9, L11 with noise 0.5 m, 10 seeds | all pass |

L14a: the six failing runs include the two without summary; the counts of reasons overlap.

### Gaps at 18 positions (1100 to 2800 m)
| Disturbance | One climb | Not available | Split | Latest confirmation past the estimated foot |
|---|---|---|---|---|
| both altitudes lost 100 m | 18 | 0 | 0 | 655 m |
| distance outage 300 m | 16 | 2 (no summary at all) | 0 | 665 m |
| barometer lost 800 m | 18 | 0 | 0 | 735 m |

### Altitude steps on the 5 % climb, 4 speeds x 20 instants
| Step | One event and one climb | Worst gain error |
|---|---|---|
| +8 m | 80 | 1.34 m |
| +15, +30 m | 80 | 0.05 m |
| -8 m | 52; **28 not detected**, one climb, no close | 8 m when not detected, else 1.85 m |
| -15, -30 m | 80 | 1.85 m |

A real descent of 5, 12 and 25 % at 3 and 15 m/s gives no step event and ends the climb by the drop rule, within 60 m of the summit. Two steps 50 m apart still close the climb.

## 3. What changed in this round
- Step rule: one event over two nodes (before: a 15 m step closed the climb in 10 of 20 instants).
- No confirmation past 750 m after a gap, change of source, step or outage.
- Summary average measured on the core of the climb (1 m band).
- L7 expectation changed by decision.

## 4. Limits still present
1. **A downward step of about twice the threshold can pass unseen** when split in two halves of 4 m: it stays in the gain (-8 m). `test_small_downward_step_is_removed` is marked `expectedFailure`. The same may happen to an upward step slightly under 8 m (6 m was tried only for closes).
2. **A climb can be lost entirely** when a gap pushes the confirmation past 750 m: no summary, although the climb was ridden.
3. **750 m is measured from the estimated foot**, about 25 m before the true one.
4. **Provisional state after a gap has no limit of its own**; the 400 m of the table is exceeded (up to 510 m).
5. **The summary average is a different metric from ascent / length** (core average, section 6 of the specification). On the clean synthetic profiles they differ by up to 0.22 points; elsewhere no bound is known. The 1 m band was chosen on these data. Meeting the 0.3 point tolerance with it does not show that ascent / length would meet it.
6. **Noise of 0.5 m can push the end 65 m late** (limit 60).
7. L7 appears as provisional by construction.
8. **L19 current gradient** reaches 0.62 points (limit 0.5) at one of 10 loss positions.
9. **L14a:** 6 of 18 outage positions fail; two of them leave no summary at all, two show the provisional state after more than 400 m.
10. **Climbs shorter than 1 km** have no tolerance on the average gradient.
11. **Disturbances not tried:** spikes longer than about 1.5 s, correlated or drifting noise, several gaps in one climb, a change of slope exactly at a change of source.

## 5. Choices made where the specification was open
- On GNSS the uphill test, also for confirmation, uses the 200 m window (section 6 names 100 m).
- End rules 2 and 3 wait for a complete window after a gap (sentence of section 6 added in the previous round, **still to be approved**); rule 2 also waits one window past the limit.
- After an end or a cancellation detection restarts 10 m after the top.
- *End incomplete* is a flag of the summary with the unprocessed distance.
- "Not available" keeps the climb provisional; it does not close it and start another.
- The in-between node of a step is recognised by a departure from the slope of a quarter of the threshold.

## 6. Not validated on real sensors
Steps and spikes, distance outages, late confirmation and every closing rule have run **only on synthetic replays** (specification, section 10.1). Integration is suspended until the original firmware and the hardware have been surveyed.

Also not verifiable without hardware:
Real barometer and GNSS noise, rates, drift, steps and outages, wind and weather, timing between sensors, CPU time and RAM on the ESP32-S3, and whether delays and thresholds are acceptable on the road. The reference is Python: nothing says how a C version performs, and no memory figure was measured.

## 7. Runs (PC)
| Run | Result |
|---|---|
| `make check` | pass: C tests, 38 route tests, 24 live climb tests (1 expected failure), 126 policy tests, schema corpus, simulator golden |
| `make san` | pass, including `tsan`; ASan/UBSan cover the C code, not the Python reference |

"Pass" means: golden file matches, fixed cases meet the specification, and the recorded limit fails as recorded. The sweeps of section 2 are **not** part of `make test`, and some of them fail.
