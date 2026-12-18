#!/usr/bin/env python3
"""Prepares the files of a firmware Release: the image, update.json and its signature (docs/adr/010-self-update.md).

    tools/app_build/run.sh
    python3 -B -I tools/release_fw.py --key private.pem --notes-en en.txt [--notes-it it.txt] [--notes-ru ru.txt]

Writes to build/release/<version>/ and publishes nothing. The version is the one inside the image (PROJECT_VER in
app/CMakeLists.txt). SPDX-License-Identifier: GPL-3.0-or-later
"""
import argparse
import hashlib
import json
import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
KEY = os.environ.get("OPENVELO_RELEASE_KEY")    # path of the private signing key; or pass --key
BOARD = "cc700pro"
MAX_IMAGE = 0x7D0000    # ota_0 on the device
MAX_MANIFEST = 4096     # OV_UPDATE_MANIFEST_MAX
MAX_NOTES = 600         # bytes of UTF-8, per language


def fail(why):
    sys.exit("error: " + why)


def image_version(data):
    if len(data) < 80 or data[0] != 0xE9 or struct.unpack_from("<H", data, 12)[0] != 9:
        fail("not an ESP32-S3 application image")
    if struct.unpack_from("<I", data, 32)[0] != 0xABCD5432:
        fail("the image has no application description")
    if len(data) > MAX_IMAGE:
        fail("the image does not fit in ota_0")
    version = data[48:80].split(b"\0", 1)[0].decode("ascii", "replace")
    part = r"(0|[1-9][0-9]{0,2})"
    if not re.fullmatch(rf"{part}\.{part}\.{part}", version):
        fail(f"the version in the image is {version!r}, not X.Y.Z: set PROJECT_VER and build again")
    return version


def read_notes(path, lang):
    text = pathlib.Path(path).read_text(encoding="utf-8").strip()
    if not text:
        fail(f"the {lang} notes are empty")
    if len(text.encode()) > MAX_NOTES:
        fail(f"the {lang} notes are {len(text.encode())} bytes, the limit is {MAX_NOTES}")
    if any(ord(c) < 0x20 and c != "\n" for c in text):
        fail(f"the {lang} notes contain a control character (a tab?)")
    return text


def public_key(header):
    pem = "".join(re.findall(r'"([^"]*)\\n"', header.read_text()))
    body = pem.replace("-----BEGIN PUBLIC KEY-----", "").replace("-----END PUBLIC KEY-----", "")
    return "-----BEGIN PUBLIC KEY-----\n" + "\n".join(re.findall(".{1,64}", body)) + "\n-----END PUBLIC KEY-----\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--image", type=pathlib.Path, default=ROOT / "build/app/b/openvelo_cc700pro.bin")
    ap.add_argument("--notes-en", required=True)
    ap.add_argument("--notes-it")
    ap.add_argument("--notes-ru")
    ap.add_argument("--key", type=pathlib.Path, default=KEY, required=KEY is None,
                    help="private signing key (default: $OPENVELO_RELEASE_KEY)")
    ap.add_argument("--pubkey-header", type=pathlib.Path, default=ROOT / "app/main/ov_update_key.h")
    ap.add_argument("--out", type=pathlib.Path, default=ROOT / "build/release")
    a = ap.parse_args(argv)

    data = a.image.read_bytes()
    version = image_version(data)
    notes = {lang: read_notes(path, lang) for lang, path in
             (("it", a.notes_it), ("en", a.notes_en), ("ru", a.notes_ru)) if path}
    name = f"openvelo-{BOARD}-{version}.bin"
    manifest = json.dumps({"format": 1, "version": version, "board": BOARD, "file": name, "size": len(data),
                           "sha256": hashlib.sha256(data).hexdigest(), "notes": notes},
                          ensure_ascii=False, separators=(",", ":")).encode()
    if len(manifest) > MAX_MANIFEST:
        fail(f"update.json would be {len(manifest)} bytes, the limit is {MAX_MANIFEST}: shorten the notes")

    with tempfile.TemporaryDirectory() as tmp:
        t = pathlib.Path(tmp)
        (t / "update.json").write_bytes(manifest)
        (t / "pub.pem").write_text(public_key(a.pubkey_header))
        subprocess.run(["openssl", "dgst", "-sha256", "-sign", a.key, "-out", t / "update.json.sig", t / "update.json"],
                       check=True)
        check = subprocess.run(["openssl", "dgst", "-sha256", "-verify", t / "pub.pem", "-signature", t / "update.json.sig",
                                t / "update.json"], capture_output=True)
        if check.returncode:
            fail("the signature does not verify with the public key in the firmware: wrong private key?")
        signature = (t / "update.json.sig").read_bytes()

    out = a.out / version
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_bytes(data)
    (out / "update.json").write_bytes(manifest)
    (out / "update.json.sig").write_bytes(signature)
    print(f"{out}\n  {name}\n  update.json\n  update.json.sig")
    print(f"Upload all three to a GitHub Release with tag v{version}.")


if __name__ == "__main__":
    main()
