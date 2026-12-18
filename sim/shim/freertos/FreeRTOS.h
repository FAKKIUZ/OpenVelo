/* Host shim: a critical section is a recursive mutex, matching the mutual exclusion and nesting of the ESP-IDF
 * portMUX spinlock between tasks and cores. It does not model interrupt masking, priorities or timing.
 * OV_SHIM_NO_LOCK removes the lock: only for the negative control of the concurrency test.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <pthread.h>
typedef struct { pthread_mutex_t mutex; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED { PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP }
#ifdef OV_SHIM_NO_LOCK
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m)  ((void)(m))
#else
#define portENTER_CRITICAL(m) ((void)pthread_mutex_lock(&(m)->mutex))
#define portEXIT_CRITICAL(m)  ((void)pthread_mutex_unlock(&(m)->mutex))
#endif
