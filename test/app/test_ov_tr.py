"""openvelo: every translation keeps the printf fields of its Italian key. SPDX-License-Identifier: GPL-3.0-or-later"""
import pathlib, re, sys

text = (pathlib.Path(__file__).parents[2] / "app/main/ov_tr.inc").read_text(encoding="utf-8")
S = r'"((?:[^"\\]|\\.)*)"'
rows = re.findall(rf"^T\({S}, {S}, {S}\)$", text, re.M)
assert len(rows) == sum(1 for line in text.splitlines() if line.startswith("T(")), "a row does not parse"
FIELD = re.compile(r"%[-+0-9.]*(?:l|ll|z)?[diucsfx%]")
keys = [r[0] for r in rows]
assert len(keys) == len(set(keys)), "key twice"
for it, en, ru in rows:
    assert FIELD.findall(it) == FIELD.findall(en) == FIELD.findall(ru), it
print(f"PASS: {len(rows)} translations")
