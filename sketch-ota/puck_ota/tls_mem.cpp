// v29: mbedTLS memory goes to PSRAM (internal RAM only as a fallback).
// Root cause of "Check failed: connection refused (-1, tls), RAM 61K (max 30K)": the Arduino core's prebuilt mbedTLS allocates everything from
// INTERNAL RAM (CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC): 2 x 16 KB record buffers + ~10 KB handshake + the parsed CA list. With Wi-Fi, LVGL, tasks and
// the SD/audio drivers already holding internal RAM, a TLS handshake no longer fits. The core defines these two allocator hooks in esp_mem.c.obj;
// defining them here makes the linker use ours and never pull that object in. (S3 hardware AES/SHA handle PSRAM buffers.)
#include <stddef.h>
#include "esp_heap_caps.h"
extern "C" {
void *esp_mbedtls_mem_calloc(size_t n, size_t size) {
  void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return p;
}
void esp_mbedtls_mem_free(void *ptr) { heap_caps_free(ptr); }
}
