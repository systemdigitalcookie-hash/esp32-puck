// PC test + balance simulation for lemon_logic.h:  gcc -O2 tests/lemon_test.c -lm && ./a.out [verbose]
#include <stdio.h>
#include <stdlib.h>
#include "../sketch-ota/puck_ota/lemon_logic.h"
static int bad = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); bad++; } } while (0)
// test players (v45): one decision core, several strategies
enum { ST_BALANCED = 0, ST_CHEAP, ST_PREMIUM, ST_OVERSTOCK, ST_LAZY, ST_N };
static const char *ST_NAME[ST_N] = {"balanced", "cheap volume", "premium", "overstock 3x", "lazy (fixed)"};
static void tune(LmSave *g, int st) {   // best recipe for tomorrow's forecast at the place we open, minus a little ingredient cost
  if (st == ST_LAZY) { g->recipe[0] = 6; g->recipe[1] = 3; g->recipe[2] = 2; return; }
  int t = lm_avg_forecast_temp(g), loc = lm_open_loc(g); int bs = -1000000; uint8_t br[3] = {6, 3, 2};
  for (int ice = 0; ice <= 6; ice++) for (int le = 2; le <= 12; le++) for (int su = 0; su <= 8; su++) {
    uint8_t r[3] = {(uint8_t)le, (uint8_t)su, (uint8_t)ice};
    int cpp = lm_cups_per_pitcher(r); int cost = (le * 25 + su * 10) * 100 / cpp + ice * 200 / 100;   // cents*100 per cup... rough
    int sc = lm_mix_score(r, t, loc) * (st == ST_CHEAP ? 60 : st == ST_PREMIUM ? 160 : 100) - cost * (st == ST_CHEAP ? 3 : 1) / 10;
    if (sc > bs) { bs = sc; br[0] = r[0]; br[1] = r[1]; br[2] = r[2]; }
  }
  memcpy(g->recipe, br, 3);
}
static int base_price(const LmSave *g, int loc) {   // what most of the local crowd will pay on an average day
  int t = lm_avg_forecast_temp(g); double s = 0, w = 0;
  for (int k = 0; k < LM_NTYPE; k++) { s += LM_TYPE[k].pref * LM_TYPE_W[loc][k]; w += LM_TYPE_W[loc][k]; }
  double p = s / w * (1.0 + (t - 22) * 0.025) * (0.8 + 0.4 * lm_open_rep(g, loc)) * LM_LOC[loc].budget;
  return (int)(p / 5) * 5;
}
static void play_morning(LmSave *g, int st) {
  if (st != ST_LAZY) {
    if (g->cash > 4000 && g->up[LM_BLENDER] < 1) lm_up_buy(g, LM_BLENDER);
    if (g->cash > 5000 && g->up[LM_FRIDGE] < 1) lm_up_buy(g, LM_FRIDGE);
    if (g->cash > 9000 && g->ads < 1) g->ads = 1;
    if (g->up[LM_STAND] < 3 && g->cash > lm_up_price(g, LM_STAND) + 5000) lm_up_buy(g, LM_STAND);
    if (g->up[LM_STAND] >= 2 && g->staff < 1 && g->cash > 15000) g->staff = 1;
    if (g->ev == LM_EV_INSPECT && g->up[LM_FRIDGE] < 1) lm_up_buy(g, LM_FRIDGE);
    // where to open: best expected takings minus fees
    int best = g->loc; double bv = -1e9;
    for (int l = 0; l < LM_NLOC; l++) if ((g->unlocked >> l) & 1) {
      LmSave t = *g; t.pend = (uint8_t)l; double v = lm_expected_customers(&t) * base_price(&t, l) * 0.55 - (double)lm_open_fees(&t);
      if (t.rival_days && t.rival_loc == l) v *= 0.8;
      if (v > bv && lm_open_fees(&t) + 1500 < g->cash) { bv = v; best = l; }
    }
    g->pend = (uint8_t)best;
  }
  tune(g, st);
  int loc = lm_open_loc(g), bp = st == ST_LAZY ? 150 : base_price(g, loc);
  int pr = st == ST_CHEAP ? bp * 52 / 100 : st == ST_PREMIUM ? bp * 78 / 100 : bp * 64 / 100;
  if (st != ST_LAZY && g->rival_days && g->rival_loc == loc && st != ST_PREMIUM && pr > g->rival_price) pr = g->rival_price;
  g->price = (uint16_t)LM_CLAMP(pr, 50, 600);
  int exp = lm_expected_customers(g);
  int cups = st == ST_OVERSTOCK ? exp * 3 : st == ST_CHEAP ? exp * 11 / 10 : exp;
  lm_restock(g, cups);
}
static int sim_day(LmSave *g, int st, LmDay *s) { play_morning(g, st); if (!lm_open_day(s, g)) return 0; lm_finish(s); lm_next_day(s, g); return 1; }
int main(int argc, char **argv) {
  int verbose = argc > 1 ? atoi(argv[1]) : 0, vst = argc > 2 ? atoi(argv[2]) : 0;
  // --- taste: weather and customer types change what sells
  { uint8_t hot[3] = {8, 3, 5}, cold[3] = {5, 3, 0}, mild[3] = {6, 3, 2};
    printf("taste @34C hot %d cold %d mild %d | @16C hot %d cold %d mild %d (Suburbs mix)\n", lm_mix_score(hot, 34, 0), lm_mix_score(cold, 34, 0), lm_mix_score(mild, 34, 0),
           lm_mix_score(hot, 16, 0), lm_mix_score(cold, 16, 0), lm_mix_score(mild, 16, 0));
    CHECK(lm_mix_score(hot, 34, 0) > lm_mix_score(cold, 34, 0) + 20, "ice wins on hot days"); CHECK(lm_mix_score(cold, 16, 0) > lm_mix_score(hot, 16, 0) + 10, "less ice / sweeter on cold days");
    uint8_t sweet[3] = {5, 4, 2}, tart[3] = {7, 2, 3};
    CHECK(lm_taste_t(sweet, 26, LM_T_KID).score > lm_taste_t(sweet, 26, LM_T_JOG).score, "kids like it sweeter than joggers");
    CHECK(lm_taste_t(tart, 26, LM_T_JOG).score > lm_taste_t(tart, 26, LM_T_GRAN).score, "joggers like it tart, grandparents do not");
    uint8_t w[3] = {0, 0, 0}; CHECK(lm_taste_t(w, 30, LM_T_KID).score < 60, "water is bad"); }
  { LmSave g; lm_new(&g, 2026); CHECK(g.cash == 4000 && g.magic == LM_MAGIC4, "start cash"); CHECK(lm_buy(&g, LM_LEMON, 0) && g.cash == 4000 - 300 && g.stock[0] == 12 && g.lem_b[0] == 12, "buy lemon pack");
    CHECK(lm_min_cost(LM_ICE, 60, 999) == 200, "min cost ice 60 (50+50 = $2.00)"); CHECK(lm_store_cap(&g) == LM_STORE_CAP[0], "cart storage"); }
  // --- storage: purchases beyond capacity are blocked
  { LmSave g; lm_new(&g, 5); g.cash = 1000000; int n = 0; while (lm_buy(&g, LM_LEMON, 2)) n++;
    CHECK(lm_store_used(&g) <= lm_store_cap(&g) && !lm_can_buy(&g, LM_LEMON, 0) == (lm_store_room(&g, LM_LEMON) < 12), "storage cap blocks lemons");
    CHECK(lm_can_buy(&g, LM_ICE, 0), "ice is not in storage"); printf("cart storage %d/%d after %d big lemon packs\n", lm_store_used(&g), lm_store_cap(&g), n);
    g.up[LM_STAND] = 3; CHECK(lm_store_room(&g, LM_LEMON) > 200, "booth has more room"); }
  // --- spoilage: lemons go in the bin after 3 days, oldest used first
  { LmSave g; lm_new(&g, 9); g.cash = 100000; lm_buy(&g, LM_LEMON, 2); lm_buy(&g, LM_SUGAR, 1); lm_buy(&g, LM_ICE, 2); lm_buy(&g, LM_CUP, 0); g.price = 600; int spoiled = 0, ants = 0;
    for (int d = 0; d < 3; d++) { LmDay s; g.pend = 0xFF; if (!lm_open_day(&s, &g)) break; lm_finish(&s); spoiled += s.d.spoiled; ants += s.d.ants; lm_next_day(&s, &g); if (g.stock[LM_CUP] < 5) lm_buy(&g, LM_CUP, 0); if (g.stock[LM_ICE] < 100) lm_buy(&g, LM_ICE, 1); }
    printf("spoilage test: spoiled %d lemons in 3 days, left %d, ants %d\n", spoiled, g.stock[LM_LEMON], ants); CHECK(spoiled > 0 && g.stock[LM_LEMON] == 0, "lemons spoil after 3 days");
    int sum = 0; for (int a = 0; a < LM_LEMON_DAYS; a++) sum += g.lem_b[a]; CHECK(sum == g.stock[LM_LEMON], "lemon batches add up"); }
  { int hit = 0; for (int sd = 1; sd <= 400; sd++) { LmSave g; lm_new(&g, sd); g.cash = 100000; lm_buy(&g, LM_SUGAR, 2); lm_buy(&g, LM_LEMON, 1); lm_buy(&g, LM_ICE, 1); lm_buy(&g, LM_CUP, 1); g.price = 900;
      LmDay s; if (!lm_open_day(&s, &g)) continue; lm_finish(&s); hit += s.d.ants > 0; }
    printf("ants hit %d / 400 nights without a fridge\n", hit); CHECK(hit > 15 && hit < 70, "ants about 10%"); }
  // --- determinism + accounting
  { LmSave g; lm_new(&g, 7); tune(&g, ST_BALANCED); lm_restock(&g, 40); LmSave g0 = g; LmDay a, b; CHECK(lm_open_day(&a, &g0) && lm_open_day(&b, &g0), "open"); lm_finish(&a); lm_finish(&b);
    CHECK(a.d.sold == b.d.sold && a.d.revenue == b.d.revenue && a.g.seed == b.g.seed, "deterministic");
    CHECK(a.g.cash == g0.cash - lm_open_fees(&g0) - a.d.fine + a.d.revenue, "cash = before - fees - fine + revenue");
    CHECK(a.d.sold + a.d.price_rej + a.d.passed + a.d.sold_out + a.d.abandoned + a.d.rival == a.d.visitors && a.d.visitors == a.traffic, "all visitors accounted");
    CHECK(a.g.stock[LM_CUP] == g0.stock[LM_CUP] - a.d.sold, "cups consumed (and never spoil)"); }
  // --- migrations: LMN1 -> LMN3 and LMN2 -> LMN3
  { LmSaveV1 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC1; o.cash = 12345; o.lifetime = 99999; o.day = 20; o.stock[0] = 7; o.price = 175; o.recipe[0] = 5; o.up[LM_STAND] = 2; o.up[LM_FRIDGE] = 1;
    o.staff = 1; o.ads = 2; o.loc = 2; o.unlocked = 7; o.won = 1; o.best_days = 22; o.sat[2] = 0.8f; o.pop[1] = 0.6f;
    LmSave g; lm_migrate_v1(&o, &g);
    CHECK(g.magic == LM_MAGIC4 && g.cash == 12345 && g.lifetime == 99999 && g.day == 20 && g.stock[0] == 7 && g.lem_b[0] == 7 && g.price == 175 && g.recipe[0] == 5, "v1 migrate core fields");
    CHECK(g.up[LM_STAND] == 2 && g.up[LM_FRIDGE] == 1 && g.staff == 1 && g.ads == 2 && g.loc == 2 && g.unlocked == 7, "v1 migrate upgrades/places");
    CHECK(g.won == 0 && g.best_days == 0 && g.sat[2] == 0.8f && g.pop[1] == 0.6f && g.sat[LM_STAD] == 0.5f && g.pend == 0xFF && g.rep > 0.2f, "v1 migrate goal reset + stadium neutral + rep");
    LmSaveV2 m; memset(&m, 0, sizeof m); m.magic = LM_MAGIC2; m.cash = 54321; m.day = 33; m.stock[0] = 40; m.stock[1] = 9; m.stock[3] = 120; m.up[LM_STAND] = 3; m.unlocked = 15; m.loc = 3; m.pend = 0xFF; m.best_profit = 4321;
    for (int i = 0; i < 4; i++) m.sat[i] = 0.6f;
    lm_migrate_v2(&m, &g);
    CHECK(g.magic == LM_MAGIC4 && g.cash == 54321 && g.day == 33 && g.stock[0] == 40 && g.lem_b[0] == 40 && g.lem_b[1] == 0 && g.best_profit == 4321 && g.loc == 3 && g.unlocked == 15, "v2 migrate, lemons fresh");
    CHECK(g.rep > 0.59f && g.rep < 0.61f && g.ev == 0 && g.rival_days == 0, "v2 migrate rep from places");
    // LMN3 (v45..v52) -> LMN4 (v53): the four old places keep their slot, Beach / Mall start locked and neutral, regulars start at 128
    { LmSaveV3 o3; memset(&o3, 0, sizeof o3); o3.magic = LM_MAGIC3; o3.cash = 77777; o3.day = 40; o3.loc = 2; o3.unlocked = 15; o3.up[LM_STAND] = 2; o3.price = 190; o3.rep = 0.7f;
      for (int i = 0; i < 4; i++) { o3.sat[i] = 0.5f + 0.1f * i; o3.pop[i] = 0.4f + 0.1f * i; } o3.ev = LM_EV_FEST; o3.ev_loc = 3; o3.stock[0] = 12; o3.lem_b[1] = 12; o3.pend = 3; o3.last_pk[0][1] = 2;
      LmSave g4; lm_migrate_v3(&o3, &g4);
      CHECK(g4.magic == LM_MAGIC4 && g4.cash == 77777 && g4.day == 40 && g4.loc == 2 && g4.unlocked == 15 && g4.up[LM_STAND] == 2 && g4.price == 190 && g4.rep == 0.7f, "v3 -> v4 core fields");
      CHECK(g4.sat[3] == o3.sat[3] && g4.pop[2] == o3.pop[2] && g4.sat[LM_BEACH] > 0.5f && g4.sat[LM_MALL] < 0.9f && g4.psat[LM_MALL][LM_T_SHOP] == 128 && g4.psat[0][0] == 128, "v3 -> v4 places + regulars");
      CHECK(g4.ev == LM_EV_FEST && g4.ev_loc == 3 && g4.pend == 3 && g4.lem_b[1] == 12 && g4.last_pk[0][1] == 2 && sizeof(LmSave) == 236, "v3 -> v4 event, pending place, stock ages, packs");
      printf("save sizes: LMN3 %d B -> LMN4 %d B\n", (int)sizeof(LmSaveV3), (int)sizeof(LmSave)); }

    printf("save sizes: v1 %d B, v2 %d B, v3 %d B\n", (int)sizeof(LmSaveV1), (int)sizeof(LmSaveV2), (int)sizeof(LmSave)); }
  { LmSave g; lm_new(&g, 3); CHECK(lm_up_price(&g, LM_STAND) == 6000, "stand $60"); g.up[LM_STAND] = 1; CHECK(lm_up_price(&g, LM_STAND) == 22000, "kiosk $220");
    g.up[LM_STAND] = 2; CHECK(lm_up_price(&g, LM_STAND) == 60000, "booth $600"); g.up[LM_STAND] = 3; CHECK(!lm_up_buy(&g, LM_STAND), "booth is max"); }
  { LmSave g; lm_new(&g, 11); g.day = 11; g.lifetime = 40000; g.sat[0] = 0.9f; g.unlocked = 7; g.cash = 10000; g.up[LM_STAND] = 3; lm_restock(&g, 80);
    LmDay s; lm_open_day(&s, &g); lm_finish(&s); CHECK(!((s.g.unlocked >> LM_STAD) & 1), "stadium locked before day 12");
    g.day = 12; lm_open_day(&s, &g); lm_finish(&s); int hs = 0; for (int i = 0; i < LM_HOURS; i++) hs += s.d.hour[i];
    CHECK(hs == s.d.sold, "hourly buckets add up"); }
  // --- QoL helpers: restock to target, same as yesterday
  { LmSave g; lm_new(&g, 21); uint32_t est = lm_restock_cost(&g, 30); uint32_t c0 = g.cash; uint32_t sp = lm_restock(&g, 30);
    CHECK(est == sp && c0 - g.cash == sp && lm_ready_cups(&g) >= 30, "restock buys enough for 30 cups");
    LmDay s; lm_open_day(&s, &g); lm_finish(&s); lm_next_day(&s, &g); CHECK(lm_has_last_order(&g), "remembers yesterday's order");
    uint32_t r = lm_repeat_order(&g); CHECK(r == sp || g.cash < sp || lm_store_room(&g, LM_LEMON) < 30, "same as yesterday re-buys the packs"); }
  // --- events: all four show up, inspector fines / awards, rival steals price-sensitive customers
  { int seen[LM_NEV] = {0}; LmSave g; lm_new(&g, 99); for (int d = 0; d < 400; d++) { g.day = (uint16_t)(3 + d); lm_forecast(&g); seen[g.ev]++; if (g.rival_days) g.rival_days--; }
    printf("events in 400 mornings: heat %d rival %d inspector %d festival %d\n", seen[1], seen[2], seen[3], seen[4]);
    CHECK(seen[1] > 10 && seen[2] > 10 && seen[3] > 10 && seen[4] > 10, "all events happen");
    LmSave h; lm_new(&h, 5); h.cash = 20000; lm_restock(&h, 40); h.ev = LM_EV_INSPECT; LmDay s; lm_open_day(&s, &h); CHECK(s.d.inspect == 3 && s.d.fine == 2500, "inspector fines dirty gear");
    h.up[LM_FRIDGE] = 1; h.up[LM_BLENDER] = 1; lm_open_day(&s, &h); CHECK(s.d.inspect == 1 && s.d.fine < 0, "inspector rewards clean gear");
    int sa = 0, sb = 0, sr = 0; for (int k = 0; k < 20; k++) { LmSave r = h; r.seed = 100 + k; r.ev = 0; r.price = 140; r.cash = 20000; lm_restock(&r, 60); LmDay a, b; lm_open_day(&a, &r); lm_finish(&a);
      r.rival_days = 2; r.rival_loc = r.loc; r.rival_price = 100; lm_open_day(&b, &r); lm_finish(&b); sa += a.d.sold; sb += b.d.sold; sr += b.d.rival; }
    LmDaily A, B; A.sold = sa; B.sold = sb; B.rival = sr; struct { LmDaily d; } a = {A}, b = {B};
    printf("rival at $1.00 vs our $1.40 (20 days): sold %d -> %d (%d went to the rival)\n", a.d.sold, b.d.sold, b.d.rival); CHECK(b.d.rival > 0 && b.d.sold < a.d.sold, "rival steals customers"); }
  // --- balance: strategies x seeds
  int N = 40; int reach_ok = 0;
  printf("\nstrategy        reached  median day  avg profit/day (days 1-40)  waste/day\n");
  double med_bal = 0, prof[ST_N];
  for (int st = 0; st < ST_N; st++) {
    int days_to[64], nreach = 0; double psum = 0, wsum = 0; int pdays = 0;
    for (int seed = 1; seed <= N; seed++) {
      LmSave g; lm_new(&g, (uint32_t)seed * 7919u); int day; days_to[seed - 1] = 999;
      for (day = 1; day <= 120; day++) {
        if (g.cash >= LM_GOAL) { days_to[seed - 1] = day; nreach++; break; }
        LmDay s; memset(&s, 0, sizeof s); uint32_t c0 = g.cash; if (!sim_day(&g, st, &s)) { if (lm_bankrupt(&g)) break; g.pend = 0; if (!sim_day(&g, st, &s)) break; }
        if (day <= 40) { psum += lm_profit(&s); wsum += s.d.waste; pdays++; }
        if (verbose && seed == verbose && st == vst)
          printf("d%2d %-9s %-6s %2dC ev %d %s$%.2f r%d/%d/%d exp %3d vis %3d sold %3d rej %2d pass %2d riv %2d out %2d ab %2d waste %4u fine %5d profit %6d rep %.2f cash %u\n",
                 g.day - 1, LM_LOC[s.loc].name, LM_WX_NAME[s.act_label[1]], s.act_temp[1], s.d.ev, "", s.g.price / 100.0, s.g.recipe[0], s.g.recipe[1], s.g.recipe[2], 0, s.d.visitors, s.d.sold,
                 s.d.price_rej, s.d.passed, s.d.rival, s.d.sold_out, s.d.abandoned, s.d.waste, s.d.fine, lm_profit(&s), g.rep, g.cash), (void)c0;
      }
    }
    for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) if (days_to[j] < days_to[i]) { int t = days_to[i]; days_to[i] = days_to[j]; days_to[j] = t; }
    double med = days_to[N / 2]; prof[st] = psum / (pdays ? pdays : 1);
    char mb[8]; if (med > 900) snprintf(mb, sizeof mb, "-"); else snprintf(mb, sizeof mb, "%.0f", med);
    printf("%-15s %3d/%-3d  %6s      %8.2f                    %6.2f\n", ST_NAME[st], nreach, N, mb, prof[st] / 100.0, wsum / (pdays ? pdays : 1) / 100.0);
    if (st == ST_BALANCED) { med_bal = med; reach_ok = nreach; }
  }
  CHECK(reach_ok >= N * 3 / 4, "balanced player reaches the goal for most seeds");
  CHECK(med_bal >= 50 && med_bal <= 80, "balanced median day 50..80");
  CHECK(prof[ST_OVERSTOCK] < prof[ST_BALANCED] * 0.85, "overstocking clearly costs profit");
  CHECK(prof[ST_BALANCED] >= prof[ST_CHEAP] * 0.9 && prof[ST_BALANCED] >= prof[ST_PREMIUM] * 0.9, "no strategy dominates balanced play by >10%");
  printf(bad ? "FAILED\n" : "all ok\n"); return bad ? 1 : 0;
}
