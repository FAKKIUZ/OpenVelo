#!/usr/bin/env python3
"""End to end on the PC: host.py against proto.c (fake_device). SPDX-License-Identifier: GPL-3.0-or-later

    test_dump.py FAKE_DEVICE
"""
import os
import random
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import host  # noqa: E402

FAKE = sys.argv[1]


class Pipe:
    def __init__(self, image):
        self.p = subprocess.Popen([FAKE, image], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
        self.sent = []
        self.corrupt = 0

    def write(self, data):
        self.sent.append(data)
        self.p.stdin.write(data)

    def read(self, n):
        out = self.p.stdout.read(n)
        if self.corrupt and n > 100:
            self.corrupt -= 1
            out = bytes([out[0] ^ 1]) + out[1:]
        return out

    def close(self):
        self.p.stdin.close()
        self.p.wait(timeout=5)
        self.p.stdout.close()


class Dump(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        rnd = random.Random(1)
        self.data = rnd.randbytes(512 * 40) + bytes(512 * 64) + rnd.randbytes(512 * 5)
        self.image = os.path.join(self.dir.name, "card")
        with open(self.image, "wb") as f:
            f.write(self.data)
        self.out = os.path.join(self.dir.name, "out.img")
        self.pipe = Pipe(self.image)
        self.addCleanup(self.pipe.close)

    def check(self):
        with open(self.out, "rb") as f:
            self.assertEqual(f.read(), self.data)

    def test_copy_is_identical_and_only_reads(self):
        total, _ = host.dump(host.Link(self.pipe), self.out)
        self.assertEqual(total, 109)
        self.check()
        self.assertTrue(all(c == b"I\n" or c.startswith(b"R ") for c in self.pipe.sent))

    def test_corrupted_block_is_asked_again(self):
        self.pipe.corrupt = 1
        host.dump(host.Link(self.pipe), self.out)
        self.check()

    def test_resume_and_no_overwrite(self):
        with open(self.out + ".part", "wb") as f:
            f.write(self.data[:512 * 32 + 100])
        host.dump(host.Link(self.pipe), self.out)
        self.check()
        with self.assertRaises(RuntimeError):
            host.dump(host.Link(self.pipe), self.out)

    def test_bad_commands_are_refused(self):
        link = host.Link(self.pipe)
        for command in (b"W 0 1\n", b"R 0 0\n", b"R 0 33\n", b"R 108 2\n", b"R 4294967295 1\n", b"R 0 1 x\n"):
            self.pipe.write(command)
            self.assertTrue(link.line().startswith("E "), command)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
