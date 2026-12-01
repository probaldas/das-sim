// heap_caps: one kind of memory on the Mac, so the caps are ignored (DasSim).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MALLOC_CAP_EXEC (1 << 0)
#define MALLOC_CAP_32BIT (1 << 1)
#define MALLOC_CAP_8BIT (1 << 2)
#define MALLOC_CAP_DMA (1 << 3)
#define MALLOC_CAP_SPIRAM (1 << 10)
#define MALLOC_CAP_INTERNAL (1 << 11)
#define MALLOC_CAP_DEFAULT (1 << 12)
static inline void* heap_caps_malloc(size_t n, uint32_t caps) { (void)caps; return malloc(n); }
static inline void* heap_caps_calloc(size_t c, size_t n, uint32_t caps) { (void)caps; return calloc(c, n); }
static inline void* heap_caps_realloc(void* p, size_t n, uint32_t caps) { (void)caps; return realloc(p, n); }
static inline void heap_caps_free(void* p) { free(p); }
static inline void* heap_caps_malloc_prefer(size_t n, size_t num, ...) { (void)num; return malloc(n); }
static inline void* heap_caps_aligned_alloc(size_t align, size_t n, uint32_t caps) {
  (void)caps; void* p = NULL; if (align < sizeof(void*)) align = sizeof(void*);
  return posix_memalign(&p, align, n) == 0 ? p : NULL;
}
static inline void* heap_caps_aligned_calloc(size_t align, size_t c, size_t n, uint32_t caps) {
  void* p = heap_caps_aligned_alloc(align, c * n, caps); if (p) { unsigned char* b = (unsigned char*)p; for (size_t i = 0; i < c * n; i++) b[i] = 0; } return p;
}
static inline void heap_caps_aligned_free(void* p) { free(p); }
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_total_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
size_t heap_caps_get_minimum_free_size(uint32_t caps);
static inline size_t esp_get_free_heap_size(void) { return heap_caps_get_free_size(MALLOC_CAP_DEFAULT); }
static inline size_t esp_get_minimum_free_heap_size(void) { return heap_caps_get_minimum_free_size(MALLOC_CAP_DEFAULT); }
static inline void* ps_malloc(size_t n) { return malloc(n); }
static inline void* ps_calloc(size_t c, size_t n) { return calloc(c, n); }
static inline void* ps_realloc(void* p, size_t n) { return realloc(p, n); }

#ifdef __cplusplus
}
#endif
