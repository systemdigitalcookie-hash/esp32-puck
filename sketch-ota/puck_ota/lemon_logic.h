// Lemonade Stand engine. Pure C (no LVGL / Arduino); unit-tested on a PC (tests/lemon_test.c).
//
// Origin: v31 started as a C port of the simulation in Gamez0/lemonade-tycoon (https://github.com/Gamez0/lemonade-tycoon,
// src/game/simulation/*.ts and src/game/content/*.ts): pitcher sizes, the recipe concentration ("weak") test, weather forecast +
// per-period perturbation, the traffic formula shape, queue / patience / service ticks, satisfaction + popularity update,
// location unlocks, equipment / staff / advertising effects and ice melt with the refrigerator. Only 3 of its 10 locations were ported.
// Our own additions (not upstream):
//   v42: a 4th place (Stadium), news headlines, stand tiers with a footfall bonus and new prices, a $1,500 goal, hourly sales buckets,
//        best-day profit and the LMN2 save format.
//   v45: six customer types with their own price sensitivity and taste (replacing the eleven upstream groups), weather-dependent
//        recipe preferences, a reputation that carries across days and places, random events (heatwave, rival stand, health
//        inspector, festival), stock pressure (lemons spoil after 3 days, ants in the sugar, shared storage by stand tier),
//        new ingredient prices, restock / repeat-order helpers and the LMN3 save format (LMN1 and LMN2 files are migrated).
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
enum { LM_K_BOUGHT = 0, LM_K_PRICE, LM_K_PASSED, LM_K_SOLDOUT, LM_K_ABANDONED, LM_K_RIVAL };
enum { LM_I_BUY = 0, LM_I_PRICE, LM_I_PASSED, LM_I_RIVAL };
enum { LM_C_WEAK = 0, LM_C_WARM, LM_C_SOUR, LM_C_SWEET, LM_C_ICY, LM_NCOMPLAINT };
enum { LM_T_KID = 0, LM_T_JOG, LM_T_OFFICE, LM_T_GRAN, LM_T_TOUR, LM_T_FAN, LM_NTYPE };
enum { LM_EV_NONE = 0, LM_EV_HEAT, LM_EV_RIVAL, LM_EV_INSPECT, LM_EV_FEST, LM_NEV };

#define LM_START_CASH 4000      // $40.00
#define LM_GOAL 150000          // $1,500.00 cash = season goal (v42)
#define LM_HOURS 12             // results screen: sales per twelfth of the day
#define LM_MAXQ 24
#define LM_WALK_TICKS 22
#define LM_LEMON_DAYS 3         // v45: lemons are thrown out at the end of their 3rd day

static const char *LM_ITEM_NAME[LM_NITEMS] = {"Lemons", "Sugar", "Ice", "Cups"};
// v45 prices: ingredients cost enough that waste hurts (about 25c of stock per cup at the classic recipe)
static const uint16_t LM_PACK_QTY[LM_NITEMS][3] = {{12, 30, 60}, {10, 25, 50}, {50, 150, 400}, {50, 150, 300}};
static const uint16_t LM_PACK_PRICE[LM_NITEMS][3] = {{300, 720, 1380}, {100, 240, 460}, {100, 270, 640}, {250, 690, 1290}};
static const uint8_t LM_PITCHER_CUPS[8] = {10, 11, 12, 14, 16, 20, 25, 33};
// storage (v45): lemons and sugar take 1 slot each, cups 1 slot per 5; ice lives in the cooler and does not count
static const uint16_t LM_STORE_CAP[4] = {110, 180, 270, 400};   // Cart, Stand, Kiosk, Booth
static inline int lm_slots5(int item, int qty) { return item == LM_ICE ? 0 : item == LM_CUP ? qty : qty * 5; }   // fifths of a slot

typedef struct { uint8_t label, temp, traffic; } LmWx;
static const LmWx LM_WX[4] = {{LM_SUNNY, 32, 48}, {LM_CLOUDY, 23, 40}, {LM_RAINY, 18, 32}, {LM_SUNNY, 28, 44}};
static const char *LM_WX_NAME[3] = {"Sunny", "Cloudy", "Rainy"};

