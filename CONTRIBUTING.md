# Contributing

Feature contributions are discussed first: open an issue before you start. Documentation, review, translations (English and Russian need review) and hardware notes are welcome.

Rules that always apply:
1. **Device safety first**: read docs/architecture/device-safety-and-recovery.md. Do not submit tools that write to a device without a verified backup path.
2. **Licence**: GPL-3.0-or-later. Do not copy code from projects without a compatible licence. State the origin of any adopted file (see ADR 003).
3. **Host tests**: `make check` must pass. New logic comes with a host test.
4. **Layering**: logic components must not include ESP-IDF drivers (ADR 001).
5. Hardware claims need evidence: say how a fact was verified (dump, log, measurement) and on which firmware and hardware revision.

## Running the tests
Run `tools/fetch_lvgl.sh` and `tools/fetch_tinyusb.sh` once, then `make check` (see the README). For visual changes, also run the simulator and look at the screen.

## Pull requests
Keep them small, one topic each, from a fork. Say what changed, how you checked it (host test, simulator, or device with firmware version) and what you did not check. Do not edit generated files by hand (`ov_fonts.c`, `ov_icons.*`, `generated/`): change the generator and run `make gen`.
