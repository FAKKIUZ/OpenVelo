/* Host test of app/main/ov_autobl.c: frame decoding, curve, smoothing, the rider's correction.
 * The curve points were measured on the device on 14/12 (5 points, one day); this checks them and the shape.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "ov_autobl.h"

int main(void)
{
    /* frames copied from the serial log of the device (torch on the sensor, and covered) */
    static const uint8_t bright[16] = { 0xa5, 0x0c, 0x6f, 0xf1, 0x04, 0x10, 0xf1, 0x04, 0x58, 0x02, 0x00, 0x00, 0x4b, 0x07, 0x27, 0xa5 };
    static const uint8_t dark[16] = { 0xa5, 0x0c, 0x6f, 0xf1, 0x04, 0x10, 0xf1, 0x04, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x92, 0x0e };
    static const uint8_t temp[16] = { 0xa5, 0x0c, 0x6f, 0xf1, 0x04, 0x10, 0xf1, 0x0a, 0x94, 0x0a, 0x00, 0x00, 0x00, 0x00, 0x80, 0x81 };
    uint32_t range = 0;
    uint16_t reading = 0;
    assert(ov_autobl_decode(bright, sizeof bright, &range, &reading) && range == 600 && reading == 1867);
    assert(ov_autobl_decode(dark, sizeof dark, &range, &reading) && range == 0 && reading == 1);
    assert(!ov_autobl_decode(temp, sizeof temp, &range, &reading));   /* F1 0A is the temperature */
    assert(!ov_autobl_decode(bright, 15, &range, &reading));          /* too short */

    /* curve: the calibration points (range -> level), monotonic, between the limits */
    assert(ov_autobl_curve(0.0f) == OV_AUTOBL_MIN);       /* dark or covered */
    assert(ov_autobl_curve(10.0f) == OV_AUTOBL_MIN);
    assert(ov_autobl_curve(50.0f) >= 10 && ov_autobl_curve(50.0f) <= 14);        /* evening lamp: 10..20 % wanted */
    assert(ov_autobl_curve(3000.0f) >= 44 && ov_autobl_curve(3000.0f) <= 50);    /* shade */
    assert(ov_autobl_curve(6000.0f) >= 50 && ov_autobl_curve(6000.0f) <= 60);    /* indoors by the window */
    assert(ov_autobl_curve(100000.0f) == OV_AUTOBL_MAX);  /* full sun */
    assert(ov_autobl_curve(1e9f) == OV_AUTOBL_MAX);
    int prev = 0;
    for (float r = 0.5f; r < 1e6f; r *= 1.3f) {
        int v = ov_autobl_curve(r);
        assert(v >= prev && v >= OV_AUTOBL_MIN && v <= OV_AUTOBL_MAX);
        prev = v;
    }

    /* no sample yet: the manual level is used and the slider sets it */
    ov_autobl_reset();
    assert(ov_autobl_level() == 0);
    assert(ov_autobl_shown(true, 70, 20) == 70);
    uint8_t manual = 70;
    int8_t bias = 0;
    ov_autobl_user_set(true, 40, &manual, &bias, 90);
    assert(manual == 40 && bias == 0);

    /* first sample sets the level at once; later ones move it by few points */
    ov_autobl_feed(0, 1);
    assert(ov_autobl_level() == OV_AUTOBL_MIN);
    int last = ov_autobl_level();
    for (int i = 0; i < 20; i++) {
        ov_autobl_feed(100000, 2000);
        int now = ov_autobl_level();
        assert(now >= last && now - last <= 6);
        last = now;
    }
    assert(last == OV_AUTOBL_MAX);
    for (int i = 0; i < 40; i++) {
        ov_autobl_feed(0, 0);
        int now = ov_autobl_level();
        assert(now <= last && last - now <= 6);
        last = now;
    }
    assert(last == OV_AUTOBL_MIN);

    /* the rider's correction */
    ov_autobl_reset();
    ov_autobl_feed(100000, 2000);   /* level 100 */
    ov_autobl_feed(0, 0);        /* level 94 */
    int lvl = ov_autobl_level();
    assert(lvl > 80 && lvl < 100);
    assert(ov_autobl_shown(false, 55, 30) == 55);      /* mode off: the manual level */
    assert(ov_autobl_shown(true, 55, 0) == lvl);
    assert(ov_autobl_shown(true, 55, -30) == lvl - 30);
    assert(ov_autobl_shown(true, 55, 50) == OV_AUTOBL_MAX);
    manual = 55;
    ov_autobl_user_set(true, lvl - 25, &manual, &bias, 90);
    assert(bias == -25 && manual == 55);               /* the manual level is left alone */
    assert(ov_autobl_shown(true, manual, bias) == lvl - 25);
    ov_autobl_user_set(true, 3, &manual, &bias, 20);   /* clamped */
    assert(bias == -20);
    ov_autobl_user_set(false, 80, &manual, &bias, 90); /* mode off: the manual level */
    assert(manual == 80 && bias == -20);

    puts("test_ov_autobl: ok");
    return 0;
}
