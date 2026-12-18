# SPDX-License-Identifier: GPL-3.0-or-later
"""State colours (red, amber, green) come from theme_status() in app/main/theme.c, not from hex literals."""
import pathlib
import re
import unittest

MAIN = pathlib.Path(__file__).resolve().parents[2] / "app" / "main"
# retired near-duplicates: must not come back anywhere
RETIRED = re.compile(r"0x(E0A10F|E3A810|2FA84F)\b", re.I)
# a state colour written as a literal colour (tables of identity colours use plain numbers and are allowed)
LITERAL = re.compile(r"lv_color_hex\(\s*0x(E5484D|E0A30F|2E9E57)\b|#define\s+RED\b", re.I)
# a state colour taken from the generic palette (green, red, orange): use theme_status() instead
PALETTE = re.compile(r"theme_palette\(\s*LV_PALETTE_(GREEN|RED|ORANGE)\b")


class StatusColours(unittest.TestCase):
    def sources(self):
        return [p for p in sorted(MAIN.iterdir()) if p.suffix in (".c", ".h", ".inc") and p.name != "theme.c"]

    def scan(self, rx):
        hits = []
        for p in self.sources():
            for n, line in enumerate(p.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                if rx.search(line):
                    hits.append("%s:%d" % (p.name, n))
        return hits

    def test_no_retired_values(self):
        self.assertEqual(self.scan(RETIRED), [])

    def test_no_literal_state_colours(self):
        self.assertEqual(self.scan(LITERAL), [])

    def test_no_palette_state_colours(self):
        self.assertEqual(self.scan(PALETTE), [])

    def test_theme_defines_them(self):
        t = (MAIN / "theme.c").read_text(encoding="utf-8")
        for v in ("0xC9353C", "0xE5484D", "0xE0A30F", "0x1F7F43", "0x2E9E57"):
            self.assertIn(v, t)


if __name__ == "__main__":
    unittest.main()
