/* openvelo: power meter zero offset. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_calib.h"

int main(void)
{
    uint8_t p[8];
    static const uint8_t want[8] = { 0x01, 0xAA, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    ov_calib_request(p);
    assert(!memcmp(p, want, 8));

    const uint8_t ok[8] = { 0x01, 0xAC, 0xFF, 0xFF, 0xFF, 0xFF, 0x9C, 0x01 }, bad[8] = { 0x01, 0xAF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0 },
                  power[8] = { 0x10, 0xAC };
    ov_calib_page(ok);                                       /* not asked */
    assert(ov_calib_state() == OV_CALIB_IDLE);
    ov_calib_start(100);
    ov_calib_page(power);
    assert(ov_calib_state() == OV_CALIB_WAIT);
    ov_calib_page(ok);
    assert(ov_calib_state() == OV_CALIB_OK && ov_calib_offset() == 412);
    assert(!ov_calib_resend(100000) && ov_calib_state() == OV_CALIB_OK);

    ov_calib_start(0);
    ov_calib_page(bad);
    assert(ov_calib_state() == OV_CALIB_FAIL);

    ov_calib_start(0);
    assert(!ov_calib_resend(1000));
    assert(ov_calib_resend(4000) && !ov_calib_resend(4100) && ov_calib_resend(8000));
    assert(!ov_calib_resend(15000) && ov_calib_state() == OV_CALIB_TIMEOUT);
    puts("PASS: power meter calibration");
    return 0;
}
