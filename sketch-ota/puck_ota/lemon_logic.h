// Lemonade Stand engine. Pure C (no LVGL / Arduino); unit-tested on a PC (tests/lemon_test.c).
//
// The rules, prices and formulas are a C port of the simulation in Gamez0/lemonade-tycoon
// (https://github.com/Gamez0/lemonade-tycoon, src/game/simulation/*.ts and src/game/content/*.ts):
// ingredient prices, supply packs, pitcher sizes, recipe taste score, customer demand / willingness / buy probability,
// the eleven customer groups and per-location mix, weather forecast + per-period perturbation, traffic formula,
// queue / patience / service ticks, satisfaction + popularity update, location unlocks, equipment and staff / advertising
// prices and effects, ice melt with the refrigerator. Only 3 of its 10 locations are ported (Neighborhood, Park, Downtown).
// v42 additions of our own (not upstream): a 4th place (Stadium), news headlines, stand tiers with a footfall bonus and new prices,
// a $1,500 goal, hourly sales buckets, best-day profit and the LMN2 save format (LMN1 files are migrated, see lm_migrate_v1).
// No art, text or other assets are taken from that repository.
//
// The upstream repository is MIT licensed:
//
//   MIT License
//   Copyright (c) 2024 Phaser Studio Inc
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
//   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
//   persons to whom the Software is furnished to do so, subject to the following conditions:
//   The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
//   Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
//   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
//   COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
//   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// Money is integer cents. One logic tick = 100 ms of game time.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

enum { LM_LEMON = 0, LM_SUGAR, LM_ICE, LM_CUP, LM_NITEMS };
enum { LM_FRIDGE = 0, LM_ICEMAKER, LM_BLENDER, LM_STAND, LM_NUP };
enum { LM_NEIGH = 0, LM_PARK, LM_DOWN, LM_STAD, LM_NLOC };
enum { LM_SUNNY = 0, LM_CLOUDY, LM_RAINY };
enum { LM_K_BOUGHT = 0, LM_K_PRICE, LM_K_PASSED, LM_K_SOLDOUT, LM_K_ABANDONED };
enum { LM_I_BUY = 0, LM_I_PRICE, LM_I_PASSED };
enum { LM_C_WEAK = 0, LM_C_WARM, LM_C_SOUR, LM_C_SWEET, LM_NCOMPLAINT };

#define LM_START_CASH 4000      // $40.00
#define LM_GOAL 150000          // $1,500.00 cash = season goal (v42; was $500)
#define LM_HOURS 12             // results screen: sales per twelfth of the day
#define LM_MAXQ 24
#define LM_WALK_TICKS 22

typedef struct { const char *name; uint16_t qty[3]; uint16_t price[3]; } LmPacks;
static const char *LM_ITEM_NAME[LM_NITEMS] = {"Lemons", "Sugar", "Ice", "Cups"};
static const uint8_t LM_UNIT_COST[LM_NITEMS] = {8, 4, 2, 6};
// packs: lemon/sugar = 1x/2x/5x bundle (40 / 20) at unit price; ice + cups use the original's bulk quotes
static const uint16_t LM_PACK_QTY[LM_NITEMS][3] = {{40, 80, 200}, {20, 40, 100}, {50, 200, 500}, {75, 225, 400}};
static const uint16_t LM_PACK_PRICE[LM_NITEMS][3] = {{320, 640, 1600}, {80, 160, 400}, {100, 300, 500}, {100, 235, 375}};
static const uint8_t LM_PITCHER_CUPS[8] = {10, 11, 12, 14, 16, 20, 25, 33};

typedef struct { uint8_t label, temp, traffic; } LmWx;
static const LmWx LM_WX[4] = {{LM_SUNNY, 32, 48}, {LM_CLOUDY, 23, 40}, {LM_RAINY, 18, 32}, {LM_SUNNY, 28, 44}};
static const char *LM_WX_NAME[3] = {"Sunny", "Cloudy", "Rainy"};

