#include <stdio.h>
#include "../sketch-ota/puck_ota/poker_logic.h"
static int bad = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); bad++; } } while (0)
static uint8_t C(const char *s) { int r = 0; static const char *R = "23456789TJQKA"; for (; r < 13; r++) if (R[r] == s[0]) break; int su = s[1] == 's' ? 0 : s[1] == 'h' ? 1 : s[1] == 'd' ? 2 : 3; return (uint8_t)(su * 13 + r); }
static uint32_t H(const char *a) { uint8_t c[7]; int n = 0; for (const char *p = a; *p; p += p[2] ? 3 : 2) c[n++] = C(p); return pk_eval(c, n); }
int main() {
  srand(7);
  CHECK(pk_cat(H("As Ks Qs Js Ts 2d 3c")) == 8, "royal/straight flush");
  CHECK(pk_cat(H("5h 4h 3h 2h Ah 9d 9c")) == 8, "wheel straight flush");
  CHECK(pk_cat(H("9s 9h 9d 9c Ah 2d 3c")) == 7, "quads");
  CHECK(pk_cat(H("9s 9h 9d Kc Kh 2d 3c")) == 6, "full house");
  CHECK(pk_cat(H("9s 9h 9d Kc Kh Kd 3c")) == 6, "two trips -> full house");
  CHECK(H("9s 9h 9d Kc Kh Kd 3c") > H("9s 9h 9d Kc Kh 2d 3c") - 1 && pk_cat(H("9s 9h 9d 4c 4h 4d 3c")) == 6, "ft");
  CHECK(pk_cat(H("As 3s 9s Js 2s 2d 3c")) == 5, "flush");
  CHECK(pk_cat(H("As 2d 3s 4c 5h 9d Kc")) == 4, "wheel straight");
  CHECK(pk_cat(H("9s 9h 9d Kc 4h 2d 3c")) == 3, "trips");
  CHECK(pk_cat(H("9s 9h 4d 4c Kh 2d 3c")) == 2, "two pair");
  CHECK(pk_cat(H("9s 9h 5d 4c Kh 2d Jc")) == 1, "pair");
  CHECK(pk_cat(H("9s Ah 5d 4c Kh 2d Jc")) == 0, "high card");
  CHECK(H("As Ks Qs Js Ts 2d 3c") > H("9s 9h 9d 9c Ah 2d 3c"), "SF beats quads");
  CHECK(H("Ah Ad 5d 4c Kh 2d Jc") > H("Kh Kd 5d 4c Ah 2d Jc"), "pair of aces beats kings");
  CHECK(H("Ah Ad 5d 4c Kh 2d Jc") > H("Ah Ad 5d 4c Qh 2d Jc"), "kicker");
  CHECK(H("6s 5s 4s 3s 2s Ad Ac") > H("5s 4s 3s 2s As 9d 9c"), "6-high SF beats wheel SF");
  CHECK(pk_chen(C("As"), C("Ah")) == 20, "AA chen");
  CHECK(pk_chen(C("As"), C("Ks")) == 12, "AKs chen");
  CHECK(pk_chen(C("7s"), C("2d")) < 1, "72o chen");
  { uint8_t h[2] = {C("As"), C("Ah")}; float e = pk_equity(h, NULL, 0, 1, 4000, 5000); printf("AA vs 1 equity %.3f (expect ~0.85)\n", e); CHECK(e > 0.82f && e < 0.88f, "AA equity");
    uint8_t h2[2] = {C("7s"), C("2d")}; float e2 = pk_equity(h2, NULL, 0, 1, 4000, 5000); printf("72o vs 1 equity %.3f (expect ~0.35)\n", e2); CHECK(e2 > 0.31f && e2 < 0.40f, "72o equity");
    float e3 = pk_equity(h, NULL, 0, 3, 4000, 5000); printf("AA vs 3 equity %.3f (expect ~0.64)\n", e3); }
  // simulate many full games with all-bot play: chips must be conserved, hands always finish
  long hands = 0; int diffs[3] = {0, 1, 2}; double ms_max = 0;
  for (int d = 0; d < 3; d++) {
    for (int game = 0; game < 40; game++) {
      PkGame g; memset(&g, 0, sizeof g); g.n = 4; g.dealer = 3; g.difficulty = diffs[d];
      for (int i = 0; i < 4; i++) { g.p[i].chips = PK_START; g.p[i].pers = i % 3; snprintf(g.p[i].name, 12, "P%d", i); g.p[i].human = false; }
      int total = 4 * PK_START;
      for (int h = 0; h < 150; h++) {
        if (!pk_new_hand(&g)) break; hands++;
        int guard = 0;
        while (!g.over) {
          if (++guard > 400) { printf("LOOP GUARD hit\n"); bad++; break; }
          if (g.runout) { pk_end_round(&g); continue; }
          int i = g.cur; if (i < 0 || g.p[i].folded || g.p[i].allin) { printf("bad cur %d\n", i); bad++; break; }
          int amt = 0; uint32_t t0 = PK_NOW_MS(); int k = pk_bot_decide(&g, i, diffs[(d + i) % 3], &amt, NULL); double ms = PK_NOW_MS() - t0; if (ms > ms_max) ms_max = ms;
          if (k == PK_RAISE) { int c = pk_clamp_raise(&g, i, amt); if (c <= 0) { k = PK_CALL; } }
          pk_act(&g, i, k, amt);
        }
        int sum = 0; for (int i = 0; i < 4; i++) { sum += g.p[i].chips; if (g.p[i].chips < 0) { printf("negative chips\n"); bad++; } }
        if (sum != total) { printf("CHIPS NOT CONSERVED: %d vs %d (hand %d, game %d)\n", sum, total, h, game); bad++; goto next; }
        if (h == 0 && game == 0 && d == 0) printf("sample: %s\n", g.result);
        for (int i = 0; i < 4; i++) if (g.p[i].chips == 0) g.p[i].chips = 0;
      }
      next:;
    }
  }
  printf("%ld hands simulated, max bot decision %.1f ms (host)\n", hands, ms_max);
  // stack outcome by personality at normal difficulty, 4 bots (sanity: nothing crazy)
  printf(bad ? "FAILURES %d\n" : "ALL OK\n", bad); return bad;
}
