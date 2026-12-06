// Balance prototype for the six-place Lemonade (v3 mock-up round).  gcc -O2 -w balance_v3.c -o /tmp/bal -lm && /tmp/bal > ../BALANCE_raw.txt
#include <stdio.h>
#include <stdlib.h>
#include "../sketch-ota/puck_ota/lemon_logic.h"
#define NSEED 5
#define NDAYS 28          // four weeks, so every weekday appears 4 times per seed
// A policy = a recipe ARCHETYPE (what a player picks on the recipe screen; ice follows the forecast, lemons/sugar follow the pitcher size) + a price.
typedef struct { const char *name; int lean, ice_off; double lem_k; } Arch;
#define NARCH 12
static const Arch ARCH[NARCH] = {{"Sweet & mild", 2, -1, 0.55}, {"Sweet & cool", 2, 1, 0.55}, {"Sweet & icy", 2, 2, 0.55}, {"Sweet & freezing", 2, 3, 0.55},
                                 {"Classic mild", 0, -1, 0.55}, {"Classic cool", 0, 1, 0.55}, {"Classic icy", 0, 2, 0.55}, {"Classic freezing", 0, 3, 0.55},
                                 {"Tart & mild", -2, -1, 0.65}, {"Tart & cool", -2, 1, 0.65}, {"Tart & icy", -2, 2, 0.65}, {"Tart & freezing", -2, 3, 0.65}};