typedef struct { const char *name; uint16_t rent, move; float traffic, budget; uint8_t patience, arrival, days; uint16_t revenue; float sat; uint8_t rain_pct; } LmLoc;
static const LmLoc LM_LOC[LM_NLOC] = {
  {"Suburbs", 0, 0, 1.0f, 1.0f, 18, 5, 0, 0, 0.0f, 45},
  {"Park", 300, 150, 1.25f, 1.0f, 24, 5, 3, 4500, 0.55f, 8},
  {"Downtown", 800, 400, 1.5f, 1.25f, 12, 3, 7, 14000, 0.62f, 65},
  {"Stadium", 1500, 700, 1.9f, 1.15f, 14, 3, 12, 28000, 0.65f, 40},
};
// v45: six customer types (the sprites): preferred / max price, patience, taste offsets and how hard price and recipe hit them
typedef struct { const char *name; uint16_t pref, max; uint8_t patience; int8_t sweet, ice; uint8_t elastic, picky; } LmType;
static const LmType LM_TYPE[LM_NTYPE] = {
  {"Kid", 95, 175, 45, 1, 0, 150, 70},          // sweet tooth, pocket money
  {"Jogger", 135, 245, 55, -1, 1, 100, 100},    // tart and icy
  {"Office worker", 200, 360, 30, 0, 1, 50, 150},  // pays well, impatient, picky
  {"Grandparent", 115, 205, 100, 1, -1, 125, 90},  // sweeter, not too icy, patient
  {"Tourist", 175, 320, 70, 1, 0, 70, 80},      // generous, likes it sweet
  {"Fan", 145, 270, 40, 0, 2, 95, 100},         // wants it ice cold, hates queues
};
static const uint8_t LM_TYPE_W[LM_NLOC][LM_NTYPE] = {{30, 15, 5, 35, 5, 10}, {25, 35, 5, 15, 15, 5}, {5, 10, 50, 10, 20, 5}, {10, 5, 10, 5, 10, 60}};
// equipment: fridge keeps 50% / 100% of leftover ice and keeps ants out of the sugar; ice maker +60/+120 free ice at opening;
// juicer 1 / 2 ticks faster service; stand tiers Cart -> Stand -> Kiosk -> Lemon Booth (footfall bonus, more storage)
static const uint16_t LM_UP_PRICE[LM_NUP][3] = {{900, 1700, 0}, {1200, 2200, 0}, {1400, 2600, 0}, {44999, 65535, 65535}};
static const uint32_t LM_STAND_PRICE[3] = {6000, 22000, 60000};   // Stand $60, Kiosk $220, Booth $600
static const float LM_TIER_TRAFFIC[4] = {1.0f, 1.08f, 1.18f, 1.32f};
static const char *LM_TIER_NAME[4] = {"Cart", "Stand", "Kiosk", "Lemon Booth"};
static const uint8_t LM_UP_MAX[LM_NUP] = {2, 2, 2, 3};
static const uint8_t LM_ANTS_PCT[3] = {10, 4, 1};   // nightly chance by fridge level
static const char *LM_STAFF_NAME[3] = {"Owner only", "Server", "Queue host"};
static const uint16_t LM_STAFF_WAGE[3] = {0, 300, 220}; static const uint8_t LM_STAFF_SPEED[3] = {0, 2, 0}, LM_STAFF_PAT[3] = {0, 0, 12};
static const char *LM_ADS_NAME[3] = {"Word of mouth", "Flyers", "Radio"};
static const uint16_t LM_ADS_COST[3] = {0, 220, 550}; static const float LM_ADS_TRAFFIC[3] = {1.0f, 1.2f, 1.45f};
// daily news: index = ((day-1)*7) % 9; factor applies to the listed locations (bitmask)
typedef struct { const char *text; uint8_t locs; float factor; } LmNews;
static const LmNews LM_NEWS[9] = {
  {"Ordinary day in town", 0, 1.0f}, {"Fair at the Park today!", 1 << LM_PARK, 1.6f}, {"Hot drinks are out, cold ones are in", 0, 1.0f},
  {"Home team loses again: quiet Stadium", 1 << LM_STAD, 0.6f}, {"Match day at the Stadium!", 1 << LM_STAD, 2.2f}, {"Quiet day around town", 0, 1.0f},
  {"Roadworks Downtown: fewer walk-ins", 1 << LM_DOWN, 0.5f}, {"School break: families head to the Park", 1 << LM_PARK, 1.35f}, {"Cup final tonight! Stadium sold out", 1 << LM_STAD, 2.6f}};
static const char *LM_EV_NAME[LM_NEV] = {"", "Heatwave", "Rival stand", "Health inspector", "Festival"};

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
  int32_t best_profit;                        // v42: best single-day profit (cents)
  // v45 (LMN3)
  uint16_t lem_b[LM_LEMON_DAYS];              // lemons by age: [0] bought today ... [2] last day before the bin
  uint16_t w_lem, w_sug;                      // last night's waste (spoiled lemons, sugar lost to ants) for the morning line
  float rep;                                  // reputation 0..1, follows you between days and places
  uint8_t ev, ev_loc, rival_days, rival_loc;  // tomorrow's event (announced in the morning) and a running rival stand
  uint16_t rival_price;
  uint8_t last_pk[LM_NITEMS][3], cur_pk[LM_NITEMS][3];   // packs bought yesterday / today ("same as yesterday")
  uint8_t ev_res, pad[3];                     // last event result (1 award, 2 fine, 3 rained off) for the morning line
} LmSave;
#define LM_MAGIC3 0x4C4D4E33u   // "LMN3" (v45+)
#define LM_MAGIC2 0x4C4D4E32u   // "LMN2" (v42, v43)
#define LM_MAGIC1 0x4C4D4E31u   // "LMN1" (v31..v41)
typedef struct {   // exact v31..v41 layout
  uint32_t magic; uint32_t cash, lifetime, seed, best_days; uint16_t day, stock[LM_NITEMS], free_ice; uint32_t val[LM_NITEMS]; uint16_t price;
  uint8_t recipe[3]; uint8_t up[LM_NUP], staff, ads, loc, pend, unlocked, won; uint8_t fc_label[3], fc_temp[3]; float sat[3], pop[3];
} LmSaveV1;
typedef struct {   // exact v42..v43 layout
  uint32_t magic; uint32_t cash, lifetime, seed, best_days; uint16_t day, stock[LM_NITEMS], free_ice; uint32_t val[LM_NITEMS]; uint16_t price;
  uint8_t recipe[3]; uint8_t up[LM_NUP], staff, ads, loc, pend, unlocked, won; uint8_t fc_label[3], fc_temp[3]; float sat[LM_NLOC], pop[LM_NLOC];
  int32_t best_profit;
} LmSaveV2;

typedef struct {
  uint16_t visitors, sold, price_rej, passed, sold_out, abandoned, rival;
  uint32_t revenue, cost, rent, move, wages, ads, sat_total, melted;
  uint16_t complaints[LM_NCOMPLAINT];
  uint16_t hour[LM_HOURS];                    // cups sold per twelfth of the day (by visitor order)
  uint16_t spoiled, ants;                     // v45: lemons thrown out / sugar lost tonight
  uint32_t waste;                             // value of that waste (cents), counted in profit
  int32_t fine;                               // inspector: >0 fine, <0 award (cents)
  uint8_t ev, inspect, rained_off, pad;       // inspect: 1 spotless, 2 ok, 3 failed
} LmDaily;
typedef struct { int16_t id; uint8_t profile, intent; int16_t willing; } LmVisitor;   // profile = customer type (LM_T_*)
typedef struct { LmVisitor v; uint16_t joined; } LmWait;
typedef struct { uint8_t kind, sat, profile, complaint; int16_t id; } LmEvent;   // sat: 100 happy, 0 unhappy, 255 n/a

