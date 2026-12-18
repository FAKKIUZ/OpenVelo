#!/usr/bin/env python3
"""Checks the budget tables of the T1.5 document. SPDX-License-Identifier: GPL-3.0-or-later

A budget table follows a marker  <!-- budget id=X capacity=N margin=N total=N expect=fits|over [includes=Y] -->.
Every line needs a known kind, basis and hardware tag; `total` must equal the sum of the lines (plus the included
table), and `expect` must match whether total + margin is within capacity. This checks arithmetic and labelling,
not whether the figures are right.

    budget.py [DOCUMENT]     exit 0 ok, 1 problems, 2 usage/I-O error
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCUMENT = os.path.join(ROOT, "docs", "architecture", "memory-performance-budget.md")
KINDS = {"static", "stack", "buffer", "heap", "reserve", "image"}
BASES = {"MEASURED-BUILD", "MEASURED-QEMU", "MEASURED-HOST", "CALCULATED", "ESTIMATED", "REPORTED", "PROPOSED"}
HARDWARE = {"-", "H2", "H4"}
HEADER = ["Line", "Kind", "Bytes", "Basis", "Source", "HW"]
MARKER = re.compile(r"^<!-- budget (.*) -->$")


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def check(text):
    """Return (problems, {id: total})."""
    problems, totals = [], {}
    lines = text.splitlines()
    for i, line in enumerate(lines):
        m = MARKER.match(line)
        if not m:
            continue
        attr = dict(p.split("=", 1) for p in m.group(1).split())
        name = attr.get("id", "?")
        missing = {"id", "capacity", "margin", "total", "expect"} - set(attr)
        if missing or name in totals:
            problems.append("%s: bad or duplicate marker" % name)
            continue
        if i + 2 >= len(lines) or cells(lines[i + 1]) != HEADER:
            problems.append("%s: table header must be %s" % (name, HEADER))
            continue
        total, rows = 0, 0
        if "includes" in attr:
            if attr["includes"] not in totals:
                problems.append("%s: includes a table not defined above" % name)
                continue
            total = totals[attr["includes"]]
        for row in lines[i + 3:]:
            if not row.startswith("|"):
                break
            c = cells(row)
            rows += 1
            if len(c) != len(HEADER) or not c[2].isdigit():
                problems.append("%s: malformed row: %s" % (name, row))
                continue
            for value, allowed, what in ((c[1], KINDS, "kind"), (c[3], BASES, "basis"), (c[5], HARDWARE, "HW")):
                if value not in allowed:
                    problems.append("%s: %s: unknown %s %r" % (name, c[0], what, value))
            total += int(c[2])
        totals[name] = total
        if not rows:
            problems.append("%s: empty table" % name)
        if total != int(attr["total"]):
            problems.append("%s: lines add up to %d, marker says %s" % (name, total, attr["total"]))
        verdict = "fits" if total + int(attr["margin"]) <= int(attr["capacity"]) else "over"
        if verdict != attr["expect"]:
            problems.append("%s: result is '%s', marker says '%s'" % (name, verdict, attr["expect"]))
    if not totals:
        problems.append("no budget table found")
    return problems, totals


def main(argv):
    if len(argv) > 2:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        with open(argv[1] if len(argv) == 2 else DOCUMENT, encoding="utf-8") as f:
            problems, totals = check(f.read())
    except (OSError, ValueError) as ex:
        print("error: %s" % ex, file=sys.stderr)
        return 2
    for p in problems:
        print("FAIL " + p)
    if not problems:
        print("budget: %d tables consistent (%s)" % (len(totals), ", ".join("%s=%d" % t for t in totals.items())))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
