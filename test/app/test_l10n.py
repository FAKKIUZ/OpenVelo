"""openvelo: l10n_it.inc and l10n_ru.inc: keys, fields, empty or unprintable texts. SPDX-License-Identifier: GPL-3.0-or-later"""
import pathlib, re

MAIN = pathlib.Path(__file__).parents[2] / "app/main"
S = r'"((?:[^"\\]|\\.)*)"'
FIELD = re.compile(r"%[-+0-9.]*(?:l|ll|z)?[diucsfx%]")
RU_ONLY = {"mi", "mph", "ft", "ft/h"}   # imperial units: Italian keeps the English text
NOT_FORMAT = {"%LTHR"}                  # field label, not a printf format
NO_GLYPH = ("\u2013", "\u2265")   # en dash, >=: not in the font; other characters are not checked


def load(name):
    text = (MAIN / name).read_text(encoding="utf-8")
    rows = re.findall(rf"^T\({S}, {S}\)$", text, re.M)
    declared = sum(1 for line in text.splitlines() if line.startswith("T("))
    assert len(rows) == declared, f"{name}: a row does not parse"
    keys = [k for k, _ in rows]
    assert len(keys) == len(set(keys)), f"{name}: key twice"
    for k, v in rows:
        assert v.strip(), f"{name}: empty translation of {k!r}"
        assert not any(c in v for c in NO_GLYPH), f"{name}: no glyph in {v!r}"
        if k not in NOT_FORMAT:
            assert FIELD.findall(k) == FIELD.findall(v), f"{name}: fields of {k!r}"
    return dict(rows)


it, ru = load("l10n_it.inc"), load("l10n_ru.inc")
assert set(it) - set(ru) == set(), f"missing in RU: {sorted(set(it) - set(ru))}"
assert set(ru) - set(it) == RU_ONLY, f"RU only: {sorted(set(ru) - set(it))}"
print(f"PASS: {len(it)} IT, {len(ru)} RU")
