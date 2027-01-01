// track.h - force-included (-include) into the engine and cJSON sources of test_heap only: routes their heap calls
// through the counters in test_heap.c so the compile peak and leaks can be measured.
#pragma once
#include <stdlib.h>
void *tm_malloc(size_t n);
void *tm_calloc(size_t a, size_t b);
void *tm_realloc(void *p, size_t n);
void tm_free(void *p);
#define malloc tm_malloc
#define calloc tm_calloc
#define realloc tm_realloc
#define free tm_free
