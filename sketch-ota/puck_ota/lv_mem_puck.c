#include "lv_mem_puck.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include <stdlib.h>
#define LV_PUCK_KEEP_INTERNAL (40 * 1024)   // leave at least this much internal RAM to the drivers
volatile unsigned lv_puck_ps_bytes = 0;
static int lv_puck_internal_ok(size_t n) { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) > n + LV_PUCK_KEEP_INTERNAL; }
// v35: PSRAM first for everything LVGL allocates. v33 used internal RAM down to a 40 KB floor, which in practice parked internal RAM at
// ~38 KB free with a 13 KB largest block (photo from Settings > Storage) - too fragmented for the SD card, I2S and TLS. Internal RAM is only
// a last resort now. (Draw buffers are static and stay internal for SPI DMA; they are not allocated through here.)
void *lv_puck_malloc(size_t n) {
  void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  if (p) { lv_puck_ps_bytes += n; return p; }
  if (lv_puck_internal_ok(n)) p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p;
}
void *lv_puck_realloc(void *p, size_t n) {
  if (!p) return lv_puck_malloc(n);
  if (!n) { heap_caps_free(p); return NULL; }
  void *q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM);
  if (!q && lv_puck_internal_ok(n)) q = heap_caps_realloc(p, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return q;
}
void lv_puck_free(void *p) { heap_caps_free(p); }
void lv_puck_assert(void) {   // was while(1) (watchdog reboot with no clue): log the memory state, then a normal panic reboot with a backtrace
  esp_rom_printf("[lvgl] ASSERT: internal %u free, max %u; PSRAM %u free\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  abort();
}
