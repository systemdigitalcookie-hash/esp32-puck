// Device-like LVGL heap model. "internal" is capped (cap_limit); with cap_fb_mode=1 an allocation that does not fit goes to "PSRAM" instead
// (what v33's lv_puck_malloc does); with 0 it fails like v32 (malloc returns NULL from an exhausted internal heap).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lv_memcap.h"
typedef struct { size_t n; size_t ps; } hdr_t;
size_t cap_used, cap_peak, cap_limit = (size_t)-1, cap_nalloc, cap_fail, cap_ps, cap_fb_mode;
void *cap_malloc(size_t n) {
  int ps = 0;
  if (cap_used + n > cap_limit) { if (!cap_fb_mode) { cap_fail++; return NULL; } ps = 1; }
  hdr_t *h = (hdr_t *)malloc(sizeof(hdr_t) + n); if (!h) return NULL; h->n = n; h->ps = ps;
  if (ps) cap_ps += n; else { cap_used += n; if (cap_used > cap_peak) cap_peak = cap_used; }
  cap_nalloc++; return h + 1;
}
void cap_free(void *p) { if (!p) return; hdr_t *h = (hdr_t *)p - 1; if (h->ps) cap_ps -= h->n; else cap_used -= h->n; cap_nalloc--; free(h); }
void *cap_realloc(void *p, size_t n) {
  if (!p) return cap_malloc(n);
  hdr_t *h = (hdr_t *)p - 1; void *q = cap_malloc(n); if (!q) return NULL;
  memcpy(q, p, h->n < n ? h->n : n); cap_free(p); return q;
}
void cap_assert(void) { fprintf(stderr, "LV_ASSERT fired (v32 device: while(1) -> watchdog reboot). used %zu limit %zu fails %zu\n", cap_used, cap_limit, cap_fail); abort(); }
