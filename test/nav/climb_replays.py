"""Synthetic replays L1..L20 of docs/architecture/climb-live-detection.md, section 9, and their evaluation.
SPDX-License-Identifier: GPL-3.0-or-later

    python3 -B -I test/nav/climb_replays.py           prints the measured results (no file is written)
    python3 -B -I test/nav/climb_replays.py --sweep   other seeds and instants, with a 1 s and a 3 s median

All data is generated here with fixed seeds; nothing is read from outside the repository.
"""
import importlib.util
import os
import random
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
spec = importlib.util.spec_from_file_location("ovclimblive", os.path.join(ROOT, "tools", "ovclimblive.py"))
lc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lc)
ov = lc.ov

# tolerances of section 9, unchanged
TOL = {False: {"ends": 60, "gain": 3.0, "average": 0.3, "maximum": 0.5, "gradient": 0.5, "vam": 50,
               "provisional": 400, "confirmed": 600},
       True: {"ends": 150, "gain": 5.0, "average": 0.5, "maximum": 2.0, "gradient": 2.0, "vam": 200,
              "provisional": 500, "confirmed": 700}}


def road(*parts):
    """(length m, gradient) pieces -> altitude function, total length."""
    marks, d, h = [], 0.0, 200.0
    for length, g in parts:
        marks.append((d, h, g))
        d, h = d + length, h + length * g

    def altitude(x):
        for start, base, g in reversed(marks):
            if x >= start:
                return base + (min(x, d) - start) * g
        return marks[0][1]
    return altitude, d


L2 = ((1000, 0), (2000, 0.05), (1000, 0))


def between(*parts):
    return ((1000, 0),) + parts + ((1000, 0),)


def pressure(h):
    return 101325.0 * (1.0 - h / 44330.0) ** (1 / 0.190263)


def replay(parts, speed=5.0, baro_noise=0.0, gnss_noise=0.0, seed=1, baro=True, wheel=False,
           baro_off=(), gnss_alt_off=(), gnss_off=(), baro_offset=lambda d, t: 0.0, gnss_offset=0.0,
           drift_pa_s=0.0, stop=None):
    """Yields (true distance m, sample). `*_off` are (from m, to m) ranges. `stop` = (at m, seconds, drift Pa,
    transport m): the recorder keeps running, the speed is zero."""
    altitude, length = road(*parts)
    rng = random.Random(seed)
    t, d, stopped_ms, drift, moved = 0, 0.0, 0, 0.0, 0.0

    def off(ranges):
        return any(a <= d < b for a, b in ranges)

    while d < length:
        v = speed
        if stop and d >= stop[0] and stopped_ms < stop[1] * 1000:
            v = 0.0
            stopped_ms += 100
            drift = stop[2] * stopped_ms / (stop[1] * 1000)
            if stopped_ms >= stop[1] * 500:
                moved = stop[3]
        s = {"t": t}
        gnss_ok = not off(gnss_off)
        if gnss_ok:
            s["fix"] = 3
        if baro and t % 200 == 0 and not off(baro_off):
            h = altitude(d) + baro_offset(d, t) + (rng.uniform(-baro_noise, baro_noise) if baro_noise else 0)
            s["pressure"] = pressure(h) + drift + drift_pa_s * t / 1000
        if gnss_ok and t % 500 == 0:
            s["gnss_speed"], s["pos"] = v, (d + moved, 0.0)
            if not off(gnss_alt_off):
                s["gnss_alt"] = altitude(d) + gnss_offset + (rng.uniform(-gnss_noise, gnss_noise) if gnss_noise else 0)
        if wheel and t % 200 == 0:
            s["wheel"] = v
        yield d, s
        d += v * 0.1
        t += 100


def run(**kw):
    live = lc.Live()
    trace = []
    for d, s in replay(**kw):
        live.push(s)
        if s["t"] % 500 == 0:
            o = live.output()
            o["true"], o["t"], o["stopped"] = d, s["t"], live.stopped
            trace.append(o)
    live.finish()
    return live, trace