typedef struct { const char *name; uint16_t rent, move; float traffic, budget; uint8_t patience, arrival, days; uint16_t revenue; float sat; uint8_t rain_pct; } LmLoc;
static const LmLoc LM_LOC[LM_NLOC] = {
  {"Suburbs", 0, 0, 1.0f, 1.0f, 18, 5, 0, 0, 0.0f, 45},
  {"Park", 200, 100, 1.25f, 0.95f, 24, 5, 3, 4500, 0.55f, 8},
  {"Downtown", 500, 300, 1.5f, 1.25f, 12, 3, 7, 12000, 0.65f, 65},
  {"Stadium", 1200, 600, 1.9f, 1.2f, 14, 3, 12, 25000, 0.70f, 40},   // v42, ours: unlock day 12, $250 lifetime sales, 70% happy
};
// eleven customer groups (patience, preferred price, max price) and the per-location mix
static const uint8_t LM_PROF_PATIENCE[11] = {35, 50, 60, 70, 50, 100, 70, 70, 70, 100, 70};
static const uint16_t LM_PROF_PREF[11] = {200, 150, 100, 150, 150, 75, 120, 100, 120, 100, 120};
static const uint16_t LM_PROF_MAX[11] = {400, 300, 210, 300, 350, 150, 250, 250, 250, 150, 250};
static const uint8_t LM_WEIGHTS[LM_NLOC][11] = {
  {5, 5, 25, 5, 5, 35, 10, 10, 0, 0, 0}, {5, 0, 10, 20, 10, 40, 10, 5, 0, 0, 0}, {25, 15, 15, 15, 15, 5, 5, 5, 0, 0, 0}, {20, 25, 15, 15, 15, 0, 5, 5, 0, 0, 0}};
// equipment prices (cents) and effects: fridge keeps 50% / 100% of leftover ice; ice maker +60/+120 free ice at opening;
// blender (juicer) 1 / 2 ticks faster service; stand tiers (v42): Cart -> Stand -> Kiosk -> Lemon Booth, each with a footfall bonus
static const uint16_t LM_UP_PRICE[LM_NUP][3] = {{900, 1700, 0}, {1200, 2200, 0}, {1400, 2600, 0}, {44999, 65535, 65535}};
static const uint32_t LM_STAND_PRICE[3] = {6000, 22000, 60000};   // v42: Stand $60, Kiosk $220, Booth $600
static const float LM_TIER_TRAFFIC[4] = {1.0f, 1.08f, 1.18f, 1.32f};
static const char *LM_TIER_NAME[4] = {"Cart", "Stand", "Kiosk", "Lemon Booth"};
static const uint8_t LM_UP_MAX[LM_NUP] = {2, 2, 2, 3};
// staff: wage, speed, patience.  ads: cost, traffic multiplier
static const char *LM_STAFF_NAME[3] = {"Owner only", "Server", "Queue host"};
static const uint16_t LM_STAFF_WAGE[3] = {0, 250, 180}; static const uint8_t LM_STAFF_SPEED[3] = {0, 2, 0}, LM_STAFF_PAT[3] = {0, 0, 12};
static const char *LM_ADS_NAME[3] = {"Word of mouth", "Flyers", "Radio"};
static const uint16_t LM_ADS_COST[3] = {0, 180, 450}; static const float LM_ADS_TRAFFIC[3] = {1.0f, 1.2f, 1.45f};
// daily news: index = ((day-1)*7) % 9; factor applies to the listed location (bitmask of LM_NEIGH/PARK/DOWN)
typedef struct { const char *text; uint8_t locs; float factor; } LmNews;
static const LmNews LM_NEWS[9] = {
  {"Ordinary day in town", 0, 1.0f}, {"Fair at the Park today!", 1 << LM_PARK, 1.6f}, {"Hot drinks are out, cold ones are in", 0, 1.0f},
  {"Home team loses again: quiet Stadium", 1 << LM_STAD, 0.6f}, {"Match day at the Stadium!", 1 << LM_STAD, 2.5f}, {"Quiet day around town", 0, 1.0f},
  {"Roadworks Downtown: fewer walk-ins", 1 << LM_DOWN, 0.5f}, {"School break: families head to the Park", 1 << LM_PARK, 1.35f}, {"Cup final tonight! Stadium sold out", 1 << LM_STAD, 3.0f}};

