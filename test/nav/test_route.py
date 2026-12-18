"""`.ovroute` generator, C reader and GPX fallback. SPDX-License-Identifier: GPL-3.0-or-later

Run by `make route-test` (part of `make test`, so also of `make san`):
    python3 -B -I test/nav/test_route.py path/to/ovdump            tests
    python3 -B -I test/nav/test_route.py --update-golden           rewrite test/golden/ovroute (deliberate only)
"""
import hashlib
import importlib.util
import os
import random
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FIX = os.path.join(ROOT, "test", "fixtures", "route")
GOLD = os.path.join(ROOT, "test", "golden", "ovroute")
spec = importlib.util.spec_from_file_location("ovroute", os.path.join(ROOT, "tools", "ovroute.py"))
ov = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ov)

CLIMB_NAMES = ("climb_flat", "climb_ramp", "climb_double", "climb_noisy")
NAMES = ("basic", "gaps", "route_only", "long") + CLIMB_NAMES
DUMP = None


def gpx(name):
    with open(os.path.join(FIX, name + ".gpx"), "rb") as f:
        return f.read()


def annotated():
    """basic.gpx plus turns and climbs supplied through the writer input (section 7.6)."""
    turns = [{"index": 0, "type": 0, "source": 1, "confidence": 90, "street": "Via Roma", "text": "Parti"},
             {"index": 3, "type": 8, "exit": 3, "source": 2, "street": "Via Roma"},
             {"index": 3, "type": 200, "text": "tipo futuro"},
             {"index": 5, "type": 9, "text": "Arrivo"}]
    climbs = [{"start": 1, "end": 4, "ascent": 1234, "score": 77, "name": "Salita", "average": 650,
               "maximum": -1, "category": 2},
              {"start": 4, "end": 6, "ascent": 10}]
    return ov.build(gpx("basic"), turns=turns, climbs=climbs)[0]


def golden_outputs():
    out = {n: ov.build(gpx(n))[0] for n in NAMES}
    out["annotated"] = annotated()
    return out


def sums(outputs):
    return "".join("%s  %s.ovroute\n" % (hashlib.sha256(d).hexdigest(), n) for n, d in sorted(outputs.items()))


def run(*args, stdin=None):
    p = subprocess.run([DUMP, *args], input=stdin, capture_output=True, text=True, timeout=600)
    if p.returncode not in (0, 1) or p.stderr:
        raise AssertionError("ovdump %s: status %d\n%s" % (args, p.returncode, p.stderr[-4000:]))
    return p.returncode, p.stdout.splitlines()


def hx(s):
    return s.encode().hex() if s else "-"


def with_file(data, mode):
    with tempfile.NamedTemporaryFile() as f:
        f.write(data)
        f.flush()
        return run(mode, f.name)


def wpt_line(w):
    return "W %d %d %d %s %s %s %s" % (w["lat"], w["lon"], w["ele"], hx(w["name"]), hx(w["desc"]), hx(w["type"]),
                                       hx(w["sym"]))


def box_lines(points, breaks):
    out = []
    for s in range(0, len(points), 256):
        e = min(s + 256, len(points))
        stop = e + 1 if e < len(points) and e not in breaks else e
        crossing = any(i not in breaks and ov._crosses(points[i - 1], points[i]) for i in range(s + 1, stop))
        out.append("B %d %d %d %d %d" % (*ov._box(points[s:stop], crossing), points[s][2]))
    return out


def expected_route(m):
    n = len(m["points"])
    out = ["H %d %d %d %d %s %d %d" % (n, m["total"], m["ascent"], m["descent"], hx(m["name"]),
                                       -1 if m["turns"] is None else len(m["turns"]),
                                       -1 if m["climbs"] is None else len(m["climbs"]))]
    out += ["P %d %d %d %d %d" % (*p, i in m["breaks"]) for i, p in enumerate(m["points"])]
    out += box_lines(m["points"], set(m["breaks"]))
    out += [wpt_line(w) for w in m["waypoints"]]
    for t in m["turns"] or []:
        out.append("T %d %d %d %d %d %d %s %s" % (
            t["index"], m["points"][t["index"]][2], t["type"], t["exit"], t["source"], t["confidence"],
            hx(t["street"]), hx(t["text"])))
    for c in m["climbs"] or []:
        out.append("C %d %d %d %d %d %d %d %s" % (c["start"], c["end"], c["ascent"], c["score"], c["average"],
                                                  c["maximum"], c["category"], hx(c["name"])))
    return out


