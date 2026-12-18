"""Tests of tools/check_fw_link.py on synthetic build directories. SPDX-License-Identifier: GPL-3.0-or-later"""
import contextlib
import io
import os
import struct
import tempfile
import unittest

from _load import ROOT, load

link = load("check_fw_link")
FUNC, OBJECT = 0x12, 0x11


def elf(symbols):
    """Minimal ELF32: null section, .symtab, .strtab. symbols = [(name, size, info, shndx)]."""
    strings, table = b"\0", struct.pack("<IIIBBH", 0, 0, 0, 0, 0, 0)
    for name, size, info, shndx in symbols:
        table += struct.pack("<IIIBBH", len(strings), 0, size, info, 0, shndx)
        strings += name.encode() + b"\0"
    off_sym, off_str = 52, 52 + len(table)
    shoff = off_str + len(strings)
    header = b"\x7fELF\x01\x01\x01" + b"\0" * 25 + struct.pack("<I", shoff) + b"\0" * 10 + struct.pack("<HH", 40, 3)
    header = header.ljust(52, b"\0")
    sections = (b"\0" * 40 + struct.pack("<10I", 0, 2, 0, 0, off_sym, len(table), 2, 0, 0, 16)
                + struct.pack("<10I", 0, 3, 0, 0, off_str, len(strings), 0, 0, 0, 0))
    return header + table + strings + sections


def archive(names):
    long_names = b"".join(n.encode() + b"/\n" for n in names)
    out, offset = b"!<arch>\n", 0

    def member(name, body):
        return ("%-16s%-32s%-10d`\n" % (name, "", len(body))).encode() + body + (b"\n" if len(body) & 1 else b"")

    out += member("//", long_names)
    for n in names:
        out += member("/%d" % offset, b"x")
        offset += len(n) + 2
    return out


def declared():
    names = set()
    for h in link.HEADERS:
        with open(os.path.join(ROOT, h), encoding="utf-8") as f:
            names |= link.declared_functions(f.read())
    return names


class LinkCheck(unittest.TestCase):
    def build(self, functions, skip_source=None):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        for comp in link.COMPONENTS:
            d = os.path.join(tmp.name, "esp-idf", comp)
            os.makedirs(d)
            src = os.listdir(os.path.join(ROOT, "firmware", "components", comp, "src"))
            with open(os.path.join(d, "lib%s.a" % comp), "wb") as f:
                f.write(archive([s + ".obj" for s in src if s.endswith(".c") and s != skip_source]))
        with open(os.path.join(tmp.name, "openvelo.elf"), "wb") as f:
            f.write(elf(functions))
        return link.check(tmp.name)[0]

    def all_linked(self):
        return [(n, 8, FUNC, 1) for n in sorted(declared() - link.HOST_ONLY)]

    def test_headers_are_parsed(self):
        names = declared()
        for n in ("ds_publish_number", "ds_read", "ds_info", "ds_table", "ds_type_name", "ds_selftest"):
            self.assertIn(n, names)
        self.assertNotIn("ds_id_t", names)

    def test_complete_build_passes(self):
        self.assertEqual(self.build(self.all_linked()), [])

    def test_missing_function_fails(self):
        functions = [s for s in self.all_linked() if s[0] != "ds_read"]
        self.assertEqual(self.build(functions), ["not linked into openvelo.elf: ds_read"])

    def test_symbol_without_a_body_does_not_count(self):
        for bad in ((0, FUNC, 1), (8, FUNC, 0), (8, FUNC, 0xFFF1), (8, OBJECT, 1)):   # empty, undef, ABS, data
            functions = [s for s in self.all_linked() if s[0] != "ds_read"] + [("ds_read",) + bad]
            self.assertEqual(self.build(functions), ["not linked into openvelo.elf: ds_read"], bad)

    def test_uncompiled_source_fails(self):
        self.assertEqual(self.build(self.all_linked(), skip_source="datasource.c"),
                         ["not compiled: core/src/datasource.c"])

    def test_missing_build_is_an_error(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(link.main(["x", os.path.join(ROOT, "no-such-build")]), 2)


if __name__ == "__main__":
    unittest.main()
