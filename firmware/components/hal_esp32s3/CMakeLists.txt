idf_component_register(
    SRCS "src/lcd.c" "src/backlight.c" "src/nrf_link.c" "src/sdcard.c" "src/gps.c" "src/gps_aid_protocol.c" "src/epo.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_ledc esp_driver_uart esp_timer fatfs sdmmc esp_driver_sdmmc vfs driver hal)