def expected_fallback(data):
    """The fallback keeps every point; inserted points are interpolated between the two ends of their gap."""
    segments, name, waypoints, _ = ov.parse_gpx(data)
    dense = ov.densify(segments)
    points, breaks, ref, up, down = [], set(), None, 0, 0
    for seg in dense:
        raw = [i for i, p in enumerate(seg) if not p[4]]
        for a, b in zip(raw, raw[1:]):
            ea, eb, da, span = seg[a][3], seg[b][3], seg[a][2], seg[b][2] - seg[a][2]
            if ov.ELE_UNKNOWN not in (ea, eb):
                for q in seg[a + 1:b]:
                    q[3] = ea + ov.round_div((eb - ea) * (q[2] - da), span) if span else ea
        if points:
            breaks.add(len(points))
        points += [tuple(p[:4]) for p in seg]
        u, d = ov.ascent_descent([[p for p in seg if not p[4]]], 200)
        up, down = up + u, down + d
    out = ["H %d %d %d %d %s" % (len(points), points[-1][2], up, down, hx(name))]
    out += ["P %d %d %d %d %d" % (*p, i in breaks) for i, p in enumerate(points)]
    out += box_lines(points, breaks)
    return out + [wpt_line(w) for w in waypoints]


def doc(body, prolog=""):
    return (prolog + "<gpx>" + body + "</gpx>").encode()


def trk(*points):
    return "<trk><trkseg>%s</trkseg></trk>" % "".join('<trkpt lat="%s" lon="%s"/>' % p for p in points)


TWO = trk(("1", "1"), ("1.001", "1"))


class Golden(unittest.TestCase):
    def test_outputs_match_the_references_and_are_deterministic(self):
        first = golden_outputs()
        for name, data in first.items():
            with open(os.path.join(GOLD, name + ".ovroute"), "rb") as f:
                self.assertEqual(f.read(), data, name)
        with open(os.path.join(GOLD, "SHA256SUMS"), encoding="ascii") as f:
            self.assertEqual(f.read(), sums(first))
        self.assertEqual(golden_outputs(), first)

    def test_deterministic_across_processes_and_environments(self):
        tool = os.path.join(ROOT, "tools", "ovroute.py")
        with tempfile.TemporaryDirectory() as d:
            results = []
            for seed, locale in (("1", "C"), ("2", "it_IT.UTF-8")):
                out = os.path.join(d, seed)
                subprocess.run([sys.executable, "-B", tool, "build", os.path.join(FIX, "long.gpx"), out], check=True,
                               capture_output=True, env={"PYTHONHASHSEED": seed, "LC_ALL": locale}, cwd=d)
                with open(out, "rb") as f:
                    results.append(f.read())
        self.assertEqual(results[0], results[1])
        self.assertEqual(results[0], ov.build(gpx("long"))[0])


class RoundTrip(unittest.TestCase):
    def test_c_reader_returns_exactly_what_was_written(self):
        for name, data in golden_outputs().items():
            with self.subTest(name):
                code, lines = with_file(data, "route")
                self.assertEqual(code, 0, lines[-1:])
                self.assertEqual(lines, expected_route(ov.verify(data)))

    def test_model_survives_write_and_verify(self):
        for name in NAMES:
            model = ov.model_from_gpx(gpx(name))
            back = ov.verify(ov.write(model))
            for key in ("points", "breaks", "name", "waypoints", "ascent", "descent"):
                self.assertEqual(back[key], model[key], (name, key))

    def test_waypoint_fields(self):
        model = ov.model_from_gpx(gpx("basic"))
        w = model["waypoints"]
        self.assertEqual((w[0]["name"], w[0]["type"], w[0]["sym"], w[0]["ele"]),
                         ("Fontana & bar", "water", "Drinking Water", 12050))
        self.assertIn("\n", w[0]["desc"])
        self.assertEqual(w[1]["name"], "<Cima> &lt;")
        self.assertEqual(w[1]["desc"], "solo commento \U0001F6B2")
        self.assertEqual(len(w[2]["desc"].encode()), 1024)
        self.assertTrue(any("description cut" in x for x in model["warnings"]))
        self.assertEqual([w[3][k] for k in ("name", "desc", "type", "sym")], [None] * 4)

    def test_gpx_selection_and_long_gaps(self):
        self.assertEqual(ov.model_from_gpx(gpx("route_only"))["name"], "Solo percorso")
        m = ov.model_from_gpx(gpx("long"))
        self.assertEqual(m["name"], "Lungo")
        self.assertTrue(all(abs(b[0] - a[0]) < 30000000 for a, b in zip(m["points"], m["points"][1:])))
        self.assertEqual(ov.verify(ov.build(gpx("gaps"))[0])["box"][1:4:2], (-ov.LON_MAX, ov.LON_MAX))


class Geometry(unittest.TestCase):
    def test_c_and_python_agree(self):
        rng = random.Random(7)
        lat, lon = ov.LAT_MAX, ov.LON_MAX
        pairs = [(0, 0, 0, 0), (lat, lon, -lat, -lon), (-lat, 0, lat, lon), (lat, 0, lat, lon), (0, lon, 0, -lon),
                 (0, 0, 0, lon), (0, lon, 0, 0), (lat, lon, lat, -lon), (1, 1, 2, 2), (0, -lon, lat, lon)]
        for _ in range(400):
            a = (rng.randint(-lat, lat), rng.randint(-lon, lon))
            span = 10 ** rng.randrange(1, 10)
            pairs.append((*a, max(-lat, min(lat, a[0] + rng.randint(-span, span))),
                          max(-lon, min(lon, a[1] + rng.randint(-span, span)))))
        code, lines = run("dist", stdin="".join("%d %d %d %d\n" % p for p in pairs))
        self.assertEqual((code, len(lines)), (0, len(pairs)))
        for p, line in zip(pairs, lines):
            dlat, dlon = p[2] - p[0], ov.wrap_dlon(p[3] - p[1])
            n = (max(abs(dlat), abs(dlon)) + 999999) // 1000000
            flat = [v for q in ov.subdivide(*p) for v in q]
            self.assertEqual([int(x) for x in line.split()], [ov.cos_q30(p[0]), ov.piece_cm(*p), n, *flat], p)