// ---------------- state ----------------
typedef struct {
  uint32_t magic;
  uint32_t cash, lifetime, seed, best_days;   // cents; best_days = fewest days to reach the goal (0 = never)
  uint16_t day, stock[LM_NITEMS], free_ice;
  uint32_t val[LM_NITEMS];                    // money paid for the stock still on hand (weighted cost)
  uint16_t price;                             // cents per cup
  uint8_t recipe[3];                          // lemons / sugar per pitcher, ice cubes per cup
  uint8_t up[LM_NUP], staff, ads, loc, pend, unlocked, won;
  uint8_t fc_label[3], fc_temp[3];            // forecast for morning / noon / evening
  float sat[LM_NLOC], pop[LM_NLOC];
  int32_t best_profit;                        // v42: best single-day profit (cents) for the results screen
} LmSave;
#define LM_MAGIC2 0x4C4D4E32u   // "LMN2" (v42+)
#define LM_MAGIC1 0x4C4D4E31u   // "LMN1" (v31..v41): 3 places, $500 goal
typedef struct {   // exact v31..v41 layout, only used to migrate old /games/lemon.dat
  uint32_t magic; uint32_t cash, lifetime, seed, best_days; uint16_t day, stock[LM_NITEMS], free_ice; uint32_t val[LM_NITEMS]; uint16_t price;
  uint8_t recipe[3]; uint8_t up[LM_NUP], staff, ads, loc, pend, unlocked, won; uint8_t fc_label[3], fc_temp[3]; float sat[3], pop[3];
} LmSaveV1;

typedef struct {
  uint16_t visitors, sold, price_rej, passed, sold_out, abandoned;
  uint32_t revenue, cost, rent, move, wages, ads, sat_total, melted;
  uint16_t complaints[LM_NCOMPLAINT];
  uint16_t hour[LM_HOURS];                    // cups sold per twelfth of the day (by visitor order)
} LmDaily;
typedef struct { int16_t id; uint8_t profile, intent; int16_t willing; } LmVisitor;
typedef struct { LmVisitor v; uint16_t joined; } LmWait;
typedef struct { uint8_t kind, sat, profile, complaint; int16_t id; } LmEvent;   // sat: 100 happy, 0 unhappy, 255 n/a

typedef struct {
  LmSave g; LmDaily d;
  uint16_t tick, arrived, traffic, quota[3], pitcher_cups, nwait;
  uint8_t loc, act_label[3], act_temp[3], finished;
  uint8_t arrival_every, service_ticks, loc_patience, staff_patience; float open_sat;
  LmWait wait[LM_MAXQ]; bool serving; LmVisitor sv; uint16_t sv_done;
  uint32_t report_cash0; uint8_t unlock_new;   // unlock_new: bitmask of locations unlocked today
} LmDay;

// ---------------- helpers ----------------
#define LM_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
static inline double lm_rnd(uint32_t *seed) { *seed = *seed * 1664525u + 1013904223u; return (double)*seed / 4294967296.0; }
static inline int lm_cups_per_pitcher(const uint8_t *recipe) { return LM_PITCHER_CUPS[recipe[2]]; }
static inline int lm_round(double v) { return (int)floor(v + 0.5); }

