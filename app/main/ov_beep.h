/* openvelo: the buzzer behind the nRF. SPDX-License-Identifier: GPL-3.0-or-later
 * Command E2 01 <tone>: found by static reading of the original firmware (see
 * docs/hardware/buzzer.md), never tried on a device. */
#pragma once
#include <stdbool.h>

enum {
    OV_TONE_CLICK = 0,       /* a touch or a key */
    OV_TONE_START = 1,       /* ride started or resumed, manual lap */
    OV_TONE_PAUSE = 3,
    OV_TONE_POWER_OFF = 3,   /* provisional: the tone of the original shutdown is not known yet; try them with the console "beep N" */
    OV_TONE_NOTICE = 8,      /* a window or a strip asks for attention */
    OV_TONE_OFF_ROUTE = 20,
};

bool ov_beep_any_on(void);            /* at least one of the three sound settings is on */
bool ov_beep_muted(void);             /* control center: every tone off, the settings stay */
void ov_beep_set_muted(bool on);      /* tones back on: one click says so (if the settings allow any) */
void ov_beep_hush_touch(bool on);     /* no touch click for the tap in progress (the mute tile itself) */
void ov_beep_key(void);               /* follows "Suoni dei tasti" */
void ov_beep_alert(int tone);         /* follows "Suoni degli avvisi" */
/* the touch driver reports every reading: a tap (not a drag) clicks when the finger leaves */
void ov_beep_touch(bool pressed, int x, int y);
