# Back up your GEOID CC700 Pro before installing OpenVelo

**Do this first. Without a backup there is no way back to the original software.**
OpenVelo only writes the application slot `ota_0`, but a mistake, a cut cable or a bad flash can still leave a unit that does not start.
With the backup below you can always put the original firmware back ([restore.md](restore.md)).

What was tested: the commands below were run by the project on one CC700 Pro with `esptool` 4.9.0 on Linux (measured). Other computers, other units and other esptool versions have not been tried.

## What you need

- A USB-C **data** cable (some cables only charge), plugged directly into the computer, no hub.
- A battery charged to at least 50 %.
- Python 3 and `esptool`: `python3 -m pip install esptool`.
- About 17 MB free for the flash copy, and **about 8 GB** for the eMMC copy.
- Linux: your user must be allowed to use the serial port (`sudo setfacl -m u:$USER:rw /dev/ttyACM0`, or the `dialout`/`uucp` group). Windows: the port is `COM<n>`. macOS: `/dev/cu.usbmodem*`.
- Turn off automatic mounting and sleep on the computer during the copy.

In the commands, replace `/dev/ttyACM0` with your port. The port number can change after a reset.

## What the backup contains

| Item | Why | How |
|---|---|---|
| Full flash, 16 MB | bootloader, partition table, both application slots, `otadata`, `nvs` | step 2 |
| Chip and flash identity | to check that a restore goes to the same kind of unit | step 1 |
| eMMC (maps, rides, settings of the original firmware) | your data; OpenVelo does not touch it outside its own `openvelo/` folder, but it cannot be recreated | step 3 |

Not backed up, because there is no known way to read it: the nRF coprocessor firmware and its calibration. OpenVelo never writes it. If you pair sensors with the original firmware, you may need to pair them again after a restore.

## Step 1: identify the unit (reads only)

Switch the device on and connect it.

```sh
esptool.py --chip esp32s3 --port /dev/ttyACM0 flash_id
esptool.py --chip esp32s3 --port /dev/ttyACM0 read_mac
```

Expected on the tested unit: `ESP32-S3`, `16MB` flash, USB mode `USB-Serial/JTAG`. If you see something else, **stop**: it is not the unit this project was tested on. Save the output in a text file next to the backup.

## Step 2: copy the whole flash, twice

Use `--no-stub`. On the tested unit a read with the faster stub failed near address `0x5BE000`.

```sh
esptool.py --chip esp32s3 --port /dev/ttyACM0 --no-stub read_flash 0 0x1000000 flash-A.bin
esptool.py --chip esp32s3 --port /dev/ttyACM0 --no-stub read_flash 0 0x1000000 flash-B.bin
sha256sum flash-A.bin flash-B.bin
ls -l flash-A.bin
```

Each read took about 22 minutes (measured: 1308 s). The two hashes **must be identical** and the size **must be 16777216 bytes**. If they differ, repeat until two reads agree. Do not install with a copy that was never confirmed.

Check that the copy has the layout this guide expects (partition table at `0x8000`):

```sh
dd if=flash-A.bin bs=1 skip=$((0x8000)) count=$((0x400)) 2>/dev/null | strings | head
```

You should see the names `nvs`, `otadata`, `phy_init`, `coredump`, `ota_0`, `ota_1`. On the tested unit the offsets were:

| Partition | Offset | Size |
|---|---|---|
| `nvs` | `0x9000` | `0x4000` |
| `otadata` | `0xD000` | `0x2000` |
| `phy_init` | `0xF000` | `0x1000` |
| `coredump` | `0x10000` | `0x10000` |
| `ota_0` | `0x20000` | `0x7D0000` |
| `ota_1` | `0x7F0000` | `0x7D0000` |

If your offsets differ, **stop** and do not install; open an issue with the output.

Write down which application slot is running: it is the one `otadata` points to. You do not need to decode it: the restore guide writes both back.

## Step 3: copy the eMMC

The eMMC is a card inside the unit. Two ways, in order of preference:

**A. Raw image with the project's read-only RAM program** (tested once on one unit: about 55 minutes for 7.65 GB, measured). The program is loaded into RAM only, reads sectors, checks a CRC for every 16 KB block, and disappears at the next power cycle. It has no code to write to the card or the flash (the build script lists the write functions it contains and expects "none"). The source is in `tools/emmc_reader/`. You need a clone of this repository, Python 3 with `pyserial` (`python3 -m pip install pyserial`) and Podman or Docker. From the root of the clone:

1. Build it (runs a test on the PC first, then builds in the ESP-IDF container, no network, no device):
   `tools/emmc_reader/build.sh`
2. Note the flash status registers (read only), to compare later:
   `esptool.py --chip esp32s3 --port /dev/ttyACM0 --no-stub read_flash_status --bytes 3`
3. Load the program into RAM (writes RAM only; the screen may stay as it is):
   ```sh
   podman run --rm --network=none --security-opt label=disable --device /dev/ttyACM0 \
     -v "$PWD/build/emmc_reader:/o:ro" --entrypoint bash docker.io/espressif/idf:v5.4.2 \
     -c '. $IDF_PATH/export.sh >/dev/null 2>&1; esptool.py --chip esp32s3 --port /dev/ttyACM0 --no-stub load_ram /o/b/emmc_reader.bin'
   ```
4. Ask for the card size (reads nothing). If you get an error or silence, switch the unit off and on and stop:
   ```sh
   python3 -B -c 'import sys,serial; sys.path.insert(0,"tools/emmc_reader"); import host; print(host.Link(serial.Serial("/dev/ttyACM0",115200,timeout=5)).info(), "sectors")'
   ```
5. Copy it (can be resumed if interrupted; keep the image outside the repository):
   `python3 -B tools/emmc_reader/host.py /dev/ttyACM0 emmc.img`
6. Switch the unit off and on. It starts normally; check that your data is there. Repeat step 2 and compare the status registers with the first reading.
7. Check the image: `fsck.fat -n emmc.img` (read only; never mount it read-write).

On the tested unit, after unplugging the cable the unit looked off because the RAM program was still running on battery and ignores the keys. One read-only esptool command that ends with a hard reset (`read_flash_status --after hard_reset`) brought the original firmware back; so did a power cycle.

**B. File copy.** If the original firmware offers a USB disk mode, copy every file to a folder on your computer and eject the disk properly. This route was **not verified** on the original firmware by this project.

After either way: keep the copy somewhere safe. It holds private data (rides with positions, Wi-Fi settings).

## Step 4: keep it safe

- Copy `flash-A.bin`, the hash list, the identity output and the eMMC copy to **a second medium**.
- Never share them. They contain the manufacturer's firmware and your personal data. OpenVelo does not include, distribute or ask you to upload any of it.
- Record the date and the version shown by the original firmware (Settings, About).

## Before you install

- [ ] Two identical flash hashes, size 16777216.
- [ ] Partition offsets as in the table above.
- [ ] eMMC copy finished and kept.
- [ ] Second copy on another medium.
- [ ] You have read [restore.md](restore.md), including "The unit does not start", and know the restore commands.

Then go on with [install.md](install.md).
