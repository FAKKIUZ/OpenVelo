"""Configuration schemas and cross-file rules (tools/ovconfig_check.py). SPDX-License-Identifier: GPL-3.0-or-later"""
import json
import os
import shutil
import tempfile
import unittest

from _load import ROOT, load

cc = load("ovconfig_check")
ov = load("ovschema")
SAMPLE = os.path.join(ROOT, "samples", "openvelo")
PROFILE, SCREEN, WIDGET = "config/profiles/road.json", "config/screens/main.json", "config/widgets/next-turn.json"


class Tree(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, tmp, True)
        self.tree = os.path.join(tmp, "openvelo")
        shutil.copytree(SAMPLE, self.tree)

    def edit(self, rel, change):
        path = os.path.join(self.tree, rel)
        doc = ov.load_json(path)
        change(doc)
        with open(path, "w") as f:
            json.dump(doc, f)

    def problems(self):
        return cc.check_tree(self.tree, ROOT)

    def expect(self, text):
        found = self.problems()
        self.assertTrue(any(text in p for p in found), (text, found))


class Rules(Tree):
    """One planted fault per rule; the untouched sample is clean."""

    def test_sample_is_clean(self):
        self.assertEqual(self.problems(), [])

    def screen(self, index, **fields):
        self.edit(SCREEN, lambda d: d["widgets"][index].update(fields))

    def test_unknown_profile(self):
        self.edit("config/settings.json", lambda d: d.update(active_profile="nope"))
        self.expect("unknown profile")

    def test_missing_settings(self):
        os.remove(os.path.join(self.tree, "config", "settings.json"))
        self.expect("missing")

    def test_unknown_references(self):
        self.edit(PROFILE, lambda d: d.update(screens=["nope"], theme="nope", bike="nope"))
        self.screen(4, widget="nope")
        for kind in ("screen", "theme", "bike", "widget"):
            self.expect("unknown %s 'nope'" % kind)

    def test_file_name_must_match_id(self):
        self.edit(PROFILE, lambda d: d.update(id="other"))
        self.expect("file name must be")

    def test_screen_listed_twice(self):
        self.edit(PROFILE, lambda d: d.update(screens=["main", "main"]))
        self.expect("listed twice")

    def test_climb_category_order(self):
        self.edit(PROFILE, lambda d: d["climbs"].update(category_scores=[5, 4, 3, 2, 1]))
        self.expect("must increase")

    def test_climb_merge_gap_order(self):
        self.edit(PROFILE, lambda d: d["climbs"].update(merge_gap_min_m=600))
        self.expect("larger than merge_gap_max_m")

    def test_alerts(self):
        self.edit(PROFILE, lambda d: d.update(alerts=[{"source": "gnss.fix"}]))
        self.expect("not a known number")
        self.expect("no threshold")

    def test_duplicate_widget_id(self):
        self.screen(1, id="speed")
        self.expect("duplicate id")

    def test_outside_grid(self):
        self.screen(0, w=5)
        self.expect("outside the grid")

    def test_overlap(self):
        self.screen(1, y=0)
        self.expect("overlaps")

    def test_grid_too_large(self):
        self.edit(SCREEN, lambda d: d.update(grid={"columns": 5, "rows": 8}))
        self.expect("grid larger")

    def test_unknown_source_and_wrong_type(self):
        self.screen(0, source="speed.nope")
        self.screen(1, source="gnss.fix")
        self.expect("unknown data source")
        self.expect("cannot show a enum source")

    def test_per_type_fields(self):
        self.screen(0, min=0)
        self.edit(SCREEN, lambda d: d["widgets"][3].pop("max"))
        self.expect("field 'min' not used by number")
        self.expect("missing 'max'")

    def test_min_below_max(self):
        self.screen(3, min=1, max=1)
        self.expect("min must be below max")

    def test_text_needs_exactly_one_content(self):
        self.edit(WIDGET, lambda d: d["parts"][2].update(text="x"))
        self.expect("exactly one")

    def test_expanded_widget_limit(self):
        parts = [{"id": "p%d" % i, "type": "shape", "shape": "rect", "x": i % 4, "y": i // 4, "w": 1, "h": 1}
                 for i in range(9)]
        self.edit(WIDGET, lambda d: d.update(grid={"columns": 4, "rows": 3}, parts=parts))
        self.expect("13 widgets after expansion, limit 12")

    def test_too_many_screens_and_profiles(self):
        self.edit(PROFILE, lambda d: d.update(screens=["s%d" % i for i in range(11)]))
        doc = ov.load_json(os.path.join(self.tree, PROFILE))
        for i in range(8):
            with open(os.path.join(self.tree, "config", "profiles", "p%d.json" % i), "w") as f:
                json.dump(dict(doc, id="p%d" % i), f)
        self.expect("more than 10 screens")
        self.expect("more than 8 profiles")

    def test_unknown_major_and_unloadable(self):
        self.edit(PROFILE, lambda d: d.update(version=2))
        with open(os.path.join(self.tree, SCREEN), "w") as f:
            f.write('{"minor":1e400}')
        self.expect("unknown or missing major")
        self.expect("not loadable")


class Manifest(Tree):
    def put(self, *paths):
        files = [{"path": p, "size": 1, "sha256": "0" * 64, "installed_by": "t"} for p in paths]
        with open(os.path.join(self.tree, "manifest.json"), "w") as f:
            json.dump({"format": "openvelo.manifest", "version": 1, "minor": 0, "files": files}, f)

    def test_managed_files_accepted(self):
        self.put("LAYOUT", "config/settings.json", "maps/a.map", "bikes/b.json")
        self.assertEqual(self.problems(), [])

    def test_files_not_ours_rejected(self):
        for path in ("MAP/vendor.map", "x.fit", "manifest.json", "DCIM/a.jpg"):
            self.put(path)
            self.expect("not in a directory OpenVelo manages")

    def test_escaping_paths_rejected_by_schema(self):
        for path in ("../MAP/a", "/MAP/a", "maps/../../a", "maps/a\n", ".tmp/a", "maps\\a"):
            self.put(path)
            self.assertTrue(self.problems(), repr(path))

    def test_reserved_leftover_and_case(self):
        self.put("maps/CON.map", "maps/a.old", "maps/B.map", "maps/b.map")
        for text in ("reserved name", "leftover", "listed twice"):
            self.expect(text)


class Capabilities(unittest.TestCase):
    """caps.json tells defined formats apart from those the firmware supports."""

    def setUp(self):
        self.formats = ov.load_json(os.path.join(ROOT, "generated", "caps.json"))["formats"]

    def test_defined_matches_the_schemas(self):
        schemas = os.path.join(ROOT, "schemas")
        want = {"openvelo." + n: sorted(ov.schema_majors(os.path.join(schemas, n)))
                for n in os.listdir(schemas) if n != "trivial"}
        self.assertEqual({f["format"]: f["defined_majors"] for f in self.formats}, want)

    def test_supported_is_only_what_the_firmware_has(self):
        for f in self.formats:
            self.assertLessEqual(set(f["supported_majors"]), set(f["defined_majors"]), f["format"])
        self.assertEqual([f["format"] for f in self.formats if f["supported_majors"]], ["openvelo.datasources"])


if __name__ == "__main__":
    unittest.main()
