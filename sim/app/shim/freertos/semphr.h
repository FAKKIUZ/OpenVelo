#pragma once
#include "FreeRTOS.h"
typedef void *SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateMutex(void);
int xSemaphoreTake(SemaphoreHandle_t s, unsigned wait);
int xSemaphoreGive(SemaphoreHandle_t s);
typedef struct { char unused; } StaticSemaphore_t;
#define xSemaphoreCreateMutexStatic(b) ((void)(b), xSemaphoreCreateMutex())
