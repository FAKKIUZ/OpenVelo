"""Live climb detection without a route: PC reference of docs/architecture/climb-live-detection.md (T1.8a).
SPDX-License-Identifier: GPL-3.0-or-later

Spike on the PC: not firmware code. Feed `Live.push` with time-ordered samples, then call `Live.finish`.
Section numbers in comments refer to the specification.

Positions are ride distances in cm. The 10 m interval `k` covers k*1000..(k+1)*1000 cm; its node and every
smoothed value of the interval sit at its middle. Altitudes are integers in cm.
"""
import importlib.util
import math
import os
from bisect import bisect_right

_spec = importlib.util.spec_from_file_location("ovroute", os.path.join(os.path.dirname(__file__), "ovroute.py"))
ov = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ov)

BARO, GNSS = "baro", "gnss"
STEP = 1000                         # node interval, cm
SMOOTH = {BARO: 5000, GNSS: 20000}  # total smoothing window (2.1)
GRADIENT = {BARO: 10000, GNSS: 20000}
COMMON, COMMON_MIN = 20000, 5000    # common window of the offset series c (2.1)
PROVISIONAL = 30000
STOP_SPEED, STOP_MS, RESTART_SPEED, STALE_MS = 0.5, 3000, 0.8, 3000
GAP_CM, GAP_MS = 20000, 60000
OUTAGE_CM, OUTAGE_MS = 50000, 180000
RETURN_MS = 60000
TRANSPORT_M = 100.0
SPIKE_CM = {BARO: 400, GNSS: 1000}  # step threshold (3)
SECOND_STEP_CM = 10000
MEDIAN_MS = 3000                    # time median (3)
HISTORY = 128                       # positions kept (6)
LATE_CM = 75000                     # no confirmation past this after missing data (6)
BAND_CM, BAND_SEARCH = 100, 20000    # core of a climb for the average of the summary (6)
VAM_MS, VAM_MIN_MS = 60000, 30000


def pressure_altitude(pa):
    return 44330.0 * (1.0 - (pa / 101325.0) ** 0.190263)


def mid(k):
    return k * STEP + STEP // 2


