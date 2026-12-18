#!/usr/bin/env python3
"""Checks what a firmware build really contains. SPDX-License-Identifier: GPL-3.0-or-later

A successful build only proves that sources compile: the linker silently drops code that nothing calls. This check
reads the build directory (standard library only, no toolchain, no device) and fails unless
  1. every source of the portable components is a member of its component archive (compiled), and
  2. every function declared in the registry headers is defined in openvelo.elf (linked), except those in HOST_ONLY.
It says nothing about behaviour on hardware.

    check_fw_link.py BUILD_DIR     exit 0 ok, 1 something is missing, 2 usage/I-O/format error
"""
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMPONENTS = ("activity", "core", "geo")
HEADERS = ("firmware/components/core/include/datasource.h",
           "firmware/components/core/include/datasource_selftest.h")
HOST_ONLY = {"ds_type_name"}   # used by the host generator only; nothing on the device needs it
PROTOTYPE = re.compile(r"^(?!typedef\b)[A-Za-z_][\w \t]*?[ \t\*]+(ds_\w+)\s*\(", re.M)


def declared_functions(text):
    return set(PROTOTYPE.findall(re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)))


def elf_functions(data):
    """Names of functions with a body defined in a section of a 32-bit little-endian ELF."""
    if data[:6] != b"\x7fELF\x01\x01":
        raise ValueError("not a 32-bit little-endian ELF file")
    shoff = struct.unpack_from("<I", data, 32)[0]
    shentsize, shnum = struct.unpack_from("<HH", data, 46)
    sections = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
    found = set()
    for s in sections:
        if s[1] != 2:                                        # SHT_SYMTAB
            continue
        off, size, link, entsize = s[4], s[5], s[6], s[9]
        strings = data[sections[link][4]:sections[link][4] + sections[link][5]]
        for p in range(off, off + size, entsize):
            name, _, sym_size, info, _, shndx = struct.unpack_from("<IIIBBH", data, p)
            if info & 0xF == 2 and sym_size > 0 and 0 < shndx < 0xFF00:      # STT_FUNC, defined, not ABS
                found.add(strings[name:strings.index(b"\0", name)].decode("ascii", "replace"))
    return found


def archive_members(data):
    if data[:8] != b"!<arch>\n":
        raise ValueError("not an ar archive")
    members, long_names, p = set(), b"", 8
    while p + 60 <= len(data):
        name = data[p:p + 16].decode("ascii").rstrip()
        size = int(data[p + 48:p + 58])
        body = data[p + 60:p + 60 + size]
        if name == "//":
            long_names = body
        elif name not in ("/", "/SYM64/"):
            if name.startswith("/"):
                start = int(name[1:])
                name = long_names[start:long_names.index(b"\n", start)].decode("ascii")
            members.add(name.rstrip("/"))
        p += 60 + size + (size & 1)
    return members


def read(path):
    with open(path, "rb") as f:
        return f.read()


def check(build_dir, root=ROOT):
    """Return (problems, number of sources checked, number of functions checked)."""
    problems, n_src = [], 0
    for comp in COMPONENTS:
        src = os.path.join(root, "firmware", "components", comp, "src")
        members = archive_members(read(os.path.join(build_dir, "esp-idf", comp, "lib%s.a" % comp)))
        for f in sorted(os.listdir(src)):
            if f.endswith(".c"):
                n_src += 1
                if f + ".obj" not in members:
                    problems.append("not compiled: %s/src/%s" % (comp, f))
    wanted = set()
    for h in HEADERS:
        names = declared_functions(read(os.path.join(root, h)).decode("utf-8"))
        if not names:
            problems.append("no function declaration found in " + h)
        wanted |= names
    wanted -= HOST_ONLY
    linked = elf_functions(read(os.path.join(build_dir, "openvelo.elf")))
    problems += ["not linked into openvelo.elf: " + n for n in sorted(wanted - linked)]
    return problems, n_src, len(wanted)


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        problems, n_src, n_fn = check(argv[1])
    except (OSError, ValueError, struct.error, IndexError) as ex:
        print("error: %s" % ex, file=sys.stderr)
        return 2
    for p in problems:
        print("FAIL " + p)
    if not problems:
        print("link check: %d sources compiled, %d registry functions linked" % (n_src, n_fn))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
