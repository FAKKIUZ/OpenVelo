/* SPDX-License-Identifier: GPL-3.0-or-later
 * hal_api: display. Draft interface (Phase 0); implemented by sim/ and, later, hal_esp32s3. */
#pragma once
#include <stdint.h>

typedef struct { uint16_t x1, y1, x2, y2; } hal_rect_t;   /* inclusive pixel bounds */

typedef struct {
    uint16_t width, height;
    /* Pushes the pixels of `area` (row-major RGB565, native byte order, stride = area width). Returns when
     * the pixels have been consumed and the buffer can be reused. */
    void (*flush)(void *ctx, const hal_rect_t *area, const uint16_t *rgb565);
    void *ctx;
} hal_display_t;
