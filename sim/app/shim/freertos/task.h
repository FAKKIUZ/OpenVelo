#pragma once
#include "FreeRTOS.h"
int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int prio, TaskHandle_t *out);
unsigned ulTaskNotifyTake(int clear, unsigned wait);
int xTaskNotifyGive(TaskHandle_t t);
void vTaskDelay(unsigned ms);
void vTaskDelete(TaskHandle_t t);
