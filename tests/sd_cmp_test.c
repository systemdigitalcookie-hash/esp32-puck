// host test: gcc -O2 -x c++ tests/sd_cmp_test.c -o /tmp/sdt && /tmp/sdt
#include "../sketch-ota/puck_ota/sd_test_util.h"
#include <string.h>
#include <assert.h>
int main() {
  static uint8_t a[8192], b[8192]; SdCmp c; char t[160];
  sd_fill(a, 8192, 111); assert(sd_compare(a, 8192, 111, 0, &c) && !c.bad);
  memcpy(b, a, 8192); b[1234] ^= 0x40; assert(!sd_compare(b, 8192, 111, 0, &c)); assert(c.first == 1234 && c.bad == 1 && c.exp == a[1234] && c.got == b[1234] && !c.all_zero);
  memset(b, 0, 8192); assert(!sd_compare(b, 8192, 111, 0, &c)); assert(c.all_zero && c.first == 0);
  sd_fill(b, 8192, 99); assert(!sd_compare(b, 8192, 111, 99, &c)); assert(c.stale);                 // previous trial's data
  assert(!sd_compare(b, 8192, 111, 5, &c)); assert(!c.stale);
  for (int i = 0; i < 8192; i++) b[i] = i + 512 < 8192 + 512 ? sd_pat(111, i >= 512 ? i - 512 : 0) : 0;   // shifted up by one sector: b[i+512] == pat[i]
  for (int i = 0; i < 512; i++) b[i] = 0x55;
  assert(!sd_compare(b, 8192, 111, 0, &c)); assert(c.shifted);
  // the old pattern repeated every 256 bytes (i*7+3): this one must not
  int same = 0; for (int i = 0; i < 4096; i++) if (sd_pat(7, i) == sd_pat(7, i + 256)) same++; assert(same < 100);
  sd_fill(b, 2048, 5); assert(sd_compare(b, 2048, 5, 0, &c));                                              // 2 KB fallback size
  b[0] ^= 1; sd_compare(b, 2048, 5, 0, &c); sd_cmp_text(c, t, sizeof t); printf("%s\n", t);
  puts("sd_cmp_test OK"); return 0;
}
