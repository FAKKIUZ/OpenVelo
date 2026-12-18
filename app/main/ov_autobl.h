/* Automatic brightness. The nRF sends the ambient light sensor every ~1.5 s as the frame
 * F1 04 <u32 range> <u16 reading> (layout seen in the serial log; not verified against the vendor code). The sensor
 * changes its own range; reading / range does not follow the light, the range does (measured on the device 14/12).
 * The curve uses the range only. It is calibrated on 5 points of one day, by eye: PROVISIONAL, to be refined with more
 * light (the diagnostics page shows the raw values and the level).
 * The rider's slider works like the iPhone one: with the automatic mode on it shows the level in use and moving it
 * stores a correction ("bias") added to the automatic level. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OV_AUTOBL_MIN 3     /* the lowest level, as the manual slider */
#define OV_AUTOBL_MAX 100

/* The light frame as received from the nRF (f = the frame from the 0xA5 byte, len including the CRC). */
bool ov_autobl_decode(const uint8_t *f, size_t len, uint32_t *range, uint16_t *reading);

/* One sample: smooths it and moves the automatic level toward the curve (a few points at a time). */
void ov_autobl_feed(uint32_t range, uint16_t reading);
void ov_autobl_reset(void);

/* The automatic level 10..100, 0 until the first sample. */
int ov_autobl_level(void);
/* Last sample, for the diagnostics page. */
void ov_autobl_last(uint32_t *range, uint16_t *reading);

/* The curve alone: sensor range (0 = dark) to a level 3..100. */
int ov_autobl_curve(float range);

/* The level to put on the backlight and on the slider. on = automatic mode, manual = the fixed level, bias = the
 * rider's correction. Without a sample yet (or with the mode off) it is the manual level. */
int ov_autobl_shown(bool on, int manual, int bias);

/* The rider moved the slider to pct: with the mode on it changes the bias (clamped to +-bias_max), otherwise the
 * manual level. */
void ov_autobl_user_set(bool on, int pct, uint8_t *manual, int8_t *bias, int bias_max);