typedef struct {
  LmSave g; LmDaily d;
  uint16_t tick, arrived, traffic, quota[3], pitcher_cups, nwait;
  uint8_t loc, act_label[3], act_temp[3], finished;
  uint8_t arrival_every, service_ticks, loc_patience, staff_patience; float open_sat;
  LmWait wait[LM_MAXQ]; bool serving; LmVisitor sv; uint16_t sv_done;
  uint32_t report_cash0; uint8_t unlock_new;   // unlock_new: bitmask of locations unlocked today
  uint8_t rival_on, fest_on;
} LmDay;

// ---------------- helpers ----------------
#define LM_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
static inline double lm_rnd(uint32_t *seed) { *seed = *seed * 1664525u + 1013904223u; return (double)*seed / 4294967296.0; }
static inline int lm_cups_per_pitcher(const uint8_t *recipe) { return LM_PITCHER_CUPS[recipe[2]]; }
static inline int lm_round(double v) { return (int)floor(v + 0.5); }
static int lm_store_cap(const LmSave *g) { return LM_STORE_CAP[g->up[LM_STAND] & 3]; }
static int lm_store_used5(const LmSave *g) { int u = 0; for (int i = 0; i < LM_NITEMS; i++) u += lm_slots5(i, g->stock[i]); return u; }
static int lm_store_used(const LmSave *g) { return (lm_store_used5(g) + 4) / 5; }
static int lm_store_room(const LmSave *g, int item) {   // units of `item` that still fit
  if (item == LM_ICE) return 999 - g->stock[LM_ICE];
  int free5 = lm_store_cap(g) * 5 - lm_store_used5(g); if (free5 < 0) free5 = 0;
  int r = item == LM_CUP ? free5 : free5 / 5; int c = 999 - g->stock[item]; return r < c ? r : c;
}

