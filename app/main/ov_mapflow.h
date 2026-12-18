/* openvelo: the steps of the "Aggiungi mappa" page and where its back arrow leads. No LVGL: tested on the PC.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "ov_mapnet.h"

enum { MF_NET, MF_CONT, MF_STATE, MF_REG, MF_CONFIRM, MF_DL };
enum { MF_BACK_EXIT = -1, MF_BACK_ASK = -2 };

/* The step to show, or MF_BACK_EXIT (leave the page) or MF_BACK_ASK (a download runs: ask first).
 * From an error before there is a list there is nothing to go back to. */
static inline int ov_mapflow_back(int step, ov_mapnet_state_t st)
{
    if (step == MF_DL && st == OV_MAPNET_DOWNLOADING) return MF_BACK_ASK;
    if (st == OV_MAPNET_NO_WIFI || step <= MF_CONT) return MF_BACK_EXIT;
    return step == MF_DL ? MF_REG : step - 1;
}
