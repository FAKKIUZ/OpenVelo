#include <stdio.h>
#include <stdlib.h>
#include "esp_partition.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ov_update_flash.h"
#if WHO == 2
const char padding[90000] = {1};   /* B is larger than A: it writes past where A ended */
#endif
void app_main(void)
{
    const esp_partition_t *run = esp_ota_get_running_partition();
    printf("\nBOOTED %c at 0x%lx\n", "?ABC"[WHO], (unsigned long)run->address);
#if WHO == 2
    unsigned sum = 0;
    for (size_t i = 0; i < sizeof padding; i++) sum += ((volatile const char *)padding)[i];
    printf("padding %u\n", sum);
#endif
#if WHO == 1
    const esp_partition_t *st = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "staging");
    uint32_t len;
    esp_partition_read(st, 0, &len, 4);
    void *image = malloc(len);
    printf("image %lu bytes, buffer %p\n", (unsigned long)len, image);
    if (!image || esp_partition_read(st, 4096, image, len) != ESP_OK) { printf("NO IMAGE\n"); return; }
    vTaskDelay(pdMS_TO_TICKS(200));
    printf("START %d\n", ov_update_flash_start(image, len));
#endif
}
