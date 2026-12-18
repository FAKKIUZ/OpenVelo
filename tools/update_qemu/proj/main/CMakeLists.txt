idf_component_register(SRCS "main.c" "ov_update_write.c" "ov_update_flash.c" INCLUDE_DIRS "." LDFRAGMENTS "linker.lf"
                       PRIV_REQUIRES app_update spi_flash esp_partition)
target_compile_definitions(${COMPONENT_LIB} PRIVATE WHO=$ENV{WHO})
