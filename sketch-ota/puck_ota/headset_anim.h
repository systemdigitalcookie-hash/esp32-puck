// v46: Nosey (headset character) frames, packed by tools_gif2lvgl.py into the gitignored headset_img.h:
// identical frames stored once (headset_idx), frame 0 as its own zlib stream, all unique frames as one zlib stream.
// Inflated with the ESP32-S3 ROM tinfl (no decoder code in flash). Frame 0 (~5.7 KB) is unpacked once at boot and is
// what every descriptor shows while the full set is not loaded; the full set (~234 KB PSRAM) is unpacked only while the
// Recorder page is on screen or a recording runs, and freed 3 s after leaving. An old raw headset_img.h still builds.
#pragma once
#if defined(HAVE_HEADSET) && defined(HEADSET_Z)
#include "miniz.h"            // esp_rom: tinfl_decompress lives in ROM
#include "esp_heap_caps.h"

static lv_img_dsc_t headset_frames[HEADSET_FRAMES];   // RAM descriptors; .data points at hs_still or into hs_all
static uint8_t *hs_still = NULL, *hs_all = NULL;
static uint32_t hs_away = 0;
static bool hs_failed = false;                        // full-set unpack failed: don't retry until the page is left
static const uint8_t hs_blank[17] = {0};              // 1x1 transparent fallback if even frame 0 can't be unpacked

static bool hs_inflate(const uint8_t *z, size_t zn, uint8_t *out, size_t outn) {
  tinfl_decompressor *d = (tinfl_decompressor *)heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!d) d = (tinfl_decompressor *)heap_caps_malloc(sizeof(tinfl_decompressor), MALLOC_CAP_8BIT);
  if (!d) return false;
  tinfl_init(d);
  size_t in = zn, on = outn;
  tinfl_status s = tinfl_decompress(d, z, &in, out, out, &on, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  heap_caps_free(d);
  return s == TINFL_STATUS_DONE && on == outn;   // zlib adler32 is checked by tinfl
}
static void hs_point() {
  for (int i = 0; i < HEADSET_FRAMES; i++) {
    lv_img_dsc_t &f = headset_frames[i];
    f.header.cf = LV_IMG_CF_INDEXED_2BIT; f.header.always_zero = 0; f.header.reserved = 0;
    const uint8_t *src = hs_all ? hs_all + (size_t)headset_idx[i] * HEADSET_FRAME_BYTES : hs_still;
    if (src) { f.header.w = HEADSET_W; f.header.h = HEADSET_W; f.data_size = HEADSET_FRAME_BYTES; f.data = src; }
    else { f.header.w = 1; f.header.h = 1; f.data_size = sizeof hs_blank; f.data = hs_blank; }
  }
  lv_img_cache_invalidate_src(NULL);
}
static void hs_init() {   // boot, before the Recorder page is built
  hs_still = (uint8_t *)heap_caps_malloc(HEADSET_FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (hs_still && !hs_inflate(headset_z0, sizeof headset_z0, hs_still, HEADSET_FRAME_BYTES)) { heap_caps_free(hs_still); hs_still = NULL; }
  if (!hs_still) Serial.println("[hs] frame 0 unpack failed");
  hs_point();
}
// want: Recorder page on screen (settled) or a recording running. Returns true when the frame set changed,
// so the caller re-sets its image sources (and restarts the frame counter when unloaded).
static bool hs_tick(uint32_t now, bool want) {
  if (want) {
    hs_away = 0;
    if (hs_all || hs_failed) return false;
    const size_t n = (size_t)HEADSET_UNIQUE * HEADSET_FRAME_BYTES;
    uint8_t *p = (uint8_t *)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint32_t t0 = millis();
    if (!p || !hs_inflate(headset_zall, sizeof headset_zall, p, n)) {
      if (p) heap_caps_free(p);
      hs_failed = true; Serial.println("[hs] frame set unpack failed, showing still"); return false;
    }
    hs_all = p; hs_point();
    Serial.printf("[hs] %u frames unpacked in %lu ms\n", (unsigned)HEADSET_UNIQUE, (unsigned long)(millis() - t0));
    return true;
  }
  hs_failed = false;
  if (!hs_all) return false;
  if (!hs_away) { hs_away = now ? now : 1; return false; }
  if (now - hs_away < 3000) return false;
  uint8_t *p = hs_all; hs_all = NULL; hs_point(); heap_caps_free(p);   // descriptors re-pointed before the free
  return true;
}
static inline bool hs_all_loaded() { return hs_all != NULL; }
#else
static inline void hs_init() {}
static inline bool hs_tick(uint32_t, bool) { return false; }
static inline bool hs_all_loaded() { return true; }
#endif