class Fallback(unittest.TestCase):
    def test_matches_the_reference(self):
        for name in NAMES:
            with self.subTest(name):
                code, lines = with_file(gpx(name), "gpx")
                self.assertEqual(code, 0, lines[-1:])
                self.assertEqual(lines, expected_fallback(gpx(name)))

    def test_line_endings_bom_and_prefixes(self):
        data = b"\xef\xbb\xbf" + gpx("basic").replace(b"\n", b"\r\n")
        self.assertEqual(with_file(data, "gpx")[1], expected_fallback(data))
        data = doc(TWO).replace(b"<trk", b"<g:trk").replace(b"</trk", b"</g:trk")
        self.assertEqual(with_file(data, "gpx")[1], expected_fallback(data))

    def test_no_write_access_in_the_library(self):
        src = os.path.join(ROOT, "firmware", "components", "nav", "src")
        for fn in os.listdir(src):
            with open(os.path.join(src, fn), encoding="utf-8") as f:
                text = f.read()
            for word in ("fopen", "fwrite", "open(O_", "unlink", "rename(", "#include <stdio.h>", "<fcntl.h>",
                         "<unistd.h>", "esp_", "malloc"):
                self.assertNotIn(word, text, fn)


HOSTILE = {
    "doctype": doc(TWO, '<!DOCTYPE gpx [<!ENTITY a "aaaaaaaa"><!ENTITY b "&a;&a;&a;&a;">]>'),
    "external entity": doc(TWO, '<!DOCTYPE gpx SYSTEM "file:///etc/passwd">'),
    "unknown entity": doc("<wpt lat='1' lon='1'><name>&xx;</name></wpt>" + TWO),
    "deep": doc("<a>" * 40 + "</a>" * 40 + TWO),
    "long text": doc("<metadata>" + "a" * 70000 + "</metadata>" + TWO),
    "long attribute": doc('<metadata a="' + "a" * 70000 + '"/>' + TWO),
    "not gpx": b"<kml>" + TWO.encode() + b"</kml>",
    "truncated": doc(TWO)[:-10],
    "mismatched": doc("<a></b>" + TWO),
    "two roots": doc(TWO) + doc(TWO),
    "one point": doc(trk(("1", "1"))),
    "repeated point": doc(trk(("1", "1"), ("1.00000000001", "1"))),
    "no lat": doc('<trk><trkseg><trkpt lon="1"/></trkseg></trk>' + TWO),
    "exponent": doc(trk(("1e1", "1"), ("1", "1"))),
    "nan": doc(trk(("NaN", "1"), ("1", "1"))),
    "lat range": doc(trk(("90.0000001", "1"), ("1", "1"))),
    "lon range": doc(trk(("1", "180.0000001"), ("1", "1"))),
    "huge": doc(trk(("9" * 50, "1"), ("1", "1"))),
    "ele range": doc('<trk><trkseg><trkpt lat="1" lon="1"><ele>9000.01</ele></trkpt></trkseg></trk>' + TWO),
    "ele text": doc('<wpt lat="1" lon="1"><ele>high</ele></wpt>' + TWO),
    "bad utf-8": doc("<metadata>XX</metadata>" + TWO).replace(b"XX", b"\xc3("),
    "overlong utf-8": doc("<metadata>XX</metadata>" + TWO).replace(b"XX", b"\xc0\xaf"),
    "control byte": doc("<metadata>\x01</metadata>" + TWO),
    "too many waypoints": doc('<wpt lat="1" lon="1"/>' * 4097 + TWO),
    "too many segments": doc("<trk>" + "".join('<trkseg><trkpt lat="1" lon="%d.5"/></trkseg>' % (i % 90)
                                                for i in range(4099)) + "</trk>"),
    "element in ele": doc('<trk><trkseg><trkpt lat="1" lon="1"><ele>12<x/>3</ele></trkpt></trkseg></trk>' + TWO),
    "element in route ele": doc('<rte><rtept lat="1" lon="1"><ele><x>1</x></ele></rtept></rte>' + TWO),
    "element in name": doc("<trk><name>A<b/>B</name></trk>" + TWO),
    "element in desc": doc('<wpt lat="1" lon="1"><desc>a<br/>b</desc></wpt>' + TWO),
    "element in cmt": doc('<wpt lat="1" lon="1"><cmt><i>a</i></cmt></wpt>' + TWO),
    "duplicate attribute": doc('<m a="1" a="2"/>' + TWO),
    "cdata end in text": doc("<m>]]></m>" + TWO),
    "cdata end after brackets": doc("<m>a]]]></m>" + TWO),
    "double dash in comment": doc("<!-- a -- b -->" + TWO),
    "dash before comment end": doc("<!-- a --->" + TWO),
    "late declaration": doc('<?xml version="1.0"?>' + TWO),
    "declaration after space": b' <?xml version="1.0"?>' + doc(TWO),
    "declaration case": b'<?XML version="1.0"?>' + doc(TWO),
    "U+FFFE": doc("<m>\ufffe</m>" + TWO),
    "name with times sign": doc("<a\u00d7/>" + TWO),
    "name starting with digit": doc("<1a/>" + TWO),
    "name starting with dash": doc("<m -a='1'/>" + TWO),
    "too many attributes": doc("<m %s/>" % " ".join('a%d="1"' % i for i in range(65)) + TWO),
    "long bad number": doc(trk(("1." + "0" * 200 + "x", "1"), ("2", "1"))),
    "long ele out of range": doc('<wpt lat="1" lon="1"><ele>%s9001</ele></wpt>' % ("0" * 3000) + TWO),
    "empty": b"",
    "binary": bytes(range(256)),
}


