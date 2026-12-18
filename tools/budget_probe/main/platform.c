/* SPDX-License-Identifier: GPL-3.0-or-later
 * Link-size probe: references the drivers and portable modules so that the linker keeps them and their static memory
 * can be read from the ELF. NEVER flash or run this on a device. The calls are not a meaningful program. */
#include "backlight.h"
#include "datasource_selftest.h"
#include "epo.h"
#include "fit.h"
#include "fitread.h"
#include "gps.h"
#include "lcd.h"
#include "mapfile.h"
#include "nrf_link.h"
#include "sdcard.h"
#include "stats.h"

void probe_ui(void);
void probe_radio(void);

static volatile int s_never;   /* stays 0: keeps the references without running anything */

void app_main(void)
{
    if (!s_never) return;
    static mapfile_t mf;
    static fit_writer_t fw;
    static const fit_mesg_t mesg;
    static uint8_t blob[EPO_GPS_SET_SIZE];
    char text[96];
    bool water;
    uint32_t expires;
    lcd_init(); lcd_draw_bitmap(0, 0, 1, 1, blob); backlight_init(); backlight_set(50);
    nrf_link_init(NULL, NULL); nrf_link_send_gps_power(1);
    gps_init(NULL, NULL); gps_assist_utc(0); gps_assist_epo(blob);
    epo_select_gps(blob, sizeof blob, 0, blob, &expires);
    sdcard_mount(); sdcard_unmount();
    mapfile_open(&mf, text); mapfile_read_tile(&mf, 14, 0, 0, &water, NULL, NULL); mapfile_close(&mf);
    fit_open(&fw, text); fit_write(&fw, 0, &mesg, blob, 1); fit_sync(&fw); fit_close(&fw);
    fitread_file(text, NULL, NULL, NULL);
    stats_init(); stats_update(0, 1.0f); stats_format(0, 1.0f, true, text, sizeof text);
    ds_selftest(text, sizeof text);
#if PROBE_LVGL
    probe_ui();
#endif
#if PROBE_RADIO
    probe_radio();
#endif
}
