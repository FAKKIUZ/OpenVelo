"""Host test of tools/release_fw.py, with a throwaway key. SPDX-License-Identifier: GPL-3.0-or-later"""
import contextlib
import hashlib
import io
import json
import pathlib
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import release_fw  # noqa: E402


def image(version=b"0.2.0", chip=9):
    d = bytearray(4096)
    d[0] = 0xE9
    struct.pack_into("<H", d, 12, chip)
    struct.pack_into("<I", d, 32, 0xABCD5432)
    d[48:48 + len(version)] = version
    return bytes(d)


with tempfile.TemporaryDirectory() as tmp:
    t = pathlib.Path(tmp)
    for name in ("mine", "other"):
        subprocess.run(["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", t / f"{name}.pem"], check=True)
    pub = subprocess.run(["openssl", "ec", "-in", t / "mine.pem", "-pubout"], check=True, capture_output=True, text=True).stdout
    header = t / "key.h"
    header.write_text("#define K \\\n" + " \\\n".join(f'    "{line}\\n"' for line in pub.strip().split("\n")) + "\n")
    (t / "en.txt").write_text("Fixes")
    (t / "long.txt").write_text("x" * 601)

    def run(data, key="mine", notes="en.txt"):
        (t / "app.bin").write_bytes(data)
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                release_fw.main(["--image", str(t / "app.bin"), "--notes-en", str(t / notes), "--key", str(t / f"{key}.pem"),
                                 "--pubkey-header", str(header), "--out", str(t / "out")])
            except SystemExit as e:
                return str(e.code)
        return None

    out = t / "out"
    assert "wrong private key" in run(image(), key="other") and not out.exists()
    assert "not X.Y.Z" in run(image(b"poc-0.1")) and not out.exists()
    assert "not an ESP32-S3" in run(image(chip=5)) and not out.exists()
    assert "limit is 600" in run(image(), notes="long.txt") and not out.exists()
    assert run(image()) is None
    m = json.loads((out / "0.2.0/update.json").read_bytes())
    assert m == {"format": 1, "version": "0.2.0", "board": "cc700pro", "file": "openvelo-cc700pro-0.2.0.bin", "size": 4096,
                 "sha256": hashlib.sha256(image()).hexdigest(), "notes": {"en": "Fixes"}}
    assert (out / "0.2.0" / m["file"]).read_bytes() == image()
    assert 0 < (out / "0.2.0/update.json.sig").stat().st_size <= 72

print("PASS: firmware release files")
