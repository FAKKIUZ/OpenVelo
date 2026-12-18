#!/usr/bin/env python3
"""PC side of the eMMC dump: asks for blocks, checks each CRC, writes a raw image. It only ever sends "I" and "R".
SPDX-License-Identifier: GPL-3.0-or-later

    host.py PORT OUTPUT.img        resumes if OUTPUT.img.part exists
"""
import hashlib
import os
import sys
import time
import zlib

SECTOR, COUNT = 512, 32


class Link:
    """`stream` has write(bytes) and read(n) returning b"" on timeout."""

    def __init__(self, stream):
        self.s = stream

    def exact(self, n):
        out = bytearray()
        while len(out) < n:
            part = self.s.read(n - len(out))
            if not part:
                raise TimeoutError("no data from the device")
            out += part
        return bytes(out)

    def line(self):
        out = bytearray()
        while not out.endswith(b"\n"):
            out += self.exact(1)
            if len(out) > 200:
                raise ValueError("line too long")
        return out[:-1].decode("ascii", "replace")

    def info(self):
        self.s.write(b"I\n")
        for _ in range(50):                       # skip boot noise
            words = self.line().split()
            if len(words) == 3 and words[0] == "OK" and words[2] == str(SECTOR):
                return int(words[1])
            if words[:1] == ["E"]:
                raise RuntimeError("device: " + " ".join(words))
        raise RuntimeError("no answer to I")

    def block(self, start, count):
        self.s.write(b"R %d %d\n" % (start, count))
        words = self.line().split()
        if len(words) != 5 or words[0] != "D" or (int(words[1]), int(words[2])) != (start, count):
            raise ValueError("bad answer: %r" % words)
        data = bytes(count * SECTOR) if words[4] == "z" else self.exact(count * SECTOR)
        if zlib.crc32(data) != int(words[3], 16):
            raise ValueError("CRC mismatch")
        return data


def dump(link, path, progress=lambda done, total: None, retries=3, drain=lambda: None):
    if os.path.exists(path):
        raise RuntimeError("%s exists: not overwritten" % path)
    total = link.info()
    if total <= 0:
        raise RuntimeError("device reports no sectors")
    part = path + ".part"
    done = os.path.getsize(part) // (COUNT * SECTOR) * COUNT if os.path.exists(part) else 0
    with open(part, "r+b" if os.path.exists(part) else "wb") as f:
        f.truncate(done * SECTOR)
        f.seek(done * SECTOR)
        while done < total:
            count = min(COUNT, total - done)
            for attempt in range(retries):
                try:
                    data = link.block(done, count)
                    break
                except (ValueError, TimeoutError):
                    if attempt == retries - 1:
                        raise
                    drain()
            f.write(data)
            done += count
            progress(done, total)
    os.rename(part, path)
    digest = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return total, digest.hexdigest()


def main(argv):
    if len(argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    out = os.path.abspath(argv[2])
    if out.startswith(repo + os.sep):
        print("the image holds private data: write it outside the repository", file=sys.stderr)
        return 2
    import serial                                   # python3-pyserial
    os.umask(0o077)
    port = serial.Serial(argv[1], 115200, timeout=5)
    started, last = time.time(), [0.0]

    def progress(done, total):
        if time.time() - last[0] > 10 or done == total:
            last[0] = time.time()
            print("%.1f%%  %d/%d MB  %d s" % (100 * done / total, done // 2048, total // 2048,
                                               time.time() - started), flush=True)

    def drain():
        time.sleep(0.5)
        port.reset_input_buffer()

    drain()
    total, sha = dump(Link(port), out, progress, drain=drain)
    with open(out + ".sha256", "w") as f:
        f.write("%s  %s\n" % (sha, os.path.basename(out)))
    print("done: %d sectors, sha256 %s" % (total, sha))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
