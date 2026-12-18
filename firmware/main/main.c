/* SPDX-License-Identifier: GPL-3.0-or-later
 * Stub entry point. It is not an application and has never been run on a device. Do not flash it: it would replace
 * working firmware with a stub.
 *
 * No driver is initialised here. The only behaviour is the power-on self-test of the data-source registry. Modules that
 * nothing calls yet (stats, activity, geo, drivers) are compiled but NOT linked into the image; a successful build is
 * not proof that they link. tools/check_fw_link.py checks what is compiled and linked. */
#include "datasource_selftest.h"
#include "esp_log.h"

static const char *TAG = "openvelo";

void app_main(void)
{
    char err[96] = "";
    if (!ds_selftest(err, sizeof err)) {
        ESP_LOGE(TAG, "data-source self-test failed: %s", err);
        return;
    }
    ESP_LOGW(TAG, "stub: data-source self-test passed; not a usable firmware");
}
