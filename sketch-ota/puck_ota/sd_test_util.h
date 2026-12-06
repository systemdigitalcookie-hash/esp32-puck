// v50: SD write/read-back test helpers, plain C++ (no Arduino/IDF) so tests/sd_cmp_test.c can run them on the host.
// The pattern is a hash of (seed, offset): a different seed every trial, so stale data from a previous trial or a repeating 256-byte
// pattern (the old i*7+3) cannot pass by accident, and the first mismatch tells what went wrong.
#pragma once
#include <stdint.h>
#include <stdio.h>
struct SdCmp {
  uint32_t n, bad, first;       // bytes compared, number of differing bytes, offset of the first one
  uint8_t exp, got;             // expected / actual byte at `first`
  bool all_zero;                // everything read back was 0x00 (the read never filled the buffer / DMA did nothing)
  bool stale;                   // the data read back equals the previous trial's pattern
  bool shifted;                 // the data read back equals the right pattern but moved by 512 bytes (wrong sector)
  uint8_t head[6];              // first bytes actually read back
};
static inline uint8_t sd_pat(uint32_t seed, uint32_t i) {
  uint32_t x = (i + 1) * 2654435761u ^ seed; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; x ^= x >> 16; return (uint8_t)x;
}
static inline void sd_fill(uint8_t *b, uint32_t n, uint32_t seed) { for (uint32_t i = 0; i < n; i++) b[i] = sd_pat(seed, i); }
// returns true when identical
static inline bool sd_compare(const uint8_t *b, uint32_t n, uint32_t seed, uint32_t prev_seed, SdCmp *c) {
  *c = SdCmp(); c->n = n; c->all_zero = true;
  for (uint32_t i = 0; i < n; i++) {
    if (b[i]) c->all_zero = false;
    if (b[i] != sd_pat(seed, i)) { if (!c->bad) { c->first = i; c->exp = sd_pat(seed, i); c->got = b[i]; } c->bad++; }
  }
  for (int i = 0; i < 6 && (uint32_t)i < n; i++) c->head[i] = b[i];
  if (c->bad) {
    bool st = prev_seed != 0; for (uint32_t i = 0; st && i < n; i++) if (b[i] != sd_pat(prev_seed, i)) st = false;
    c->stale = st;
    bool sh = n > 512; for (uint32_t i = 0; sh && i + 512 < n; i++) if (b[i + 512] != sd_pat(seed, i)) sh = false;   // data[i+512] == pattern[i]
    c->shifted = sh;
  }
  return c->bad == 0;
}
static inline void sd_cmp_text(const SdCmp &c, char *o, size_t n) {
  snprintf(o, n, "@%u exp %02X got %02X, %u of %u bad%s%s%s | read %02X %02X %02X %02X", (unsigned)c.first, c.exp, c.got, (unsigned)c.bad, (unsigned)c.n,
           c.all_zero ? ", ALL ZERO" : "", c.stale ? ", STALE (previous data)" : "", c.shifted ? ", SHIFTED 512" : "", c.head[0], c.head[1], c.head[2], c.head[3]);
}
