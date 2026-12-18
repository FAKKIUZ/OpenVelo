/* openvelo: see ov_calib.h. ov_calib_page runs on the radio task, the rest on the screen task: single words only.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "ov_calib.h"

static volatile ov_calib_state_t s_state;
static volatile int s_offset;
static uint32_t s_start, s_sent;

void ov_calib_request(uint8_t page[8])
{
    memset(page, 0xFF, 8);
    page[0] = 0x01;   /* calibration page */
    page[1] = 0xAA;   /* manual zero */
}

void ov_calib_start(uint32_t now_ms)
{
    s_start = s_sent = now_ms;
    s_offset = 0;
    s_state = OV_CALIB_WAIT;
}

void ov_calib_page(const uint8_t page[8])
{
    if (s_state != OV_CALIB_WAIT || page[0] != 0x01) return;
    if (page[1] == 0xAC) {
        s_offset = (int16_t)(page[6] | page[7] << 8);
        s_state = OV_CALIB_OK;
    } else if (page[1] == 0xAF) {
        s_state = OV_CALIB_FAIL;
    }
}

bool ov_calib_resend(uint32_t now_ms)
{
    if (s_state != OV_CALIB_WAIT) return false;
    if (now_ms - s_start >= OV_CALIB_TIMEOUT_MS) {
        s_state = OV_CALIB_TIMEOUT;
        return false;
    }
    if (now_ms - s_sent < OV_CALIB_RESEND_MS) return false;
    s_sent = now_ms;
    return true;
}

ov_calib_state_t ov_calib_state(void) { return s_state; }
int ov_calib_offset(void) { return s_offset; }
