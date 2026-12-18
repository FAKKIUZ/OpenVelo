#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM   (1u << 0)
#define MALLOC_CAP_INTERNAL (1u << 1)
#define MALLOC_CAP_DMA      (1u << 2)
#define MALLOC_CAP_8BIT     (1u << 3)
static inline void *heap_caps_malloc(size_t n, unsigned caps) { (void)caps; return malloc(n); }
static inline void *heap_caps_calloc(size_t n, size_t s, unsigned caps) { (void)caps; return calloc(n, s); }
static inline void *heap_caps_realloc(void *p, size_t n, unsigned caps) { (void)caps; return realloc(p, n); }
static inline void heap_caps_free(void *p) { free(p); }
static inline size_t heap_caps_get_free_size(unsigned caps) { (void)caps; return 4u << 20; }
static inline size_t heap_caps_get_minimum_free_size(unsigned caps) { (void)caps; return 4u << 20; }
static inline size_t heap_caps_get_largest_free_block(unsigned caps) { (void)caps; return 2u << 20; }
