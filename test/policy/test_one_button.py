# SPDX-License-Identifier: GPL-3.0-or-later
"""Buttons of pages and popups come from ov_button() in app/main/ov_button.c; only the map overlay (mapview.c) builds its own."""
import pathlib
import re
import unittest

MAIN = pathlib.Path(__file__).resolve().parents[2] / "app" / "main"
OWN = {"ov_button.c", "mapview.c"}
RAW = re.compile(r"\blv_button_create\s*\(")


class OneButton(unittest.TestCase):
    def test_no_other_button_builders(self):
        hits = []
        for p in sorted(MAIN.iterdir()):
            if p.suffix not in (".c", ".inc") or p.name in OWN:
                continue
            for n, line in enumerate(p.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                if RAW.search(line):
                    hits.append("%s:%d" % (p.name, n))
        self.assertEqual(hits, [])

    def test_builder_is_built(self):
        self.assertIn("ov_button.c", (MAIN / "CMakeLists.txt").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