class HostileGpx(unittest.TestCase):
    def test_generator_and_fallback_refuse(self):
        for name, data in HOSTILE.items():
            with self.subTest(name):
                with self.assertRaises(ov.RouteError):
                    ov.build(data)
                code, lines = with_file(data, "gpx")
                self.assertEqual(code, 1, lines[-3:])

    def test_accepted_extremes(self):
        for data in (doc(trk(("90", "180"), ("-90", "-180"), ("0", "0"))),
                     doc(trk(("0", "-179"), ("0", "179"))),
                     doc(trk(("+1.000000049", "000001"), ("1.00000005", "1")))):
            ov.build(data)
            self.assertEqual(with_file(data, "gpx")[1], expected_fallback(data))

    def test_same_lengths_and_valid_constructs_in_both(self):
        zeros = "0" * 3000
        point = '<trk><trkseg><trkpt lat=" 1.%s5 " lon="%s1"><ele> 12.%s </ele></trkpt>' % (zeros, zeros, zeros)
        end = '<trkpt lat="1.001" lon="1"/></trkseg></trk>'
        cases = [
            doc(point + end),
            doc('<wpt lat="1" lon="1"><ele>%s7</ele><name>&#%s65;</name><desc>%s</desc></wpt>'
                % (zeros, zeros, "\u0085" * 700 + "z" * 600) + TWO),
            doc("<!-- a - b --><!----><m>]] ] ]&gt; ]]&gt;<![CDATA[]]]]></m><\u00e9\u00b7-.1 x='1'/>" + TWO),
            doc("<m %s/>" % " ".join('a%d="1"' % i for i in range(64)) + TWO),
            b'<?xml version="1.0"' + b" " * 500 + b'encoding="UTF-8"?>' + doc(TWO),
            b'\xef\xbb\xbf<?xml version="1.0"?><?xml-stylesheet href="a"?>' + doc(TWO),
        ]
        for i, data in enumerate(cases):
            with self.subTest(i):
                ov.build(data)
                code, lines = with_file(data, "gpx")
                self.assertEqual(code, 0, lines[-1:])
                self.assertEqual(lines, expected_fallback(data))

    def test_point_limits_count_all_segments_together(self):
        seg = '<trkseg><trkpt lat="0" lon="%d"/><trkpt lat="0.5" lon="%d"/></trkseg>'     # 4 inserted points
        data = doc("<trk>" + "".join(seg % (i, i) for i in range(3)) + "</trk>")      # 18 dense points
        straight = '<trkseg><trkpt lat="%d" lon="0"/><trkpt lat="%d.001" lon="0"/></trkseg>'
        short = doc("<trk>" + "".join(straight % (i, i) for i in range(10)) + "</trk>")  # 20 kept points
        saved, real, calls = dict(ov.LIMITS), ov.simplify, []
        try:
            ov.LIMITS["input_points"] = 17
            with self.assertRaisesRegex(ov.RouteError, "after subdivision"):
                ov.build(data)
            ov.LIMITS.update(saved)
            ov.LIMITS[ov.POINTS] = 11                       # 12 inserted in all, 4 per segment
            with self.assertRaisesRegex(ov.RouteError, "the format holds 11"):
                ov.densify(ov.parse_gpx(data)[0])
            ov.LIMITS[ov.POINTS] = 5
            ov.simplify = lambda *a: calls.append(a) or real(*a)
            with self.assertRaisesRegex(ov.RouteError, "the format holds 5"):
                ov.build(short)
            self.assertEqual(len(calls), 3)                 # refused at the third of ten segments
        finally:
            ov.LIMITS.update(saved)
            ov.simplify = real

    def test_fallback_total_limit_over_many_segments(self):
        # 1200 segments of 1801 points each: every segment is small, the total is over 2000000
        seg = '<trkseg><trkpt lat="0" lon="0"/><trkpt lat="0" lon="180"/></trkseg>'
        data = doc("<trk>" + seg * 1200 + "</trk>")
        self.assertEqual(with_file(data, "gpx"), (1, ["error 3"]))
        with self.assertRaises(ov.RouteError):
            ov.build(data)

    def test_parameters(self):
        for bad in ({"simplify_h_cm": 0}, {"simplify_v_cm": 10001}, {"smooth_window_cm": -1}, {"x": 1}):
            with self.assertRaises(ov.RouteError):
                ov.build(gpx("basic"), bad)
        coarse = ov.build(gpx("basic"), {"simplify_h_cm": 10000, "simplify_v_cm": 10000})[0]
        self.assertLess(len(coarse), len(ov.build(gpx("basic"))[0]))


