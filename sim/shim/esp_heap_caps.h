/* Host shim for heap capabilities: everything is plain malloc. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM   (1u << 0)
#define MALLOC_CAP_INTERNAL (1u << 1)
#define MALLOC_CAP_DMA      (1u << 2)
#define MALLOC_CAP_8BIT     (1u << 3)
static inline void *heap_caps_malloc(size_t n, unsigned caps) { (void)caps; return malloc(n); }
