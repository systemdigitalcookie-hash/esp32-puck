// v33: LVGL allocator. Internal RAM while there is plenty, PSRAM once internal RAM gets low, so a big screen (e.g. Lemonade Stand: ~330 objects,
// ~1,800 small allocations) can no longer use up the internal RAM that Wi-Fi, TLS sockets, I2S and the SD card driver need.
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void *lv_puck_malloc(size_t n);
void *lv_puck_realloc(void *p, size_t n);
void lv_puck_free(void *p);
void lv_puck_assert(void);
extern volatile unsigned lv_puck_ps_bytes;   // bytes LVGL has placed in PSRAM so far (diagnostics)
#ifdef __cplusplus
}
#endif
