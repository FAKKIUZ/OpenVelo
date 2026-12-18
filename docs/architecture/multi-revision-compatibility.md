# Device identity and multi-revision compatibility

Status: **specification (T1.1)**, reference logic in `tools/check_compat.py`, data in `compat/compat.json`. Nothing here was verified on a device.
Related: [ADR 006](../adr/006-device-identity-and-compatibility.md), [emmc-file-policy.md](emmc-file-policy.md), [device-safety-and-recovery.md](device-safety-and-recovery.md).

## 1. Why
Public repositories describe different original firmware versions on CC700 Pro units (V1.710, V1.712, V1.905/V1.906) and different nRF firmware, and the same ESP32-S3 platform family hosts other devices. An installer that assumes "one device, one firmware" will eventually install on something untested. The project must (a) identify exactly what it is looking at, (b) refuse what it does not know, (c) grow support one verified combination at a time, (d) leave room for other hardware revisions and boards.

## 2. Identity model (`openvelo.device-identity`, version 1)
An identity is a small JSON document describing **what the device is**, never **whose it is**.

| Field | Meaning | How obtained (read-only) | Notes |
|---|---|---|---|
| `board_id` | OpenVelo's id of the board family, e.g. `cc700pro` | decided from the other fields by the tool | stable string, lowercase |
| `soc.chip`, `soc.revision`, `soc.package` | e.g. `esp32s3`, `v0.2`, `QFN56` | chip information over the ROM loader | |
| `flash.size_mb`, `flash.jedec` | e.g. 16, `c8/4018` | flash ID over the ROM loader | |
| `psram.size_mb`, `psram.mode` | e.g. 8, `octal` | chip information | |
| `vendor_fw.version` | application descriptor version string, e.g. `CC700Pro_V1.712-dirty` | descriptor inside **the user's own backup** of the application slot | not sufficient alone: the on-screen menu may show a different number, and `-dirty` builds exist |
| `vendor_fw.app_sha256` | SHA-256 of the application image in the active slot | hash computed from the user's backup (the hash is stored, never the image) | **the real fingerprint**; required for `tested` |
| `vendor_fw.active_slot` | `ota_0` / `ota_1` | from `otadata` in the backup | may be unknown |
| `partition_table_sha256` | SHA-256 of the 4 KB partition table at 0x8000 | from the backup | detects a different layout |
| `bootloader_sha256` | SHA-256 of the bootloader region | from the backup | detects a different bootloader |
| `nrf.version` | firmware version of the nRF coprocessor | **not readable before an install** by any known read-only means; original files on the eMMC may state it (unverified) | allowed to be `null` |
| `sources` | per-field note on how the value was obtained | tool | audit trail |

**Hardware revision** is the combination `soc.revision` + `flash.jedec` + `psram` + the partition/bootloader fingerprints; it is not a single number printed by the vendor. Display and touch controller ICs cannot be read before an install and are therefore **not** part of the matching identity (they matter for the firmware's board profile, not for refusing an installation).

**Privacy rule (enforced by the validator):** an identity never contains MAC addresses, serial numbers, unique chip ids, eFuse contents, Wi-Fi names or passwords, e-mail addresses or user names. Any key of that kind makes the identity invalid. If a census of compatible devices is ever collected, it is opt-in, uses this same document and nothing more.

Missing information is `null`. **An unknown field can never satisfy a pinned field in the matrix.**

## 3. The matrix (`compat.json`, version 1)
```
{ "format": "openvelo.compat", "version": 1,
  "policy": { "unknown_combination_install": "refuse", "unknown_combination_readonly": "allow" },
  "boards":  [ { "board_id", "display_name", "notes" } ],
  "entries": [ { "id", "board_id", "state", "match", "evidence", "reason"?, "nrf_unpinned_reason"?, "notes"? } ] }
```
- `match` has up to eight keys: `soc_revision`, `flash_jedec`, `psram_mb`, `vendor_fw_version`, `vendor_app_sha256`, `partition_table_sha256`, `bootloader_sha256`, `nrf_version`. Each is `null` (not constrained) or a non-empty list of accepted values. All constrained keys must match.
- `state`:
  - **`tested`**: this project installed and ran a build on a device with this identity and recorded it. Install allowed *only if the three safety preconditions also hold*.
  - **`untested`**: known to exist, not tested by this project. Install refused. Read-only diagnostics allowed.
  - **`refused`**: known to be harmful or unsupported. All writes refused; `reason` mandatory.
- Rules enforced by the validator:
  - `tested` **must pin `vendor_app_sha256`** (a version string is not an identity), **must carry at least one `project-test` evidence item** with a hardware gate **H2, H3 or H4** and a date (H1 is read-only and proves nothing about a build), and must either pin `nrf_version` or state `nrf_unpinned_reason`.
  - `untested` entries cannot carry a `project-test`; promote them or drop the test.
  - Third-party reports (`third-party-report`) are allowed as evidence only to justify listing an entry as `untested` or `refused`.
  - Unknown keys anywhere are errors (typos must not silently weaken a rule).
  - Hashes are lowercase 64-hex.
- **Today's file contains no `tested` entry.** Three `untested` entries record versions seen in public reports (V1.710, V1.712, V1.905); they are information, not a green light.

## 4. Decision (reference: `decide()`)
Inputs: matrix, identity, and three booleans: `backup_verified`, `restore_verified`, `owner_authorised`.
1. Collect entries of the same `board_id` whose constrained keys all match.
2. No board or no matching entry: state **`unknown`**. Any matching `refused` entry: **`refused`**.
3. Otherwise take the matching entries with the **most constrained keys** (specificity); if they differ in state, the most restrictive wins (`untested` over `tested`).
4. `readonly_allowed` is always true.
5. `install_allowed` is true **only** if state is `tested` **and** all three booleans are true. Each missing one is listed as a reason.
There is no override in version 1.

## 5. Supporting more hardware revisions and boards
- **Firmware side:** the hardware layer keeps one board profile per `board_id` (pin map, panel init, quirks), selected at build time, plus runtime variant detection where a board has known variants. Adding a board means: a profile, an identity mapping rule, matrix entries (all `untested` at first), and tests on the host.
- **Package side:** a firmware package manifest lists `supports: [{board_id, match}]` using the same `match` keys; the installer intersects it with the matrix. A package never claims support the matrix does not grant.
- **Promotion path to `tested`:** a developer or tester completes the verified-backup and verified-restore preconditions, installs on their own unit under their own authorisation, records the result as `project-test` evidence with the gate and date, and the matrix entry is updated by a reviewed change. One verified combination at a time.
- **Original firmware updates:** a new vendor version produces a new identity, therefore `unknown` until listed. The same holds for a changed nRF firmware once detectable.

## 6. Open questions
| # | Question | To resolve at |
|---|---|---|
| O1 | How to learn the nRF version before an install (original files on the eMMC such as a version file?) | H1, read-only |
| O2 | Whether the application fingerprint differs across units of the same vendor version (per-unit data inside the app image?) | H1, needs several units |
| O3 | How to determine the active slot reliably from `otadata` | H1, from a backup |
| O4 | Whether hardware variants exist that the chip/flash/PSRAM triple does not separate | testers' read-only reports |
| O5 | Where the matrix is hosted and how clients get a signed copy | Phase 1 later tasks (catalogue) |

## 7. Verification status
| Item | Status |
|---|---|
| Identity and matrix formats, validator, decision logic | implemented in Python, 26 tests (`test/policy/test_compat.py`) on the host |
| Matrix content | three `untested` entries from third-party reports; no `tested` entry |
| Reading an identity from a real device | **not done**; needs gate H1 |
