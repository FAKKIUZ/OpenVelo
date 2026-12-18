"""Live climb detection (T1.8a): synthetic replays and the cases they do not cover. SPDX-License-Identifier: GPL-3.0-or-later

    python3 -B -I test/nav/test_climb_live.py                    tests
    python3 -B -I test/nav/test_climb_live.py --update-golden    rewrite test/golden/climb_live.json (deliberate only)

KNOWN_DEVIATIONS lists where the reference does NOT meet the specification. The thresholds are the specification's and
are not relaxed: a test fails if a listed deviation changes or disappears, or if a new one appears.
"""
import importlib.util
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
GOLD = os.path.join(os.path.dirname(HERE), "golden", "climb_live.json")
spec = importlib.util.spec_from_file_location("climb_replays", os.path.join(HERE, "climb_replays.py"))
r = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r)

KNOWN_DEVIATIONS = {}
CACHE = {}


def result(name):
    if name not in CACHE:
        CACHE[name] = r.evaluate(name)
    return CACHE[name]


def golden():
    return {name: json.loads(json.dumps(result(name)[0])) for name in r.PROFILES}


class Replays(unittest.TestCase):
    def test_specification(self):
        for name in r.PROFILES:
            with self.subTest(name):
                self.assertEqual(result(name)[1], KNOWN_DEVIATIONS.get(name, []))

    def test_golden(self):
        with open(GOLD, encoding="utf-8") as f:
            self.assertEqual(golden(), json.load(f))

    def test_l16_over_seeds(self):
        ok, closed, failures = r.seeds_l16()
        self.assertGreaterEqual(ok, 19, failures)
        self.assertEqual(closed, 0)

    def test_repeatable(self):
        self.assertEqual(r.evaluate("L4"), result("L4"))

    def test_against_t17(self):
        for name in ("L2", "L3", "L4", "L5", "L6"):
            tol = r.TOL[name == "L4"]
            route, live = r.t17(name), result(name)[0]["climbs"]
            self.assertEqual(len(route), len(live), name)
            for a, b in zip(route, live):
                self.assertLessEqual(abs(a["start_cm"] / 100 - b[0]), tol["ends"], name)
                self.assertLessEqual(abs(a["end_cm"] / 100 - b[1]), tol["ends"], name)
                self.assertLessEqual(abs(a["ascent"] / 100 - b[2]), tol["gain"], name)


