#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *cap_malloc(size_t n); void cap_free(void *p); void *cap_realloc(void *p, size_t n);
void cap_assert(void);
extern size_t cap_used, cap_peak, cap_limit, cap_nalloc, cap_fail, cap_ps, cap_fb_mode;
#ifdef __cplusplus
}
#endif