static uint8_t lm_traffic_base(uint8_t label, uint8_t temp) {
  if (label == LM_SUNNY) return temp >= 34 ? 54 : temp >= 30 ? 48 : 44;
  return label == LM_CLOUDY ? 40 : 32;
}
// events are rolled with tomorrow's forecast, so the morning screen can announce them (risk vs reward: stock up, move, fix gear...)
static void lm_roll_event(LmSave *g) {
  g->ev = LM_EV_NONE; if (g->day < 3) return;
  double r = lm_rnd(&g->seed), q = lm_rnd(&g->seed);
  if (r < 0.08) { g->ev = LM_EV_HEAT; for (int i = 0; i < 3; i++) { g->fc_label[i] = LM_SUNNY; g->fc_temp[i] = (uint8_t)LM_CLAMP(g->fc_temp[i] + 8, 33, 40); } }
  else if (r < 0.15 && !g->rival_days) { g->ev = LM_EV_RIVAL; g->rival_days = 3; g->rival_loc = g->pend < LM_NLOC ? g->pend : g->loc; g->rival_price = (uint16_t)(90 + 10 * (int)(q * 5)); }
  else if (r < 0.22) g->ev = LM_EV_INSPECT;
  else if (r < 0.31) { int n = 0, pick[LM_NLOC]; for (int i = 0; i < LM_NLOC; i++) if ((g->unlocked >> i) & 1) pick[n++] = i; g->ev = LM_EV_FEST; g->ev_loc = (uint8_t)pick[(int)(q * n) % n]; }
}
static void lm_forecast(LmSave *g) {   // three consecutive draws from the seed, then tomorrow's event
  for (int i = 0; i < 3; i++) { const LmWx *w = &LM_WX[(int)(lm_rnd(&g->seed) * 4)]; g->fc_label[i] = w->label; g->fc_temp[i] = w->temp; }
  lm_roll_event(g);
}
static void lm_new(LmSave *g, uint32_t seed) {
  uint32_t best = g->best_days;
  memset(g, 0, sizeof *g);
  g->magic = LM_MAGIC3; g->best_days = best; g->cash = LM_START_CASH; g->day = 1; g->seed = seed ? seed : 2026;
  g->price = 150; g->recipe[0] = 6; g->recipe[1] = 3; g->recipe[2] = 2; g->unlocked = 1 << LM_NEIGH; g->pend = 0xFF; g->rep = 0.5f;
  for (int i = 0; i < LM_NLOC; i++) { g->sat[i] = 0.5f; g->pop[i] = 0.5f; }
  lm_forecast(g);
}
// LMN2 -> LMN3: same progress; existing lemons count as fresh, reputation starts from the places you know
static void lm_migrate_v2(const LmSaveV2 *o, LmSave *g) {
  memset(g, 0, sizeof *g); memcpy(g, o, sizeof *o); g->magic = LM_MAGIC3;
  g->lem_b[0] = g->stock[LM_LEMON]; g->pend = o->pend < LM_NLOC ? o->pend : 0xFF;
  float s = 0; int n = 0; for (int i = 0; i < LM_NLOC; i++) if ((g->unlocked >> i) & 1) { s += g->sat[i]; n++; }
  g->rep = n ? s / n : 0.5f; if (g->up[LM_STAND] > 3) g->up[LM_STAND] = 3;
  int over = lm_store_used(g) - lm_store_cap(g); (void)over;   // overfull old stock is kept; it just blocks new buying until used
}
// LMN1 -> LMN2: the Stadium starts neutral; the old goal ($500) differs, so best time and won flag reset
static void lm_migrate_v1(const LmSaveV1 *o, LmSave *g) {
  LmSaveV2 m; memset(&m, 0, sizeof m); m.magic = LM_MAGIC2;
  m.cash = o->cash; m.lifetime = o->lifetime; m.seed = o->seed; m.best_days = 0; m.day = o->day; memcpy(m.stock, o->stock, sizeof m.stock); m.free_ice = o->free_ice;
  memcpy(m.val, o->val, sizeof m.val); m.price = o->price; memcpy(m.recipe, o->recipe, 3); memcpy(m.up, o->up, sizeof m.up);
  m.staff = o->staff; m.ads = o->ads; m.loc = o->loc < LM_NLOC ? o->loc : 0; m.pend = 0xFF; m.unlocked = (uint8_t)(o->unlocked & 7) | 1; m.won = m.cash >= LM_GOAL;
  memcpy(m.fc_label, o->fc_label, 3); memcpy(m.fc_temp, o->fc_temp, 3);
  for (int i = 0; i < 3; i++) { m.sat[i] = o->sat[i]; m.pop[i] = o->pop[i]; }
  m.sat[LM_STAD] = 0.5f; m.pop[LM_STAD] = 0.5f;
  if (m.up[LM_STAND] > 3) m.up[LM_STAND] = 3;
  lm_migrate_v2(&m, g);
}
static const LmNews *lm_news(int day) { return &LM_NEWS[(uint32_t)((day - 1) * 7) % 9]; }
static float lm_news_factor(int day, int loc) { const LmNews *n = lm_news(day); return (n->locs >> loc) & 1 ? n->factor : 1.0f; }
static float lm_rain_factor(int loc, uint8_t label) { return label == LM_RAINY ? LM_LOC[loc].rain_pct / 100.0f : 1.0f; }
static float lm_open_rep(const LmSave *g, int loc) { return 0.5f * g->sat[loc] + 0.5f * g->rep; }
static float lm_event_traffic(const LmSave *g, int loc) { return g->ev == LM_EV_FEST && g->ev_loc == loc ? 1.7f : 1.0f; }
static int lm_single_traffic(const LmSave *g, int loc, uint8_t label, uint8_t temp) {
  int v = lm_round(lm_traffic_base(label, temp) * LM_LOC[loc].traffic * lm_rain_factor(loc, label) * lm_news_factor(g->day, loc) * lm_event_traffic(g, loc) *
                   (0.8f + 0.4f * g->pop[loc]) * (0.85f + 0.3f * g->rep) * LM_ADS_TRAFFIC[g->ads] * LM_TIER_TRAFFIC[g->up[LM_STAND] & 3]);
  return v < 1 ? 1 : v;
}
static int lm_open_loc(const LmSave *g) { return g->pend < LM_NLOC ? g->pend : g->loc; }
static int lm_expected_customers(const LmSave *g) {
  int loc = lm_open_loc(g), t = 0;
  for (int i = 0; i < 3; i++) t += lm_round(lm_single_traffic(g, loc, g->fc_label[i], g->fc_temp[i]) / 3.0);
  return t < 1 ? 1 : t;
}
static const char *LM_COMPLAINT[LM_NCOMPLAINT] = {"too weak", "too warm", "too sour", "too sweet", "too icy"};
static const char *LM_COMPLAINT_FIX[LM_NCOMPLAINT] = {"more lemons + sugar", "add ice", "add sugar", "less sugar", "less ice"};
static int lm_avg_forecast_temp(const LmSave *g) { return (g->fc_temp[0] + g->fc_temp[1] + g->fc_temp[2] + 1) / 3; }
// ---------------- recipe taste (v45: per customer type and temperature) ----------------
typedef struct { int score; uint8_t pref_ice, ncomp, comp[3]; } LmTaste;
static int lm_ice_want(int temp, int type) { int w = (int)ceil((temp - 20) / 4.0); if (w < 0) w = 0; w += LM_TYPE[type].ice; return LM_CLAMP(w, 0, 7); }
static int lm_sweet_want(int temp, int type) { return LM_TYPE[type].sweet + (temp < 20 ? 1 : 0); }   // cold days: sweeter
static LmTaste lm_taste_t(const uint8_t *r, int temp, int type) {
  LmTaste t; t.ncomp = 0; int pen[LM_NCOMPLAINT] = {0, 0, 0, 0, 0};
  int iw = lm_ice_want(temp, type); t.pref_ice = (uint8_t)iw;
  int idev = r[2] - iw;
  if (idev < 0) pen[LM_C_WARM] = 20 * -idev * (temp >= 28 ? 2 : 1) / (temp >= 28 ? 1 : 2) + (temp >= 28 ? 5 : 0);
  if (idev > 2) pen[LM_C_ICY] = 14 * (idev - 2) + (temp < 22 ? 10 : 0);
  int dil = 10000 / (100 - 10 * r[2]);
  int conc = (4 * dil / 10) + 2 * (2 * dil / 10);
  if (conc - 10 * (2 * r[1] + r[0]) > 20) pen[LM_C_WEAK] = 55;
  int dev = (2 * r[1] - r[0]) - lm_sweet_want(temp, type);
  if (dev > 1) pen[LM_C_SWEET] = 15 + 20 * (dev - 2);
  else if (dev < -1) pen[LM_C_SOUR] = 15 + 20 * (-dev - 2);
  int tot = 0; for (int k = 0; k < LM_NCOMPLAINT; k++) tot += pen[k];
  t.score = 100 - tot * LM_TYPE[type].picky / 100; t.score = LM_CLAMP(t.score, 0, 100);
  for (int n = 0; n < 3; n++) { int b = -1; for (int k = 0; k < LM_NCOMPLAINT; k++) if (pen[k] > 0 && (b < 0 || pen[k] > pen[b])) { bool used = false; for (int j = 0; j < t.ncomp; j++) used |= t.comp[j] == k; if (!used) b = k; } if (b < 0) break; t.comp[t.ncomp++] = (uint8_t)b; }
  return t;
}
static LmTaste lm_taste(const uint8_t *r, int temp) {   // average customer (for hints): weighted over the types of the current mix
  LmTaste t = lm_taste_t(r, temp, LM_T_JOG); LmTaste a = lm_taste_t(r, temp, LM_T_GRAN); t.score = (t.score + a.score) / 2; return t;
}
static int lm_mix_score(const uint8_t *r, int temp, int loc) {   // expected happiness at a place (0..100)
  int s = 0, w = 0; for (int k = 0; k < LM_NTYPE; k++) { s += lm_taste_t(r, temp, k).score * LM_TYPE_W[loc][k]; w += LM_TYPE_W[loc][k]; } return s / (w ? w : 1);
}
// ---------------- shopping ----------------
static bool lm_can_buy(const LmSave *g, int item, int pack) {
  return g->cash >= LM_PACK_PRICE[item][pack] && LM_PACK_QTY[item][pack] <= lm_store_room(g, item);
}
static bool lm_buy(LmSave *g, int item, int pack) {
  if (!lm_can_buy(g, item, pack)) return false;
  g->cash -= LM_PACK_PRICE[item][pack]; g->stock[item] += LM_PACK_QTY[item][pack]; g->val[item] += LM_PACK_PRICE[item][pack];
  if (item == LM_LEMON) g->lem_b[0] += LM_PACK_QTY[item][pack];
  if (g->cur_pk[item][pack] < 255) g->cur_pk[item][pack]++;
  return true;
}
// cheapest legal order covering `need` units within `room` (coin-change over the three packs)
static uint32_t lm_min_cost(int item, int need, int room) {
  if (need <= 0) return 0;
  if (room < need) return 0xFFFFFFFFu;
  static uint32_t c[1000]; if (room > 999) room = 999; c[0] = 0; for (int q = 1; q <= room; q++) c[q] = 0xFFFFFFFFu;
  for (int p = 0; p < 3; p++) for (int q = LM_PACK_QTY[item][p]; q <= room; q++) if (c[q - LM_PACK_QTY[item][p]] != 0xFFFFFFFFu && c[q - LM_PACK_QTY[item][p]] + LM_PACK_PRICE[item][p] < c[q]) c[q] = c[q - LM_PACK_QTY[item][p]] + LM_PACK_PRICE[item][p];
  uint32_t best = 0xFFFFFFFFu; for (int q = need; q <= room; q++) if (c[q] < best) best = c[q];
  return best;
}
static int lm_pitchers_for(int cups, const uint8_t *r) { int pc = lm_cups_per_pitcher(r); return (cups + pc - 1) / pc; }
// QoL (v45): buy just enough for `cups` with the current recipe (smallest packs that cover the gap). Returns cents spent.
static uint32_t lm_restock(LmSave *g, int cups) {
  uint32_t c0 = g->cash; int np = lm_pitchers_for(cups, g->recipe);
  int need[LM_NITEMS] = {np * g->recipe[0], np * g->recipe[1], cups * g->recipe[2], cups};
  for (int i = 0; i < LM_NITEMS; i++) {
    for (int guard = 0; guard < 40 && g->stock[i] < need[i]; guard++) {
      int gap = need[i] - g->stock[i], p = -1;
      for (int k = 0; k < 3; k++) if (LM_PACK_QTY[i][k] >= gap && lm_can_buy(g, i, k)) { p = k; break; }   // smallest pack that covers the gap
      if (p < 0) for (int k = 2; k >= 0; k--) if (LM_PACK_QTY[i][k] < gap && lm_can_buy(g, i, k)) { p = k; break; }
      if (p < 0) break; lm_buy(g, i, p);
    }
  }
  return c0 - g->cash;
}
static uint32_t lm_restock_cost(const LmSave *g, int cups) { LmSave t = *g; return lm_restock(&t, cups); }
static bool lm_has_last_order(const LmSave *g) { for (int i = 0; i < LM_NITEMS; i++) for (int k = 0; k < 3; k++) if (g->last_pk[i][k]) return true; return false; }
static uint32_t lm_repeat_order(LmSave *g) {   // "same as yesterday": the same packs again, as far as cash and space allow
  uint32_t c0 = g->cash;
  for (int i = 0; i < LM_NITEMS; i++) for (int k = 0; k < 3; k++) for (int n = 0; n < g->last_pk[i][k]; n++) if (!lm_buy(g, i, k)) break;
  return c0 - g->cash;
}
// ---------------- opening costs / readiness ----------------
static uint32_t lm_open_fees(const LmSave *g) {
  int id = lm_open_loc(g); const LmLoc *l = &LM_LOC[id];
  uint32_t rent = l->rent; if (g->ev == LM_EV_FEST && g->ev_loc == id) rent = rent * 3 / 2 + 200;   // festival pitch fee
  return rent + (id == g->loc ? 0 : l->move) + LM_STAFF_WAGE[g->staff] + LM_ADS_COST[g->ads];
}
static int lm_open_ice(const LmSave *g) { int room = 999 - g->stock[LM_ICE]; int m = g->up[LM_ICEMAKER] * 60; return m < room ? m : room; }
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
static void lm_missing(const LmSave *g, int *miss) {
  int ice = g->stock[LM_ICE] + lm_open_ice(g);
  miss[LM_LEMON] = g->recipe[0] > g->stock[LM_LEMON] ? g->recipe[0] - g->stock[LM_LEMON] : 0;
  miss[LM_SUGAR] = g->recipe[1] > g->stock[LM_SUGAR] ? g->recipe[1] - g->stock[LM_SUGAR] : 0;
  miss[LM_ICE] = g->recipe[2] > ice ? g->recipe[2] - ice : 0; miss[LM_CUP] = g->stock[LM_CUP] < 1 ? 1 : 0;
}
static bool lm_bankrupt(const LmSave *g) {   // true when even the cheapest legal restock can't pay for one pitcher + a cup
  if (lm_ready_cups(g) > 0) return false;
  int m[LM_NITEMS]; lm_missing(g, m); uint32_t need = 0;
  for (int i = 0; i < LM_NITEMS; i++) { uint32_t c = lm_min_cost(i, m[i], lm_store_room(g, i)); if (c == 0xFFFFFFFFu) return true; need += c; }
  return g->cash < need;
}
static bool lm_can_open(const LmSave *g) { return lm_ready_cups(g) > 0 && g->cash >= lm_open_fees(g); }
// ---------------- day simulation ----------------
static uint32_t lm_consume(LmDay *s, int item, int qty) {   // weighted cost of stock; free ice is used first; lemons oldest first
  LmSave *g = &s->g; int freeq = 0;
  if (item == LM_ICE) { freeq = g->free_ice < qty ? g->free_ice : qty; g->free_ice -= freeq; }
  int paid_have = g->stock[item] - (item == LM_ICE ? g->free_ice + freeq : 0), paidq = qty - freeq;
  uint32_t c = 0;
  if (paidq > 0 && paid_have > 0) { c = (uint32_t)lm_round((double)g->val[item] * paidq / paid_have); if (c > g->val[item]) c = g->val[item]; g->val[item] -= c; }
  g->stock[item] -= qty;
  if (item == LM_LEMON) { int q = qty; for (int a = LM_LEMON_DAYS - 1; a >= 0 && q > 0; a--) { int t = g->lem_b[a] < q ? g->lem_b[a] : q; g->lem_b[a] -= t; q -= t; } }
  return c;
}
static void lm_make_pitcher(LmDay *s) {
  s->d.cost += lm_consume(s, LM_LEMON, s->g.recipe[0]); s->d.cost += lm_consume(s, LM_SUGAR, s->g.recipe[1]);
  s->pitcher_cups = lm_cups_per_pitcher(s->g.recipe);
}
static int lm_capacity(const LmDay *s) { return lm_capacity_stock(s->g.recipe, s->g.stock, s->pitcher_cups); }
// pays fees, rolls the actual weather, the event outcome and visitor quotas. Returns false if the stand cannot open.
static bool lm_open_day(LmDay *s, const LmSave *g) {
  memset(s, 0, sizeof *s); s->g = *g;
  if (!lm_can_open(&s->g)) return false;
  int id = lm_open_loc(&s->g); const LmLoc *l = &LM_LOC[id];
  uint32_t fees = lm_open_fees(&s->g);
  s->d.rent = fees - (id == s->g.loc ? 0 : l->move) - LM_STAFF_WAGE[s->g.staff] - LM_ADS_COST[s->g.ads];
  s->d.move = id == s->g.loc ? 0 : l->move; s->d.wages = LM_STAFF_WAGE[s->g.staff]; s->d.ads = LM_ADS_COST[s->g.ads];
  s->g.cash -= fees; s->g.loc = (uint8_t)id; s->d.ev = s->g.ev;
  { int ice = lm_open_ice(&s->g); s->g.stock[LM_ICE] += ice; s->g.free_ice += ice; }
  s->fest_on = s->g.ev == LM_EV_FEST && s->g.ev_loc == id;
  if (s->fest_on && lm_rnd(&s->g.seed) < 0.3) { s->d.rained_off = 1; s->fest_on = 0; }   // the risk: 30% of festivals get rained off
  s->rival_on = s->g.rival_days && s->g.rival_loc == id;
  if (s->g.ev == LM_EV_INSPECT) {   // clean gear = fridge + juicer
    int clean = (s->g.up[LM_FRIDGE] > 0) + (s->g.up[LM_BLENDER] > 0);
    if (clean == 2) { s->d.inspect = 1; s->d.fine = -1500; s->g.rep = LM_CLAMP(s->g.rep + 0.08f, 0.0f, 1.0f); }
    else if (clean == 1) s->d.inspect = 2;
    else { s->d.inspect = 3; s->d.fine = s->g.cash < 2500 ? (int32_t)s->g.cash : 2500; s->g.rep = LM_CLAMP(s->g.rep - 0.08f, 0.0f, 1.0f); }
    s->g.cash = (uint32_t)((int32_t)s->g.cash - s->d.fine);
  }
  for (int i = 0; i < 3; i++) {
    double change = lm_rnd(&s->g.seed), temp = lm_rnd(&s->g.seed);
    int roll = (int)(change * 7), lab = s->g.fc_label[i] + (roll == 0 ? -1 : roll == 6 ? 1 : 0);
    s->act_label[i] = (uint8_t)LM_CLAMP(lab, 0, 2);
    if (s->d.rained_off) s->act_label[i] = LM_RAINY;
    s->act_temp[i] = (uint8_t)LM_CLAMP((int)s->g.fc_temp[i] + (int)(temp * 7) - 3, 10, 40);
    uint8_t base = s->act_label[i] == s->g.fc_label[i] ? lm_traffic_base(s->g.fc_label[i], s->act_temp[i]) : lm_traffic_base(s->act_label[i], s->act_temp[i]);
    int t = lm_round(base * l->traffic * lm_rain_factor(id, s->act_label[i]) * lm_news_factor(s->g.day, id) * (s->fest_on ? 1.7f : 1.0f) *
                     (0.8f + 0.4f * s->g.pop[id]) * (0.85f + 0.3f * s->g.rep) * LM_ADS_TRAFFIC[s->g.ads] * LM_TIER_TRAFFIC[s->g.up[LM_STAND] & 3]);
    if (t < 1) t = 1; s->quota[i] = (uint16_t)lm_round(t / 3.0); s->traffic += s->quota[i];
  }
  if (s->traffic == 0) { s->quota[0] = 1; s->traffic = 1; }
  s->loc = (uint8_t)id; s->open_sat = lm_open_rep(&s->g, id); s->loc_patience = l->patience; s->staff_patience = LM_STAFF_PAT[s->g.staff];
  s->arrival_every = (uint8_t)(lm_round(l->arrival / LM_ADS_TRAFFIC[s->g.ads]) < 1 ? 1 : lm_round(l->arrival / LM_ADS_TRAFFIC[s->g.ads]));
  if (s->fest_on && s->arrival_every > 2) s->arrival_every--;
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
  double a = lm_rnd(&s->g.seed), b = lm_rnd(&s->g.seed), c = lm_rnd(&s->g.seed), d = lm_rnd(&s->g.seed);
  const uint8_t *w = LM_TYPE_W[s->loc]; int tot = 0; for (int i = 0; i < LM_NTYPE; i++) tot += w[i];
  double roll = a * tot; int ty = 0; while (ty < LM_NTYPE - 1 && roll >= w[ty]) roll -= w[ty++];
  const LmType *T = &LM_TYPE[ty]; double rep = s->open_sat;
  double will = T->pref * (1.0 + (temp - 22) * 0.025) * (0.65 + b * 0.7) * (0.8 + 0.4 * rep) * LM_LOC[s->loc].budget;
  double cap = T->max * LM_LOC[s->loc].budget; if (will > cap) will = cap;
  int willing = lm_round(will);
  double ratio = willing > 0 ? (double)s->g.price / willing : 2.0;
  double prob = 0.50 + 0.30 * rep + (temp - 22) * 0.012 - (label == LM_RAINY ? 0.10 : 0) - T->elastic / 100.0 * ratio * 0.30;
  prob = LM_CLAMP(prob, 0.05, 0.95);
  LmVisitor v; v.id = (int16_t)id; v.profile = (uint8_t)ty; v.willing = (int16_t)willing;
  v.intent = s->g.price > willing ? LM_I_PRICE : c >= prob ? LM_I_PASSED : LM_I_BUY;
  if (v.intent == LM_I_BUY && s->rival_on && s->g.price > s->g.rival_price) {   // a rival undercuts you: price-sensitive people walk over
    double over = (s->g.price - s->g.rival_price) / 80.0; if (over > 1) over = 1;
    if (d < T->elastic / 100.0 * 0.6 * over * (1.15 - rep)) v.intent = LM_I_RIVAL;
  }
  return v;
}
static void lm_unlock(LmDay *s) {
  for (int i = 1; i < LM_NLOC; i++) if (!((s->g.unlocked >> i) & 1) && s->g.day >= LM_LOC[i].days && s->g.lifetime >= LM_LOC[i].revenue && s->g.sat[s->loc] >= LM_LOC[i].sat) {
    s->g.unlocked |= 1 << i; s->unlock_new |= 1 << i;
  }
}
// end of the day: lemons age (the oldest batch goes in the bin), ants may find the sugar
static void lm_waste(LmDay *s) {
  LmSave *g = &s->g; LmDaily *d = &s->d;
  int sp = g->lem_b[LM_LEMON_DAYS - 1];
  if (sp > g->stock[LM_LEMON]) sp = g->stock[LM_LEMON];
  if (sp > 0) { uint32_t v = g->stock[LM_LEMON] ? (uint32_t)lm_round((double)g->val[LM_LEMON] * sp / g->stock[LM_LEMON]) : 0; if (v > g->val[LM_LEMON]) v = g->val[LM_LEMON];
    g->val[LM_LEMON] -= v; g->stock[LM_LEMON] -= sp; d->spoiled = (uint16_t)sp; d->waste += v; }
  for (int a = LM_LEMON_DAYS - 1; a > 0; a--) g->lem_b[a] = g->lem_b[a - 1]; g->lem_b[0] = 0;
  { int sum = 0; for (int a = 0; a < LM_LEMON_DAYS; a++) sum += g->lem_b[a]; if (sum != g->stock[LM_LEMON]) { g->lem_b[1] += g->stock[LM_LEMON] - sum < 0 ? 0 : g->stock[LM_LEMON] - sum; } }
  if (g->stock[LM_SUGAR] > 0 && lm_rnd(&g->seed) * 100 < LM_ANTS_PCT[g->up[LM_FRIDGE] > 2 ? 2 : g->up[LM_FRIDGE]]) {
    int lost = lm_round(g->stock[LM_SUGAR] * (0.25 + 0.25 * lm_rnd(&g->seed))); if (lost < 1) lost = 1; if (lost > g->stock[LM_SUGAR]) lost = g->stock[LM_SUGAR];
    uint32_t v = (uint32_t)lm_round((double)g->val[LM_SUGAR] * lost / g->stock[LM_SUGAR]); if (v > g->val[LM_SUGAR]) v = g->val[LM_SUGAR];
    g->val[LM_SUGAR] -= v; g->stock[LM_SUGAR] -= lost; d->ants = (uint16_t)lost; d->waste += v;
  }
}
static LmEvent lm_settle(LmDay *s, LmVisitor v, bool abandoned) {
  LmSave *g = &s->g; LmDaily *d = &s->d; LmEvent ev; memset(&ev, 0, sizeof ev); ev.sat = 255; ev.id = v.id; ev.profile = v.profile; ev.complaint = 255;
  int kind = abandoned ? LM_K_ABANDONED : v.intent == LM_I_RIVAL ? LM_K_RIVAL : v.intent != LM_I_BUY ? (v.intent == LM_I_PRICE ? LM_K_PRICE : LM_K_PASSED) : lm_capacity(s) == 0 ? LM_K_SOLDOUT : LM_K_BOUGHT;
  bool sold = kind == LM_K_BOUGHT;
  if (sold && s->pitcher_cups == 0) lm_make_pitcher(s);
  LmTaste t = lm_taste_t(g->recipe, s->act_temp[lm_period(s, v.id)], v.profile);
  uint32_t sd = (uint32_t)(s->g.seed ^ ((uint32_t)v.id * 0x9e3779b1u)); double td = floor(lm_rnd(&sd) * 101);
  int sat = !sold ? -1 : (td <= t.score ? 100 : 0);
  if (sold) {
    uint8_t ice = g->recipe[2]; d->cost += lm_consume(s, LM_ICE, ice); d->cost += lm_consume(s, LM_CUP, 1);
    s->pitcher_cups--; g->cash += g->price; d->revenue += g->price; d->sold++;
    { int hb = s->traffic ? (int)((v.id - 1) * LM_HOURS / s->traffic) : 0; d->hour[LM_CLAMP(hb, 0, LM_HOURS - 1)]++; }
    d->sat_total += sat; ev.sat = (uint8_t)sat;
    if (sat == 0 && t.ncomp) { ev.complaint = t.comp[0]; d->complaints[t.comp[0]]++; }
  }
  d->visitors++; d->price_rej += kind == LM_K_PRICE; d->passed += kind == LM_K_PASSED; d->sold_out += kind == LM_K_SOLDOUT; d->abandoned += kind == LM_K_ABANDONED; d->rival += kind == LM_K_RIVAL;
  ev.kind = (uint8_t)kind;
  if (d->visitors >= s->traffic) {   // day over
    s->finished = 1; s->pitcher_cups = 0;
    g->lifetime += d->revenue;
    float cnt = d->sold + 0.4f * (d->price_rej + d->rival) + d->sold_out + d->abandoned;   // walk-aways over price weigh less than a bad cup
    if (d->sold > 0 && cnt > 0) {
      float day = (float)d->sat_total / cnt / 100.0f;
      float ns = g->sat[s->loc] * 0.65f + day * 0.35f;
      g->pop[s->loc] = g->pop[s->loc] * 0.8f + ns * 0.2f; g->sat[s->loc] = ns;
      g->rep = LM_CLAMP(g->rep * 0.75f + day * 0.25f, 0.0f, 1.0f);
      for (int i = 0; i < LM_NLOC; i++) if (i != s->loc) g->sat[i] += (ns - g->sat[i]) * 0.05f;   // word gets around
    } else if (cnt > 0) g->rep = LM_CLAMP(g->rep * 0.9f, 0.0f, 1.0f);
    lm_waste(s);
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
      LmWait w = s->wait[i]; int base = s->loc_patience; int pat = lm_round(base * (double)LM_TYPE[w.v.profile].patience / 70) + s->staff_patience; if (pat < 1) pat = 1;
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
static int32_t lm_profit(const LmDay *s) { const LmDaily *d = &s->d; return (int32_t)d->revenue - (int32_t)d->cost - (int32_t)d->rent - (int32_t)d->move - (int32_t)d->wages - (int32_t)d->ads - (int32_t)d->waste - d->fine; }
// commit the finished day -> next morning (ice melts unless refrigerated)
static void lm_next_day(const LmDay *s, LmSave *out) {
  *out = s->g; int keep = out->stock[LM_ICE] * out->up[LM_FRIDGE] / 2;
  uint32_t oldval = out->val[LM_ICE]; int oldpaid = out->stock[LM_ICE] - out->free_ice;
  out->free_ice = (uint16_t)(out->free_ice * out->up[LM_FRIDGE] / 2); int newpaid = keep - out->free_ice;
  out->val[LM_ICE] = oldpaid > 0 && newpaid > 0 ? (uint32_t)lm_round((double)oldval * newpaid / oldpaid) : 0;
  out->stock[LM_ICE] = (uint16_t)keep;
  { int32_t p = lm_profit(s); if (p > out->best_profit) out->best_profit = p; }
  if (!out->won && out->cash >= LM_GOAL) { out->won = 1; if (!out->best_days || out->day < out->best_days) out->best_days = out->day; }
  out->w_lem = s->d.spoiled; out->w_sug = s->d.ants;
  out->ev_res = s->d.inspect == 1 ? 1 : s->d.inspect == 3 ? 2 : s->d.rained_off ? 3 : 0;
  memcpy(out->last_pk, out->cur_pk, sizeof out->last_pk); memset(out->cur_pk, 0, sizeof out->cur_pk);
  if (out->rival_days) out->rival_days--;
  out->day++; out->pend = 0xFF; lm_forecast(out);
}
static uint16_t lm_melted(const LmDay *s) { int keep = s->g.stock[LM_ICE] * s->g.up[LM_FRIDGE] / 2; return (uint16_t)(s->g.stock[LM_ICE] - keep); }
// ---------------- upgrades ----------------
static uint32_t lm_up_price(const LmSave *g, int id) { return id == LM_STAND ? LM_STAND_PRICE[g->up[id] < 3 ? g->up[id] : 2] : LM_UP_PRICE[id][g->up[id] < 2 ? g->up[id] : 1]; }
static bool lm_up_buy(LmSave *g, int id) {
  if (g->up[id] >= LM_UP_MAX[id]) return false; uint32_t p = lm_up_price(g, id); if (g->cash < p) return false;
  g->cash -= p; g->up[id]++; return true;
}
