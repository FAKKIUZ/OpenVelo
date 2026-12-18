#!/usr/bin/env python3
"""Repository and package guard: no vendor firmware, no flash/eMMC backups.

SPDX-License-Identifier: GPL-3.0-or-later

Policy (docs/architecture/emmc-file-policy.md, section "Vendor firmware and backups"): OpenVelo never includes or
redistributes the proprietary GEOID firmware, and backups of a user's device never enter the repository or a
release package. This script is a *heuristic safety net*, not proof: it recognises the shapes such files have.
It only reads files; it never modifies anything and never touches a device.

Usage:
    guard_no_vendor_firmware.py [--json] [PATH ...]

PATH may be a directory, a file or a .zip archive. With no PATH the repository root is scanned (files known to git:
tracked, staged or untracked-but-not-ignored). Exit status: 0 clean, 1 violations found, 2 usage or I/O error.

Rules:
    R1 name       file name looks like a backup/dump (binary-looking extensions only)
    R2 esp-image  an ESP application or bootloader image that is not an OpenVelo application image
    R3 flash-dump partition table magic (AA 50) at flash offset 0x8000: a whole-flash dump
    R4 large-blob binary of 1 MiB or more that is not a recognised, allowed data type
    R5 fs-image   FAT filesystem image (eMMC backup) of 1 MiB or more
    R6 marker     binary file containing vendor-firmware identifier strings
"""
import io
import json
import os
import re
import struct
import subprocess
import sys
import zipfile

ALLOWED_APP_PROJECTS = {"openvelo"}
LARGE = 1 << 20
HEAD = 0x8010                      # enough to see the app descriptor, the 0x8000 table magic and FAT markers
CHUNK = 1 << 20
MAX_SCAN = 1 << 30                 # members larger than this are reported as unscannable
MAX_ZIP_DEPTH = 3

TEXT_EXT = {".md", ".txt", ".json", ".py", ".c", ".h", ".csv", ".yml", ".yaml", ".sh", ".cmake", ".rst", ".html",
            ".toml", ".cfg", ".ini", ".mk", ".in", ".svg", ".jsonl"}
NAME_PATTERNS = [re.compile(p, re.I) for p in (
    r"(^|[\\/._-])backup[-_.]",
    r"original[-_.]?flash",
    r"(^|[\\/._-])ota_[01]([\\/._-]|$)",
    r"flash[-_.]?(dump|image|backup)",
    r"emmc[-_.]?(dump|image|backup)",
    r"esp32s?3?[-_.]?backup",
    r"\.(img|dump|rom)$",
)]
MARKERS = [b"BRAND_OVERSEA_GEOID", b"CC700Pro_V", b"Modules/Middlewares", b"MidLcd", b"MidVFSMount",
           b"KeyFunc_SwitchPage"]
MAX_MARKER = max(len(m) for m in MARKERS)


class Violation:
    def __init__(self, rule, path, detail):
        self.rule, self.path, self.detail = rule, path, detail

    def as_dict(self):
        return {"rule": self.rule, "path": self.path, "detail": self.detail}

    def __str__(self):
        return "%s %s: %s" % (self.rule, self.path, self.detail)


def esp_image_info(head):
    """None if `head` is not an ESP image; else {'project': name-or-None}."""
    if len(head) < 24 or head[0] != 0xE9 or not 1 <= head[1] <= 16:
        return None
    if struct.unpack_from("<H", head, 12)[0] > 31:       # chip id
        return None
    project = None
    if len(head) >= 112 and struct.unpack_from("<I", head, 32)[0] == 0xABCD5432:
        project = head[80:112].split(b"\0")[0].decode("ascii", "replace")
    return {"project": project}


def is_binary(head):
    return b"\0" in head[:8192]


def allowed_data_type(head):
    return (head.startswith(b"mapsforge binary OSM") or head.startswith(b"\x89PNG") or head.startswith(b"\xff\xd8")
            or head[:4] in (b"\x00\x01\x00\x00", b"OTTO", b"wOFF", b"wOF2"))


