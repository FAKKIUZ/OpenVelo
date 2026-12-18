#!/usr/bin/env python3
"""Reference generator and verifier of `.ovroute` v1. SPDX-License-Identifier: GPL-3.0-or-later

Specification: docs/architecture/ovroute-format.md (section numbers below refer to it).
Integer arithmetic only: same input, parameters and generator version give the same bytes.
PC only; standard library only; never touches a device.

Usage:
    ovroute.py build IN.gpx OUT.ovroute [--simplify-h-cm N] [--simplify-v-cm N]
                                        [--smooth-window-cm N] [--ascent-hysteresis-cm N]
                                        [--profile PROFILE.json]   climb parameters (climb-detection.md)
    ovroute.py verify FILE.ovroute
"""
import argparse
import hashlib
import json
import math
import re
import struct
import sys
import zlib
from bisect import bisect_left, bisect_right
from decimal import ROUND_HALF_UP, Decimal
from xml.parsers import expat

GENERATOR_VERSION = (1, 2, 0)

MAGIC = b"OVROUTE\0"
HEADER_SIZE, ENTRY_SIZE, BLOCK_POINTS = 128, 32, 256
NONE_REF, ELE_UNKNOWN = 0xFFFFFFFF, -0x80000000
LAT_MAX, LON_MAX, LON_TURN = 900000000, 1800000000, 3600000000
ELE_MIN, ELE_MAX = -50000, 900000
SUBDIVIDE, CHUNK_POINTS = 1000000, 10000
U32_MAX = 0xFFFFFFFF
REQUIRED = 1

POINTS, BLOCKS, TURNS, CLIMBS, STRINGS, BREAKS, WAYPOINTS = range(1, 8)
RECORD = {POINTS: 16, BLOCKS: 24, TURNS: 24, CLIMBS: 40, STRINGS: 1, BREAKS: 4, WAYPOINTS: 32}
MANDATORY = (POINTS, BLOCKS, WAYPOINTS)

# One table for every limit of sections 3 and 7.2, so that tests can lower or raise one.
LIMITS = {
    "file": 4194304, "sections": 16,
    POINTS: 200000, BLOCKS: 782, TURNS: 8192, CLIMBS: 512, STRINGS: 524288, BREAKS: 4096, WAYPOINTS: 4096,
    "string": 128, "description": 1024,
    "gpx_size": 64 * 1024 * 1024, "input_points": 2000000, "input_waypoints": 4096, "depth": 32, "value": 65536, "attributes": 64,
}
PARAMS = {  # name: (default, minimum, maximum); defaults are provisional (section 7.5)
    "simplify_h_cm": (300, 1, 10000),
    "simplify_v_cm": (200, 1, 10000),
    "smooth_window_cm": (5000, 0, 100000),
    "ascent_hysteresis_cm": (200, 0, 10000),
}
K = 4775792331  # centimetres per 1e-7 degree, Q32
# climb-detection.md, all provisional. name: (profile key, scale to the integer unit, default, minimum, maximum)
CLIMB_PARAMS = {
    "min_length_cm": ("min_length_m", 100, 50000, 10000, 10000000),
    "min_gradient_bp": ("min_average_gradient", 10000, 300, 100, 3000),     # 0.01 %
    "merge_gap_min_cm": ("merge_gap_min_m", 100, 20000, 0, 500000),
    "merge_gap_max_cm": ("merge_gap_max_m", 100, 50000, 0, 500000),
    "merge_gap_permille": ("merge_gap_ratio", 1000, 500, 0, 1000),
    "merge_drop_cm": ("merge_max_drop_m", 100, 1000, 0, 20000),
    "window_cm": ("gradient_window_m", 100, 10000, 2000, 100000),
    "smoothing_cm": ("smoothing_window_m", 100, 5000, 0, 100000),
    "main_min_ascent_cm": ("main_min_ascent_m", 100, 3500, 0, 100000),
    "main_min_gradient_bp": ("main_min_average_gradient", 10000, 600, 0, 3000),
}
CATEGORY_SCORES = (8000, 16000, 32000, 64000, 80000)   # lowest score of categories 4, 3, 2, 1, HC (codes 1..5)
CLIMB_GRID_CM = 1000    # largest spacing of the points on which climbs are searched


class RouteError(Exception):
    """The input or the file is refused."""


# ---------------------------------------------------------------------------------------------------- geometry (7.3)
def round_div(a, b):
    """Divide and round half away from zero; b > 0."""
    q = (2 * abs(a) + b) // (2 * b)
    return q if a >= 0 else -q


def wrap_dlon(d):
    if d > LON_MAX:
        return d - LON_TURN
    if d <= -LON_MAX:
        return d + LON_TURN
    return d


def wrap_lon(lon):
    if lon > LON_MAX:
        return lon - LON_TURN
    if lon < -LON_MAX:
        return lon + LON_TURN
    return lon


def cos_q30(lat):
    x = (abs(lat) * 8048910509) >> 32
    x2 = (x * x) >> 30
    t = 1 << 30
    for d in (240, 182, 132, 90, 56, 30, 12, 2):
        t = (1 << 30) - ((x2 * t) >> 30) // d
    return max(t, 0)