PROFILES = {
    "L1": dict(parts=((3000, 0),)),
    "L2": dict(parts=L2),
    "L3": dict(parts=between((1000, 0.06), (800, -0.04), (1500, 0.07))),
    "L4": dict(parts=L2, baro_noise=1.5),
    "L5": dict(parts=between((800, 0.06), (150, 0), (800, 0.06))),
    "L6": dict(parts=between((800, 0.06), (700, 0), (800, 0.06))),
    "L7": dict(parts=between((200, 0.06))),
    "L8": dict(parts=between((400, 0.06))),
    "L9": dict(parts=((100, 0.04), (100, -0.04)) * 15),
    "L10": dict(parts=L2, stop=(2000, 600, 200, 0)),
    "L11": dict(parts=((18000, 0),), drift_pa_s=300 / 3600),
    "L12": dict(parts=L2, baro_offset=lambda d, t: 20.0 if 400000 <= t < 401000 else 0.0),
    "L13a": dict(parts=L2, baro_off=((1500, 1600),), gnss_alt_off=((1500, 1600),)),
    "L13b": dict(parts=L2, baro_off=((1900, 2300),), gnss_alt_off=((1900, 2300),)),
    "L14a": dict(parts=L2, gnss_off=((1800, 2100),)),
    "L14b": dict(parts=L2, gnss_off=((1800, 2100),), wheel=True),
    "L15a": dict(parts=L2, speed=1.0),
    "L15b": dict(parts=L2, speed=15.0),
    "L16": dict(parts=L2, baro=False, gnss_noise=5.0),
    "L17": dict(parts=L2, stop=(2000, 120, 0, 1000)),
    "L18": dict(parts=between((600, 0.06))),
    "L19": dict(parts=L2, baro_off=((1500, 2300),), gnss_offset=30.0),
    "L20": dict(parts=((1000, 0), (3000, 0.05), (1000, 0)), baro_off=((1500, 2300),) + tuple(
        (a, a + 30) for a in (2450, 2600, 2750)), gnss_offset=30.0,
        baro_offset=lambda d, t: -15.0 if d >= 2300 else 0.0),
}

# expected closed climbs: (start m, end m, gain m, category)
L2_CLIMB = [(1000, 3000, 100, 1)]
EXPECT = {
    "L1": [], "L2": L2_CLIMB, "L3": [(1000, 2000, 60, 0), (2800, 4300, 105, 1)], "L4": L2_CLIMB,
    "L5": [(1000, 2750, 96, 1)], "L6": [(1000, 1800, 48, 0), (2500, 3300, 48, 0)], "L7": [], "L8": [], "L9": [],
    "L10": L2_CLIMB, "L11": [], "L12": L2_CLIMB, "L13a": L2_CLIMB,
    "L13b": [(1000, 1900, 45, 0), (2300, 3000, 35, 0)], "L14a": L2_CLIMB, "L14b": L2_CLIMB, "L15a": L2_CLIMB,
    "L15b": L2_CLIMB, "L16": L2_CLIMB, "L17": [(1000, 2000, 50, 0), (2000, 3000, 50, 0)], "L18": [(1000, 1600, 36, 0)],
    "L19": L2_CLIMB, "L20": [(1000, 4000, 150, 1)],
}
NEVER_PROVISIONAL = ("L1", "L9", "L11")
DEGRADED = ("L13a", "L14a", "L16", "L19", "L20")
STEADY = ("L2", "L4", "L15a", "L15b")


