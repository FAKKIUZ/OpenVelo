# Buzzer (CC700 Pro)

Status: **found by static analysis, never tried on a device** (2026-12-11).

The ESP32 does not drive the buzzer: it asks the nRF, with the usual frame
(`[A5][len+4][6F][F1][type][cmd][payload][crc16]`), type 2, cmd 0x10, payload

    E2 01 <tone> 00 00 00 00 00      tone <= 27

This is `nrf_link_send_ctrl(2, 0x01, tone, 0)`.

## How it was found
Read-only analysis of the original firmware V1.716 on the maintainer's own unit,
nothing copied into this repository. One routine builds
that payload after two settings checks, and is called from about fifty places.

Tone numbers by the place that sends them (meaning **inferred**, not heard):

| tone | sent by |
|---|---|
| 0 | button callbacks, map zoom buttons, most dialogs |
| 1, 3, 4, 5 | ride state changes |
| 2 | route planning done |
| 8, 9 | notification, firmware update failed |
| 20 | off the planned route |
| 21, 22 | a notification timer |
| 23 | start-up |
| 24, 25 | one of two, chosen by a setting |

## What to check on the device (needs a written authorisation)
That `E2 01 00` makes a short click, then how each tone in `ov_beep.h` sounds.
Some ids may drive something other than the buzzer (c606-oss calls group 1
"LED/misc" on the C606).
