/* openvelo: zero offset calibration of an ANT+ power meter (data page 0x01). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OV_CALIB_RESEND_MS 4000
#define OV_CALIB_TIMEOUT_MS 15000

typedef enum { OV_CALIB_IDLE, OV_CALIB_WAIT, OV_CALIB_OK, OV_CALIB_FAIL, OV_CALIB_TIMEOUT } ov_calib_state_t;

void ov_calib_request(uint8_t page[8]);          /* the manual zero request to send to the meter */
void ov_calib_start(uint32_t now_ms);            /* the caller has just sent it */
void ov_calib_page(const uint8_t page[8]);       /* every power page received */
bool ov_calib_resend(uint32_t now_ms);           /* true: send it again (also moves to the timeout) */
ov_calib_state_t ov_calib_state(void);
int  ov_calib_offset(void);                      /* of a successful calibration, raw signed value */