class OtherRules(unittest.TestCase):
    """Rules of the specification that L1..L20 do not exercise."""

    def go(self, change=None, **kw):
        live, trace = r.lc.Live(), []
        for d, s in r.replay(parts=r.L2, **kw):
            if change:
                change(d, s)
            live.push(s)
            if s["t"] % 500 == 0:
                trace.append(dict(live.output(), true=d, stopped=live.stopped))
        live.finish()
        return live, trace

    def closes(self, live):
        return [e[2] for e in live.events if e[1] == "close"]

    def test_one_altitude_step_is_one_event(self):
        for size in (8.0, 15.0, 30.0, -15.0, -30.0):
            for i in range(10):
                at = 400000 + i * 200
                live, _ = self.go(baro_offset=lambda d, t: size if t >= at else 0.0)
                self.assertEqual(self.closes(live), [], (size, i))
                self.assertEqual(sum(e[1] == "step" for e in live.events), 1, (size, i))
                self.assertEqual(len(live.summaries), 1, (size, i))
                self.assertTrue(live.summaries[0]["degraded"])
                self.assertAlmostEqual(live.summaries[0]["ascent"] / 100, 100, delta=3, msg=(size, i))

    def test_small_downward_step_never_closes(self):
        for i in range(10):
            live, _ = self.go(baro_offset=lambda d, t, a=400000 + i * 200: -8.0 if t >= a else 0.0)
            self.assertEqual((self.closes(live), len(live.summaries)), ([], 1), i)

    # KNOWN LIMIT (results, section 4): -8 m split over two nodes is 4 m each, not above the threshold, so it is not
    # seen and stays in the gain.
    @unittest.expectedFailure
    def test_small_downward_step_is_removed(self):
        for i in range(10):
            live, _ = self.go(baro_offset=lambda d, t, a=400000 + i * 200: -8.0 if t >= a else 0.0)
            self.assertAlmostEqual(live.summaries[0]["ascent"] / 100, 100, delta=3, msg=i)

    def test_a_real_descent_is_not_a_step(self):
        for g in (0.05, 0.12, 0.25):
            for speed in (3.0, 15.0):
                live = r.lc.Live()
                for _, s in r.replay(parts=((500, 0), (1000, 0.06), (400, -g), (500, 0)), speed=speed):
                    live.push(s)
                live.finish()
                self.assertEqual([e for e in live.events if e[1] in ("step", "close")], [], (g, speed))
                self.assertEqual([c["why"] for c in live.summaries], ["drop"], (g, speed))
                self.assertAlmostEqual(live.summaries[0]["end_cm"] / 100, 1500, delta=60)

    def test_no_late_confirmation_after_a_gap(self):
        live, trace = self.go(gnss_off=((1400, 1700),))
        self.assertTrue(any(e[0] == "unavailable" for e in live.log))
        self.assertTrue(any(o["confirmation_unavailable"] and not o["confirmed"] for o in trace))
        for e in live.log:
            if e[0] == "confirmed":
                self.assertLessEqual(e[2] - e[1], r.lc.LATE_CM)

    def test_second_step_closes(self):
        live, _ = self.go(baro_offset=lambda d, t: 30.0 if d >= 2050 else 15.0 if d >= 2000 else 0.0)
        self.assertIn("second_step", self.closes(live))

    def test_long_distance_outage_closes(self):
        live, _ = self.go(gnss_off=((1800, 2400),))
        self.assertIn("distance_outage", self.closes(live))

    def test_wheel_lost_gnss_present(self):
        live, _ = self.go(wheel=True, change=lambda d, s: s.pop("wheel", None) if d > 2000 else None)
        self.assertEqual((self.closes(live), len(live.summaries)), ([], 1))

    def test_pause_flag(self):
        live, trace = self.go(change=lambda d, s: s.update(paused=60000 <= s["t"] < 90000))
        self.assertTrue(any(o["stopped"] for o in trace))
        self.assertTrue(all(o["vam"] is None and o["stale"] for o in trace if o["stopped"]))

    def test_stop_inside_gap_closes(self):
        live, _ = self.go(stop=(2000, 60, 0, 0), baro_off=((1950, 2050),), gnss_alt_off=((1950, 2050),))
        self.assertIn("stop_in_gap", self.closes(live))

    def test_transport_with_wheel_sensor(self):
        live, _ = self.go(stop=(2000, 120, 0, 1000), wheel=True)
        self.assertIn("transport", self.closes(live))

    def test_silent_altitude_is_stale_after_3_s(self):
        _, trace = self.go(speed=1.0, baro_off=((2000, 2010),), gnss_alt_off=((2000, 2010),))
        self.assertTrue(all(o["stale"] and o["gradient"] is None for o in trace if 2004 <= o["true"] < 2010))

    def test_barometer_appearing_later(self):
        live, _ = self.go(baro_off=((0, 1800),))
        self.assertEqual([c["to"] for c in live.changes], ["baro"])
        self.assertEqual(len(live.summaries), 1)
        self.assertTrue(live.summaries[0]["degraded"])

    def test_gnss_lost_while_barometer_is_coming_back_closes(self):
        for lost_at in (2400, 2480):
            live, _ = self.go(baro_off=((1500, 2300),), gnss_alt_off=((lost_at, 3000),))
            self.assertEqual([c["to"] for c in live.changes], ["gnss"], lost_at)
            self.assertIn("altitude_gap", self.closes(live), lost_at)

    def test_closure_does_not_shorten_windows(self):
        live, _ = self.go(baro_off=((1900, 2300),), gnss_alt_off=((1900, 2300),))
        first = live.summaries[0]
        self.assertFalse(first["end_complete"])
        self.assertGreater(first["unprocessed_cm"], 20000)
        self.assertLessEqual(first["end_cm"], 187000)       # last node 1895 m, full window up to 1870 m

    def test_distance_outage_counts_time_once(self):
        live = r.lc.Live()
        for _, s in r.replay(parts=r.L2, gnss_off=((1800, 2100),)):
            live.push(s)
        self.assertLessEqual(abs(live.moving_ms - s["t"]), 200)

    def test_gap_does_not_end_a_climb_that_goes_on(self):
        for at in (1300, 1400, 1500):
            live, trace = self.go(gnss_off=((at, at + 300),))
            self.assertTrue(all(o["active"] for o in trace if 1900 <= o["true"] <= 2900), at)

    def test_history_is_bounded(self):
        live = r.lc.Live()
        for _, s in r.replay(parts=((500, 0), (4000, 0.05), (500, 0))):
            live.push(s)
            self.assertLessEqual(len(live.det.points), r.lc.HISTORY)
        limit = r.lc.HISTORY + 30                           # plus the positions still waiting for their window
        for series in live.series.values():
            self.assertLessEqual(max(len(series.nodes), len(series.a)), limit)
            self.assertLessEqual(len(series.vam), 2 * 60 // 2 + 2)
        self.assertLessEqual(len(live.interval_ms), limit)
        live.finish()
        self.assertEqual(len(live.summaries), 1)
        self.assertAlmostEqual(live.summaries[0]["ascent"] / 100, 200, delta=3)
        self.assertAlmostEqual(live.summaries[0]["maximum"] / 100, 5, delta=0.5)

    def test_top_not_moved_by_noise_on_the_flat(self):
        live, _ = self.go(baro_noise=1.5, seed=3)
        self.assertAlmostEqual(live.summaries[0]["end_cm"] / 100, 3000, delta=150)

if __name__ == "__main__":
    if "--update-golden" in sys.argv:
        with open(GOLD, "w", encoding="utf-8") as f:
            json.dump(golden(), f, indent=1, sort_keys=True)
            f.write("\n")
    else:
        unittest.main()
