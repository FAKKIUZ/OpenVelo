"""Checks on the generated datasources.json and caps.json. SPDX-License-Identifier: GPL-3.0-or-later

`make gen-check` separately proves the committed files match the C table; these tests check their content.
"""
import os
import unittest

from _load import ROOT, load

ovschema = load("ovschema")
GOLDEN = os.path.join(ROOT, "test", "golden", "datasource_ids.txt")


def read(*parts):
    return ovschema.load_json(os.path.join(ROOT, *parts))


def signature(s):
    """The stable part of a source: id, type, quantity, unit, enum values."""
    return (s["id"], s["type"], s.get("quantity", "-"), s.get("unit", "-"), ",".join(s.get("values", [])) or "-")


def golden():
    with open(GOLDEN, encoding="utf-8") as f:
        return [tuple(line.split()) for line in f if line.strip() and not line.startswith("#")]


def stability_problems(recorded, current):
    """Recorded sources must still exist unchanged (enum values may only be appended); new ones must be recorded."""
    now = {s[0]: s for s in current}
    out = []
    for g in recorded:
        s = now.get(g[0])
        if s is None:
            out.append("removed id: " + g[0])
        elif s[1:4] != g[1:4]:
            out.append("changed type/quantity/unit: " + g[0])
        elif s[4] != g[4]:
            old, new = g[4].split(","), s[4].split(",")
            if new[:len(old)] != old:
                out.append("enum values removed or reordered: " + g[0])
            else:
                out.append("appended enum values not recorded: " + g[0])
    ids = {g[0] for g in recorded}
    out += ["id not recorded: " + i for i in now if i not in ids]
    return out


class Generated(unittest.TestCase):
    def setUp(self):
        self.ds = read("generated", "datasources.json")
        self.caps = read("generated", "caps.json")

    def test_validate_against_schemas(self):
        for name, doc in (("datasources", self.ds), ("caps", self.caps)):
            schema = read("schemas", name, name + ".v1.schema.json")
            self.assertEqual(ovschema.validate(schema, doc), [], name)

    def test_ids_unique(self):
        ids = [s["id"] for s in self.ds["sources"]]
        self.assertEqual(len(ids), len(set(ids)))

    def test_fields_match_type(self):
        for s in self.ds["sources"]:
            extra = set(s) - {"id", "type", "stale_ms"}
            want = {"number": {"quantity", "unit", "decimals"}, "enum": {"values"}}.get(s["type"], set())
            self.assertEqual(extra, want, s["id"])

    def test_units_are_canonical(self):
        units = {"speed": "m/s", "vertical_speed": "m/s", "distance": "m", "altitude": "m", "duration": "s",
                 "ratio": "1", "angle": "rad", "frequency": "Hz", "power": "W", "temperature": "K", "count": "1"}
        for s in self.ds["sources"]:
            if s["type"] == "number":
                self.assertEqual(s["unit"], units.get(s["quantity"]), s["id"])

    def test_caps_consistency(self):
        self.assertEqual(self.caps["datasources"], {"major": self.ds["version"], "count": len(self.ds["sources"])})
        self.assertEqual(self.caps["limits"]["status"], "provisional")
        self.assertEqual(self.caps["widgets"]["status"], "provisional")

    def test_identity_is_board_and_build_only(self):
        self.assertEqual(set(self.caps["build"]), {"firmware_version"})
        known = read("compat", "examples", "identity-cc700pro-example.json")
        self.assertEqual(self.caps["board"], {"id": known["board_id"], "chip": known["soc"]["chip"],
                                              "flash_mb": known["flash"]["size_mb"],
                                              "psram_mb": known["psram"]["size_mb"]})


class Stability(unittest.TestCase):
    def test_current_ids_match_golden(self):
        current = [signature(s) for s in read("generated", "datasources.json")["sources"]]
        self.assertEqual(stability_problems(golden(), current), [])

    def test_detects_breaking_changes(self):
        base = [("a.b", "number", "speed", "m/s", "-"), ("a.e", "enum", "-", "-", "x,y")]
        self.assertEqual(stability_problems(base, base), [])
        self.assertEqual(stability_problems(base, list(reversed(base))), [])
        cases = {"removed id": base[:1],
                 "changed type": [("a.b", "number", "speed", "km/h", "-"), base[1]],
                 "removed or reordered": [base[0], ("a.e", "enum", "-", "-", "y,x")],
                 "appended enum": [base[0], ("a.e", "enum", "-", "-", "x,y,z")],
                 "not recorded": base + [("a.c", "bool", "-", "-", "-")]}
        for want, current in cases.items():
            problems = stability_problems(base, current)
            self.assertTrue(problems and want in problems[0], (want, problems))


if __name__ == "__main__":
    unittest.main()
