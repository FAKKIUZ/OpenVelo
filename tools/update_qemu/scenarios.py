"""The checks of tools/update_qemu/run.sh, on flash images and QEMU. SPDX-License-Identifier: GPL-3.0-or-later"""
import binascii
import struct
import subprocess
import sys
import time

out = sys.argv[1]
OTA0, OTA1, STAGING = 0x20000, 0x120000, 0x220000


def read(name):
    with open(f"{out}/{name}", "rb") as f:
        return f.read()


def flash_with(staged):
    f = bytearray(b"\xff" * 0x400000)

    def put(at, b):
        f[at:at + len(b)] = b

    put(0, read("bootloader.bin"))
    put(0x8000, read("partition-table.bin"))
    put(0x9000, bytes((i * 7) & 255 for i in range(0x5000)))         # a pattern in "nvs": it must not change
    crc = binascii.crc32(struct.pack("<I", 1), 0xFFFFFFFF) & 0xFFFFFFFF
    put(0xE000, struct.pack("<I20sII", 1, b"\xff" * 20, 2, crc))      # otadata: ota_0
    put(OTA0, read("app1.bin"))
    put(OTA1, read("app3.bin"))
    put(STAGING, struct.pack("<I", len(staged)))
    put(STAGING + 0x1000, staged)
    put(0x3F0000, bytes((i * 3) & 255 for i in range(0x10000)))       # and in unallocated space
    return bytes(f)


def boot(flash, seconds):
    """Power on with this flash; returns (serial output, flash afterwards)."""
    with open("/tmp/flash.bin", "wb") as f:
        f.write(flash)
    open("/tmp/serial.txt", "wb").close()
    p = subprocess.Popen(["qemu-system-xtensa", "-nographic", "-machine", "esp32s3", "-drive",
                          "file=/tmp/flash.bin,if=mtd,format=raw", "-serial", "file:/tmp/serial.txt", "-monitor", "none"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(seconds)
    p.kill()
    p.wait()
    with open("/tmp/serial.txt", "rb") as s, open("/tmp/flash.bin", "rb") as f:
        return s.read().decode("ascii", "replace"), f.read()


failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print("  ok  " if ok else "  FAIL", what, flush=True)


a, b = read("app1.bin"), read("app2.bin")

print("1. an application installs itself over itself and restarts on its own")
serial, _ = boot(flash_with(a), 40)
check(serial.count("BOOTED A at 0x20000") >= 2, "it came back up after writing, without a power cycle")

print("2. an application installs a larger, different one over itself")
before = flash_with(b)
serial, after = boot(before, 90)
check("BOOTED A at 0x20000" in serial, "the old application started the installation")
check(after[OTA0:OTA0 + len(b)] == b, "ota_0 holds the new image, byte for byte")
check(after[:OTA0] == before[:OTA0], "bootloader, partition table, nvs and otadata unchanged")
check(after[OTA1:] == before[OTA1:], "ota_1 and everything after it unchanged")
# QEMU keeps serving the old bytes from its cache model after a warm reset, so the new version is started from power off
serial, _ = boot(after, 25)
check("BOOTED B at 0x20000" in serial, "the new version starts")

print("3. power lost before the header was written")
f = bytearray(after)
f[OTA0:OTA0 + 0x1000] = b"\xff" * 0x1000
serial, _ = boot(bytes(f), 25)
check("BOOTED C at 0x120000" in serial and "BOOTED B" not in serial, "the bootloader starts ota_1")

print("4. a header, but a damaged body")
f = bytearray(after)
f[OTA0 + 0x10000:OTA0 + 0x11000] = b"\xff" * 0x1000
serial, _ = boot(bytes(f), 25)
check("BOOTED C at 0x120000" in serial and "BOOTED B" not in serial, "the bootloader starts ota_1")

sys.exit(f"{failed} checks failed" if failed else 0)
