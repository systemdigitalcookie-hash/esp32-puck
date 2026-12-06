// Host check of the music player's MP3 handling: minimp3 as configured in the sketch (MP3 only, no SIMD) decodes whole files, and the
// header probe used by music_player.cpp (ID3v2 skip, Xing/Info frame count, CBR bitrate) gives the right duration.
//   gcc -O2 -std=gnu11 -DMINIMP3_IMPLEMENTATION -DMINIMP3_ONLY_MP3 -DMINIMP3_NO_SIMD tests/mp3_probe_test.c -o /tmp/mp3_probe_test -lm && /tmp/mp3_probe_test a.mp3 [b.mp3 ...]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../sketch-ota/puck_ota/minimp3.h"
static uint32_t be32(const uint8_t *b) { return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]; }
static uint32_t synchsafe(const uint8_t *b) { return ((uint32_t)(b[0] & 0x7F) << 21) | ((uint32_t)(b[1] & 0x7F) << 14) | ((uint32_t)(b[2] & 0x7F) << 7) | (b[3] & 0x7F); }
int main(int argc, char **argv) {
  int bad = 0;
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb"); if (!f) { printf("cannot open %s\n", argv[a]); return 2; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(size); if (fread(d, 1, size, f) != (size_t)size) return 2; fclose(f);
    uint32_t st = (size > 10 && !memcmp(d, "ID3", 3)) ? 10 + synchsafe(d + 6) : 0;
    static mp3dec_t dec; mp3dec_init(&dec);
    static short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; mp3dec_frame_info_t fi = {0};
    int n = mp3dec_decode_frame(&dec, d + st, size - st > 4096 ? 4096 : size - st, pcm, &fi);
    (void)n;
    uint32_t dur_ms = 0; int xing = 0;
    const uint8_t *hd = d + st + fi.frame_offset; int mpeg1 = hd[1] & 0x08, mono = (hd[3] >> 6) == 3;
    int side = mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17), crc = (hd[1] & 1) ? 0 : 2; const uint8_t *x = hd + 4 + crc + side;
    if (!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4)) { uint32_t fl = be32(x + 4); if (fl & 1) { dur_ms = (uint64_t)be32(x + 8) * (mpeg1 ? 1152 : 576) * 1000 / fi.hz; xing = 1; } }
    if (!dur_ms && fi.bitrate_kbps > 0) dur_ms = (uint64_t)(size - st) * 8 / fi.bitrate_kbps;
    // full decode with the same 8 KB sliding buffer + 4 KB refill threshold as the player
    mp3dec_init(&dec); uint64_t frames = 0; long pos = st; int bad_frames = 0;
    while (pos < size) {
      int chunk = size - pos > 8192 ? 8192 : size - pos;
      int off = 0, left = chunk;
      while (left > 4096 || (pos + chunk >= size && left > 0)) {
        n = mp3dec_decode_frame(&dec, d + pos + off, left, pcm, &fi);
        if (!fi.frame_bytes) { if (pos + chunk >= size) { left = 0; break; } off += 1024; left -= 1024; bad_frames++; continue; }
        off += fi.frame_bytes; left -= fi.frame_bytes; frames += n;
      }
      pos += off;
    }
    uint32_t real_ms = (uint32_t)(frames * 1000 / fi.hz);
    int diff = (int)real_ms - (int)dur_ms;
    printf("%s: %d Hz %dch %d kbps, %s duration %u ms, decoded %u ms (diff %d ms)%s\n", argv[a], fi.hz, fi.channels, fi.bitrate_kbps, xing ? "Xing" : "CBR", dur_ms, real_ms, diff, bad_frames ? " [resyncs]" : "");
    if (abs(diff) > 150 || bad_frames) bad++;
    free(d);
  }
  printf(bad ? "mp3_probe_test: FAILED\n" : "mp3_probe_test: all passed\n");
  return bad ? 1 : 0;
}