typedef struct { uint8_t style; uint16_t price; } Pol;
typedef struct { double profit, cups, wkday_profit, wkend_profit; double by_wx[3]; int by_wx_n[3]; double satis; } Res;
static const char *WD[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static void tune_style(LmSave *g, int a) {
  int t = lm_avg_forecast_temp(g); int ice = LM_CLAMP((int)ceil((t - 20) / 4.0) + ARCH[a].ice_off, 0, 7);
  uint8_t r[3] = {0, 0, (uint8_t)ice}; int cpp = lm_cups_per_pitcher(r); int L = (int)ceil(cpp * ARCH[a].lem_k); if (L < 3) L = 3;
  if (((L + ARCH[a].lean) & 1) != 0) L++;   // 2*sugar - lemons == lean exactly
  int S = (L + ARCH[a].lean) / 2; if (S < 0) S = 0;
  g->recipe[0] = (uint8_t)L; g->recipe[1] = (uint8_t)S; g->recipe[2] = (uint8_t)ice;
}
static void rs(LmSave *g, int cups) {   // buy for `cups`, or the most the storage can hold (a full store is a real limit: bigger stands hold more)
  for (int c = cups; c >= 8; c = c * 94 / 100) { LmSave t = *g; lm_restock(&t, c); if (lm_ready_cups(&t) >= c * 95 / 100) { *g = t; return; } }
  lm_restock(g, 8);
}
static int G_BLENDER = 1, G_STAFF = 0;
static Res run(int loc, Pol p, int tier, int days, int seeds, double bring, int force_event) {
  Res r; memset(&r, 0, sizeof r); int nwd = 0, nwe = 0, n = 0;
  for (int sd = 0; sd < seeds; sd++) {
    LmSave g; lm_new(&g, 1000 + sd * 77); g.unlocked = (1 << LM_NLOC) - 1; g.loc = (uint8_t)loc; g.up[LM_STAND] = (uint8_t)tier; g.up[LM_FRIDGE] = 1; g.up[LM_BLENDER] = (uint8_t)G_BLENDER; g.staff = (uint8_t)G_STAFF;
    for (int d = 0; d < days; d++) {
      g.cash = 200000; g.pend = (uint8_t)loc; tune_style(&g, p.style); g.price = p.price;
      int exp = lm_expected_customers(&g); int cups = (int)(exp * bring); rs(&g, cups);
      LmDay s; if (!lm_open_day(&s, &g)) { lm_forecast(&g); g.day++; continue; }
      lm_finish(&s); int32_t pr = lm_profit(&s); r.profit += pr; r.cups += s.d.sold; r.satis += s.d.sold ? (double)s.d.sat_total / s.d.sold : 0; n++;
      if (lm_weekend(g.day)) { r.wkend_profit += pr; nwe++; } else { r.wkday_profit += pr; nwd++; }
      int lab = s.act_label[1]; r.by_wx[lab] += pr; r.by_wx_n[lab]++;
      lm_next_day(&s, &g);
    }
  }
  r.profit /= n ? n : 1; r.cups /= n ? n : 1; r.satis /= n ? n : 1; r.wkday_profit /= nwd ? nwd : 1; r.wkend_profit /= nwe ? nwe : 1;
  for (int i = 0; i < 3; i++) r.by_wx[i] /= r.by_wx_n[i] ? r.by_wx_n[i] : 1;
  return r;
}
static const uint16_t PRICES[] = {60, 80, 100, 120, 140, 160, 180, 200, 230, 260, 300, 350};
#define NP (int)(sizeof PRICES / 2)
static double usd(double c) { return c / 100.0; }
int main(int argc, char **argv) {
  int quick = argc > 1;
  // ---------- tables ----------
  printf("## Personas\n\n| Persona | Pays (pref / max) | Patience | Sweet want | Ice want | Price sens. | Picky | Sweet hit | Sour hit | Peak AM / Noon / PM |\n|---|---|---|---|---|---|---|---|---|---|\n");
  for (int k = 0; k < LM_NTYPE; k++) { const LmType *t = &LM_TYPE[k]; printf("| %s | $%.2f / $%.2f | %d | %+d | %+d | %d | %d | %d%% | %d%% | %d / %d / %d |\n", t->name, t->pref / 100.0, t->max / 100.0, t->patience, t->sweet, t->ice, t->elastic, t->picky, t->sweet_pen, t->sour_pen, t->peak[0], t->peak[1], t->peak[2]); }
  printf("\n## Places\n\n| Place | Permit/rent | Move cost | Foot traffic | Budget | Patience | Unlock (day / lifetime / name) |\n|---|---|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { const LmLoc *x = &LM_LOC[l]; printf("| %s | $%.2f | $%.2f | x%.2f | x%.2f | %d | day %d / $%.0f / %.0f%% |\n", x->name, x->rent / 100.0, x->move / 100.0, x->traffic, x->budget, x->patience, x->days, x->revenue / 100.0, x->sat * 100); }
  // ---------- grid search: style x price at every place (Stand tier, Fridge 1, Juicer 1) ----------
  int seeds = quick ? 2 : NSEED, days = quick ? 14 : NDAYS;
  Pol best[LM_NLOC]; Res bres[LM_NLOC]; double sp[LM_NLOC][NARCH][12];   // profit by (place, style, price)
  Pol bs_price[LM_NLOC][NARCH]; Res bs_res[LM_NLOC][NARCH];                  // best price for each (place, style)
  for (int l = 0; l < LM_NLOC; l++) { double bp = -1e9;
    for (int st = 0; st < NARCH; st++) { double sb = -1e9;
      for (int q = 0; q < NP; q++) { Pol p = {(uint8_t)st, PRICES[q]}; Res r = run(l, p, 1, days, seeds, 1.05, 0); sp[l][st][q] = r.profit;
        if (r.profit > sb) { sb = r.profit; bs_price[l][st] = p; bs_res[l][st] = r; }
        if (r.profit > bp) { bp = r.profit; best[l] = p; bres[l] = r; } } }
    fprintf(stderr, "place %d done\n", l); }
  printf("\n## Best strategy per place (recipe x price; Stand tier, Fridge 1, Juicer 1; %d seeds x %d days, weekends included, 105%% stock)\n\n", seeds, days);
  printf("| Place | Best recipe | Typical recipe (lemons / sugar / ice at 26C) | Price | Cups/day | Happy | Profit/day | Mon-Fri | Sat-Sun | Sunny | Cloudy | Rainy |\n|---|---|---|---|---|---|---|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { Res *r = &bres[l]; Pol *p = &best[l]; LmSave g; lm_new(&g, 1); g.fc_temp[0] = g.fc_temp[1] = g.fc_temp[2] = 26; tune_style(&g, p->style);
    printf("| %s | %s | %d / %d / %d | $%.2f | %.0f | %.0f%% | **$%.2f** | $%.2f | $%.2f | $%.2f | $%.2f | $%.2f |\n", LM_LOC[l].name, ARCH[p->style].name, g.recipe[0], g.recipe[1], g.recipe[2], p->price / 100.0, r->cups, r->satis, usd(r->profit), usd(r->wkday_profit), usd(r->wkend_profit), usd(r->by_wx[0]), usd(r->by_wx[1]), usd(r->by_wx[2])); }
  // ---------- price bands ----------
  printf("\n## Profit/day by price band at each place (best recipe style inside the band)\n\n| Place | Cheap (<= $1.00) | Mid ($1.20 - $1.80) | Premium (>= $2.00) | Winner |\n|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { double bb[3] = {-1e9, -1e9, -1e9}; int bq[3] = {0}, bst[3] = {0};
    for (int st = 0; st < NARCH; st++) for (int q = 0; q < NP; q++) { int b = PRICES[q] <= 100 ? 0 : PRICES[q] <= 180 ? 1 : 2; if (sp[l][st][q] > bb[b]) { bb[b] = sp[l][st][q]; bq[b] = q; bst[b] = st; } }
    int w = 0; for (int b = 1; b < 3; b++) if (bb[b] > bb[w]) w = b;
    printf("| %s |", LM_LOC[l].name); for (int b = 0; b < 3; b++) printf(" $%.2f (%s @ $%.2f) |", usd(bb[b]), ARCH[bst[b]].name, PRICES[bq[b]] / 100.0); printf(" **%s** |\n", w == 0 ? "cheap" : w == 1 ? "mid" : "premium"); }
  // ---------- cross matrix: recipe style (at the best price for that style+place) ----------
  printf("\n## Recipe matrix: profit/day ($) of each recipe at each place (price re-optimised for every cell, so only the recipe differs)\n\n| Recipe \\ played at |"); for (int l = 0; l < LM_NLOC; l++) printf(" %s |", LM_LOC[l].name); printf("\n|---|"); for (int l = 0; l < LM_NLOC; l++) printf("---|"); printf("\n");
  for (int st = 0; st < NARCH; st++) { printf("| %s |", ARCH[st].name); for (int l = 0; l < LM_NLOC; l++) { int isbest = best[l].style == st; printf(" %s$%.2f%s |", isbest ? "**" : "", usd(bs_res[l][st].profit), isbest ? "**" : ""); } printf("\n"); }
  // ---------- price matrix: price of place A at place B (own best style) ----------
  printf("\n## Price matrix: profit/day ($) when you charge row-place's best price at column-place (recipe = column place's best)\n\n| Price of \\ played at |"); for (int l = 0; l < LM_NLOC; l++) printf(" %s |", LM_LOC[l].name); printf("\n|---|"); for (int l = 0; l < LM_NLOC; l++) printf("---|"); printf("\n");
  double pm[LM_NLOC][LM_NLOC];
  for (int a = 0; a < LM_NLOC; a++) { printf("| %s ($%.2f) |", LM_LOC[a].name, best[a].price / 100.0);
    for (int l = 0; l < LM_NLOC; l++) { Pol p = {best[l].style, best[a].price}; Res r = run(l, p, 1, days, seeds, 1.05, 0); pm[a][l] = r.profit; printf(" %s$%.2f%s |", a == l ? "**" : "", usd(r.profit), a == l ? "**" : ""); } printf("\n"); }
  // ---------- one strategy everywhere ----------
  { double bsc = -1e9; Pol bp = best[0];
    for (int st = 0; st < NARCH; st++) for (int q = 0; q < NP; q++) { double sc = 0; for (int l = 0; l < LM_NLOC; l++) sc += sp[l][st][q] / (bres[l].profit > 1 ? bres[l].profit : 1); if (sc > bsc) { bsc = sc; bp.style = (uint8_t)st; bp.price = PRICES[q]; } }
    printf("\nBest SINGLE strategy for all six places = %s at $%.2f. Share of each place's own optimum it earns: ", ARCH[bp.style].name, bp.price / 100.0);
    int q0 = 0; for (int q = 0; q < NP; q++) if (PRICES[q] == bp.price) q0 = q;
    for (int l = 0; l < LM_NLOC; l++) printf("%s %.0f%%%s", LM_LOC[l].name, 100 * sp[l][bp.style][q0] / (bres[l].profit > 1 ? bres[l].profit : 1), l < LM_NLOC - 1 ? ", " : ".\n");
    printf("The old default (Classic @ $1.40): "); int qd = 4; for (int l = 0; l < LM_NLOC; l++) printf("%s %.0f%%%s", LM_LOC[l].name, 100 * sp[l][1][qd] / (bres[l].profit > 1 ? bres[l].profit : 1), l < LM_NLOC - 1 ? ", " : ".\n"); }
  // ---------- by weekday ----------
  double pw[LM_NLOC][7];
  for (int l = 0; l < LM_NLOC; l++) { double sum[7] = {0}; int cnt[7] = {0};
    for (int sd = 0; sd < seeds * 3; sd++) { LmSave g; lm_new(&g, 5000 + sd * 31); g.unlocked = 63; g.loc = (uint8_t)l; g.up[LM_STAND] = 1; g.up[LM_FRIDGE] = 1; g.up[LM_BLENDER] = 1;
      for (int d = 0; d < 28; d++) { g.cash = 200000; g.pend = (uint8_t)l; tune_style(&g, best[l].style); g.price = best[l].price;
        rs(&g, (int)(lm_expected_customers(&g) * 1.05)); LmDay s; int wd = lm_weekday(g.day); if (!lm_open_day(&s, &g)) { g.day++; continue; } lm_finish(&s); sum[wd] += lm_profit(&s); cnt[wd]++; lm_next_day(&s, &g); } }
    for (int d = 0; d < 7; d++) pw[l][d] = sum[d] / (cnt[d] ? cnt[d] : 1); }
  printf("\n## Profit by weekday with each place's best strategy ($/day)\n\n| Place |"); for (int d = 0; d < 7; d++) printf(" %s |", WD[d]); printf("\n|---|"); for (int d = 0; d < 7; d++) printf("---|"); printf("\n");
  for (int l = 0; l < LM_NLOC; l++) { printf("| %s |", LM_LOC[l].name); for (int d = 0; d < 7; d++) printf(" %s$%.2f |", pw[l][d] < 0 ? "-" : "", fabs(pw[l][d]) / 100.0); printf("\n"); }
  printf("\n## Where to open on each weekday (each place with its own best strategy)\n\n| Day | 1st | 2nd | 3rd | Worst |\n|---|---|---|---|---|\n");
  int winners[LM_NLOC] = {0};
  for (int d = 0; d < 7; d++) { int o[LM_NLOC]; for (int i = 0; i < LM_NLOC; i++) o[i] = i; for (int i = 0; i < LM_NLOC; i++) for (int j = i + 1; j < LM_NLOC; j++) if (pw[o[j]][d] > pw[o[i]][d]) { int t = o[i]; o[i] = o[j]; o[j] = t; }
    winners[o[0]]++; printf("| %s | %s ($%.2f) | %s ($%.2f) | %s ($%.2f) | %s ($%.2f) |\n", WD[d], LM_LOC[o[0]].name, usd(pw[o[0]][d]), LM_LOC[o[1]].name, usd(pw[o[1]][d]), LM_LOC[o[2]].name, usd(pw[o[2]][d]), LM_LOC[o[LM_NLOC - 1]].name, usd(pw[o[LM_NLOC - 1]][d])); }
  printf("\nDays of the week each place is the best choice: "); for (int l = 0; l < LM_NLOC; l++) printf("%s %d%s", LM_LOC[l].name, winners[l], l < LM_NLOC - 1 ? ", " : "\n");
  // ---------- steady-state trials: a established stand (reputation .75) on a given weekday / weather ----------
  #define NW 4
  static const char *WXN[NW] = {"Hot & sunny 35C", "Sunny 26C", "Cloudy 22C", "Rainy 18C"}; static const int WXL[NW] = {LM_SUNNY, LM_SUNNY, LM_CLOUDY, LM_RAINY}, WXT[NW] = {35, 26, 22, 18};
  static const char *DCL[3] = {"Mon-Fri", "Saturday", "Sunday"};
  static double cell[LM_NLOC][3][NW];
  for (int l = 0; l < LM_NLOC; l++) for (int dc = 0; dc < 3; dc++) for (int w = 0; w < NW; w++) { double sum = 0; int n = 0;
    for (int wk = 0; wk < 9; wk++) for (int sd = 0; sd < 5; sd++) { int wds = dc == 0 ? 5 : 1; for (int q = 0; q < wds; q++) { int wd = dc == 0 ? q : dc + 4;
        LmSave g; lm_new(&g, 700 + sd * 37 + wk * 11 + q); g.unlocked = 63; g.day = (uint16_t)(7 * (wk + 2) + wd + 1); g.loc = g.pend = (uint8_t)l; g.up[LM_STAND] = 1; g.up[LM_FRIDGE] = 1; g.up[LM_BLENDER] = 1; g.rep = .75f;
        for (int i = 0; i < LM_NLOC; i++) { g.sat[i] = .75f; g.pop[i] = .75f; for (int k = 0; k < LM_NTYPE; k++) g.psat[i][k] = 190; }
        for (int i = 0; i < 3; i++) { g.fc_label[i] = (uint8_t)WXL[w]; g.fc_temp[i] = (uint8_t)WXT[w]; } g.ev = LM_EV_NONE;
        tune_style(&g, best[l].style); g.price = best[l].price; g.cash = 200000; rs(&g, (int)(lm_expected_customers(&g) * 1.05)); g.cash = 200000;
        LmDay s; if (!lm_open_day(&s, &g)) continue; lm_finish(&s); sum += lm_profit(&s); n++; } }
    cell[l][dc][w] = sum / (n ? n : 1); }
  printf("\n## Best place by weekday and weather (established stand, each place with its own best strategy; $ profit/day)\n\n| When |"); for (int w = 0; w < NW; w++) printf(" %s |", WXN[w]); printf("\n|---|"); for (int w = 0; w < NW; w++) printf("---|"); printf("\n");
  int wins[LM_NLOC] = {0};
  for (int dc = 0; dc < 3; dc++) { printf("| %s |", DCL[dc]); for (int w = 0; w < NW; w++) { int o[LM_NLOC]; for (int i = 0; i < LM_NLOC; i++) o[i] = i; for (int i = 0; i < LM_NLOC; i++) for (int j = i + 1; j < LM_NLOC; j++) if (cell[o[j]][dc][w] > cell[o[i]][dc][w]) { int t = o[i]; o[i] = o[j]; o[j] = t; }
      wins[o[0]]++; printf(" **%s** $%.0f, then %s $%.0f |", LM_LOC[o[0]].name, usd(cell[o[0]][dc][w]), LM_LOC[o[1]].name, usd(cell[o[1]][dc][w])); } printf("\n"); }
  printf("\nCells won (of 12): "); for (int l = 0; l < LM_NLOC; l++) printf("%s %d%s", LM_LOC[l].name, wins[l], l < LM_NLOC - 1 ? ", " : "\n");
  printf("\nFull grid, profit/day ($):\n\n| Place |"); for (int dc = 0; dc < 3; dc++) for (int w = 0; w < NW; w++) printf(" %s %s |", dc == 0 ? "M-F" : dc == 1 ? "Sat" : "Sun", w == 0 ? "hot" : w == 1 ? "sun" : w == 2 ? "cld" : "rain"); printf("\n|---|"); for (int i = 0; i < 12; i++) printf("---|"); printf("\n");
  for (int l = 0; l < LM_NLOC; l++) { printf("| %s |", LM_LOC[l].name); for (int dc = 0; dc < 3; dc++) for (int w = 0; w < NW; w++) printf(" %s%.0f |", cell[l][dc][w] < 0 ? "-" : "", fabs(usd(cell[l][dc][w]))); printf("\n"); }
  // ---------- event days (same trials, with and without the place event; the event day also gets its own best price) ----------
  printf("\n## Place events: established stand, same weekday and weather mix, with vs without the event (events rained off are excluded)\n\n| Place | Event | Persona pulled in | Normal day | Event day (same price) | Event day (best price) | Visitors | Cups to stock |\n|---|---|---|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { double pn = 0, pe[NP] = {0}, vn = 0, ve = 0, cn = 0, ce = 0; int n = 0;
    for (int wk = 0; wk < 9; wk++) for (int sd = 0; sd < 8; sd++) { int wd = (sd + wk) % 7; double rp[2], rv[2], rc[2], rq[NP]; int okk = 1;
      for (int e = 0; e < 2 && okk; e++) for (int q = (e ? 0 : -1); q < (e ? NP : 0); q++) {
        LmSave g; lm_new(&g, 300 + sd * 13 + wk * 7); g.unlocked = 63; g.day = (uint16_t)(7 * (wk + 2) + wd + 1); g.loc = g.pend = (uint8_t)l; g.up[LM_STAND] = 1; g.up[LM_FRIDGE] = 1; g.up[LM_BLENDER] = 1; g.rep = .75f;
        for (int i = 0; i < LM_NLOC; i++) { g.sat[i] = .75f; g.pop[i] = .75f; for (int k = 0; k < LM_NTYPE; k++) g.psat[i][k] = 190; }
        for (int i = 0; i < 3; i++) { g.fc_label[i] = LM_SUNNY; g.fc_temp[i] = 27; } g.ev = e ? LM_EV_FEST : LM_EV_NONE; g.ev_loc = (uint8_t)l;
        tune_style(&g, best[l].style); g.price = (q < 0) ? best[l].price : PRICES[q]; g.cash = 200000; int cups = (int)(lm_expected_customers(&g) * 1.05); rs(&g, cups); g.cash = 200000; LmDay s;
        if (!lm_open_day(&s, &g) || (e && !s.fest_on)) { okk = 0; break; } lm_finish(&s);
        if (!e) { rp[0] = lm_profit(&s); rv[0] = s.d.visitors; rc[0] = s.d.sold; } else { rq[q] = lm_profit(&s); if (PRICES[q] == best[l].price) { rp[1] = rq[q]; rv[1] = s.d.visitors; rc[1] = s.d.sold; } } }
      if (okk) { pn += rp[0]; vn += rv[0]; cn += rc[0]; ve += rv[1]; ce += rc[1]; for (int q = 0; q < NP; q++) pe[q] += rq[q]; n++; } }
    int bq = 0; for (int q = 1; q < NP; q++) if (pe[q] > pe[bq]) bq = q;
    double same = 0; for (int q = 0; q < NP; q++) if (PRICES[q] == best[l].price) same = pe[q];
    printf("| %s | %s | %s x%.1f | $%.2f | $%.2f | **$%.2f** @ $%.2f | +%.0f%% | %.0f vs %.0f |\n", LM_LOC[l].name, LM_PEV[l].name, LM_TYPE[LM_PEV[l].boost].name, LM_PEV[l].boost_w, usd(pn / n), usd(same / n), usd(pe[bq] / n), PRICES[bq] / 100.0, 100 * ve / vn - 100, ce / n, cn / n); }
  // ---------- value of speed: Juicer 2 + Server vs Juicer 1 (impatient crowds queue-walk) ----------
  printf("\n## Value of speed (best strategy per place; Juicer 2 + Server vs Juicer 1 alone; wages included)\n\n| Place | Patience | Juicer 1 | Juicer 2 + Server | Gain/day |\n|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { G_BLENDER = 1; G_STAFF = 0; Res a1 = run(l, best[l], 1, days, seeds, 1.05, 0); G_BLENDER = 2; G_STAFF = 1; Res a2 = run(l, best[l], 1, days, seeds, 1.05, 0); G_BLENDER = 1; G_STAFF = 0;
    printf("| %s | %d | $%.2f | $%.2f | %s$%.2f |\n", LM_LOC[l].name, LM_LOC[l].patience, usd(a1.profit), usd(a2.profit), a2.profit - a1.profit < 0 ? "-" : "+", fabs(usd(a2.profit - a1.profit))); }
  // ---------- stand tier ----------
  printf("\n## Stand tier by place (best strategy; profit/day after the tier's traffic bonus; storage not modelled)\n\n| Place | Cart | Stand | Kiosk | Booth |\n|---|---|---|---|---|\n");
  for (int l = 0; l < LM_NLOC; l++) { printf("| %s |", LM_LOC[l].name); for (int t = 0; t < 4; t++) { Res r = run(l, best[l], t, days, seeds, 1.05, 0); printf(" $%.2f |", usd(r.profit)); } printf("\n"); }
  // ---------- migration ----------
  { LmSaveV3 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC3; o.cash = 12345; o.lifetime = 99999; o.day = 31; o.unlocked = 0x0B; o.loc = 3; o.pend = 3; o.price = 175; o.recipe[0] = 7; o.recipe[1] = 3; o.recipe[2] = 3;
    o.sat[0] = .7f; o.sat[1] = .6f; o.sat[2] = .5f; o.sat[3] = .8f; o.pop[0] = .6f; o.pop[1] = .5f; o.pop[2] = .4f; o.pop[3] = .9f; o.rep = .66f; o.ev = LM_EV_FEST; o.ev_loc = 3; o.up[LM_STAND] = 2; o.stock[LM_LEMON] = 40; o.lem_b[0] = 40;
    LmSave g; lm_migrate_v3(&o, &g);
    int ok = g.magic == LM_MAGIC4 && g.cash == 12345 && g.day == 31 && g.unlocked == 0x0B && g.loc == 3 && g.sat[3] > .79f && g.sat[3] < .81f && g.sat[4] > .69f && g.sat[4] < .71f && g.rep > .65f && g.ev == LM_EV_FEST && g.ev_loc == 3 && g.up[LM_STAND] == 2 && g.stock[LM_LEMON] == 40 && g.recipe[0] == 7;
    printf("\n## Save migration LMN3 (%zu B) -> LMN4 (%zu B): %s (Stadium keeps slot 3 + its 0.80 name; new Beach/Mall start at the 0.70 average of the places you know)\n", sizeof(LmSaveV3), sizeof(LmSave), ok ? "PASS" : "FAIL");
    // new places unlock through the normal rule
    LmDay s; g.cash = 100000; g.lifetime = 100000; g.sat[3] = .9f; g.day = 20; g.pend = 3; g.price = 175; rs(&g, 60); if (lm_open_day(&s, &g)) { lm_finish(&s); printf("after one more day at the Stadium: unlocked mask = 0x%02X (Beach bit4, Mall bit5 appear once day/revenue/name rules are met)\n", s.g.unlocked); } }
  return 0;
}
