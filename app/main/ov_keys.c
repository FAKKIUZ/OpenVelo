/* openvelo: see ov_keys.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "board.h"
#include "config.h"
#include "ov_keys.h"

ov_key_action_t ov_key_action(uint8_t key)
{
    const app_cfg_t *c = config_get();
    uint8_t a;
    if (key == KEY_NEXT_PAGE) a = c->key_act[OV_KEY_LEFT];
    else if (key == KEY_RIDE) a = c->key_act[OV_KEY_RIGHT];
    else if (key == KEY_POWER) a = c->key_act[OV_KEY_POWER];
    else return KEYACT_NONE;
    return a < KEYACT_COUNT ? (ov_key_action_t)a : KEYACT_NONE;
}