def piece_cm(lat1, lon1, lat2, lon2):
    dlat = lat2 - lat1
    dlon = wrap_dlon(lon2 - lon1)
    dx = (abs(dlon) * cos_q30((lat1 + lat2) // 2)) >> 30
    s = dx * dx + dlat * dlat
    k = 16
    while s > ((1 << 64) - 1) >> k:
        k -= 2
    f = k // 2
    length = math.isqrt(s << k)
    v = length + ((length * (K - (1 << 32))) >> 32)
    return (v + ((1 << f) >> 1)) >> f


def subdivide(lat1, lon1, lat2, lon2):
    """Points to insert between two consecutive input points."""
    dlat = lat2 - lat1
    dlon = wrap_dlon(lon2 - lon1)
    n = (max(abs(dlat), abs(dlon)) + SUBDIVIDE - 1) // SUBDIVIDE
    return [(lat1 + round_div(dlat * i, n), wrap_lon(lon1 + round_div(dlon * i, n))) for i in range(1, n)]


# ------------------------------------------------------------------------------------------------------- GPX (7.2)
_DECIMAL = re.compile(r"([+-]?)([0-9]+)(?:\.([0-9]+))?\Z")


def parse_decimal(text, digits, low, high, what):
    """Decimal text to an integer scaled by 10**digits, rounded half away from zero."""
    m = _DECIMAL.match(text.strip(" \t\r\n"))
    if not m:
        raise RouteError("bad number in %s" % what)
    sign, whole, frac = m.group(1), m.group(2).lstrip("0"), m.group(3) or ""
    if len(whole) > 10:
        raise RouteError("%s out of range" % what)
    padded = frac[:digits + 1].ljust(digits + 1, "0")
    value = int(whole or "0") * 10 ** digits + int(padded[:digits] or "0") + (padded[digits] >= "5")
    if sign == "-":
        value = -value
    if not low <= value <= high:
        raise RouteError("%s out of range" % what)
    return value


def clean_text(text, limit, keep_lf, warnings, what):
    """Control characters become spaces; cut at a character boundary; empty is none."""
    if text is None:
        return None
    text = "".join(" " if (ord(c) < 32 or 127 <= ord(c) <= 159) and not (keep_lf and c == "\n") else c
                   for c in text)
    raw = text.encode("utf-8")
    if len(raw) > limit:
        warnings.append("%s cut to %d bytes" % (what, limit))
        text = raw[:limit].decode("utf-8", "ignore")
    return text or None


# elements whose text is read, by their path below <gpx>: they hold text only
_FIELDS = frozenset(
    [("trk", "trkseg", "trkpt", "ele"), ("rte", "rtept", "ele"), ("trk", "name"), ("rte", "name")] +
    [("wpt", k) for k in ("ele", "name", "desc", "cmt", "type", "sym")])


class _Gpx:
    """Streaming collector. Only elements at their GPX position count; extensions are ignored."""

    def __init__(self):
        self.stack, self.text = [], []
        self.trk, self.rte = [], []          # segments: lists of [lat, lon, ele]
        self.names = {}
        self.waypoints = []
        self.point = self.wpt = None
        self.npoints = 0

    def start(self, name, attrs):
        name = name.rsplit(":", 1)[-1]
        if len(self.stack) >= LIMITS["depth"]:
            raise RouteError("XML nested too deeply")
        if tuple(self.stack[1:]) in _FIELDS:
            raise RouteError("element inside a text field")
        if len(attrs) > LIMITS["attributes"]:
            raise RouteError("too many attributes")
        if any(len(v.encode("utf-8")) > LIMITS["value"] for v in attrs.values()):
            raise RouteError("attribute value too long")
        if not self.stack and name != "gpx":
            raise RouteError("not a GPX document")
        self.stack.append(name)
        self.text.append([[], 0])
        path = tuple(self.stack[1:])
        if path == ("trk", "trkseg"):
            self.trk.append([])
        elif path == ("rte",):
            self.rte.append([])
        elif path in (("trk", "trkseg", "trkpt"), ("rte", "rtept")):
            self.npoints += 1
            if self.npoints > LIMITS["input_points"]:
                raise RouteError("too many input points")
            self.point = self.position(attrs) + [ELE_UNKNOWN]
        elif path == ("wpt",):
            if len(self.waypoints) >= LIMITS["input_waypoints"]:
                raise RouteError("too many waypoints")
            self.wpt = {"pos": self.position(attrs), "ele": ELE_UNKNOWN}

    @staticmethod
    def position(attrs):
        if "lat" not in attrs or "lon" not in attrs:
            raise RouteError("point without lat/lon")
        return [parse_decimal(attrs["lat"], 7, -LAT_MAX, LAT_MAX, "latitude"),
                parse_decimal(attrs["lon"], 7, -LON_MAX, LON_MAX, "longitude")]

    def chars(self, data):
        if not self.stack:
            return
        cell = self.text[-1]
        cell[1] += len(data.encode("utf-8"))
        if cell[1] > LIMITS["value"]:
            raise RouteError("text value too long")
        cell[0].append(data)

    def end(self, _name):
        path = tuple(self.stack[1:])
        text = "".join(self.text.pop()[0])
        self.stack.pop()
        if path == ("trk", "trkseg", "trkpt"):
            self.trk[-1].append(self.point)
        elif path == ("rte", "rtept"):
            self.rte[-1].append(self.point)
        elif path in (("trk", "trkseg", "trkpt", "ele"), ("rte", "rtept", "ele")):
            self.point[2] = parse_decimal(text, 2, ELE_MIN, ELE_MAX, "elevation")
        elif path in (("trk", "name"), ("rte", "name")):
            self.names.setdefault(path[0], text)
        elif path == ("wpt",):
            self.waypoints.append(self.wpt)
        elif len(path) == 2 and path[0] == "wpt":
            if path[1] == "ele":
                self.wpt["ele"] = parse_decimal(text, 2, ELE_MIN, ELE_MAX, "elevation")
            elif path[1] in ("name", "desc", "cmt", "type", "sym"):
                self.wpt.setdefault(path[1], text)


def _forbid(*_):
    raise RouteError("DOCTYPE and entity declarations are not allowed")


def parse_gpx(data):
    """-> (segments, name, waypoints, warnings). Segments are non-empty, without consecutive repeats."""
    if len(data) > LIMITS["gpx_size"]:
        raise RouteError("GPX file too large")
    g = _Gpx()
    p = expat.ParserCreate()
    p.buffer_text = False
    p.StartElementHandler, p.EndElementHandler, p.CharacterDataHandler = g.start, g.end, g.chars
    p.StartDoctypeDeclHandler = p.EntityDeclHandler = _forbid
    try:
        p.Parse(data, True)
    except expat.ExpatError as e:
        raise RouteError("bad XML: %s" % e) from None
    except (LookupError, ValueError) as e:
        raise RouteError("bad XML encoding: %s" % e) from None
    source = g.trk if any(g.trk) else g.rte
    segments = []
    for seg in source:
        kept = []
        for pt in seg:
            if not kept or kept[-1][:2] != pt[:2]:
                kept.append(pt)
        if kept:
            segments.append(kept)
    if sum(map(len, segments)) < 2:
        raise RouteError("fewer than 2 points")
    warnings = []
    name = clean_text(g.names.get("trk", g.names.get("rte")), LIMITS["string"], False, warnings, "route name")
    waypoints = []
    for i, w in enumerate(g.waypoints):
        what = "waypoint %d " % i
        waypoints.append({
            "lat": w["pos"][0], "lon": w["pos"][1], "ele": w["ele"],
            "name": clean_text(w.get("name"), LIMITS["string"], False, warnings, what + "name"),
            "desc": clean_text(w.get("desc") or w.get("cmt"), LIMITS["description"], True, warnings,
                               what + "description"),
            "type": clean_text(w.get("type"), LIMITS["string"], False, warnings, what + "type"),
            "sym": clean_text(w.get("sym"), LIMITS["string"], False, warnings, what + "symbol"),
        })
    return segments, name, waypoints, warnings


# ---------------------------------------------------------------------------------------- dense route (7.3, 7.4)
def _too_many():
    return RouteError("the route needs more than %d points, the format holds %d: raise a tolerance or split the route"
                      % (LIMITS[POINTS], LIMITS[POINTS]))


def densify(segments):
    """-> list of segments of [lat, lon, dist, ele, inserted]. Both limits count all segments together."""
    total, out, count, inserted = 0, [], 0, 0
    for seg in segments:
        dense = []
        for lat, lon, ele in seg:
            if dense:
                prev = dense[-1]
                chain = subdivide(prev[0], prev[1], lat, lon)
                inserted += len(chain)
                count += len(chain)
                if inserted > LIMITS[POINTS]:       # inserted points are always kept in the file
                    raise _too_many()
                if count >= LIMITS["input_points"]:
                    raise RouteError("too many points after subdivision")
                for ins in chain:
                    last = dense[-1]
                    total += piece_cm(last[0], last[1], ins[0], ins[1])
                    dense.append([ins[0], ins[1], total, ELE_UNKNOWN, True])
                total += piece_cm(dense[-1][0], dense[-1][1], lat, lon)
                if total > U32_MAX:
                    raise RouteError("route too long for the format")
            dense.append([lat, lon, total, ele, False])
            count += 1
            if count > LIMITS["input_points"]:
                raise RouteError("too many points after subdivision")
        out.append(dense)
    return out


def interpolate(seg):
    prev = None
    for i, p in enumerate(seg):
        if p[3] == ELE_UNKNOWN:
            continue
        if prev is not None and i > prev + 1:
            a, da, span = seg[prev][3], seg[prev][2], p[2] - seg[prev][2]
            for q in seg[prev + 1:i]:
                q[3] = a + round_div((p[3] - a) * (q[2] - da), span) if span else a
        prev = i


def smooth(seg, window):
    known = [p for p in seg if p[3] != ELE_UNKNOWN]
    dist = [p[2] for p in known]
    prefix = [0]
    for p in known:
        prefix.append(prefix[-1] + p[3])
    half = window // 2          # |d_j - d_i| <= window / 2 with integer distances
    values = []
    for d in dist:
        lo, hi = bisect_left(dist, d - half), bisect_right(dist, d + half)
        values.append(round_div(prefix[hi] - prefix[lo], hi - lo))
    for p, v in zip(known, values):
        p[3] = v


def ascent_descent(segments, hysteresis):
    up = down = 0
    for seg in segments:
        ref = None
        for p in seg:
            v = p[3]
            if v == ELE_UNKNOWN:
                continue
            if ref is None:
                ref = v
            elif abs(v - ref) >= hysteresis:
                if v > ref:
                    up += v - ref
                else:
                    down += ref - v
                ref = v
    if up > U32_MAX or down > U32_MAX:
        raise RouteError("ascent total too large")
    return up, down


# ----------------------------------------------------------------------------------------- climbs (climb-detection.md)
def make_climb_params(overrides=None):
    """`overrides` uses the internal integer names; `category_scores` is a list of 5 increasing integers."""
    params = {k: v[2] for k, v in CLIMB_PARAMS.items()}
    params["category_scores"] = CATEGORY_SCORES
    for key, value in (overrides or {}).items():
        if key == "category_scores":
            ok = (len(value) == len(CATEGORY_SCORES) and all(isinstance(v, int) and v > 0 for v in value)
                  and all(a < b for a, b in zip(value, value[1:])))
        else:
            ok = (key in CLIMB_PARAMS and isinstance(value, int)
                  and CLIMB_PARAMS[key][3] <= value <= CLIMB_PARAMS[key][4])
        if not ok:
            raise RouteError("climb parameter %s out of range" % key)
        params[key] = value
    if params["merge_gap_min_cm"] > params["merge_gap_max_cm"]:
        raise RouteError("climb merge gap minimum is larger than the maximum")
    return params


def climb_params_from_profile(data):
    """Bytes of an `openvelo.profile` file -> overrides for `make_climb_params`. Other fields are not read here."""
    try:
        profile = json.loads(data.decode("utf-8"), parse_float=Decimal)
        if profile["format"] != "openvelo.profile" or profile["version"] != 1:
            raise RouteError("not an openvelo.profile v1 file")
        climbs = profile.get("climbs", {})
        by_key = {v[0]: (k, v[1]) for k, v in CLIMB_PARAMS.items()}
        out = {}
        for key, value in climbs.items():
            if key == "category_scores":
                out[key] = tuple(value)
            elif key in by_key and type(value) in (int, Decimal):
                name, scale = by_key[key]
                out[name] = int((value * scale).to_integral_value(ROUND_HALF_UP) if isinstance(value, Decimal)
                                else value * scale)
            else:
                raise RouteError("unknown or non-numeric climb parameter %s" % key)
    except (ValueError, KeyError, TypeError, AttributeError, ArithmeticError) as e:
        raise RouteError("bad profile: %s" % e) from None
    make_climb_params(out)
    return out


def _elevation_at(dist, ele, d):
    """Linear interpolation of the profile at distance d, inside dist[0]..dist[-1]."""
    i = bisect_left(dist, d)
    if dist[i] == d:
        return ele[i]
    return ele[i - 1] + round_div((ele[i] - ele[i - 1]) * (d - dist[i - 1]), dist[i] - dist[i - 1])


def _windows(dist, low, high, window):
    """Window starts in [low, high - window] where the window gradient can change slope."""
    last = high - window
    first, stop = bisect_left(dist, low), bisect_right(dist, high)
    starts = {d for i in range(first, stop) for d in (dist[i], dist[i] - window) if low <= d <= last}
    if low <= last:
        starts.update((low, last))
    return sorted(starts)


def _climb_profile(dist, ele, window):
    """One run of known elevation (distances increasing) -> the profile used to search climbs.

    Positions: the input points, with every longer piece cut at most CLIMB_GRID_CM apart. Value: exact mean of the
    polyline through the input points over a window centred on the position, shortened symmetrically at the ends of
    the run; one rounding. It does not depend on how densely a given polyline is sampled."""
    grid = []
    for a, b in zip(dist, dist[1:]):
        n = (b - a + CLIMB_GRID_CM - 1) // CLIMB_GRID_CM
        grid += [a + (b - a) * k // n for k in range(n)]
    grid.append(dist[-1])
    area = [0]                              # twice the area under the polyline, up to each input point
    for i in range(1, len(dist)):
        area.append(area[-1] + (ele[i] + ele[i - 1]) * (dist[i] - dist[i - 1]))

    def twice_area(x):
        """Up to x, as (numerator, denominator)."""
        i = max(1, min(bisect_right(dist, x), len(dist) - 1))
        piece, part, rise = dist[i] - dist[i - 1], x - dist[i - 1], ele[i] - ele[i - 1]
        return (area[i - 1] + 2 * ele[i - 1] * part) * piece + rise * part * part, piece

    values = []
    for x in grid:
        half = min(window // 2, x - dist[0], dist[-1] - x)
        if half <= 0:
            values.append(_elevation_at(dist, ele, x))
            continue
        p1, q1 = twice_area(x - half)
        p2, q2 = twice_area(x + half)
        values.append(round_div(p2 * q1 - p1 * q2, 4 * half * q1 * q2))
    return grid, values


def _climbs_in_run(dist, ele, p):
    """One climb profile -> list of (start, end) indices, in order, not overlapping."""
    window, gradient = p["window_cm"], p["min_gradient_bp"]
    ranges = []
    for a in _windows(dist, dist[0], dist[-1], window):
        if (_elevation_at(dist, ele, a + window) - _elevation_at(dist, ele, a)) * 10000 < gradient * window:
            continue
        lo, hi = bisect_right(dist, a) - 1, bisect_left(dist, a + window)
        if ranges and lo <= ranges[-1][1]:
            ranges[-1][1] = max(ranges[-1][1], hi)
        else:
            ranges.append([lo, hi])

    found = []
    for lo, hi in ranges:       # trim: first highest point, then the last lowest point before it
        end = max(range(lo, hi + 1), key=lambda i: (ele[i], -i))
        start = min(range(lo, end + 1), key=lambda i: (ele[i], -i))
        if start < end:
            found.append((start, end))

    def gap_if_mergeable(first, second):
        (s1, e1), (s2, e2) = first, second
        gap = dist[s2] - dist[e1]
        shorter = min(dist[e1] - dist[s1], dist[e2] - dist[s2])
        limit = max(p["merge_gap_min_cm"], min(p["merge_gap_max_cm"], shorter * p["merge_gap_permille"] // 1000))
        if (gap <= limit and ele[e2] > ele[e1] and ele[e1] - min(ele[e1:s2 + 1]) <= p["merge_drop_cm"]
                and (ele[e2] - ele[s1]) * 10000 >= gradient * (dist[e2] - dist[s1])):
            return gap
        return None

    while True:                 # shortest gap first; of equal gaps, the first along the route
        candidates = [(gap, i) for i, gap in enumerate(map(gap_if_mergeable, found, found[1:])) if gap is not None]
        if not candidates:
            break
        i = min(candidates)[1]
        found[i:i + 2] = [(found[i][0], found[i + 1][1])]

    return [(s, e) for s, e in found
            if dist[e] - dist[s] >= p["min_length_cm"] and (ele[e] - ele[s]) * 10000 >= gradient * (dist[e] - dist[s])]


def detect_climbs(distances, elevations, p):
    """One track segment (distance and interpolated, **unsmoothed** elevation, before simplification) -> climbs.
    Their ends are distances (`start_cm`, `end_cm`), which can fall between two input points."""
    out, n, i = [], len(distances), 0
    while i < n:
        if elevations[i] == ELE_UNKNOWN:
            i += 1
            continue
        j = i
        while j < n and elevations[j] != ELE_UNKNOWN:
            j += 1
        dist, ele = [], []                  # one point per distance
        for k in range(i, j):
            if not dist or distances[k] > dist[-1]:
                dist.append(distances[k])
                ele.append(elevations[k])
        i = j
        if len(dist) < 2:
            continue
        dist, ele = _climb_profile(dist, ele, p["smoothing_cm"])
        for s, e in _climbs_in_run(dist, ele, p):
            length, gain = dist[e] - dist[s], ele[e] - ele[s]
            average = round_div(gain * 10000, length)
            window = p["window_cm"]
            steep = [round_div((_elevation_at(dist, ele, a + window) - _elevation_at(dist, ele, a)) * 10000, window)
                     for a in _windows(dist, dist[s], dist[e], window)]
            score = gain        # length [m] * average gradient [%] is the net gain in cm
            out.append({"start_cm": dist[s], "end_cm": dist[e], "ascent": gain, "score": score,
                        "average": min(average, 32767), "maximum": min(max(steep, default=average), 32767),
                        "category": bisect_right(p["category_scores"], score), "name": None})
    return out


def is_main_climb(climb, p):
    """Main or secondary, from what a `CLIMBS` record holds. Nothing is stored and no climb is removed."""
    return climb["category"] > 0 or (climb["ascent"] >= p["main_min_ascent_cm"]
                                     and climb["average"] >= p["main_min_gradient_bp"])


def point_at(seg, distance):
    """The first point of a dense segment at `distance`, inserted if there is none. Position and elevation are
    interpolated by distance; an inserted point is always kept by the simplification."""
    i = bisect_left(seg, distance, key=lambda q: q[2])
    if seg[i][2] == distance:
        return seg[i]
    a, b = seg[i - 1], seg[i]
    part, piece = distance - a[2], b[2] - a[2]
    ele = ELE_UNKNOWN
    if ELE_UNKNOWN not in (a[3], b[3]):
        ele = a[3] + round_div((b[3] - a[3]) * part, piece)
    point = [a[0] + round_div((b[0] - a[0]) * part, piece),
             wrap_lon(a[1] + round_div(wrap_dlon(b[1] - a[1]) * part, piece)), distance, ele, True]
    seg.insert(i, point)
    return point


# --------------------------------------------------------------------------------------------- simplification (7.5)
def _farthest(seg, a, b, tol_h, tol_v):
    """Index in (a, b) with the highest score above 1, or None. Scores are exact fractions (squared)."""
    lat_a, lon_a, da, ea = seg[a][:4]
    lat_b, lon_b, db, eb = seg[b][:4]
    c = cos_q30(lat_a)
    bx, by = wrap_dlon(lon_b - lon_a) * c, (lat_b - lat_a) << 30
    ab2 = bx * bx + by * by
    h_scale, h_den = K * K, (1 << 124) * tol_h * tol_h
    best, best_n, best_d = None, 1, 1
    for i in range(a + 1, b):
        lat, lon, d, e = seg[i][:4]
        px, py = wrap_dlon(lon - lon_a) * c, (lat - lat_a) << 30
        dot = px * bx + py * by
        if dot <= 0:
            num, den = px * px + py * py, 1
        elif dot >= ab2:
            num, den = (px - bx) ** 2 + (py - by) ** 2, 1
        else:
            cross = px * by - py * bx
            num, den = cross * cross, ab2
        num, den = num * h_scale, den * h_den
        if e != ELE_UNKNOWN and ea != ELE_UNKNOWN and eb != ELE_UNKNOWN:
            span = db - da
            vn = (e - ea) * span - (eb - ea) * (d - da) if span else e - ea
            vd = span or 1
            v_num, v_den = vn * vn, vd * vd * tol_v * tol_v
            if v_num * den > num * v_den:
                num, den = v_num, v_den
        if num * best_d > best_n * den:
            best, best_n, best_d = i, num, den
    return best


def simplify(seg, tol_h, tol_v, room):
    """`room` is what is left of the point limit of the file: refuse as soon as it is exceeded."""
    n = len(seg)
    keep = [False] * n
    keep[0] = keep[n - 1] = True
    for i, p in enumerate(seg):
        if p[4] or i % (CHUNK_POINTS - 1) == 0:
            keep[i] = True
        if i and (p[3] == ELE_UNKNOWN) != (seg[i - 1][3] == ELE_UNKNOWN):
            keep[i] = keep[i - 1] = True
    fixed = [i for i in range(n) if keep[i]]
    kept = len(fixed)
    if kept > room:
        raise _too_many()
    stack = list(zip(fixed, fixed[1:]))
    while stack:
        a, b = stack.pop()
        if b - a < 2:
            continue
        i = _farthest(seg, a, b, tol_h, tol_v)
        if i is not None:
            keep[i] = True
            kept += 1
            if kept > room:
                raise _too_many()
            stack += [(a, i), (i, b)]
    return [p for p, k in zip(seg, keep) if k]


# ---------------------------------------------------------------------------------------------------------- writer
def _crosses(a, b):
    return abs(b[1] - a[1]) > LON_MAX


def _box(points, crossing):
    lats = [p[0] for p in points]
    lons = [-LON_MAX, LON_MAX] if crossing else [p[1] for p in points]
    return min(lats), min(lons), max(lats), max(lons)


def _align(off, a):
    return (off + a - 1) // a * a


class _Strings:
    def __init__(self):
        self.data, self.refs = bytearray(), {}

    def ref(self, text, limit):
        if text is None:
            return NONE_REF
        raw = text.encode("utf-8")
        if not 1 <= len(raw) <= limit:
            raise RouteError("string of %d bytes, limit %d" % (len(raw), limit))
        if raw not in self.refs:
            self.refs[raw] = len(self.data)
            self.data += struct.pack("<H", len(raw)) + raw
        return self.refs[raw]


def write(model):
    """Serialise a model: points [(lat, lon, dist, ele)], breaks, name, turns, climbs, waypoints, ascent,
    descent, params, source_sha256. `turns` / `climbs` None means "not computed"."""
    points, breaks = model["points"], list(model.get("breaks", []))
    n = len(points)
    if n > LIMITS[POINTS]:
        raise RouteError("%d points, the format holds %d: raise a tolerance or split the route" % (n, LIMITS[POINTS]))
    if n < 2:
        raise RouteError("fewer than 2 points")
    turns, climbs = model.get("turns"), model.get("climbs")
    waypoints = model.get("waypoints", [])
    for what, items, kind in (("segment breaks", breaks, BREAKS), ("turns", turns or [], TURNS),
                              ("climbs", climbs or [], CLIMBS), ("waypoints", waypoints, WAYPOINTS)):
        if len(items) > LIMITS[kind]:
            raise RouteError("too many %s: %d, limit %d" % (what, len(items), LIMITS[kind]))
    is_break = set(breaks)
    crossing = [i > 0 and i not in is_break and _crosses(points[i - 1], points[i]) for i in range(n)]

    point_bytes = b"".join(struct.pack("<iiIi", *p) for p in points)
    blocks = bytearray()
    for start in range(0, n, BLOCK_POINTS):
        end = min(start + BLOCK_POINTS, n)
        stop = end + 1 if end < n and end not in is_break else end
        box = _box(points[start:stop], any(crossing[start + 1:stop]))
        blocks += struct.pack("<iiiiII", *box, points[start][2], zlib.crc32(point_bytes[start * 16:end * 16]))

    strings = _Strings()
    name_ref = strings.ref(model.get("name"), LIMITS["string"])
    turn_bytes = bytearray()
    for t in turns or []:
        i = t["index"]
        turn_bytes += struct.pack("<IIBBBBIII", i, points[i][2], t["type"], t.get("exit", 0), t.get("source", 0),
                                  t.get("confidence", 255), strings.ref(t.get("street"), LIMITS["string"]),
                                  strings.ref(t.get("text"), LIMITS["string"]), 0)
    climb_bytes = bytearray()
    for c in climbs or []:
        s, e = c["start"], c["end"]
        climb_bytes += struct.pack("<IIIIIIIhhB3xI", s, e, points[s][2], points[e][2], c["ascent"], c.get("score", 0),
                                   strings.ref(c.get("name"), LIMITS["string"]), c.get("average", 0),
                                   c.get("maximum", 0), c.get("category", 0), 0)
    wpt_bytes = bytearray()
    for w in waypoints:
        refs = [strings.ref(w.get(k), LIMITS["description" if k == "desc" else "string"])
                for k in ("name", "desc", "type", "sym")]
        wpt_bytes += struct.pack("<iiiIIIII", w["lat"], w["lon"], w.get("ele", ELE_UNKNOWN), *refs, 0)
    if len(strings.data) > LIMITS[STRINGS]:
        raise RouteError("string data %d bytes, limit %d" % (len(strings.data), LIMITS[STRINGS]))

    sections = [(POINTS, point_bytes), (BLOCKS, bytes(blocks))]
    if turns is not None:
        sections.append((TURNS, bytes(turn_bytes)))
    if climbs is not None:
        sections.append((CLIMBS, bytes(climb_bytes)))
    if strings.data:
        sections.append((STRINGS, bytes(strings.data)))
    if breaks:
        sections.append((BREAKS, struct.pack("<%dI" % len(breaks), *breaks)))
    sections.append((WAYPOINTS, bytes(wpt_bytes)))

    off = HEADER_SIZE + ENTRY_SIZE * len(sections)
    table, body = bytearray(), bytearray()
    for kind, data in sections:
        at = _align(off, 4096 if kind == POINTS else 4)
        body += bytes(at - off) + data
        table += struct.pack("<IIIIIHHII", kind, REQUIRED if kind in MANDATORY else 0, at, len(data),
                             len(data) // RECORD[kind], RECORD[kind], 0, zlib.crc32(data), 0)
        off = at + len(data)
    if off > LIMITS["file"]:
        raise RouteError("file would be %d bytes, limit %d" % (off, LIMITS["file"]))

    params = model["params"]
    flags = 1 if any(p[3] != ELE_UNKNOWN for p in points) else 0
    header = struct.pack("<8sHHHHIII iiiiI 32s HHHH II IIII I8x",
                         MAGIC, 1, 0, HEADER_SIZE, len(sections), off, n, points[-1][2],
                         *_box(points, any(crossing)), flags, model["source_sha256"], *GENERATOR_VERSION, 0,
                         model.get("ascent", 0), model.get("descent", 0), *(params[k] for k in PARAMS), name_ref)
    header += struct.pack("<I", zlib.crc32(header + table))
    return header + bytes(table) + bytes(body)


def make_params(overrides=None):
    params = {k: v[0] for k, v in PARAMS.items()}
    for key, value in (overrides or {}).items():
        if key not in PARAMS or not isinstance(value, int) or not PARAMS[key][1] <= value <= PARAMS[key][2]:
            raise RouteError("parameter %s out of range" % key)
        params[key] = value
    return params


def model_from_gpx(data, overrides=None, climb_overrides=None):
    params, climb_params = make_params(overrides), make_climb_params(climb_overrides)
    segments, name, waypoints, warnings = parse_gpx(data)
    if len(segments) - 1 > LIMITS[BREAKS]:
        raise RouteError("too many track segments")
    dense = densify(segments)
    found = []                          # per segment, indices into the dense segment
    for seg in dense:
        interpolate(seg)                                    # climbs have their own smoothing of the same input
        found.append(detect_climbs([p[2] for p in seg], [p[3] for p in seg], climb_params))
        smooth(seg, params["smooth_window_cm"])
    up, down = ascent_descent(dense, params["ascent_hysteresis_cm"])
    has_elevation = any(p[3] != ELE_UNKNOWN for seg in dense for p in seg)
    points, breaks, climbs = [], [], [] if has_elevation else None
    for seg, here in zip(dense, found):
        if points:
            breaks.append(len(points))
        ends = []                       # added after route smoothing and totals, which they must not change
        for c in here:                  # climb ends must survive simplification
            pair = point_at(seg, c["start_cm"]), point_at(seg, c["end_cm"])
            pair[0][4] = pair[1][4] = True
            ends.append(pair)
        kept = simplify(seg, params["simplify_h_cm"], params["simplify_v_cm"], LIMITS[POINTS] - len(points))
        if here:
            at = {id(p): len(points) + i for i, p in enumerate(kept)}
            climbs += [dict(c, start=at[id(a)], end=at[id(b)]) for c, (a, b) in zip(here, ends)]
        points += [tuple(p[:4]) for p in kept]
    return {"points": points, "breaks": breaks, "name": name, "turns": None, "climbs": climbs,
            "waypoints": waypoints, "ascent": up, "descent": down, "params": params,
            "source_sha256": hashlib.sha256(data).digest(), "warnings": warnings}


def build(data, overrides=None, turns=None, climbs=None, climb_overrides=None):
    """GPX bytes -> (file bytes, warnings). `turns` and `climbs` are the explicit writer input of section 7.6;
    an explicit `climbs` replaces the detected ones."""
    model = model_from_gpx(data, overrides, climb_overrides)
    model["turns"] = turns
    if climbs is not None:
        model["climbs"] = climbs
    out = write(model)
    verify(out)
    return out, model["warnings"]


# ------------------------------------------------------------------------------------------- full verification (6.1)
def _need(condition, what):
    if not condition:
        raise RouteError(what)


def _coord(lat, lon):
    return -LAT_MAX <= lat <= LAT_MAX and -LON_MAX <= lon <= LON_MAX


def _ele(e):
    return e == ELE_UNKNOWN or ELE_MIN <= e <= ELE_MAX


def verify(data):
    """Full verification; returns the decoded model or raises RouteError."""
    size = len(data)
    _need(HEADER_SIZE <= size <= LIMITS["file"], "bad size")
    (magic, major, minor, hsize, count, fsize, n, total, *box, flags) = struct.unpack_from("<8sHHHHIIIiiiiI", data)
    _need(magic == MAGIC and major == 1 and hsize == HEADER_SIZE, "bad header")
    _need(3 <= count <= LIMITS["sections"] and fsize == size and 2 <= n <= LIMITS[POINTS], "bad header values")
    table_end = HEADER_SIZE + ENTRY_SIZE * count
    _need(table_end <= size, "table outside the file")
    _need(struct.unpack_from("<I", data, 124)[0] == zlib.crc32(data[:124] + data[128:table_end]), "header CRC")
    sec, seen, end = {}, set(), table_end
    for i in range(count):
        kind, fl, off, length, records, rsize, _, crc, _ = struct.unpack_from("<IIIIIHHII", data, 128 + 32 * i)
        _need(off <= size and length <= size - off, "section outside the file")
        _need(off == _align(end, 4096 if kind == POINTS else 4), "section misplaced")
        _need(not any(data[end:off]), "padding not zero")
        _need(kind not in seen, "section twice")
        seen.add(kind)
        end = off + length
        if kind not in RECORD:
            _need(not fl & REQUIRED, "unknown required section")
            continue
        _need(rsize == RECORD[kind] and records <= LIMITS[kind] and length == records * rsize, "section size")
        _need(kind not in MANDATORY or fl & REQUIRED, "mandatory section not marked required")
        _need(zlib.crc32(data[off:off + length]) == crc, "section CRC")
        sec[kind] = (off, length, records)
    _need(end == size, "data after the last section")
    _need(all(k in sec for k in MANDATORY) and sec[POINTS][2] == n, "mandatory section missing")

    def raw(kind):
        off, length, _ = sec.get(kind, (0, 0, 0))
        return data[off:off + length]

    points = [p for p in struct.iter_unpack("<iiIi", raw(POINTS))]
    breaks = [b for (b,) in struct.iter_unpack("<I", raw(BREAKS))]
    _need(all(0 < b < n for b in breaks) and all(a < b for a, b in zip(breaks, breaks[1:])), "bad breaks")
    is_break = set(breaks)
    _need(_coord(box[0], box[1]) and _coord(box[2], box[3]) and box[0] <= box[2] and box[1] <= box[3], "route box")
    _need(sec[BLOCKS][2] == (n + BLOCK_POINTS - 1) // BLOCK_POINTS, "block count")
    _need(points[0][2] == 0 and points[-1][2] == total, "distance ends")
    for i, p in enumerate(points):
        _need(_coord(p[0], p[1]) and _ele(p[3]), "point range")
        if i:
            _need(p[2] >= points[i - 1][2] and (i not in is_break or p[2] == points[i - 1][2]), "distance order")
    for k, blk in enumerate(struct.iter_unpack("<iiiiII", raw(BLOCKS))):
        start, end_i = k * BLOCK_POINTS, min((k + 1) * BLOCK_POINTS, n)
        lat0, lon0, lat1, lon1, dist, crc = blk
        _need(box[0] <= lat0 <= lat1 <= box[2] and box[1] <= lon0 <= lon1 <= box[3], "block box")
        _need(dist == points[start][2], "block distance")
        _need(crc == zlib.crc32(raw(POINTS)[start * 16:end_i * 16]), "block CRC")
        stop = end_i + 1 if end_i < n and end_i not in is_break else end_i
        _need(all(lat0 <= p[0] <= lat1 and lon0 <= p[1] <= lon1 for p in points[start:stop]), "point outside box")

    strings = raw(STRINGS)

    def text(ref, limit=None, keep_lf=False):
        if ref == NONE_REF:
            return None
        limit = limit or LIMITS["string"]
        _need(len(strings) >= 2 and ref <= len(strings) - 2, "string reference")
        length = struct.unpack_from("<H", strings, ref)[0]
        _need(1 <= length <= limit and length <= len(strings) - ref - 2, "string length")
        try:
            value = strings[ref + 2:ref + 2 + length].decode("utf-8")
        except UnicodeDecodeError:
            raise RouteError("string not UTF-8") from None
        _need(all(not (ord(c) < 32 or 127 <= ord(c) <= 159) or (keep_lf and c == "\n") for c in value),
              "control character in string")
        return value

    turns = climbs = None
    if TURNS in sec:
        turns, last = [], 0
        for idx, dist, typ, ex, src, conf, street, txt, _ in struct.iter_unpack("<IIBBBBIII", raw(TURNS)):
            _need(last <= idx < n and dist == points[idx][2], "turn")
            last = idx
            turns.append({"index": idx, "type": typ, "exit": ex, "source": src, "confidence": conf,
                          "street": text(street), "text": text(txt)})
    if CLIMBS in sec:
        climbs, last = [], 0
        for s, e, ds, de, up, score, name, avg, mx, cat, _ in struct.iter_unpack("<IIIIIIIhhB3xI", raw(CLIMBS)):
            _need(last <= s < e < n and ds == points[s][2] and de == points[e][2], "climb")
            last = e
            climbs.append({"start": s, "end": e, "ascent": up, "score": score, "name": text(name),
                           "average": avg, "maximum": mx, "category": cat})
    waypoints = []
    for lat, lon, ele, name, desc, typ, sym, _ in struct.iter_unpack("<iiiIIIII", raw(WAYPOINTS)):
        _need(_coord(lat, lon) and _ele(ele), "waypoint range")
        waypoints.append({"lat": lat, "lon": lon, "ele": ele, "name": text(name),
                          "desc": text(desc, LIMITS["description"], True), "type": text(typ), "sym": text(sym)})
    name_ref = struct.unpack_from("<I", data, 112)[0]
    up, down = struct.unpack_from("<II", data, 88)
    return {"points": points, "breaks": breaks, "name": text(name_ref), "turns": turns, "climbs": climbs,
            "waypoints": waypoints, "ascent": up, "descent": down, "box": tuple(box), "flags": flags,
            "total": total, "source_sha256": data[48:80]}


def main(argv):
    ap = argparse.ArgumentParser(prog="ovroute.py")
    sub = ap.add_subparsers(dest="command", required=True)
    b = sub.add_parser("build")
    b.add_argument("gpx")
    b.add_argument("out")
    for key in PARAMS:
        b.add_argument("--" + key.replace("_", "-"), type=int, dest=key)
    b.add_argument("--profile", help="openvelo.profile file with climb parameters")
    v = sub.add_parser("verify")
    v.add_argument("file")
    args = ap.parse_args(argv)
    try:
        if args.command == "verify":
            with open(args.file, "rb") as f:
                model = verify(f.read(LIMITS["file"] + 1))
            print("ok: %d points, %d cm" % (len(model["points"]), model["total"]))
            return 0
        with open(args.gpx, "rb") as f:
            data = f.read(LIMITS["gpx_size"] + 1)
        climb_overrides = None
        if args.profile:
            with open(args.profile, "rb") as f:
                climb_overrides = climb_params_from_profile(f.read(65536))
        out, warnings = build(data, {k: getattr(args, k) for k in PARAMS if getattr(args, k) is not None},
                              climb_overrides=climb_overrides)
        with open(args.out, "wb") as f:
            f.write(out)
        for w in warnings:
            print("warning: " + w, file=sys.stderr)
        print("ok: %d bytes" % len(out))
        return 0
    except (RouteError, OSError) as e:
        print("ovroute: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
