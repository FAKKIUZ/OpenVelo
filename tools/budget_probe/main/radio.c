/* SPDX-License-Identifier: GPL-3.0-or-later
 * Link-size probe for Wi-Fi station + BLE (NimBLE). Only static memory is read from the ELF; it is never run. */
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nimble/nimble_port.h"
#include "nvs_flash.h"

void probe_radio(void)
{
    nvs_flash_init(); esp_netif_init(); esp_event_loop_create_default(); esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg); esp_wifi_set_mode(WIFI_MODE_STA); esp_wifi_start(); esp_wifi_connect();
    nimble_port_init(); nimble_port_run();
}
