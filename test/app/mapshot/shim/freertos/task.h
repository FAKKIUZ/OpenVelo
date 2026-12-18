#pragma once
typedef void *TaskHandle_t;
#define pdTRUE 1
#define portMAX_DELAY 0xffffffffu
unsigned ulTaskNotifyTake(int clear, unsigned wait);
int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int prio, TaskHandle_t *out);
int xTaskNotifyGive(TaskHandle_t t);
