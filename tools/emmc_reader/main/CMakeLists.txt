idf_component_register(SRCS "main.c" "proto.c" INCLUDE_DIRS "." REQUIRES esp_driver_sdmmc sdmmc esp_driver_usb_serial_jtag
                       PRIV_REQUIRES esp_mm)
