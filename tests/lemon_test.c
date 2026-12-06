// PC test + balance simulation for lemon_logic.h:  gcc -O2 tests/lemon_test.c -lm && ./a.out [verbose]
#include <stdio.h>
#include "../sketch-ota/puck_ota/lemon_logic.h"
static int bad = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); bad++; } } while (0)
// simple human-like player: buys what is needed for ~target cups, tunes the recipe to the forecast, plays a day
static int pitchers_needed(int cups, const uint8_t *r) { int pc = lm_cups_per_pitcher(r); return (cups + pc - 1) / pc; }
static void tune(LmSave *g) {
  int t = lm_avg_forecast_temp(g); LmTaste best; int bs = -1; uint8_t br[3] = {6, 3, 2};
  for (int ice = 0; ice <= 7; ice++) for (int le = 1; le <= 12; le++) for (int su = 0; su <= 8; su++) {
    uint8_t r[3] = {(uint8_t)le, (uint8_t)su, (uint8_t)ice}; LmTaste x = lm_taste(r, t);
    int sc = x.score * 100 - le * 3 - su * 2 - ice; if (sc > bs) { bs = sc; best = x; br[0] = r[0]; br[1] = r[1]; br[2] = r[2]; }
  }
  memcpy(g->recipe, br, 3);
}
static void restock(LmSave *g, int cups) {
  int pc = lm_cups_per_pitcher(g->recipe), np = pitchers_needed(cups, g->recipe);
  int need[4] = {np * g->recipe[0], np * g->recipe[1], cups * g->recipe[2], cups};
  for (int i = 0; i < 4; i++) while (g->stock[i] < need[i]) { int p = 0; for (int k = 2; k >= 0; k--) if (lm_can_buy(g, i, k) && LM_PACK_QTY[i][k] <= (need[i] - g->stock[i]) * 2) { p = k; break; } if (!lm_buy(g, i, p)) break; }
  (void)pc;
}
int main(int argc, char **argv) {
  int verbose = argc > 1;
  // --- basic checks
  { uint8_t r[3] = {6, 3, 2}; LmTaste t = lm_taste(r, 30); printf("taste 6/3/2 @30C score %d complaints %d\n", t.score, t.ncomp); CHECK(t.score >= 0 && t.score <= 100, "score range"); }
  { uint8_t r[3] = {0, 0, 0}; LmTaste t = lm_taste(r, 30); CHECK(t.score < 100, "water is bad"); }
  { LmSave g; lm_new(&g, 2026); CHECK(g.cash == 4000, "start cash"); CHECK(lm_buy(&g, LM_LEMON, 0) && g.cash == 4000 - 320 && g.stock[0] == 40, "buy lemon pack"); CHECK(!lm_can_buy(&g, LM_LEMON, 2) || g.cash >= 1600, "afford");
    CHECK(lm_min_cost(LM_ICE, 60, 999) == 200, "min cost ice 60 (50+50 = $2.00)"); CHECK(lm_min_cost(LM_CUP, 76, 999) == 200, "min cost cups 76"); }
  // --- determinism + accounting
  { LmSave g; lm_new(&g, 7); tune(&g); restock(&g, 50); LmSave g0 = g; LmDay a, b; CHECK(lm_open_day(&a, &g0) && lm_open_day(&b, &g0), "open"); lm_finish(&a); lm_finish(&b);
    CHECK(a.d.sold == b.d.sold && a.d.revenue == b.d.revenue && a.g.seed == b.g.seed, "deterministic");
    CHECK(a.g.cash == g0.cash - lm_open_fees(&g0) + a.d.revenue, "cash = before - fees + revenue");
    CHECK(a.d.sold + a.d.price_rej + a.d.passed + a.d.sold_out + a.d.abandoned == a.d.visitors && a.d.visitors == a.traffic, "all visitors accounted");
    CHECK(a.g.stock[LM_CUP] == g0.stock[LM_CUP] - a.d.sold, "cups consumed"); }
  // --- balance: 40 days for several seeds with the simple player (cheap and expensive price)
  int reached = 0, N = 40;
  for (int seed = 1; seed <= N; seed++) {
    LmSave g; lm_new(&g, (uint32_t)seed * 7919u); int days = 0; bool broke = false;
    for (days = 1; days <= 60; days++) {
      if (g.cash >= LM_GOAL) break;
      tune(&g);
      // upgrades when comfortably rich
      if (g.cash > 4000 && g.up[LM_BLENDER] < 1) lm_up_buy(&g, LM_BLENDER);
      if (g.cash > 6000 && g.up[LM_FRIDGE] < 1) lm_up_buy(&g, LM_FRIDGE);
      if (g.cash > 8000 && g.ads < 1) g.ads = 1;
      if ((g.unlocked >> LM_PARK) & 1) g.pend = LM_PARK; if ((g.unlocked >> LM_DOWN) & 1) g.pend = LM_DOWN;
      g.price = 150; restock(&g, lm_expected_customers(&g) + 4);
      LmDay s; if (!lm_open_day(&s, &g)) { broke = true; break; }
      lm_finish(&s);
      if (verbose && seed == 1) printf("d%2d %-12s %s %2dC exp %2d  vis %2d sold %2d rev %5u cost %4u profit %5d sat %.2f cash %u\n", g.day, LM_LOC[s.loc].name, LM_WX_NAME[s.act_label[1]], s.act_temp[1], lm_expected_customers(&g), s.d.visitors, s.d.sold, s.d.revenue, s.d.cost, lm_profit(&s), s.g.sat[s.loc], s.g.cash);
      lm_next_day(&s, &g); g.loc = s.loc;
    }
    if (g.cash >= LM_GOAL) reached++;
    if (seed <= 5 || verbose) printf("seed %d: day %d cash $%.2f%s\n", seed, days, g.cash / 100.0, broke ? " (broke)" : "");
  }
  printf("goal reached in 60 days: %d / %d\n", reached, N);
  printf(bad ? "FAILED\n" : "all ok\n"); return bad ? 1 : 0;
}
