#!/usr/bin/env python3
"""Internal-RAM and image size of the last app build, from its linker map. SPDX-License-Identifier: GPL-3.0-or-later

PC only: reads build/app/b/openvelo_cc700pro.map and .bin, writes nothing (except --save), touches no device.
Run tools/app_build/run.sh first.

    size.py [--top N] [--save FILE] [--base FILE] [--dev]   --save keeps the numbers, --base prints the difference to them;
                                                            --dev reads the DEV=1 build (build/app-dev) instead
Numbers are MEASURED-BUILD (link time); free heap at run time is [HW]. The .bss total sums input sections, so it is
about 0.5% below the figure of `idf.py size` (76,677 vs 77,056 B on 2026-12-18): compare runs of this script with each other.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
B = os.path.join(ROOT, "build/app/b")
B_DEV = os.path.join(ROOT, "build/app-dev/b")
NAME = "openvelo_cc700pro"


def bss_symbols(map_text):
    """(size, object, symbol) for every input section of .dram0.bss in the map file."""
    out, in_bss, lines = [], False, map_text.split("\n")
    for i, l in enumerate(lines):
        m = re.match(r"^(\.\S+)\s+0x[0-9a-f]+\s+0x[0-9a-f]+", l)
        if m:
            in_bss = m.group(1) == ".dram0.bss"
        if not in_bss:
            continue
        a = re.match(r"^ (\.\S+|COMMON)\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+(\S+)", l)
        if not a:
            a2 = re.match(r"^ (\.\S+|COMMON)\s*$", l)
            b = re.match(r"^\s+0x[0-9a-f]+\s+0x([0-9a-f]+)\s+(\S+)", lines[i + 1]) if a2 and i + 1 < len(lines) else None
            if b:
                out.append((int(b.group(1), 16), b.group(2), a2.group(1)))
        else:
            out.append((int(a.group(2), 16), a.group(3), a.group(1)))
    return [e for e in out if e[0] > 0]


def main(argv):
    top, save, base, dev, i = 10, None, None, False, 0
    while i < len(argv):
        if argv[i] == "--top" and i + 1 < len(argv):
            if not argv[i + 1].isdigit():
                sys.exit("error: --top needs a number")
            top = int(argv[i + 1]); i += 2
        elif argv[i] == "--save" and i + 1 < len(argv):
            save = argv[i + 1]; i += 2
        elif argv[i] == "--dev":
            dev = True; i += 1
        elif argv[i] == "--base" and i + 1 < len(argv):
            base = argv[i + 1]; i += 2
        else:
            sys.exit(__doc__)
    build = B_DEV if dev else B
    try:
        with open(os.path.join(build, NAME + ".map"), encoding="utf-8", errors="replace") as f:
            syms = bss_symbols(f.read())
        image = os.path.getsize(os.path.join(build, NAME + ".bin"))
    except OSError as e:
        sys.exit("error: %s (run tools/app_build/run.sh first)" % e)
    if not syms:
        sys.exit("error: no .dram0.bss entries in the map file (did the linker map format change?)")
    syms.sort(reverse=True)
    cur = {"image_bytes": image, "bss_bytes": sum(s[0] for s in syms)}
    print("image  %9d B" % cur["image_bytes"])
    print(".bss   %9d B (internal RAM, static)" % cur["bss_bytes"])
    print("top %d .bss:" % top)
    for size, obj, sec in syms[:top]:
        print("  %7d  %s  %s" % (size, re.sub(r"^.*/", "", obj), sec))
    if base:
        try:
            with open(base) as f:
                old = json.load(f)
            diffs = [(k, cur[k] - old[k]) for k in cur]
        except (OSError, ValueError, KeyError, TypeError) as e:
            sys.exit("error: cannot use %s: %s" % (base, e))
        for k, d in diffs:
            print("%-12s %+d B vs %s" % (k, d, base))
    if save:
        with open(save, "w") as f:
            json.dump(cur, f)
        print("saved", save)


if __name__ == "__main__":
    main(sys.argv[1:])
