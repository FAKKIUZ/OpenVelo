# SPDX-License-Identifier: GPL-3.0-or-later
"""Radii and spacing of pages and panels use the tokens of app/main/ov_style.h, not bare numbers."""
import pathlib
import re
import unittest

MAIN = pathlib.Path(__file__).resolve().parents[2] / "app" / "main"
FILES = ["ov_pages.c", "ov_home.c", "ov_mappages.inc", "ov_updatepages.inc", "ui.c", "ov_nav.c", "ov_button.c"]
RADIUS = re.compile(r"lv_obj_set_style_radius\([^,;]*,\s*(10|12|14|16)\s*,")
PAD_H = re.compile(r"lv_obj_set_style_pad_hor\([^,;]*,\s*(10|12)\s*,")
GAP = re.compile(r"lv_obj_set_style_pad_(?:row|column)\([^,;]*,\s*(4|6|8|10|12)\s*,")


# the big battery of the charging screen is a drawing, not a panel
EXEMPT = {"ui.c": ("lv_obj_set_style_radius(bat, 12, 0)",)}


class StyleTokens(unittest.TestCase):
    def test_no_bare_values(self):
        hits = []
        for name in FILES:
            for n, line in enumerate((MAIN / name).read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                if any(e in line for e in EXEMPT.get(name, ())):
                    continue
                if RADIUS.search(line) or PAD_H.search(line) or GAP.search(line):
                    hits.append("%s:%d" % (name, n))
        self.assertEqual(hits, [])

    def test_map_card_and_control_centre_follow_theme(self):
        """card_paint and the control-centre colour helpers take theme_colors(): no hex colours, no day/night pairs."""
        nav = (MAIN / "ov_nav.c").read_text(encoding="utf-8", errors="replace")
        m = re.search(r"static void card_paint\([^;]*?\)\n\{.*?\n}\n", nav, re.S)
        self.assertIsNotNone(m)
        pages = (MAIN / "ov_pages.c").read_text(encoding="utf-8", errors="replace")
        helpers = re.findall(r"static lv_color_t cc_\w+_color\(void\)[^\n]*", pages)
        self.assertEqual(len(helpers), 3)
        for body in [m.group(0)] + helpers:
            self.assertNotRegex(body, r"0x[0-9a-fA-F]{6}|lv_color_hex")

    def test_nav_row_discs_are_named(self):
        """nav_row takes a DISC_* name; no hue is shared by more than two roles."""
        pages = (MAIN / "ov_pages.c").read_text(encoding="utf-8", errors="replace")
        self.assertNotRegex(pages, r"nav_row\(\w+, &\w+, 0x")
        style = (MAIN / "ov_style.h").read_text(encoding="utf-8")
        vals = re.findall(r"#define DISC_\w+ (0x[0-9A-Fa-f]{6})", style)
        self.assertGreater(len(vals), 10)
        for v in set(vals):
            self.assertLessEqual(vals.count(v), 2, v)
        rgb = [tuple(int(v[i:i + 2], 16) for i in (2, 4, 6)) for v in sorted(set(vals))]
        for i, a in enumerate(rgb):
            for b in rgb[i + 1:]:
                self.assertGreater(sum(abs(x - y) for x, y in zip(a, b)), 60, (a, b))

    def test_tokens_defined_once(self):
        style = (MAIN / "ov_style.h").read_text(encoding="utf-8")
        for t in ("R_ROW", "R_NAV", "R_BTN", "R_BOX", "R_CTRL", "R_TILE", "R_PANEL", "PAD_H", "PAD_H_S", "GAP_XS", "GAP_S", "GAP", "GAP_M", "GAP_L"):
            self.assertRegex(style, r"#define %s\b" % t)
        for p in sorted(MAIN.iterdir()):
            if p.suffix in (".c", ".h", ".inc") and p.name != "ov_style.h":
                self.assertNotRegex(p.read_text(encoding="utf-8", errors="replace"), r"#define R_(ROW|NAV|BTN|BOX|CTRL|TILE|PANEL)\b", p.name)


if __name__ == "__main__":
    unittest.main()
