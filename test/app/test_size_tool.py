"""Host test of tools/app_build/size.py on a made-up linker map. SPDX-License-Identifier: GPL-3.0-or-later"""
import json
import pathlib
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/app_build"))
import size  # noqa: E402

MAP = """\
.dram0.data     0x3fc90000     0x100
 .data.x        0x3fc90000      0x100 esp-idf/main/libmain.a(a.c.obj)

.dram0.bss      0x3fc90100     0x3000
 .bss.one       0x3fc90100      0x800 esp-idf/main/libmain.a(a.c.obj)
 .bss.long_symbol_name_that_wraps
                0x3fc90900     0x1000 esp-idf/main/libmain.a(b.c.obj)
 COMMON         0x3fc91900      0x400 esp-idf/log/liblog.a(l.c.obj)
 .bss.empty     0x3fc91d00        0x0 esp-idf/main/libmain.a(c.c.obj)

.flash.text     0x42000000     0x2000
 .text.f        0x42000000      0x2000 esp-idf/main/libmain.a(a.c.obj)
"""

syms = sorted(size.bss_symbols(MAP), reverse=True)
assert [s[0] for s in syms] == [0x1000, 0x800, 0x400], syms          # one-line, wrapped and COMMON forms; size 0 and other sections left out
assert syms[0][2] == ".bss.long_symbol_name_that_wraps" and "b.c.obj" in syms[0][1], syms[0]


def refuses(*argv):
    try:
        size.main(list(argv))
    except SystemExit as e:
        return e.code != 0
    return False


with tempfile.TemporaryDirectory() as tmp:
    t = pathlib.Path(tmp)
    size.B = str(t)                                                  # a made-up build directory, never the real one
    assert refuses("--top", "0")                                     # no build yet: a message, not a traceback
    (t / (size.NAME + ".map")).write_text(".flash.text 0x42000000 0x10\n")
    (t / (size.NAME + ".bin")).write_bytes(b"x")
    assert refuses("--top", "0")                                     # a map with no .bss at all: an error, not "0 bytes"
    (t / (size.NAME + ".map")).write_text(MAP)
    (t / (size.NAME + ".bin")).write_bytes(b"x" * 1234)
    (t / "bad.json").write_text(json.dumps({"a": 1}))
    assert refuses("--top", "x") and refuses("--bogus")
    assert refuses("--top", "0", "--base", str(t / "missing.json"))
    assert refuses("--top", "0", "--base", str(t / "bad.json"))
    assert not refuses("--top", "0", "--save", str(t / "ok.json"))
    assert json.loads((t / "ok.json").read_text()) == {"image_bytes": 1234, "bss_bytes": 0x1C00}
    assert not refuses("--top", "0", "--base", str(t / "ok.json"))
    size.B_DEV = str(t / "dev")                                      # --dev reads another directory: missing here, then the same files
    assert refuses("--top", "0", "--dev")
    (t / "dev").mkdir()
    (t / "dev" / (size.NAME + ".map")).write_text(MAP)
    (t / "dev" / (size.NAME + ".bin")).write_bytes(b"x" * 99)
    assert not refuses("--top", "0", "--dev", "--save", str(t / "dev.json"))
    assert json.loads((t / "dev.json").read_text()) == {"image_bytes": 99, "bss_bytes": 0x1C00}
print("PASS: size.py reads .bss from a made-up map and refuses bad arguments")
