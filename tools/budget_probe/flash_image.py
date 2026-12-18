#!/usr/bin/env python3
"""Assembles a flash image FOR QEMU ONLY from an ESP-IDF build directory. SPDX-License-Identifier: GPL-3.0-or-later

    flash_image.py BUILD_DIR OUTPUT
"""
import json
import os
import sys

SIZE = 16 * 1024 * 1024


def main(build, out):
    with open(os.path.join(build, "flasher_args.json"), encoding="utf-8") as f:
        files = json.load(f)["flash_files"]
    image = bytearray(b"\xff" * SIZE)
    for offset, name in files.items():
        with open(os.path.join(build, name), "rb") as f:
            data = f.read()
        start = int(offset, 0)
        image[start:start + len(data)] = data
    assert len(image) == SIZE
    with open(out, "wb") as f:
        f.write(image)


if __name__ == "__main__":
    main(*sys.argv[1:3])