static void lm_forecast(LmSave *g) {   // three consecutive draws from the seed, like the upstream forecast
  for (int i = 0; i < 3; i++) { const LmWx *w = &LM_WX[(int)(lm_rnd(&g->seed) * 4)]; g->fc_label[i] = w->label; g->fc_temp[i] = w->temp; }
}
static uint8_t lm_traffic_base(uint8_t label, uint8_t temp) {   // base traffic belongs to the table row (sunny 32 -> 48, sunny 28 -> 44)
  if (label == LM_SUNNY) return temp >= 30 ? 48 : 44;
  return label == LM_CLOUDY ? 40 : 32;
}
static void lm_new(LmSave *g, uint32_t seed) {
  uint32_t best = g->best_days;
  memset(g, 0, sizeof *g);
  g->magic = LM_MAGIC2; g->best_days = best; g->cash = LM_START_CASH; g->day = 1; g->seed = seed ? seed : 2026;
  g->price = 150; g->recipe[0] = 6; g->recipe[1] = 3; g->recipe[2] = 2; g->unlocked = 1 << LM_NEIGH;
  for (int i = 0; i < LM_NLOC; i++) { g->sat[i] = 0.5f; g->pop[i] = 0.5f; }
  lm_forecast(g);
}
// LMN1 -> LMN2: same progress; the new Stadium starts at neutral reputation. The old goal ($500) differs, so its best time and won flag reset.
static void lm_migrate_v1(const LmSaveV1 *o, LmSave *g) {
  memset(g, 0, sizeof *g); g->magic = LM_MAGIC2;
  g->cash = o->cash; g->lifetime = o->lifetime; g->seed = o->seed; g->best_days = 0; g->day = o->day; memcpy(g->stock, o->stock, sizeof g->stock); g->free_ice = o->free_ice;
  memcpy(g->val, o->val, sizeof g->val); g->price = o->price; memcpy(g->recipe, o->recipe, 3); memcpy(g->up, o->up, sizeof g->up);
  g->staff = o->staff; g->ads = o->ads; g->loc = o->loc < LM_NLOC ? o->loc : 0; g->pend = 0xFF; g->unlocked = (uint8_t)(o->unlocked & 7) | 1; g->won = g->cash >= LM_GOAL;
  memcpy(g->fc_label, o->fc_label, 3); memcpy(g->fc_temp, o->fc_temp, 3);
  for (int i = 0; i < 3; i++) { g->sat[i] = o->sat[i]; g->pop[i] = o->pop[i]; }
  g->sat[LM_STAD] = 0.5f; g->pop[LM_STAD] = 0.5f;
  if (g->up[LM_STAND] > 3) g->up[LM_STAND] = 3;
}
static const LmNews *lm_news(int day) { return &LM_NEWS[(uint32_t)((day - 1) * 7) % 9]; }
static float lm_news_factor(int day, int loc) { const LmNews *n = lm_news(day); return (n->locs >> loc) & 1 ? n->factor : 1.0f; }
static float lm_rain_factor(int loc, uint8_t label) { return label == LM_RAINY ? LM_LOC[loc].rain_pct / 100.0f : 1.0f; }
static int lm_single_traffic(const LmSave *g, int loc, uint8_t label, uint8_t temp) {
  int v = lm_round(lm_traffic_base(label, temp) * LM_LOC[loc].traffic * lm_rain_factor(loc, label) * lm_news_factor(g->day, loc) *
                   (0.8f + 0.4f * g->pop[loc]) * LM_ADS_TRAFFIC[g->ads] * LM_TIER_TRAFFIC[g->up[LM_STAND] & 3]);
  return v < 1 ? 1 : v;
}
static int lm_expected_customers(const LmSave *g) {   // forecast based, like the upstream expectedTraffic
  int loc = g->pend < LM_NLOC ? g->pend : g->loc, t = 0;
  for (int i = 0; i < 3; i++) t += lm_round(lm_single_traffic(g, loc, g->fc_label[i], g->fc_temp[i]) / 3.0);
  return t < 1 ? 1 : t;
}
// ---------------- recipe taste ----------------
typedef struct { int score; uint8_t pref_ice, ncomp, comp[2]; } LmTaste;
static LmTaste lm_taste(const uint8_t *r, int temp) {
  LmTaste t; t.ncomp = 0; t.score = 100;
  int pi = (int)ceil((temp - 25) / 5.0); t.pref_ice = (uint8_t)LM_CLAMP(pi, 0, 7);
  if (temp > 5 * (r[2] + 4) + 5) { t.score = 50; t.comp[t.ncomp++] = LM_C_WARM; }
  int dil = 10000 / (100 - 10 * r[2]);
  int conc = (4 * dil / 10) + 2 * (2 * dil / 10);
  if (conc - 10 * (2 * r[1] + r[0]) > 20) { t.score -= 60; t.comp[t.ncomp++] = LM_C_WEAK; }
  else if (2 * r[1] - r[0] > 1) { t.score -= 40; t.comp[t.ncomp++] = LM_C_SWEET; }
  else if (2 * r[1] - r[0] < -1) { t.score -= 50; t.comp[t.ncomp++] = LM_C_SOUR; }
  return t;
}
static const char *LM_COMPLAINT[LM_NCOMPLAINT] = {"too weak", "too warm", "too sour", "too sweet"};
static int lm_avg_forecast_temp(const LmSave *g) { return (g->fc_temp[0] + g->fc_temp[1] + g->fc_temp[2] + 1) / 3; }
// ---------------- shopping ----------------
static bool lm_can_buy(const LmSave *g, int item, int pack) {
  return g->cash >= LM_PACK_PRICE[item][pack] && g->stock[item] + LM_PACK_QTY[item][pack] <= 999;
}
static bool lm_buy(LmSave *g, int item, int pack) {
  if (!lm_can_buy(g, item, pack)) return false;
  g->cash -= LM_PACK_PRICE[item][pack]; g->stock[item] += LM_PACK_QTY[item][pack]; g->val[item] += LM_PACK_PRICE[item][pack];
  return true;
}
// cheapest legal order covering `need` units without exceeding the 999 storage cap (coin-change over the three packs)
static uint32_t lm_min_cost(int item, int need, int room) {
  if (need <= 0) return 0;
  if (room < need) return 0xFFFFFFFFu;
  static uint32_t c[1000]; c[0] = 0; for (int q = 1; q <= room; q++) c[q] = 0xFFFFFFFFu;
  for (int p = 0; p < 3; p++) for (int q = LM_PACK_QTY[item][p]; q <= room; q++) if (c[q - LM_PACK_QTY[item][p]] != 0xFFFFFFFFu && c[q - LM_PACK_QTY[item][p]] + LM_PACK_PRICE[item][p] < c[q]) c[q] = c[q - LM_PACK_QTY[item][p]] + LM_PACK_PRICE[item][p];
  uint32_t best = 0xFFFFFFFFu; for (int q = need; q <= room; q++) if (c[q] < best) best = c[q];
  return best;
}
// ---------------- opening costs / readiness ----------------
static int lm_open_loc(const LmSave *g) { return g->pend < LM_NLOC ? g->pend : g->loc; }
static uint32_t lm_open_fees(const LmSave *g) {
  int id = lm_open_loc(g); const LmLoc *l = &LM_LOC[id];
  return l->rent + (id == g->loc ? 0 : l->move) + LM_STAFF_WAGE[g->staff] + LM_ADS_COST[g->ads];
}
static int lm_open_ice(const LmSave *g) { int room = 999 - g->stock[LM_ICE]; int m = g->up[LM_ICEMAKER] * 60; return m < room ? m : room; }
// cups that can be served with a fresh pitcher (day start): purchase-first model => ice is used per cup
static int lm_capacity_stock(const uint8_t *recipe, const uint16_t *stock, int pitcher_cups) {
  int np = 0x7FFF;
  if (recipe[0]) np = stock[LM_LEMON] / recipe[0];
  if (recipe[1]) { int s = stock[LM_SUGAR] / recipe[1]; if (s < np) np = s; }
  int iceCups = recipe[2] ? stock[LM_ICE] / recipe[2] : 0x7FFF;
  int cups = pitcher_cups + (np == 0x7FFF ? 0x7FFF : np * lm_cups_per_pitcher(recipe));
  if (stock[LM_CUP] < cups) cups = stock[LM_CUP];
  if (iceCups < cups) cups = iceCups;
  return cups;
}
static int lm_ready_cups(const LmSave *g) {
  uint16_t st[LM_NITEMS]; memcpy(st, g->stock, sizeof st); st[LM_ICE] += lm_open_ice(g); return lm_capacity_stock(g->recipe, st, 0);
}
// what is still missing to serve at least one cup (for the hint line)
static void lm_missing(const LmSave *g, int *miss) {
  int ice = g->stock[LM_ICE] + lm_open_ice(g);
  miss[LM_LEMON] = g->recipe[0] > g->stock[LM_LEMON] ? g->recipe[0] - g->stock[LM_LEMON] : 0;
  miss[LM_SUGAR] = g->recipe[1] > g->stock[LM_SUGAR] ? g->recipe[1] - g->stock[LM_SUGAR] : 0;
  miss[LM_ICE] = g->recipe[2] > ice ? g->recipe[2] - ice : 0; miss[LM_CUP] = g->stock[LM_CUP] < 1 ? 1 : 0;
}
static bool lm_bankrupt(const LmSave *g) {   // true when even the cheapest legal restock can't pay for one pitcher + a cup
  if (lm_ready_cups(g) > 0 && g->cash >= lm_open_fees(g)) return false;
  if (lm_ready_cups(g) > 0) return false;     // can't afford the fees -> player can still pick a free option
  int m[LM_NITEMS]; lm_missing(g, m); uint32_t need = 0;
  for (int i = 0; i < LM_NITEMS; i++) { uint32_t c = lm_min_cost(i, m[i], 999 - g->stock[i]); if (c == 0xFFFFFFFFu) return true; need += c; }
  return g->cash < need;
}
static bool lm_can_open(const LmSave *g) { return lm_ready_cups(g) > 0 && g->cash >= lm_open_fees(g); }
// ---------------- day simulation ----------------
static uint32_t lm_consume(LmDay *s, int item, int qty) {   // weighted cost of stock; free ice is used first and costs nothing
  LmSave *g = &s->g; int freeq = 0;
  if (item == LM_ICE) { freeq = g->free_ice < qty ? g->free_ice : qty; g->free_ice -= freeq; }
  int paid_have = g->stock[item] - (item == LM_ICE ? g->free_ice + freeq : 0), paidq = qty - freeq;
  uint32_t c = 0;
  if (paidq > 0 && paid_have > 0) { c = (uint32_t)lm_round((double)g->val[item] * paidq / paid_have); if (c > g->val[item]) c = g->val[item]; g->val[item] -= c; }
  g->stock[item] -= qty; return c;
}
static void lm_make_pitcher(LmDay *s) {
  s->d.cost += lm_consume(s, LM_LEMON, s->g.recipe[0]); s->d.cost += lm_consume(s, LM_SUGAR, s->g.recipe[1]);
  s->pitcher_cups = lm_cups_per_pitcher(s->g.recipe);
}
static int lm_capacity(const LmDay *s) {
  return lm_capacity_stock(s->g.recipe, s->g.stock, s->pitcher_cups);
}
// pays fees, rolls the actual weather and visitor quotas. Returns false if the stand cannot open.
static bool lm_open_day(LmDay *s, const LmSave *g) {
  memset(s, 0, sizeof *s); s->g = *g;
  if (!lm_can_open(&s->g)) return false;
  int id = lm_open_loc(&s->g); const LmLoc *l = &LM_LOC[id];
  uint32_t fees = lm_open_fees(&s->g);
  s->d.rent = l->rent; s->d.move = id == s->g.loc ? 0 : l->move; s->d.wages = LM_STAFF_WAGE[s->g.staff]; s->d.ads = LM_ADS_COST[s->g.ads];
  s->g.cash -= fees; s->g.loc = (uint8_t)id;
  { int ice = lm_open_ice(&s->g); s->g.stock[LM_ICE] += ice; s->g.free_ice += ice; }
  // actual weather: each forecast period may shift one step (1/7 each way) and +-3 degrees
  for (int i = 0; i < 3; i++) {
    double change = lm_rnd(&s->g.seed), temp = lm_rnd(&s->g.seed);
    int roll = (int)(change * 7), lab = s->g.fc_label[i] + (roll == 0 ? -1 : roll == 6 ? 1 : 0);
    s->act_label[i] = (uint8_t)LM_CLAMP(lab, 0, 2);
    s->act_temp[i] = (uint8_t)LM_CLAMP((int)s->g.fc_temp[i] + (int)(temp * 7) - 3, 10, 40);
    // upstream keeps the forecast period's traffic when the label is unchanged, else the table row of the new label
    uint8_t base = s->act_label[i] == s->g.fc_label[i] ? lm_traffic_base(s->g.fc_label[i], s->g.fc_temp[i]) : (s->act_label[i] == LM_SUNNY ? 48 : s->act_label[i] == LM_CLOUDY ? 40 : 32);
    int t = lm_round(base * l->traffic * lm_rain_factor(id, s->act_label[i]) * lm_news_factor(s->g.day, id) * (0.8f + 0.4f * s->g.pop[id]) * LM_ADS_TRAFFIC[s->g.ads] * LM_TIER_TRAFFIC[s->g.up[LM_STAND] & 3]);
    if (t < 1) t = 1; s->quota[i] = (uint16_t)lm_round(t / 3.0); s->traffic += s->quota[i];
  }
  if (s->traffic == 0) { s->quota[0] = 1; s->traffic = 1; }
  s->loc = (uint8_t)id; s->open_sat = s->g.sat[id]; s->loc_patience = l->patience; s->staff_patience = LM_STAFF_PAT[s->g.staff];
  s->arrival_every = (uint8_t)(lm_round(l->arrival / LM_ADS_TRAFFIC[s->g.ads]) < 1 ? 1 : lm_round(l->arrival / LM_ADS_TRAFFIC[s->g.ads]));
  s->service_ticks = (uint8_t)(8 - s->g.up[LM_BLENDER] - LM_STAFF_SPEED[s->g.staff]);
  s->report_cash0 = g->cash; s->g.pend = 0xFF;
  lm_make_pitcher(s);
  return true;
}
static int lm_period(const LmDay *s, int visitor) {
  int ord = visitor < s->traffic ? visitor : s->traffic;
  return ord <= s->quota[0] ? 0 : ord <= s->quota[0] + s->quota[1] ? 1 : 2;
}
static int lm_cur_period(const LmDay *s) { return lm_period(s, s->arrived > 0 ? s->arrived : 1); }
static LmVisitor lm_draw_visitor(LmDay *s, int id) {
  int per = lm_period(s, id); int temp = s->act_temp[per]; uint8_t label = s->act_label[per];
  double a = lm_rnd(&s->g.seed), b = lm_rnd(&s->g.seed), c = lm_rnd(&s->g.seed);
  const uint8_t *w = LM_WEIGHTS[s->loc]; int tot = 0; for (int i = 0; i < 11; i++) tot += w[i];
  double roll = a * tot; int prof = 0; while (prof < 10 && roll >= w[prof]) roll -= w[prof++];
  double budget = LM_PROF_PREF[prof] / 150.0, rep = s->open_sat;
  double will = lm_round((115 + (temp - 18) * 5 + 1.0 * 75 + rep * 40) * budget * (0.85 + b * 0.3));
  double prob = 0.25 + 1.0 * 0.35 + rep * 0.2 + (temp - 18) * 0.008 - s->g.price / 1000.0 - (label == LM_RAINY ? 0.08 : 0);
  prob = LM_CLAMP(prob, 0.03, 0.95);
  if (will > LM_PROF_MAX[prof]) will = LM_PROF_MAX[prof];
  int willing = lm_round(will * LM_LOC[s->loc].budget);
  LmVisitor v; v.id = (int16_t)id; v.profile = (uint8_t)prof; v.willing = (int16_t)willing;
  v.intent = s->g.price > willing ? LM_I_PRICE : c >= prob ? LM_I_PASSED : LM_I_BUY;
  return v;
}
static void lm_unlock(LmDay *s) {
  for (int i = 1; i < LM_NLOC; i++) if (!((s->g.unlocked >> i) & 1) && s->g.day >= LM_LOC[i].days && s->g.lifetime >= LM_LOC[i].revenue && s->g.sat[i == 0 ? 0 : s->loc] >= LM_LOC[i].sat) {
    s->g.unlocked |= 1 << i; s->unlock_new |= 1 << i;
  }
}
static LmEvent lm_settle(LmDay *s, LmVisitor v, bool abandoned) {
  LmSave *g = &s->g; LmDaily *d = &s->d; LmEvent ev; memset(&ev, 0, sizeof ev); ev.sat = 255; ev.id = v.id; ev.profile = v.profile; ev.complaint = 255;
  int kind = abandoned ? LM_K_ABANDONED : v.intent != LM_I_BUY ? (v.intent == LM_I_PRICE ? LM_K_PRICE : LM_K_PASSED) : lm_capacity(s) == 0 ? LM_K_SOLDOUT : LM_K_BOUGHT;
  bool sold = kind == LM_K_BOUGHT;
  if (sold && s->pitcher_cups == 0) lm_make_pitcher(s);
  LmTaste t = lm_taste(g->recipe, s->act_temp[lm_period(s, v.id)]);
  uint32_t sd = (uint32_t)(s->g.seed ^ ((uint32_t)v.id * 0x9e3779b1u)); double td = floor(lm_rnd(&sd) * 101);
  int sat = !sold ? -1 : (td <= t.score ? 100 : 0);
  if (sold) {
    uint8_t ice = g->recipe[2]; d->cost += lm_consume(s, LM_ICE, ice); d->cost += lm_consume(s, LM_CUP, 1);
    s->pitcher_cups--; g->cash += g->price; d->revenue += g->price; d->sold++;
    { int hb = s->traffic ? (int)((v.id - 1) * LM_HOURS / s->traffic) : 0; d->hour[LM_CLAMP(hb, 0, LM_HOURS - 1)]++; }
    d->sat_total += sat; ev.sat = (uint8_t)sat;
    if (sat == 0 && t.ncomp) { ev.complaint = t.comp[0]; for (int k = 0; k < t.ncomp; k++) d->complaints[t.comp[k]]++; }
  }
  d->visitors++; d->price_rej += kind == LM_K_PRICE; d->passed += kind == LM_K_PASSED; d->sold_out += kind == LM_K_SOLDOUT; d->abandoned += kind == LM_K_ABANDONED;
  ev.kind = (uint8_t)kind;
  if (d->visitors >= s->traffic) {   // day over
    s->finished = 1; s->pitcher_cups = 0;
    g->lifetime += d->revenue;
    int cnt = d->sold + d->price_rej + d->sold_out + d->abandoned;
    if (d->sold > 0 && cnt > 0) {
      float old = g->sat[s->loc]; float ns = old * 0.65f + (float)d->sat_total / cnt / 100.0f * 0.35f;
      g->pop[s->loc] = g->pop[s->loc] * 0.8f + ns * 0.2f; g->sat[s->loc] = ns;
    }
    lm_unlock(s);
  }
  return ev;
}
// one 100 ms tick; fills ev[] (max maxev), returns how many events
static int lm_tick(LmDay *s, LmEvent *ev, int maxev) {
  int n = 0; if (s->finished) return 0;
  s->tick++;
#define LM_PUSH(e) do { LmEvent _e = (e); if (n < maxev) ev[n++] = _e; } while (0)
  if (s->arrived < s->traffic && (s->tick - 1) % s->arrival_every == 0) {
    LmVisitor v = lm_draw_visitor(s, s->arrived + 1); s->arrived++;
    if (v.intent == LM_I_BUY && lm_capacity(s) > 0 && s->nwait < LM_MAXQ) { s->wait[s->nwait].v = v; s->wait[s->nwait].joined = s->tick; s->nwait++; }
    else { LM_PUSH(lm_settle(s, v, false)); }
  }
  if (!s->finished) {
    int k = 0;
    for (int i = 0; i < s->nwait; i++) {
      LmWait w = s->wait[i]; int base = s->loc_patience; int pat = lm_round(base * (double)LM_PROF_PATIENCE[w.v.profile] / 70) + s->staff_patience; if (pat < 1) pat = 1;
      if (lm_capacity(s) == 0) { LM_PUSH(lm_settle(s, w.v, false)); }
      else if (s->tick - w.joined >= pat) { LM_PUSH(lm_settle(s, w.v, true)); }
      else s->wait[k++] = w;
      if (s->finished) { k = 0; break; }
    }
    s->nwait = (uint16_t)k;
  }
  if (!s->finished && s->serving && s->tick >= s->sv_done) { LM_PUSH(lm_settle(s, s->sv, false)); s->serving = false; }
  if (!s->finished && lm_capacity(s) == 0 && s->nwait) { for (int i = 0; i < s->nwait && !s->finished; i++) { LM_PUSH(lm_settle(s, s->wait[i].v, false)); } s->nwait = 0; }
  if (s->finished) { s->nwait = 0; s->serving = false; }
  if (!s->finished && !s->serving && s->nwait) {
    s->sv = s->wait[0].v; memmove(&s->wait[0], &s->wait[1], (s->nwait - 1) * sizeof(LmWait)); s->nwait--; s->serving = true; s->sv_done = (uint16_t)(s->tick + s->service_ticks);
  }
#undef LM_PUSH
  return n;
}
static void lm_finish(LmDay *s) {   // resolve the rest of the day instantly (Skip)
  LmEvent e[8]; int guard = (s->traffic + 1) * (s->arrival_every + s->service_ticks + 60 + 8);
  for (int i = 0; i < guard && !s->finished; i++) lm_tick(s, e, 8);
}
static int32_t lm_profit(const LmDay *s) { const LmDaily *d = &s->d; return (int32_t)d->revenue - (int32_t)d->cost - (int32_t)d->rent - (int32_t)d->move - (int32_t)d->wages - (int32_t)d->ads; }
// commit the finished day -> next morning (ice melts unless refrigerated)
static void lm_next_day(const LmDay *s, LmSave *out) {
  *out = s->g; int keep = out->stock[LM_ICE] * out->up[LM_FRIDGE] / 2;
  uint32_t oldval = out->val[LM_ICE]; int oldpaid = out->stock[LM_ICE] - out->free_ice;
  out->free_ice = (uint16_t)(out->free_ice * out->up[LM_FRIDGE] / 2); int newpaid = keep - out->free_ice;
  out->val[LM_ICE] = oldpaid > 0 && newpaid > 0 ? (uint32_t)lm_round((double)oldval * newpaid / oldpaid) : 0;
  out->stock[LM_ICE] = (uint16_t)keep;
  { int32_t p = lm_profit(s); if (p > out->best_profit) out->best_profit = p; }
  if (!out->won && out->cash >= LM_GOAL) { out->won = 1; if (!out->best_days || out->day < out->best_days) out->best_days = out->day; }
  out->day++; out->pend = 0xFF; lm_forecast(out);
}
static uint16_t lm_melted(const LmDay *s) { int keep = s->g.stock[LM_ICE] * s->g.up[LM_FRIDGE] / 2; return (uint16_t)(s->g.stock[LM_ICE] - keep); }
// ---------------- upgrades ----------------
static uint32_t lm_up_price(const LmSave *g, int id) { return id == LM_STAND ? LM_STAND_PRICE[g->up[id] < 3 ? g->up[id] : 2] : LM_UP_PRICE[id][g->up[id] < 2 ? g->up[id] : 1]; }
static bool lm_up_buy(LmSave *g, int id) {
  if (g->up[id] >= LM_UP_MAX[id]) return false; uint32_t p = lm_up_price(g, id); if (g->cash < p) return false;
  g->cash -= p; g->up[id]++; return true;
}