def scan_stream(name, size, opener, depth=0):
    """Scan one file given its display name, size and a callable returning a readable binary stream."""
    out = []
    ext = os.path.splitext(name)[1].lower()
    if ext not in TEXT_EXT and any(p.search(name) for p in NAME_PATTERNS):
        out.append(Violation("R1", name, "name looks like a backup or dump"))
    if size > MAX_SCAN:
        out.append(Violation("R4", name, "too large to scan (%d bytes)" % size))
        return out
    with opener() as f:
        head = f.read(HEAD)
        if ext == ".zip" or head[:4] == b"PK\x03\x04":
            if depth >= MAX_ZIP_DEPTH:
                out.append(Violation("R4", name, "archive nested too deeply to scan"))
                return out
            f.close()
            raw = opener()
            try:
                src = io.BytesIO(raw.read()) if depth > 0 else raw   # members of an archive are not seekable
                with zipfile.ZipFile(src) as zf:
                    for info in zf.infolist():
                        if info.is_dir():
                            continue
                        out += scan_stream("%s!%s" % (name, info.filename), info.file_size,
                                           lambda i=info, z=zf: z.open(i), depth + 1)
            except zipfile.BadZipFile:
                out.append(Violation("R4", name, "unreadable archive"))
            finally:
                raw.close()
            return out
        binary = is_binary(head)
        esp = esp_image_info(head) if binary else None
        if esp is not None:
            if esp["project"] is None:
                out.append(Violation("R2", name, "ESP image without an application descriptor "
                                                 "(bootloader or foreign image)"))
            elif esp["project"] not in ALLOWED_APP_PROJECTS:
                out.append(Violation("R2", name, "ESP application image of project '%s'" % esp["project"]))
        if len(head) >= 0x8002 and head[0x8000:0x8002] == b"\xaa\x50":
            out.append(Violation("R3", name, "partition table at 0x8000: looks like a full flash dump"))
        fat = head[510:512] == b"\x55\xaa" and (head[54:57] == b"FAT" or head[82:87] == b"FAT32")
        if fat and size >= LARGE:
            out.append(Violation("R5", name, "FAT filesystem image"))
        if binary and size >= LARGE and not fat and esp is None and not allowed_data_type(head):
            out.append(Violation("R4", name, "binary of %d bytes with no recognised allowed type" % size))
        if binary and not head.startswith(b"mapsforge binary OSM"):
            tail = head
            found = set()
            while True:
                for m in MARKERS:
                    if m in tail:
                        found.add(m)
                nxt = f.read(CHUNK)
                if not nxt:
                    break
                tail = tail[-MAX_MARKER:] + nxt
            if found:
                out.append(Violation("R6", name, "vendor firmware markers: %s" %
                                     ", ".join(sorted(m.decode() for m in found))))
    return out


def repo_files(root):
    """Files known to git under `root` (tracked, staged, untracked but not ignored), else a plain walk."""
    if os.path.isdir(os.path.join(root, ".git")):
        try:
            data = subprocess.run(["git", "-C", root, "ls-files", "-z", "-c", "-o", "--exclude-standard"],
                                  check=True, capture_output=True).stdout
            return [p for p in data.decode("utf-8", "surrogateescape").split("\0") if p]
        except (OSError, subprocess.CalledProcessError):
            pass
    found = []
    for d, _, files in os.walk(root):
        for fn in files:
            found.append(os.path.relpath(os.path.join(d, fn), root))
    return found


def scan_path(path):
    out = []
    if os.path.isdir(path):
        for rel in sorted(repo_files(path)):
            full = os.path.join(path, rel)
            if os.path.isfile(full) and not os.path.islink(full):
                out += scan_stream(rel, os.path.getsize(full), lambda p=full: open(p, "rb"))
    elif os.path.isfile(path):
        out += scan_stream(os.path.basename(path), os.path.getsize(path), lambda: open(path, "rb"))
    else:
        raise FileNotFoundError(path)
    return out


def main(argv):
    args = [a for a in argv if a != "--json"]
    as_json = "--json" in argv
    if any(a.startswith("-") for a in args):
        print(__doc__, file=sys.stderr)
        return 2
    paths = args or [os.path.dirname(os.path.dirname(os.path.abspath(__file__)))]
    violations = []
    try:
        for p in paths:
            violations += scan_path(p)
    except OSError as e:
        print("guard: %s" % e, file=sys.stderr)
        return 2
    if as_json:
        print(json.dumps([v.as_dict() for v in violations], indent=2))
    else:
        for v in violations:
            print(v)
        print("guard: %s" % ("%d violation(s)" % len(violations) if violations else "clean"))
    return 1 if violations else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
