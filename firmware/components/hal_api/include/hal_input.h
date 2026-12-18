/* SPDX-License-Identifier: GPL-3.0-or-later
 * hal_api: keys and touch. Draft interface (Phase 0). The device has three hardware keys and a touch panel. */
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { HAL_EV_KEY_DOWN, HAL_EV_KEY_UP, HAL_EV_KEY_HOLD, HAL_EV_TOUCH_DOWN, HAL_EV_TOUCH_MOVE, HAL_EV_TOUCH_UP } hal_event_type_t;

typedef struct {
    hal_event_type_t type;
    uint8_t key;           /* 0..2 for key events */
    int16_t x, y;          /* touch position */
    uint32_t time_ms;
} hal_input_event_t;

/* Non-blocking: returns true and fills `ev` when an event is waiting. */
bool hal_input_poll(hal_input_event_t *ev);