def evaluate(name):
    """-> (measurements, list of deviations from the specification)."""
    live, trace = run(**PROFILES[name])
    tol = TOL[name == "L4"]
    bad, m = [], {}
    climbs = live.summaries
    shown = [e for e in live.log if e[0] == "provisional"]
    m["climbs"] = [(c["start_cm"] / 100, c["end_cm"] / 100, c["ascent"] / 100, c["average"] / 100,
                    None if c["maximum"] is None else c["maximum"] / 100, c["category"], c["degraded"]) for c in climbs]
    m["provisional"] = len(shown)
    m["cancelled"] = sum(e[0] == "cancelled" for e in live.log)
    m["changes"] = [(c["to"], c["x_c"] / 100, c["x_h"] / 100, c["rider"] / 100,
                     None if c["step"] is None else round(c["step"] / 100, 2)) for c in live.changes]
    m["closes"] = [e[2] for e in live.events if e[1] == "close"]
    expect = EXPECT.get(name)
    if name == "L16":
        tol = dict(tol, ends=200, gain=5.0)
    if name in ("L13a", "L13b", "L14a", "L19", "L20"):
        tol = dict(tol, confirmed=750)          # confirmation after a gap or a change of source
    m["unavailable"] = sum(e[0] == "unavailable" for e in live.log)
    if expect is not None:
        if len(climbs) != len(expect):
            bad.append("climb count %d, expected %d" % (len(climbs), len(expect)))
        errors = []
        for c, (a, b, gain, category) in zip(climbs, expect):
            average = gain / (b - a) * 100
            err = (c["start_cm"] / 100 - a, c["end_cm"] / 100 - b, c["ascent"] / 100 - gain,
                   c["average"] / 100 - average)
            errors.append(tuple(round(e, 2) for e in err))
            for what, value, limit in (("start", err[0], tol["ends"]), ("end", err[1], tol["ends"]),
                                       ("gain", err[2], tol["gain"]),
                                       # below 1 km only ends and gain are checked
                                       ("average", err[3] if b - a >= 1000 and name != "L16" else 0, tol["average"])):
                if abs(value) > limit:
                    bad.append("%s error %+.2f (limit %g)" % (what, value, limit))
            if c["maximum"] is not None:
                steepest = 7 if gain == 105 else 6 if name in ("L3", "L5", "L6", "L18") else 5
                if abs(c["maximum"] / 100 - steepest) > tol["maximum"]:
                    bad.append("maximum gradient %.2f %%, true %d" % (c["maximum"] / 100, steepest))
            if len(climbs) == len(expect) and name != "L16" and c["category"] != category:
                bad.append("category %d, expected %d" % (c["category"], category))
        m["errors"] = errors
        # delay of the first provisional and confirmed state after the true foot
        for state in () if name == "L16" else ("provisional", "confirmed"):
            delays = []
            for foot, *_ in expect[:len(climbs)]:
                hits = [e[2] / 100 - foot for e in live.log if e[0] == state and abs(e[1] / 100 - foot) <= 200]
                if hits:
                    delays.append(round(hits[0]))
            m["delay_" + state] = delays
            if any(d > tol[state] for d in delays):
                bad.append("%s after %s m (limit %d)" % (state, delays, tol[state]))
        if name not in ("L13b", "L16", "L17"):
            long = sum(b - a >= 700 for a, b, *_ in expect)
            if len(m["delay_confirmed"]) < long:
                bad.append("climb not confirmed in time")
    if name in NEVER_PROVISIONAL and shown:
        bad.append("shown as provisional %d times" % len(shown))
    if name == "L7" and (climbs or m["cancelled"] != len(shown) or any(e[0] == "confirmed" for e in live.log)):
        bad.append("L7 may only be provisional and then cancelled")
    if name == "L8" and not (shown and m["cancelled"] and not climbs):
        bad.append("expected provisional then cancelled")
    if name in DEGRADED and climbs and not all(c["degraded"] for c in climbs):
        bad.append("not marked degraded")
    if name == "L16" and "second_step" in m["closes"]:
        bad.append("closed on a step")
    if name == "L14b":
        if m["climbs"] != evaluate_climbs("L2"):
            bad.append("not identical to L2")
    if name in STEADY:
        # steady ramp 1000..3000: skip the part where the window or the VAM minute is not full
        speed = PROFILES[name].get("speed", 5.0)
        grad = [abs(o["gradient"] * 100 - 5) for o in trace
                if o["gradient"] is not None and 1250 <= o["true"] <= 2950]
        start = 1000 + speed * 60 + 150
        vam = [abs(o["vam"] * 3600 - 0.05 * speed * 3600) for o in trace
               if o["vam"] is not None and start <= o["true"] <= 2950]
        m["gradient_error"] = round(max(grad), 2) if grad else None
        m["vam_error"] = round(max(vam)) if vam else None
        if grad and max(grad) > tol["gradient"]:
            bad.append("current gradient error %.2f points (limit %g)" % (max(grad), tol["gradient"]))
        if vam and max(vam) > tol["vam"]:
            bad.append("VAM error %d m/h (limit %g)" % (max(vam), tol["vam"]))
    if name == "L10":
        still = [o for o in trace if o["stopped"]]
        gains = {o["ascent"] for o in still}
        if not still or len(gains) > 1 or any(o["vam"] is not None or o["climb_vam"] is not None for o in still):
            bad.append("gain or VAM while stopped")
    if name == "L12":
        steep = [c["maximum"] / 100 for c in climbs if c["maximum"] is not None]
        if any(abs(s - 5) > tol["maximum"] for s in steep) and not any("maximum" in b for b in bad):
            bad.append("maximum gradient affected: %s" % steep)
    if name == "L13a":
        lost, back = PROFILES[name]["baro_off"][0]
        inside = [o for o in trace if lost + 30 <= o["true"] < back]
        if any(o["gradient"] is not None or o["vam"] is not None for o in inside):
            bad.append("value published from the gap")
    if name == "L13b" and "altitude_gap" not in m["closes"]:
        bad.append("not closed on the gap")
    if name == "L17" and "transport" not in m["closes"]:
        bad.append("not closed on transport")
    if name in ("L19", "L20"):
        if [c[0] for c in m["changes"]] != ["gnss", "baro"]:
            bad.append("source changes %s, expected gnss then baro" % [c[0] for c in m["changes"]])
        for c in m["changes"]:
            if c[4] is None or abs(c[4]) > 1:
                bad.append("step in z %s m at change to %s" % (c[4], c[0]))
        grad = [abs(o["gradient"] * 100 - 5) for o in trace
                if o["gradient"] is not None and 1300 <= o["true"] <= 2950]
        m["gradient_error"] = round(max(grad), 2)
        if max(grad) > tol["gradient"]:
            bad.append("current gradient error %.2f points" % max(grad))
        for o in trace:
            if o["source"] == "gnss" and o["average"] is not None and o["distance"] > 0:
                foot = o["rider"] - o["distance"]
                if abs(o["average"] - o["ascent"] / (o["position"] - foot)) > 1e-12:
                    bad.append("average gradient not on the delayed distance")
                    break
        m["lag_gnss_m"] = max((o["rider"] - o["position"]) / 100 for o in trace
                              if o["source"] == "gnss" and not o["stale"]) if any(
            o["source"] == "gnss" and not o["stale"] for o in trace) else None
    if name == "L2":
        m["lag_baro_m"] = sorted((o["rider"] - o["position"]) / 100 for o in trace if o["position"])[len(trace) // 2]
    return m, bad


def evaluate_climbs(name):
    live, _ = run(**PROFILES[name])
    return [(c["start_cm"] / 100, c["end_cm"] / 100, c["ascent"] / 100, c["average"] / 100,
             None if c["maximum"] is None else c["maximum"] / 100, c["category"], c["degraded"]) for c in live.summaries]


def t17(name):
    """T1.7 on the same geometry, points every 10 m."""
    altitude, length = road(*PROFILES[name]["parts"])
    rng = random.Random(1)
    noise = PROFILES[name].get("baro_noise", 0)
    dist = list(range(0, int(length) + 1, 10))
    ele = [int(round((altitude(d) + (rng.uniform(-noise, noise) if noise else 0)) * 100)) for d in dist]
    return ov.detect_climbs([d * 100 for d in dist], ele, ov.make_climb_params())


def seeds_l16(n=20):
    """The L16 criterion over seeds: (runs that meet it, runs closed by a step, failures by seed)."""
    ok, closed, failures = 0, 0, {}
    for seed in range(1, n + 1):
        live, _ = run(**dict(PROFILES["L16"], seed=seed))
        stepped = any(e[2] == "second_step" for e in live.events if e[1] == "close")
        closed += stepped
        errors = [(round(c["start_cm"] / 100 - 1000), round(c["end_cm"] / 100 - 3000),
                   round(c["ascent"] / 100 - 100, 1)) for c in live.summaries]
        if (len(errors) == 1 and abs(errors[0][0]) <= 200 and abs(errors[0][1]) <= 200 and abs(errors[0][2]) <= 5
                and live.summaries[0]["degraded"]):
            ok += 1
        else:
            failures[seed] = errors
    return ok, closed, failures


def tally(label, names_and_kw):
    """Runs a profile's own checks on variants of it; prints how many fail and why."""
    saved, count, reasons = dict(PROFILES), 0, {}
    for name, kw in names_and_kw:
        PROFILES[name] = kw
        _, bad = evaluate(name)
        PROFILES.update(saved)
        count += bool(bad)
        for reason in bad:
            key = "".join(ch for ch in reason.split("(")[0] if not ch.isdigit() and ch not in "+-.[]").strip()
            reasons[key] = reasons.get(key, 0) + 1
    print("  %-48s %2d of %2d fail %s" % (label, count, len(names_and_kw), reasons or ""))


def sweeps():
    """Other seeds, disturbance instants and places. Same checks and thresholds as the fixed cases."""
    p = PROFILES
    print("median %d ms" % lc.MEDIAN_MS)
    tally("L4, 20 seeds", [("L4", dict(p["L4"], seed=s)) for s in range(1, 21)])
    for label, kw in (("flat, baro noise 1.5 m", dict(baro_noise=1.5)),
                      ("flat, GNSS only, noise 5 m", dict(baro=False, gnss_noise=5.0))):
        counts = [0, 0, 0]
        for seed in range(1, 21):
            live, _ = run(parts=((3000, 0),), seed=seed, **kw)
            counts[0] += sum(e[0] == "provisional" for e in live.log)
            counts[1] += len(live.summaries)
            counts[2] += sum(e[1] == "close" for e in live.events)
        print("  %-48s provisional %d, climbs %d, closes %d" % ((label,) + tuple(counts)))
    ok, closed, failures = seeds_l16()
    print("  L16, 20 seeds: %d meet the criterion, %d closed on a step, failures %s" % (ok, closed, failures))
    for speed in (3.0, 5.0, 10.0, 15.0):
        start = int(2000 / speed) * 1000
        tally("L12, 20 spike instants, %g m/s" % speed, [("L12", dict(
            parts=L2, speed=speed, baro_offset=lambda d, t, a=start + i * 100: 20.0 if a <= t < a + 1000 else 0.0))
            for i in range(20)])
    for size in (6, 8, 15, 30):
        closed = 0
        for i in range(20):
            live, _ = run(parts=L2, baro_offset=lambda d, t, a=400000 + i * 100: size if t >= a else 0.0)
            closed += any(e[2] == "second_step" for e in live.events if e[1] == "close")
        print("  one step of %2d m, 20 instants: closed %2d times" % (size, closed))
    for sign in (1, -1):
        for size in (8, 15, 30):
            wrong, worst = 0, 0.0
            for speed in (3.0, 5.0, 10.0, 15.0):
                for i in range(20):
                    at = int(2000 / speed) * 1000 + i * 100
                    live, _ = run(parts=L2, speed=speed,
                                  baro_offset=lambda d, t, a=at: sign * size if t >= a else 0.0)
                    steps = sum(e[1] == "step" for e in live.events)
                    if len(live.summaries) != 1 or steps != 1:
                        wrong += 1
                    else:
                        worst = max(worst, abs(live.summaries[0]["ascent"] / 100 - 100))
            print("  step %+3d m, 4 speeds x 20 instants: %2d of 80 not one event and one climb; worst gain error %.2f m"
                  % (sign * size, wrong, worst))
    places = range(1100, 2900, 100)
    for label, make in (("both altitudes lost 100 m", lambda x: dict(parts=L2, baro_off=((x, x + 100),),
                                                                   gnss_alt_off=((x, x + 100),))),
                        ("distance outage 300 m", lambda x: dict(parts=L2, gnss_off=((x, x + 300),))),
                        ("barometer lost 800 m", lambda x: dict(parts=L2, baro_off=((x, x + 800),), gnss_offset=30.0))):
        counts, latest = {"one climb": 0, "none": 0, "split": 0, "not available": 0}, 0
        for x in places:
            live, _ = run(**make(x))
            n = len(live.summaries)
            counts["one climb" if n == 1 else "none" if n == 0 else "split"] += 1
            counts["not available"] += any(e[0] == "unavailable" for e in live.log)
            latest = max([latest] + [e[2] - e[1] for e in live.log if e[0] == "confirmed"])
        print("  %-26s %d positions: %s; latest confirmation %d m past the foot" % (label, len(places), counts,
                                                                                   latest / 100))
    tally("L10, stop position", [("L10", dict(p["L10"], stop=(x, 600, 200, 0))) for x in places])
    tally("L13a, loss position", [("L13a", dict(parts=L2, baro_off=((x, x + 100),),
                                              gnss_alt_off=((x, x + 100),))) for x in places])
    tally("L14a, outage position", [("L14a", dict(parts=L2, gnss_off=((x, x + 300),))) for x in places])
    tally("L19, loss position", [("L19", dict(p["L19"], baro_off=((x, x + 800),))) for x in places if x <= 2000])
    tally("L13b, loss position", [("L13b", dict(parts=L2, baro_off=((x, x + 400),),
                                              gnss_alt_off=((x, x + 400),))) for x in (1900,)])
    tally("L2..L6, L18 with baro noise 0.5 m, 50 seeds", [(n, dict(p[n], baro_noise=0.5, seed=s))
                                                      for n in ("L2", "L3", "L5", "L6", "L18") for s in range(1, 51)])
    tally("L1, L7, L9, L11 with baro noise 0.5 m, 10 seeds", [(n, dict(p[n], baro_noise=0.5, seed=s))
                                                           for n in ("L1", "L7", "L9", "L11") for s in range(1, 11)])


def main():
    if "--sweep" in sys.argv:
        for median in (1000, 3000):
            lc.MEDIAN_MS = median
            sweeps()
        return
    for name in PROFILES:
        m, bad = evaluate(name)
        print("%-5s %s" % (name, "OK" if not bad else "DEVIATION: " + "; ".join(bad)))
        for key, value in m.items():
            if value not in (None, [], 0):
                print("        %s: %s" % (key, value))
    print("\nT1.7 on the same geometry (start, end, gain m):")
    for name in ("L2", "L3", "L4", "L5", "L6"):
        print("  %s T1.7 %s" % (name, [(c["start_cm"] / 100, c["end_cm"] / 100, c["ascent"] / 100) for c in t17(name)]))
        print("  %s live %s" % (name, [c[:3] for c in evaluate_climbs(name)]))


if __name__ == "__main__":
    main()
