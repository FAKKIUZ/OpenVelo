/* openvelo: what a short press of each physical key does. SPDX-License-Identifier: GPL-3.0-or-later
 * Three keys on the CC700 Pro: left (bottom edge), right (bottom edge), power (top edge). The holds are fixed: power =
 * switch off, right = end the ride. Menus keep using the keys as they always did. */
#pragma once
#include <stdint.h>

typedef enum { KEYACT_NONE, KEYACT_PAGE, KEYACT_PAUSE, KEYACT_LAP, KEYACT_COUNT } ov_key_action_t;
enum { OV_KEY_LEFT, OV_KEY_RIGHT, OV_KEY_POWER, OV_KEY_COUNT };

/* the action of a board key index (KEY_* of board.h), KEYACT_NONE for a key that is not one of the three */
ov_key_action_t ov_key_action(uint8_t key);