class Series:
    """Nodes and smoothed values of one altitude source."""

    def __init__(self, name):
        self.name = name
        self.corr = 0.0             # cm, removal of stops and steps (7)
        self.recent = []            # (t_ms, m) for the time median
        self.samples = []           # (t_ms, filtered m) of the open interval
        self.clear()

    def clear(self):
        self.nodes = {}             # k -> cm
        self.a = {}                 # k -> smoothed cm
        self.vam = []               # (k, moving ms, smoothed cm), by time and not by distance
        self.held = None            # (k, cm) suspected spike
        self.next_a = None          # first interval not smoothed yet
        self.last_step_pos = None
        self.cont_ms = None         # moving time at which the current continuous block began

    def sample(self, t, metres):
        self.recent = [s for s in self.recent if s[0] > t - MEDIAN_MS] + [(t, metres)]
        values = sorted(v for _, v in self.recent)
        n = len(values)
        self.samples.append((t, (values[(n - 1) // 2] + values[n // 2]) / 2))

    def last(self):
        return max(self.nodes) if self.nodes else None

    def close_interval(self, k, moving_ms, events):
        """Interval k is behind the rider: make its node, if it has samples."""
        if not self.samples:
            return
        value = int(round(sum(v for _, v in self.samples) / len(self.samples) * 100 + self.corr))
        self.samples = []
        prev = self.last()
        if self.held:
            hk, hv = self.held
            self.held = None
            if abs(value - self.nodes[prev]) <= SPIKE_CM[self.name]:      # spike: the held node is dropped
                self._add(k, value, moving_ms)
                return
            self._step(hk, hv, k, value, moving_ms, events)
            return
        if prev is not None and abs(value - self.nodes[prev]) > SPIKE_CM[self.name]:
            if k - prev <= 2:
                self.held = (k, value)
                return
            if abs(value - self.nodes[prev]) * 10 > 4 * (k - prev) * STEP:   # not believed across a gap (7.1)
                step = value - self.nodes[prev]
                self.corr -= step
                value -= step
                events.append((self.name, "gap_step", mid(k)))
        self._add(k, value, moving_ms)

    def _step(self, hk, hv, k, value, moving_ms, events):
        """One step event, possibly spread over two nodes (3, step 3)."""
        fit = SPIKE_CM[self.name] / 4
        base = self.last()

        def slope(end):
            return (self.nodes[end] - self.nodes[end - 3]) / 3 if end - 3 in self.nodes else None

        before = slope(base - 1) if base - 1 in self.nodes else None
        if before is not None and abs(self.nodes[base] - self.nodes[base - 1] - before) > fit:
            del self.nodes[base]                                # the in-between node
            base -= 1
        s = slope(base) or 0
        step = int(round(value - self.nodes[base] - s * (k - base)))
        self.corr -= step
        events.append((self.name, "step", mid(hk)))
        self.cont_ms = None
        if abs(hv - step - self.nodes[base] - s * (hk - base)) <= fit:
            self._add(hk, hv - step, moving_ms)
        self._add(k, value - step, moving_ms)

    def _add(self, k, value, moving_ms):
        prev = self.last()
        if prev is None or k - prev > 2 or self.cont_ms is None:    # two missing nodes are a gap (3)
            self.cont_ms = moving_ms
        self.nodes[k] = value
        if self.next_a is None:
            self.next_a = k

    def forget(self, floor):
        """Bounded history (6)."""
        for values in (self.nodes, self.a):
            for k in [k for k in values if k < floor]:
                del values[k]

    def run_of(self, k, keys=None):
        """First and last node of the gap-free run that covers interval k, or None."""
        keys = sorted(self.nodes) if keys is None else keys
        i = bisect_right(keys, k)
        lo = i - 1
        if lo < 0 or (keys[lo] != k and (i >= len(keys) or keys[i] - keys[lo] > 2)):
            return None
        hi = lo
        while lo > 0 and keys[lo] - keys[lo - 1] <= 2:
            lo -= 1
        while hi + 1 < len(keys) and keys[hi + 1] - keys[hi] <= 2:
            hi += 1
        return keys[lo], keys[hi]

    def smooth(self, times):
        """Computes the smoothed values that are final. The live end is never shortened (3, step 4); a run is
        shortened at its end only once a later run shows that it was a gap."""
        if not self.nodes:
            return
        keys = sorted(self.nodes)
        last = keys[-1]
        k = self.next_a
        while k <= last:
            run = self.run_of(k, keys)
            if run is None:
                k += 1
                continue
            first, end = run
            x, half = mid(k), SMOOTH[self.name] // 2
            closed = end < last
            h = min(half, x - mid(first))
            if mid(end) < x + h:
                if not closed:
                    break
                h = mid(end) - x
            self.a[k] = window_mean(self.nodes, keys, x, h)
            self.vam.append((k, times[k], self.a[k]))
            # 60 s in use, plus the values still waiting to be processed
            self.vam = [v for v in self.vam if v[1] >= times[k] - 2 * VAM_MS]
            k += 1
        self.next_a = k


def window_mean(nodes, keys, x, h):
    """Distance-weighted mean over x-h..x+h of the polyline through the nodes `keys`."""
    def at(d):
        i = bisect_right(keys, (d - STEP // 2) / STEP)
        if i == 0:
            return nodes[keys[0]]
        if i == len(keys):
            return nodes[keys[-1]]
        a, b = keys[i - 1], keys[i]
        return nodes[a] + (nodes[b] - nodes[a]) * (d - mid(a)) / (mid(b) - mid(a))

    if h <= 0:
        return int(round(at(x)))
    lo, hi = x - h, x + h
    first = bisect_right(keys, (lo - STEP // 2) / STEP)
    last = bisect_right(keys, (hi - STEP // 2) / STEP)
    points = [lo] + [mid(k) for k in keys[first:last] if lo < mid(k) < hi] + [hi]
    values = [at(d) for d in points]
    area = sum((values[i] + values[i - 1]) * (points[i] - points[i - 1]) for i in range(1, len(points)))
    return int(round(area / (4 * h)))


class Climb:
    def __init__(self, foot):
        self.foot = self.top = foot
        self.confirmed = self.provisional = self.degraded = self.following = False
        self.maximum = None
        self.top_maximum = None     # maximum up to the top, for the summary
        self.core_foot = self.core_top = foot
        self.disturbed = self.unavailable = False


class Detector:
    """Section 6, on the processed positions in order. A point is a dict; see `Live._process`."""

    def __init__(self, params, summaries, log):
        self.p, self.summaries, self.log = params, summaries, log
        self.clear()

    def clear(self):
        self.points, self.cursor, self.floor, self.climb = [], 0, 0, None

    def add(self, point):
        self.points.append(point)
        self._run()
        while len(self.points) > HISTORY:
            if self.climb and self.points[0]["pos"] >= self.climb.top["pos"]:
                self._end("history_full")               # the top may not leave the history (6)
                self._run()
            self.points.pop(0)
            self.cursor = max(0, self.cursor - 1)

    def _run(self):
        while self.cursor < len(self.points):
            i = self.cursor
            self.cursor += 1
            self._step(i)

    def _raise_top(self, i, pt):
        """6: only nodes covered by an uphill window can become the top. False if the climb ended."""
        c = self.climb
        if not self._uphill(pt):
            return True
        low = max(c.foot["pos"], pt["pos"] - pt["window"])
        higher = [q for q in self.points[:i + 1]
                  if q["pos"] >= low and q["pos"] > c.top["pos"] and q["z"] > c.top["z"]]
        if not higher:
            return True
        q = max(higher, key=lambda m: m["z"])                   # first of the highest
        if not self._average_ok(c, q):                          # end rule 4, or cancellation
            self._end("average")
            return False
        inside = [m["max_g"] for m in self.points[:i + 1] if m["max_g"] is not None
                  and c.top["pos"] < m["pos"] <= q["pos"] and m["pos"] - m["window"] >= c.foot["pos"]]
        if c.top_maximum is not None:
            inside.append(c.top_maximum)
        c.top_maximum = max(inside, default=None)
        c.top, c.following = q, False
        c.core_top = next((m for m in self.points[:i + 1]
                           if m["pos"] > c.foot["pos"] and m["z"] >= q["z"] - BAND_CM), q)
        return True

    def _uphill(self, pt):
        return pt["g"] is not None and pt["g"] * 10000 >= self.p["min_gradient_bp"]

    def _average_ok(self, climb, pt):
        return (pt["z"] - climb.foot["z"]) * 10000 >= self.p["min_gradient_bp"] * (pt["pos"] - climb.foot["pos"])

    def _step(self, i):
        pt, c = self.points[i], self.climb
        if pt["pos"] < self.floor:
            return
        if c is None:
            if self._uphill(pt) and pt["pos"] - pt["window"] >= self.floor:
                low = [q for q in self.points[:i + 1] if q["pos"] >= pt["pos"] - pt["window"]]
                foot = min(reversed(low), key=lambda q: q["z"])
                self.climb = c = Climb(foot)
                c.disturbed = any(q["disturbed"] for q in low if q["pos"] > foot["pos"])
                self._raise_top(i, pt)
            return
        gain_pos = pt["pos"] - c.foot["pos"]
        if not c.provisional and pt["z"] <= c.foot["z"]:
            self.climb = Climb(pt)
            return
        if pt["max_g"] is not None and pt["pos"] - pt["window"] >= c.foot["pos"]:
            c.maximum = pt["max_g"] if c.maximum is None else max(c.maximum, pt["max_g"])
        c.degraded |= pt["degraded"]
        c.disturbed |= pt["disturbed"]
        if pt["z"] <= c.foot["z"] + BAND_CM and gain_pos <= BAND_SEARCH:
            c.core_foot = pt
        if c.disturbed and not c.confirmed and not c.unavailable and pt["rider"] - c.foot["pos"] > LATE_CM:
            c.unavailable = True                                # never confirmed late (6)
            self.log.append(("unavailable", c.foot["pos"], pt["rider"]))
        if not self._raise_top(i, pt):
            return
        if not c.confirmed and not self._average_ok(c, pt) and gain_pos > 0:
            self._end("cancel_average")
            return
        if c.top["z"] - pt["z"] > self.p["merge_drop_cm"]:
            self._end("drop")
            return
        # after a gap nothing is known about uphill windows until one is complete: end rules 2 and 3 wait
        known = pt["g"] is not None
        since = pt["pos"] - c.top["pos"]
        limit = max(self.p["merge_gap_min_cm"], min(self.p["merge_gap_max_cm"],
                    (c.top["pos"] - c.foot["pos"]) * self.p["merge_gap_permille"] // 1000))
        start = pt["pos"] - pt["window"]
        if self._uphill(pt) and c.top["pos"] <= start <= c.top["pos"] + limit:
            c.following = True
        elif known and c.following and not self._uphill(pt):
            self._end("stretch_over")
            return
        if known and since > limit + pt["window"] and not c.following:    # a window starting inside the limit is now known
            self._end("gap")
            return
        if not c.provisional and gain_pos >= PROVISIONAL and self._average_ok(c, pt):
            c.provisional = True
            self.log.append(("provisional", c.foot["pos"], pt["rider"]))
        if (c.provisional and not c.confirmed and not c.unavailable and gain_pos >= self.p["min_length_cm"] and self._average_ok(c, pt)
                and self._uphill(pt)):
            c.confirmed = True
            self.log.append(("confirmed", c.foot["pos"], pt["rider"]))

    def _end(self, why):
        c, self.climb = self.climb, None
        if c.confirmed:
            self._summary(c, why)
        elif c.provisional:
            self.log.append(("cancelled", c.foot["pos"], why))
        # detection restarts from the history after the top; the floor only moves forward, so this ends
        self.floor = max(self.floor, c.top["pos"]) + STEP
        self.cursor = next((i for i, q in enumerate(self.points) if q["pos"] >= self.floor), len(self.points))

    def _summary(self, c, why, pending=None):
        length, gain = c.top["pos"] - c.foot["pos"], c.top["z"] - c.foot["z"]
        core = c.core_top["pos"] - c.core_foot["pos"]
        if core <= 0:
            core, rise = length, gain
        else:
            rise = c.core_top["z"] - c.core_foot["z"]
        average = ov.round_div(rise * 10000, core) if core else 0
        category = bisect_right(self.p["category_scores"], gain)
        self.summaries.append({
            "start_cm": c.foot["pos"], "end_cm": c.top["pos"], "ascent": gain, "average": average,
            "maximum": None if c.top_maximum is None else int(round(c.top_maximum * 10000)), "category": category,
            "main": ov.is_main_climb({"category": category, "ascent": gain, "average": average}, self.p),
            "degraded": c.degraded, "why": why,
            # closed by missing data: road after the last processed position is not available (7.1)
            "end_complete": pending is None, "unprocessed_cm": pending or 0})

    def close(self, why, rider):
        """7: confirmed ends at its last known top; otherwise cancelled; the history is cleared."""
        if self.climb:
            c, self.climb = self.climb, None
            if c.confirmed:
                self._summary(c, why, max(0, rider - self.points[-1]["pos"]))
            elif c.provisional:
                self.log.append(("cancelled", c.foot["pos"], why))
        self.clear()


class Live:
    def __init__(self, params=None):
        self.p = params or ov.make_climb_params()
        self.summaries, self.log, self.events, self.changes = [], [], [], []
        self.det = Detector(self.p, self.summaries, self.log)
        self.series = {BARO: Series(BARO), GNSS: Series(GNSS)}
        self.t = None
        self.dist = 0.0             # cm
        self.moving_ms = 0
        self.interval = 0
        self.interval_ms = {}       # interval -> moving time when the rider passed its middle
        self.speed = {}             # source -> (t, m/s)
        self.fix = None             # (t, x, y, dist)
        self.fix_moving_ms = 0
        self.outage_since = None
        self.stopped = False
        self.slow_since = None
        self.stop_ref = None        # (altitudes by source, position)
        self.restart = None         # {"t": ..., source: [samples]}
        self.alt_ms = {}            # source -> moving time of its last node
        self.sample_t = {}          # source -> time of its last altitude sample
        self.started_ms = 0
        self.source_degraded = False
        self._reset_source()

    def _reset_source(self):
        self.source, self.k = None, {BARO: 0.0, GNSS: 0.0}
        self.done = None            # last processed interval

    # ------------------------------------------------------------------------------------------------ samples
    def push(self, s):
        """s: dict with t (ms) and, only when new at that instant, pressure (Pa), gnss_alt (m), fix (0, 2, 3),
        gnss_speed (m/s), pos (x, y in m), wheel (m/s). `paused` is the recorder state."""
        t = s["t"]
        dt = 0 if self.t is None else t - self.t
        self.t = t
        if "wheel" in s:
            self.speed["wheel"] = (t, s["wheel"])
        if "gnss_speed" in s and s.get("fix", 0) >= 2:
            self.speed["gnss"] = (t, s["gnss_speed"])
        speed = None
        for name in ("wheel", "gnss"):
            if name in self.speed and t - self.speed[name][0] < STALE_MS:
                speed = self.speed[name][1]
                break
        pos = s.get("pos") if s.get("fix", 0) >= 2 else None

        if speed is None:
            if self.outage_since is None and self.speed:
                self.outage_since = max(v[0] for v in self.speed.values())
            self._feed(s, t)
            return
        if self.outage_since is not None:
            if not self._end_outage(t, pos):
                return
        self._motion(t, speed, s.get("paused", False), pos)
        if not self.stopped:
            self.dist += speed * dt / 10.0
            if speed >= STOP_SPEED:
                self.moving_ms += dt
        if pos is not None:
            self.fix = (t, pos[0], pos[1], self.dist)
            self.fix_moving_ms = self.moving_ms
        self._feed(s, t)
        if not self.stopped and speed >= STOP_SPEED:
            self._advance()

    def _end_outage(self, t, pos):
        """7.3: distance = straight line between the fixes. Returns False while there is no position yet."""
        if self.fix is None:
            self.outage_since = None
            return True
        if pos is None:
            return False
        chord = math.hypot(pos[0] - self.fix[1], pos[1] - self.fix[2]) * 100
        duration = t - self.fix[0]
        self.outage_since = None
        self.moving_ms = self.fix_moving_ms + duration    # replaces what was counted while the speed was held
        start = self.fix[3]
        self.dist = max(self.dist, start + chord)
        if chord > OUTAGE_CM or duration > OUTAGE_MS:
            self.interval = int(self.dist // STEP)
            self._close("distance_outage")
            return True
        # the stretch is a gap, even with altitude samples
        for series in self.series.values():
            series.samples = []
            for k in [k for k in series.nodes if mid(k) > start and (series.name != self.source or self.done is None
                                                                    or k > self.done)]:
                del series.nodes[k]
        self.interval = int(self.dist // STEP)
        self.source_degraded = True
        self.events.append(("distance", "outage_bridged", int(chord)))
        return True

    def _motion(self, t, speed, paused, pos):
        if not self.stopped:
            if speed < STOP_SPEED:
                if self.slow_since is None:
                    self.slow_since = t
            else:
                self.slow_since = None
            if paused or (self.slow_since is not None and t - self.slow_since >= STOP_MS):
                onset = self.slow_since if self.slow_since is not None else t
                ref = {}
                for name, series in self.series.items():
                    before = [v for st, v in series.samples if st < onset]
                    series.samples = [x for x in series.samples if x[0] < onset]
                    if before:
                        ref[name] = before[-1]
                    elif series.nodes:
                        ref[name] = (series.nodes[series.last()] - series.corr) / 100
                self.stopped = True
                self.stop_ref = (ref, (self.fix[1], self.fix[2]) if self.fix else None)
                if self.source and self._gap_open():
                    self._close("stop_in_gap")          # drift and climbing cannot be told apart (7.1)
        elif speed > RESTART_SPEED and not paused:
            self.stopped, self.slow_since = False, None
            ref, where = self.stop_ref
            if pos is None and self.fix and t - self.fix[0] < STALE_MS:
                pos = (self.fix[1], self.fix[2])
            if where and pos and math.hypot(pos[0] - where[0], pos[1] - where[1]) > TRANSPORT_M:
                self._close("transport")
            else:
                self.restart = {"t": t, "ref": ref, BARO: [], GNSS: []}
            for series in self.series.values():
                series.recent = []

    def _feed(self, s, t):
        values = {}
        if "pressure" in s:
            values[BARO] = pressure_altitude(s["pressure"])
        if "gnss_alt" in s and s.get("fix", 0) == 3:
            values[GNSS] = s["gnss_alt"]
        if self.stopped:
            return
        r = self.restart
        if r is not None:                               # 7.2: altitude after restart from its first full 1 s
            for name, v in values.items():
                r[name].append((t, v))
            if t - r["t"] < 1000:
                return
            for name, series in self.series.items():
                if r[name] and name in r["ref"]:
                    series.corr -= (sum(v for _, v in r[name]) / len(r[name]) - r["ref"][name]) * 100
                for st, v in r[name]:
                    series.sample(st, v)
            self.restart = None
            return
        for name, v in values.items():
            self.series[name].sample(t, v)
            self.sample_t[name] = t

    # ------------------------------------------------------------------------------------------------ positions
    def _advance(self):
        new = int(self.dist // STEP)
        if new <= self.interval or self.restart is not None:
            return
        events = []
        for name, series in self.series.items():
            before = series.last()
            series.close_interval(self.interval, self.moving_ms, events)
            if series.last() != before:
                self.alt_ms[name] = self.moving_ms
        self.interval_ms[self.interval] = self.moving_ms
        for k in range(self.interval + 1, new):
            self.interval_ms[k] = self.moving_ms
        self.interval = new
        for name, what, where in events:
            self.events.append((name, what, where))
            if name != self.source:
                continue
            self.source_degraded = True
            series = self.series[name]
            if what == "step":
                if series.last_step_pos is not None and where - series.last_step_pos <= SECOND_STEP_CM:
                    self._close("second_step")
                    return
                series.last_step_pos = where
        self._choose_source()
        if self.source is None:
            return
        self._gaps_and_changes()
        if self.source is not None:
            self._process()

    def _choose_source(self):
        if self.source is not None:
            return
        if self.series[BARO].nodes:
            self.source = BARO
        elif self.series[GNSS].nodes and self.moving_ms - self.started_ms >= STALE_MS:
            self.source = GNSS

    def _missing(self, name):
        """(cm, moving ms) ridden since the last node of a source."""
        series = self.series[name]
        if not series.nodes:
            return None
        return (self.interval - 1 - series.last()) * STEP, self.moving_ms - self.alt_ms[name]

    def _gap_open(self):
        series = self.series[self.source]
        return bool(series.nodes) and self.interval - 1 - series.last() >= 2

    def _gaps_and_changes(self):
        cm, ms = self._missing(self.source)
        if cm > GAP_CM or ms > GAP_MS:
            gnss = self._missing(GNSS)
            usable = self.source == BARO and gnss is not None and gnss[0] <= GAP_CM and gnss[1] <= GAP_MS
            if usable and self._change(GNSS):
                return
            self._close("altitude_gap")        # also GNSS lost while the barometer is coming back (2.1)
            return
        if self.source == GNSS:
            baro = self.series[BARO]
            cont = baro.cont_ms
            alive = self._missing(BARO) is not None and self.interval - 1 - baro.last() < 2
            if alive and cont is not None and self.moving_ms - cont >= RETURN_MS:
                self._change(BARO, need=COMMON)

    def _common(self, a, b, limit):
        """Latest interval <= limit with a common window, as wide as possible: (k, c_a, c_b) or None."""
        sa, sb = self.series[a], self.series[b]
        keys = sorted(set(sa.nodes) & set(sb.nodes))
        if not keys:
            return None
        for half in range(COMMON // 2, COMMON_MIN // 2 - 1, -STEP // 2):
            for k in range(min(limit, keys[-1]), keys[0] - 1, -1):
                if limit - k > COMMON // STEP:
                    break
                run = sa.run_of(k, keys)
                if run and mid(k) - mid(run[0]) >= half and mid(run[1]) - mid(k) >= half:
                    return k, window_mean(sa.nodes, keys, mid(k), half), window_mean(sb.nodes, keys, mid(k), half), 2 * half
        return None

    def _change(self, new, need=COMMON_MIN):
        """2.1: K_B = K_A + c_A(x_c) - c_B(x_c); positions after x_h come from B."""
        old = self.source
        self.series[new].smooth(self.interval_ms)
        x_h = self.done
        if x_h is None:
            x_h = self.series[old].last()
        found = self._common(old, new, x_h)
        if found is None or found[3] < need or x_h not in self.series[new].nodes and x_h not in self.series[new].a:
            return False
        x_c, c_old, c_new, width = found
        step = None
        if x_h in self.series[new].a and x_h in self.series[old].a:
            step = (self.series[new].a[x_h] + self.k[old] + c_old - c_new) - (self.series[old].a[x_h] + self.k[old])
        self.k[new] = self.k[old] + c_old - c_new
        self.source = new
        self.changes.append({"to": new, "x_c": mid(x_c), "x_h": mid(x_h), "step": step, "window": width,
                             "rider": int(self.dist), "a_new_ready": step is not None,
                             "old_a": self.series[old].a.get(x_h), "old_k": self.k[old]})
        return True

    def _process(self):
        name = self.source
        series = self.series[name]
        for s in self.series.values():
            s.smooth(self.interval_ms)
        if not series.a:
            return
        for k in sorted(k for k in series.a if self.done is None or k > self.done):
            if self.source != name:
                break
            for change in self.changes:         # step measured when the new source reaches x_h only later
                if change["step"] is None and mid(k) > change["x_h"] and change["to"] == name:
                    j = (change["x_h"] - STEP // 2) // STEP
                    if j in series.a and change["old_a"] is not None:
                        change["step"] = series.a[j] + self.k[name] - change["old_a"] - change["old_k"]
            self.done = k
            self.det.add(self._point(series, k))
        if self.done is not None:
            floor = self.done - HISTORY
            for s in self.series.values():
                s.forget(floor)
            for k in [k for k in self.interval_ms if k < floor]:
                del self.interval_ms[k]

    def _gradient(self, series, k, window):
        n = window // STEP
        if k - n not in series.a or any(j not in series.a for j in range(k - n, k)):
            return None
        return (series.a[k] - series.a[k - n]) / window

    def _point(self, series, k):
        name = series.name
        window = GRADIENT[name] if name == GNSS else self.p["window_cm"]
        g = self._gradient(series, k, window)
        passed = self.interval_ms.get(k, self.moving_ms)
        vam, first, expected = None, None, k
        for j, ms, a in reversed(series.vam):                   # back from k, without crossing a gap
            if j > k:
                continue
            if j != expected or passed - ms > VAM_MS:
                break
            first, expected = (ms, a), j - 1
        if first and passed - first[0] >= VAM_MIN_MS:
            vam = (series.a[k] - first[1]) / 100 / ((passed - first[0]) / 1000)
        degraded = name == GNSS or self.source_degraded or k - 1 not in series.a and self.done is not None \
            and bool(self.det.points)
        last = self.det.points[-1] if self.det.points else None
        disturbed = bool(last) and (self.source_degraded or last["source"] != name or mid(k) - last["pos"] > STEP)
        self.source_degraded = False
        return {"disturbed": disturbed, "pos": mid(k), "z": int(round(series.a[k] + self.k[name])), "g": g, "window": window,
                "max_g": g if name == BARO else None, "vam": vam, "ms": passed, "source": name,
                "rider": int(self.dist), "degraded": bool(degraded)}

    def _close(self, why):
        self.events.append(("climb", "close", why))
        self.det.close(why, int(self.dist))
        for series in self.series.values():
            series.clear()
            series.samples, series.recent = [], []
        self._reset_source()
        self.started_ms = self.moving_ms
        self.source_degraded = False

    def finish(self):
        """End of the replay: pending positions stay unprocessed (2.1); an open confirmed climb is summarised."""
        self.det.close("end_of_ride", int(self.dist))

    # ------------------------------------------------------------------------------------------------ output
    def output(self):
        """Values as a display would get them now. None = invalid."""
        c = self.det.climb
        shown = c is not None and c.provisional
        pt = self.det.points[-1] if self.det.points else None
        gap = self.source is None or self._gap_open() or self.outage_since is not None
        # waiting for the window of a new source counts as a gap (2.1)
        waiting = bool(self.changes) and pt is not None and pt["source"] != self.source
        old = self.source is not None and self.t - self.sample_t.get(self.source, -STALE_MS) >= STALE_MS
        live = pt is not None and not gap and not waiting and (self.stopped or not old)
        out = {"active": shown, "confirmed": shown and c.confirmed,
               "confirmation_unavailable": shown and c.unavailable, "source": self.source, "stale": self.stopped or not live,
               "gradient": pt["g"] if live else None, "vam": pt["vam"] if live and not self.stopped else None,
               "distance": None, "ascent": None, "average": None, "maximum": None, "climb_vam": None,
               "degraded": False, "position": pt["pos"] if pt else None, "rider": int(self.dist)}
        if shown and pt:
            length, gain = pt["pos"] - c.foot["pos"], pt["z"] - c.foot["z"]
            time = pt["ms"] - c.foot["ms"]
            out.update(distance=int(self.dist) - c.foot["pos"], ascent=gain, maximum=c.maximum,
                       average=gain / length if length > 0 else None,
                       climb_vam=gain / 100 / (time / 1000) if time > 0 and not self.stopped else None,
                       degraded=c.degraded or self.source == GNSS)
        return out