def climbs_of(data, **overrides):
    m = ov.verify(ov.build(data, climb_overrides=overrides)[0])
    return [dict(c, from_m=m["points"][c["start"]][2] / 100, to_m=m["points"][c["end"]][2] / 100) for c in m["climbs"]]


def profile_track(*pieces):
    """(length m, gradient %) pieces, a point about every 10 m, no noise."""
    ele, out = 100.0, []
    for length, grade in ((0, 0),) + pieces:
        for _ in range(max(1, round(length / 10.0075))):
            ele += 10.0075 * grade / 100 if length else 0
            out.append('<trkpt lat="%.5f" lon="11"><ele>%.2f</ele></trkpt>' % (len(out) * 0.00009, ele))
    return doc("<trk><trkseg>%s</trkseg></trk>" % "".join(out))


class Climbs(unittest.TestCase):
    # tolerances of climb-detection.md section 6: (ends m, gain m, average %, maximum %)
    CLEAN = (60, 3, 0.3, 0.5)       # average 0.3: a rounded foot can start the climb 25 m early, on the flat
    NOISY = (150, 5, 0.5, 2.0)

    def check(self, found, expected, tolerance):
        ends, gain, average, maximum = tolerance
        self.assertEqual(len(found), len(expected), found)
        for c, (start, stop, up, avg, mx, category) in zip(found, expected):
            self.assertAlmostEqual(c["from_m"], start, delta=ends)
            self.assertAlmostEqual(c["to_m"], stop, delta=ends)
            self.assertAlmostEqual(c["ascent"] / 100, up, delta=gain)
            self.assertAlmostEqual(c["average"] / 100, avg, delta=average)
            self.assertAlmostEqual(c["maximum"] / 100, mx, delta=maximum)
            self.assertEqual((c["score"], c["category"]), (c["ascent"], category))

    def test_flat_is_computed_and_empty(self):
        self.assertEqual(climbs_of(gpx("climb_flat")), [])

    def test_ramp(self):
        self.check(climbs_of(gpx("climb_ramp")), [(1000, 3000, 100, 5, 5, 1)], self.CLEAN)

    def test_double_climb(self):
        self.check(climbs_of(gpx("climb_double")),
                   [(500, 1500, 60, 6, 6, 0), (2300, 3800, 105, 7, 7, 1)], self.CLEAN)

    def test_noisy(self):
        self.check(climbs_of(gpx("climb_noisy")), [(1500, 3500, 100, 5, 5, 1)], self.NOISY)

    def test_merge_gap_and_drop_limits(self):
        def count(gap, grade, **p):
            return len(climbs_of(profile_track((800, 6), (gap, grade), (800, 6)), **p))
        self.assertEqual(count(150, 0), 1)
        self.assertEqual(count(400, 0), 1)              # limit: half of 800 m
        self.assertEqual(count(500, 0), 2)
        self.assertEqual(count(150, -4), 1)             # 6 m down
        self.assertEqual(count(150, -9), 2)             # 16 m down
        self.assertEqual(count(500, 0, merge_gap_min_cm=60000, merge_gap_max_cm=60000), 1)
        self.assertEqual(count(150, -9, merge_drop_cm=2000), 1)

    @staticmethod
    def corners(*pieces):
        """(length cm, gain cm) pieces -> (distances, elevations) with a point at the corners only."""
        dist, ele = [0], [0]
        for length, gain in pieces:
            dist.append(dist[-1] + length)
            ele.append(ele[-1] + gain)
        return dist, ele

    def test_merge_gap_threshold(self):
        def count(first, second, gap, **p):         # two climbs at 6 %, flat gap, no smoothing
            dist, ele = self.corners((first, first * 6 // 100), (gap, 0), (second, second * 6 // 100))
            return len(ov.detect_climbs(dist, ele, ov.make_climb_params(dict(p, smoothing_cm=0))))
        for first, second, limit in ((100000, 80000, 40000), (80000, 100000, 40000),   # half of the shorter
                                     (200000, 150000, 50000),                          # ceiling
                                     (50000, 50000, 25000)):                           # half of 500 m
            self.assertEqual((count(first, second, limit), count(first, second, limit + 1)), (1, 2), (first, second))
        self.assertEqual((count(100000, 80000, 20000, merge_gap_permille=0),            # floor
                          count(100000, 80000, 20001, merge_gap_permille=0)), (1, 2))
        with self.assertRaises(ov.RouteError):
            ov.make_climb_params({"merge_gap_min_cm": 60000})

    def test_shortest_gap_is_merged_first(self):
        # merging from the left would join the first two pieces and drop the rest of the third
        dist, ele = self.corners((60000, 2000), (28000, 0), (60000, 3000), (19000, 0), (30000, 900))
        found = ov.detect_climbs(dist, ele, ov.make_climb_params({"smoothing_cm": 0}))
        self.assertEqual([(c["start_cm"], c["end_cm"]) for c in found], [(0, 60000), (88000, 197000)])

    def test_smoothing_moves_the_merge_threshold(self):     # climb-detection.md section 3.1
        def count(gap, grade):
            return len(climbs_of(profile_track((800, 6), (gap, grade), (800, 6)), merge_drop_cm=5000))
        self.assertEqual((count(460, 0), count(470, 0)), (1, 2))        # flat: measured gap shorter
        self.assertEqual((count(380, -9), count(390, -9)), (1, 2))      # steep descent: measured gap longer

    def test_sampling_density_does_not_change_climbs(self):
        corners = ((100000, 0), (90000, 5400), (30000, 0), (70000, 5600), (100000, 0))
        dist, ele = self.corners(*corners)
        dense_d, dense_e = [0], [0]
        for i, (a, b) in enumerate(zip(dist, dist[1:])):
            step = 500 if i % 2 else 10000                  # uneven spacing, same road
            for x in list(range(a + step, b, step)) + [b]:
                dense_d.append(x)
                dense_e.append(ov._elevation_at(dist, ele, x))
        p = ov.make_climb_params()
        sparse, dense = ov.detect_climbs(dist, ele, p), ov.detect_climbs(dense_d, dense_e, p)
        self.assertEqual(len(sparse), len(dense))
        for a, b in zip(sparse, dense):
            for key, delta in (("start_cm", 1000), ("end_cm", 1000), ("ascent", 20), ("average", 10), ("maximum", 20)):
                self.assertAlmostEqual(a[key], b[key], delta=delta, msg=key)

    def test_main_and_secondary(self):
        p = ov.make_climb_params()
        for category, ascent, average, main in ((1, 8000, 300, True), (0, 3500, 600, True), (0, 3499, 900, False),
                                                (0, 7999, 599, False), (0, 3500, 599, False)):
            climb = {"category": category, "ascent": ascent, "average": average}
            self.assertEqual(ov.is_main_climb(climb, p), main, climb)

    def test_route_profile_is_not_changed_by_climbs(self):
        sparse = doc("<trk><trkseg>%s</trkseg></trk>" % "".join(       # 400 m pieces: climb ends fall inside them
            '<trkpt lat="%.5f" lon="11"><ele>%d</ele></trkpt>' % (i * 0.0036, e)
            for i, e in enumerate((100, 100, 100, 124, 148, 172, 172, 172))))
        inserted = 0
        for data in [gpx(n) for n in NAMES] + [sparse]:
            plain = ov.model_from_gpx(data, climb_overrides={"min_length_cm": 10000000})
            full = ov.model_from_gpx(data)
            self.assertEqual((full["ascent"], full["descent"]), (plain["ascent"], plain["descent"]))
            before = {p[:3]: p[3] for p in plain["points"]}
            ends = {full["points"][c[k]] for c in full["climbs"] or [] for k in ("start", "end")}
            for point in full["points"]:
                if point[:3] in before:
                    self.assertEqual(point[3], before[point[:3]])
                elif point in ends:
                    inserted += 1
        self.assertTrue(inserted)
        code, lines = with_file(ov.build(sparse)[0], "route")
        self.assertEqual((code, lines), (0, expected_route(ov.verify(ov.build(sparse)[0]))))

    def test_short_or_gentle_is_not_a_climb(self):
        self.assertEqual(climbs_of(profile_track((500, 0), (400, 8), (500, 0))), [])
        self.assertEqual(climbs_of(profile_track((500, 0), (3000, 2), (500, 0))), [])
        self.assertEqual(len(climbs_of(profile_track((500, 0), (400, 8), (500, 0)), min_length_cm=30000)), 1)

    def test_category_limits(self):
        for score, category in ((7999, 0), (8000, 1), (16000, 2), (32000, 3), (64000, 4), (79999, 4), (80000, 5)):
            c = ov.detect_climbs([0, 200000], [0, score], ov.make_climb_params())
            self.assertEqual((c[0]["score"], c[0]["category"]), (score, category))

    def test_breaks_and_unknown_elevation(self):
        p = ov.make_climb_params()
        dist, ele = [i * 1000 for i in range(201)], [i * 50 for i in range(201)]
        ele[100] = ov.ELE_UNKNOWN
        self.assertEqual([(c["start_cm"], c["end_cm"]) for c in ov.detect_climbs(dist, ele, p)],
                         [(0, 99000), (101000, 200000)])
        self.assertIsNone(ov.verify(ov.build(doc(TWO))[0])["climbs"])       # no elevation: not computed

    def test_ends_survive_simplification_and_c_reads_them(self):
        data = ov.build(gpx("climb_double"), {"simplify_h_cm": 10000, "simplify_v_cm": 10000})[0]
        code, lines = with_file(data, "route")
        self.assertEqual(code, 0, lines[-1:])
        self.assertEqual(lines, expected_route(ov.verify(data)))
        self.assertEqual(len([x for x in lines if x.startswith("C ")]), 2)

    def test_profile_parameters(self):
        with open(os.path.join(ROOT, "samples", "openvelo", "config", "profiles", "road.json"), "rb") as f:
            sample = f.read()
        self.assertEqual(ov.make_climb_params(ov.climb_params_from_profile(sample)), ov.make_climb_params())
        head = b'{"format":"openvelo.profile","version":1,'
        self.assertEqual(ov.climb_params_from_profile(head + b'"climbs":{"min_average_gradient":0.045}}'),
                         {"min_gradient_bp": 450})
        for bad in (b'"climbs":{"x":1}}', b'"climbs":{"min_length_m":1}}', b'"climbs":{"min_length_m":"500"}}',
                    b'"climbs":{"category_scores":[5,4,3,2,1]}}', b'"climbs":[1]}', b'"climbs":{"min_length_m":NaN}}'):
            with self.assertRaises(ov.RouteError, msg=bad):
                ov.climb_params_from_profile(head + bad)


def full_model(**extra):
    """Every section at its maximum (section 3.3). Strings: 4096 distinct waypoint texts fill 524288 bytes."""
    n = ov.LIMITS[ov.POINTS]
    points = [(i, i, i, ov.ELE_UNKNOWN) for i in range(n)]
    breaks = [(i + 1) * 40 for i in range(4096)]
    for b in breaks:
        points[b] = (b, b, b - 1, ov.ELE_UNKNOWN)
    # 4096 strings of 126 bytes plus the 2-byte length
    waypoints = [{"lat": 1, "lon": 1, "ele": 0, "name": ("%04d" % i).ljust(126, "n")} for i in range(4096)]
    model = {"points": points, "breaks": breaks, "name": None, "waypoints": waypoints,
             "turns": [{"index": i, "type": 1} for i in range(8192)],
             "climbs": [{"start": i * 2, "end": i * 2 + 1, "ascent": 1} for i in range(512)],
             "params": ov.make_params(), "source_sha256": bytes(32)}
    model.update(extra)
    return model


def one_over():
    base = full_model()
    return {
        ov.POINTS: {"points": base["points"] + [(1, 1, base["points"][-1][2] + 1, 0)]},
        ov.TURNS: {"turns": base["turns"] + [{"index": 9000, "type": 1}]},
        ov.CLIMBS: {"climbs": base["climbs"] + [{"start": 2000, "end": 2001, "ascent": 1}]},
        ov.BREAKS: {"breaks": base["breaks"] + [199999]},
        ov.WAYPOINTS: {"waypoints": base["waypoints"] + [{"lat": 1, "lon": 1}]},
        ov.STRINGS: {"name": "x"},
    }


class Limits(unittest.TestCase):
    def test_everything_at_maximum_is_accepted(self):
        data = ov.write(full_model())
        self.assertEqual(len(data), 4111696)
        ov.verify(data)
        code, lines = with_file(data, "route")
        self.assertEqual(code, 0, lines[-1:])

    def test_one_over_any_limit_is_refused_by_writer_and_readers(self):
        saved = dict(ov.LIMITS)
        for kind, change in one_over().items():
            with self.subTest(kind):
                model = full_model(**change)
                if kind == ov.POINTS:
                    model["points"][-1] = (1, 1, model["points"][-2][2] + 1, 0)
                with self.assertRaises(ov.RouteError):
                    ov.write(model)
                try:
                    ov.LIMITS.update({k: v * 2 for k, v in saved.items() if isinstance(k, int) or k == "file"})
                    data = ov.write(model)
                finally:
                    ov.LIMITS.update(saved)
                with self.assertRaises(ov.RouteError):
                    ov.verify(data)
                code, lines = with_file(data, "route")
                self.assertEqual((code, lines), (1, ["error 3"]))

    def test_file_size_and_string_lengths(self):
        code, lines = with_file(bytes(4194305), "route")
        self.assertEqual((code, lines), (1, ["error 3"]))
        base = ov.model_from_gpx(gpx("basic"))
        saved = dict(ov.LIMITS)
        for change in ({"name": "a" * 129}, {"waypoints": [{"lat": 1, "lon": 1, "desc": "a" * 1025}]}):
            model = dict(base, **change)
            with self.assertRaises(ov.RouteError):
                ov.write(model)
            try:
                ov.LIMITS.update(string=200, description=2000)
                data = ov.write(model)
            finally:
                ov.LIMITS.update(saved)
            self.assertEqual(with_file(data, "route")[0], 1)

    def test_generator_refuses_too_many_points(self):
        saved = ov.LIMITS[ov.POINTS]
        try:
            ov.LIMITS[ov.POINTS] = 5
            with self.assertRaisesRegex(ov.RouteError, "the format holds 5"):
                ov.build(gpx("long"))
        finally:
            ov.LIMITS[ov.POINTS] = saved


def reseal(data):
    """Recompute block, section and header CRCs after a deliberate change."""
    d = bytearray(data)
    count = struct.unpack_from("<H", d, 14)[0]
    entries = {struct.unpack_from("<I", d, 128 + 32 * i)[0]: 128 + 32 * i for i in range(count)}
    points_at = struct.unpack_from("<I", d, entries[1] + 8)[0]
    n = struct.unpack_from("<I", d, 20)[0]
    blocks_at = struct.unpack_from("<I", d, entries[2] + 8)[0]
    for k in range((n + 255) // 256):
        chunk = d[points_at + k * 4096:points_at + min((k + 1) * 256, n) * 16]
        struct.pack_into("<I", d, blocks_at + 24 * k + 20, zlib.crc32(chunk))
    for at in entries.values():
        off, length = struct.unpack_from("<II", d, at + 8)
        struct.pack_into("<I", d, at + 24, zlib.crc32(d[off:off + length]))
    struct.pack_into("<I", d, 124, zlib.crc32(d[:124] + d[128:128 + 32 * count]))
    return bytes(d)


class HostileRoute(unittest.TestCase):
    """Each rule of section 6.1 violated alone, CRCs recomputed. Both readers must refuse."""

    def test_rules(self):
        data = annotated()
        count = struct.unpack_from("<H", data, 14)[0]
        entry = {struct.unpack_from("<I", data, 128 + 32 * i)[0]: 128 + 32 * i for i in range(count)}
        at = {k: struct.unpack_from("<I", data, e + 8)[0] for k, e in entry.items()}
        cases = {
            "magic": (0, "<B", 0), "major": (8, "<H", 2), "header size": (12, "<H", 129),
            "section count low": (14, "<H", 2), "section count high": (14, "<H", 17),
            "file size": (16, "<I", len(data) + 1), "point count": (20, "<I", 1), "total": (24, "<I", 1),
            "box": (28, "<i", 900000001), "name ref": (112, "<I", 0xFFFFFFF0),
            "offset overflow": (entry[1] + 8, "<I", 0xFFFFF000), "length overflow": (entry[1] + 12, "<I", 0xFFFFFFF0),
            "count overflow": (entry[1] + 16, "<I", 0x10000001), "record size": (entry[2] + 20, "<H", 23),
            "duplicate type": (entry[3], "<I", 2), "unknown required": (entry[3] + 4, "<I", 1),
            "mandatory not required": (entry[7] + 4, "<I", 0), "latitude": (at[1], "<i", 900000001),
            "elevation": (at[1] + 12, "<i", 900001), "first distance": (at[1] + 8, "<I", 1),
            "distance order": (at[1] + 40, "<I", 0), "block box": (at[2], "<i", 899999999),
            "block distance": (at[2] + 16, "<I", 1), "turn index": (at[3], "<I", 100000),
            "turn distance": (at[3] + 4, "<I", 1), "turn string": (at[3] + 12, "<I", 0xFFFFFFFE),
            "climb order": (at[4] + 4, "<I", 0), "climb distance": (at[4] + 8, "<I", 0),
            "string length": (at[5], "<H", 0), "string control": (at[5] + 2, "<B", 7),
            "string utf-8": (at[5] + 2, "<B", 0xFF), "waypoint": (at[7] + 4, "<i", -1800000001),
            "padding": (128 + 32 * count, "<B", 1),
        }
        if "unknown required" in cases:
            d = bytearray(data)
            struct.pack_into("<II", d, entry[3], 99, 1)
            cases.pop("unknown required")
            variants = {"unknown required": bytes(d)}
        for name, (off, fmt, value) in cases.items():
            d = bytearray(data)
            struct.pack_into(fmt, d, off, value)
            variants[name] = bytes(d)
        for name, bad in variants.items():
            with self.subTest(name):
                if name not in ("section count low", "section count high", "offset overflow", "file size"):
                    bad = reseal(bad)
                with self.assertRaises((ov.RouteError, struct.error)):
                    ov.verify(bad)
                self.assertEqual(with_file(bad, "route")[0], 1, name)

    def test_unknown_optional_section_is_skipped(self):
        d = bytearray(annotated())
        count = struct.unpack_from("<H", d, 14)[0]
        for i in range(count):
            if struct.unpack_from("<I", d, 128 + 32 * i)[0] == 4:
                struct.pack_into("<I", d, 128 + 32 * i, 99)
        code, lines = with_file(reseal(d), "route")
        self.assertEqual(code, 0, lines[-1:])
        self.assertFalse([x for x in lines if x.startswith("C ")])


def main():
    global DUMP
    if "--update-golden" in sys.argv:
        outputs = golden_outputs()
        for name, data in outputs.items():
            with open(os.path.join(GOLD, name + ".ovroute"), "wb") as f:
                f.write(data)
        with open(os.path.join(GOLD, "SHA256SUMS"), "w", encoding="ascii") as f:
            f.write(sums(outputs))
        return
    DUMP = os.path.abspath(sys.argv.pop(1))
    unittest.main()


if __name__ == "__main__":
    main()
