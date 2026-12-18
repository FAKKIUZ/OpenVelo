"""Tests of tools/guard_no_vendor_firmware.py. SPDX-License-Identifier: GPL-3.0-or-later
Fixtures are generated in temporary directories; no vendor firmware is ever needed or stored."""
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile

from _load import ROOT, load

guard = load("guard_no_vendor_firmware")


def esp_image(project, size=4096):
    """A minimal fake ESP application image header with an app descriptor naming `project`."""
    b = bytearray(size)
    b[0] = 0xE9
    b[1] = 3
    struct.pack_into("<H", b, 12, 9)                         # chip id: ESP32-S3
    struct.pack_into("<I", b, 32, 0xABCD5432)                # app descriptor magic
    name = project.encode()
    b[80:80 + len(name)] = name
    return bytes(b)


def rules(violations):
    return sorted({v.rule for v in violations})


class GuardTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = self._tmp.name

    def tearDown(self):
        self._tmp.cleanup()

    def put(self, name, data=b"", size=None):
        p = os.path.join(self.dir, name)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as f:
            f.write(data)
            if size is not None and size > len(data):
                f.truncate(size)
        return p

    def scan(self):
        return guard.scan_path(self.dir)

    # ---- clean tree -------------------------------------------------------------------------------------
    def test_clean_tree_passes(self):
        self.put("README.md", b"# docs mention CC700Pro_V1.712 and BRAND_OVERSEA_GEOID as plain text\n")
        self.put("data/map.map", b"mapsforge binary OSM" + b"\0" * 64, size=3 << 20)
        self.put("img/shot.png", b"\x89PNG\r\n\x1a\n" + b"\0" * 32, size=2 << 20)
        self.put("pkg/openvelo.bin", esp_image("openvelo"))
        self.assertEqual(self.scan(), [])

    # ---- each rule is triggered by a planted file ----------------------------------------------------------
    def test_r1_backup_names(self):
        for name in ("original-flash-16MB.bin", "backup-2026-ota_0.bin", "dumps/emmc_dump.bin", "x/ota_1.bin",
                     "full.img"):
            self.put(name, b"\0\1\2\3")
        v = self.scan()
        self.assertEqual(rules(v), ["R1"])
        self.assertEqual(len(v), 5)

    def test_r1_ignores_text_files_named_backup(self):
        self.put("docs/backup-bundle.md", b"# backup bundle format\n")
        self.assertEqual(self.scan(), [])

    def test_r2_foreign_esp_image(self):
        self.put("a.bin", esp_image("CC700Pro"))
        v = self.scan()
        self.assertEqual(rules(v), ["R2"])
        self.assertIn("CC700Pro", v[0].detail)

    def test_r2_bootloader_like_image_without_descriptor(self):
        b = bytearray(4096)
        b[0], b[1] = 0xE9, 2
        struct.pack_into("<H", b, 12, 9)
        self.put("boot.bin", bytes(b))
        self.assertEqual(rules(self.scan()), ["R2"])

    def test_r2_allows_our_own_image(self):
        self.put("openvelo.bin", esp_image("openvelo"))
        self.assertEqual(self.scan(), [])

    def test_r3_full_flash_dump(self):
        data = bytearray(0x9000)
        data[0x8000:0x8002] = b"\xaa\x50"
        self.put("firmware16.bin", bytes(data), size=16 << 20)
        v = self.scan()
        self.assertIn("R3", rules(v))

    def test_r4_large_unknown_binary(self):
        self.put("blob.bin", b"\0\1\2\3" * 16, size=2 << 20)
        self.assertEqual(rules(self.scan()), ["R4"])

    def test_r5_fat_image(self):
        boot = bytearray(512)
        boot[82:87] = b"FAT32"
        boot[510:512] = b"\x55\xaa"
        self.put("card.bin", bytes(boot), size=2 << 20)
        self.assertIn("R5", rules(self.scan()))

    def test_r6_marker_in_binary_but_not_in_text(self):
        self.put("small.bin", b"\0\0xx" + b"BRAND_OVERSEA_GEOID" + b"\0")
        self.put("notes.txt", b"BRAND_OVERSEA_GEOID\n")
        v = self.scan()
        self.assertEqual([(x.rule, x.path) for x in v], [("R6", "small.bin")])

    def test_r6_marker_across_chunk_boundary(self):
        marker = b"BRAND_OVERSEA_GEOID"
        pad = guard.HEAD + guard.CHUNK - 7              # marker straddles the first chunk boundary
        self.put("straddle.bin", b"\0" + b"A" * (pad - 1) + marker + b"\0")
        self.assertIn("R6", rules(self.scan()))            # (also R4: an unrecognised blob over 1 MiB)

    # ---- archives -------------------------------------------------------------------------------------------
    def test_planted_file_inside_zip_is_found(self):
        zp = os.path.join(self.dir, "release.zip")
        with zipfile.ZipFile(zp, "w") as z:
            z.writestr("readme.txt", "hello")
            z.writestr("tools/original-flash-16MB.bin", b"\0\1\2")
            z.writestr("pkg/app.bin", esp_image("SomethingElse"))
        v = self.scan()
        self.assertEqual(rules(v), ["R1", "R2"])
        self.assertTrue(all("release.zip!" in x.path for x in v))

    def test_planted_file_inside_nested_zip_is_found(self):
        inner = os.path.join(self.dir, "inner.zip")
        with zipfile.ZipFile(inner, "w") as z:
            z.writestr("a.bin", esp_image("CC700Pro"))
        with open(inner, "rb") as f:
            data = f.read()
        os.remove(inner)
        with zipfile.ZipFile(os.path.join(self.dir, "outer.zip"), "w") as z:
            z.writestr("inner.zip", data)
        self.assertEqual(rules(self.scan()), ["R2"])

    def test_clean_zip_passes(self):
        with zipfile.ZipFile(os.path.join(self.dir, "ok.zip"), "w") as z:
            z.writestr("README.md", "text")
            z.writestr("openvelo.bin", esp_image("openvelo"))
        self.assertEqual(self.scan(), [])

    # ---- command line -------------------------------------------------------------------------------------
    def run_cli(self, *args):
        return subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "guard_no_vendor_firmware.py"), *args],
                              capture_output=True, text=True)

    def test_cli_exit_codes(self):
        self.assertEqual(self.run_cli(self.dir).returncode, 0)
        self.put("original-flash-16MB.bin", b"\0\1")
        r = self.run_cli(self.dir)
        self.assertEqual(r.returncode, 1)
        self.assertIn("R1", r.stdout)
        self.assertEqual(self.run_cli(os.path.join(self.dir, "missing")).returncode, 2)
        self.assertEqual(self.run_cli("--bogus").returncode, 2)

    # ---- the repository itself ----------------------------------------------------------------------------
    def test_repository_is_clean(self):
        v = guard.scan_path(ROOT)
        self.assertEqual([str(x) for x in v], [])

    def test_repository_check_fails_when_a_backup_is_planted(self):
        """Plants a fake backup in a copy of the repository layout (a temp dir), never in the real tree."""
        self.put("tools/guard_ok.py", b"print(1)\n")
        self.put("firmware/vendor_ota_0.bin", esp_image("CC700Pro", 8192))
        self.assertEqual(rules(self.scan()), ["R1", "R2"])


if __name__ == "__main__":
    unittest.main()
