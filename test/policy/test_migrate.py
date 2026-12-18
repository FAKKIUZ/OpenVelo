"""Migration between two majors, on a synthetic format. SPDX-License-Identifier: GPL-3.0-or-later"""
import copy
import os
import unittest

from _load import ROOT, load

ovmigrate = load("ovmigrate")
ovschema = load("ovschema")
SCHEMAS = os.path.join(ROOT, "test", "fixtures", "migration", "schemas")
V1 = {"format": "openvelo.demo", "version": 1, "minor": 0, "wheel_mm": 2105}


def to_v2(doc):
    return {"format": doc["format"], "version": 2, "minor": 0, "wheel_m": doc["wheel_mm"] / 1000}


STEPS = {("openvelo.demo", 1): to_v2}


class Migration(unittest.TestCase):
    def run_it(self, doc, to=2, steps=STEPS):
        return ovmigrate.migrate(doc, to, SCHEMAS, steps)

    def test_both_majors_have_a_checked_corpus(self):
        self.assertEqual(ovschema.check_corpus(SCHEMAS), ([], 6))

    def test_v1_to_v2_and_input_unchanged(self):
        before = copy.deepcopy(V1)
        out = self.run_it(V1)
        self.assertEqual(out, {"format": "openvelo.demo", "version": 2, "minor": 0, "wheel_m": 2.105})
        self.assertEqual(V1, before)

    def test_same_major_is_a_copy(self):
        out = self.run_it(V1, to=1)
        self.assertEqual(out, V1)
        self.assertIsNot(out, V1)

    def test_refusals(self):
        cases = {"unknown source major": (dict(V1, version=9), 9, STEPS),
                 "unknown target major": (V1, 3, STEPS),
                 "no step": (V1, 2, {}),
                 "downgrade": (to_v2(V1), 1, STEPS),
                 "invalid input": (dict(V1, wheel_mm=0), 2, STEPS),
                 "unknown field would be lost": (dict(V1, minor=1, extra=1), 2, STEPS),
                 "not ours": ({"format": "other", "version": 1}, 2, STEPS),
                 "bool major": (dict(V1, version=True), 2, STEPS),
                 "step keeps old version": (V1, 2, {("openvelo.demo", 1): lambda d: d}),
                 "step output invalid": (V1, 2, {("openvelo.demo", 1): lambda d: dict(to_v2(d), wheel_m=0)})}
        for what, (doc, to, steps) in cases.items():
            with self.assertRaises(ovmigrate.MigrationError, msg=what):
                self.run_it(doc, to, steps)

    def test_no_product_step_without_a_second_major(self):
        self.assertEqual(ovmigrate.STEPS, {})


if __name__ == "__main__":
    unittest.main()
