// Texas Hold'em engine + bot AI. Pure C (no LVGL / Arduino); unit-tested on a PC (tests/pk_test.c).
// Cards 0..51: rank = c % 13 (0 = '2' .. 12 = 'A'), suit = c / 13 (0 spade, 1 heart, 2 diamond, 3 club).
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#ifndef PK_NOW_MS
#include <time.h>
static inline uint32_t pk_host_ms(void) { return (uint32_t)(clock() * 1000.0 / CLOCKS_PER_SEC); }
#define PK_NOW_MS() pk_host_ms()
#endif
#ifndef PK_RND
#define PK_RND() ((uint32_t)rand())
#endif

#define PK_MAXP 4
#define PK_SB 10
#define PK_BB 20
#define PK_START 1000

// ---------------- hand evaluation ----------------
static const char *PK_HAND_NAME[9] = {"High card", "Pair", "Two pair", "Three of a kind", "Straight", "Flush", "Full house", "Four of a kind", "Straight flush"};
static int pk_straight_high(unsigned mask) {   // mask bit r = rank r present (0..12). returns top rank of the best straight or -1 (wheel A-2-3-4-5 -> 3)
  unsigned m = (mask << 1) | ((mask >> 12) & 1);     // bit 0 = ace-low, bit r+1 = rank r
  for (int h = 13; h >= 4; h--) if (((m >> (h - 4)) & 31u) == 31u) return h - 1;
  return -1;
}
static uint32_t pk_pack(int cat, const int *k, int nk) { uint32_t s = (uint32_t)cat << 20; for (int i = 0; i < 5; i++) s |= (uint32_t)(i < nk ? k[i] : 0) << (16 - 4 * i); return s; }
// best 5-card hand out of n (5..7) cards; higher score = better
static uint32_t pk_eval(const uint8_t *c, int n) {
  int cnt[13] = {0}, sc[4] = {0}; unsigned smask[4] = {0}, rmask = 0;
  for (int i = 0; i < n; i++) { int r = c[i] % 13, s = c[i] / 13; cnt[r]++; sc[s]++; smask[s] |= 1u << r; rmask |= 1u << r; }
  int k[5], nk;
  for (int s = 0; s < 4; s++) if (sc[s] >= 5) {
    int h = pk_straight_high(smask[s]);
    if (h >= 0) { k[0] = h; return pk_pack(8, k, 1); }
  }
  int quad = -1, trips[2] = {-1, -1}, pairs[3] = {-1, -1, -1}, nt = 0, np = 0;
  for (int r = 12; r >= 0; r--) {
    if (cnt[r] == 4) quad = r; else if (cnt[r] == 3) { if (nt < 2) trips[nt++] = r; } else if (cnt[r] == 2) { if (np < 3) pairs[np++] = r; }
  }
  if (quad >= 0) { k[0] = quad; nk = 1; for (int r = 12; r >= 0 && nk < 2; r--) if (cnt[r] && r != quad) k[nk++] = r; return pk_pack(7, k, nk); }
  if (nt >= 1 && (nt >= 2 || np >= 1)) { k[0] = trips[0]; k[1] = nt >= 2 ? (np >= 1 && pairs[0] > trips[1] ? pairs[0] : trips[1]) : pairs[0]; return pk_pack(6, k, 2); }
  for (int s = 0; s < 4; s++) if (sc[s] >= 5) { nk = 0; for (int r = 12; r >= 0 && nk < 5; r--) if (smask[s] >> r & 1) k[nk++] = r; return pk_pack(5, k, nk); }
  { int h = pk_straight_high(rmask); if (h >= 0) { k[0] = h; return pk_pack(4, k, 1); } }
  if (nt >= 1) { k[0] = trips[0]; nk = 1; for (int r = 12; r >= 0 && nk < 3; r--) if (cnt[r] && r != trips[0]) k[nk++] = r; return pk_pack(3, k, nk); }
  if (np >= 2) { k[0] = pairs[0]; k[1] = pairs[1]; nk = 2; for (int r = 12; r >= 0 && nk < 3; r--) if (cnt[r] && r != pairs[0] && r != pairs[1]) { k[nk++] = r; break; } return pk_pack(2, k, nk); }
  if (np == 1) { k[0] = pairs[0]; nk = 1; for (int r = 12; r >= 0 && nk < 4; r--) if (cnt[r] && r != pairs[0]) k[nk++] = r; return pk_pack(1, k, nk); }
  nk = 0; for (int r = 12; r >= 0 && nk < 5; r--) if (cnt[r]) k[nk++] = r;
  return pk_pack(0, k, nk);
}
static int pk_cat(uint32_t score) { return (int)(score >> 20); }

// ---------------- preflop strength (Chen formula) ----------------
static float pk_chen(int a, int b) {
  int ra = a % 13, rb = b % 13; if (ra < rb) { int t = ra; ra = rb; rb = t; }
  #define CH(r) ((r) == 12 ? 10.f : (r) == 11 ? 8.f : (r) == 10 ? 7.f : (r) == 9 ? 6.f : ((r) + 2) / 2.f)
  float s = CH(ra);
  if (ra == rb) { s *= 2; if (s < 5) s = 5; }
  else {
    if (a / 13 == b / 13) s += 2;
    int gap = ra - rb - 1; s -= gap == 0 ? 0 : gap == 1 ? 1 : gap == 2 ? 2 : gap == 3 ? 4 : 5;
    if (gap <= 1 && ra < 10) s += 1;
  }
  #undef CH
  return (float)((int)(s + 0.999f));
}

// ---------------- Monte-Carlo equity: share of the pot we win vs nopp random hands ----------------
static float pk_equity(const uint8_t hole[2], const uint8_t *board, int nb, int nopp, int samples, uint32_t budget_ms) {
  if (nopp < 1) return 1.f;
  uint8_t deck[52]; int nd = 0; bool used[52] = {0};
  used[hole[0]] = used[hole[1]] = true; for (int i = 0; i < nb; i++) used[board[i]] = true;
  for (int i = 0; i < 52; i++) if (!used[i]) deck[nd++] = (uint8_t)i;
  int need = nopp * 2 + (5 - nb); uint32_t t0 = PK_NOW_MS(); float win = 0; int done = 0;
  for (int sidx = 0; sidx < samples; sidx++) {
    if ((sidx & 31) == 31 && PK_NOW_MS() - t0 > budget_ms) break;
    for (int i = 0; i < need; i++) { int j = i + (int)(PK_RND() % (uint32_t)(nd - i)); uint8_t t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
    uint8_t seven[7]; seven[0] = hole[0]; seven[1] = hole[1];
    for (int i = 0; i < nb; i++) seven[2 + i] = board[i];
    for (int i = nb; i < 5; i++) seven[2 + i] = deck[nopp * 2 + (i - nb)];
    uint32_t mine = pk_eval(seven, 7); int better = 0, ties = 0;
    for (int o = 0; o < nopp; o++) {
      uint8_t s2[7]; s2[0] = deck[o * 2]; s2[1] = deck[o * 2 + 1]; for (int i = 0; i < 5; i++) s2[2 + i] = seven[2 + i];
      uint32_t th = pk_eval(s2, 7); if (th > mine) { better++; break; } if (th == mine) ties++;
    }
    if (!better) win += 1.f / (1 + ties);
    done++;
  }
  return done ? win / done : 1.f / (nopp + 1);
}

// ---------------- game state ----------------
enum { PK_FOLD = 0, PK_CALL = 1, PK_RAISE = 2 };            // action kinds (PK_CALL = check when nothing to call)
enum { PK_CAUTIOUS = 0, PK_BALANCED = 1, PK_BOLD = 2 };      // bot personalities
typedef struct {
  int chips, bet, tot; bool folded, allin, acted, human; uint8_t hole[2]; int pers; char name[12]; char last[20]; int won;
} PkPlayer;
typedef struct {
  PkPlayer p[PK_MAXP]; int n, dealer, cur, street, nb, cur_bet, min_raise, raises;
  uint8_t board[5], deck[52]; int dpos; bool over, runout, showdown;
  char result[96]; char winhand[24]; int winner;              // result text after a hand
  int difficulty;
} PkGame;

static int pk_pot(const PkGame *g) { int t = 0; for (int i = 0; i < g->n; i++) t += g->p[i].tot; return t; }
static int pk_alive(const PkGame *g) { int a = 0; for (int i = 0; i < g->n; i++) if (!g->p[i].folded) a++; return a; }
static int pk_can_act_n(const PkGame *g) { int a = 0; for (int i = 0; i < g->n; i++) if (!g->p[i].folded && !g->p[i].allin) a++; return a; }
static int pk_to_call(const PkGame *g, int i) { int d = g->cur_bet - g->p[i].bet; if (d > g->p[i].chips) d = g->p[i].chips; return d < 0 ? 0 : d; }
static void pk_shuffle(PkGame *g) { for (int i = 0; i < 52; i++) g->deck[i] = (uint8_t)i; for (int i = 51; i > 0; i--) { int j = (int)(PK_RND() % (uint32_t)(i + 1)); uint8_t t = g->deck[i]; g->deck[i] = g->deck[j]; g->deck[j] = t; } g->dpos = 0; }
static int pk_next(const PkGame *g, int i, bool need_act) {   // next seat clockwise that is in the hand (and can still act)
  for (int k = 1; k <= g->n; k++) { int j = (i + k) % g->n; const PkPlayer *q = &g->p[j]; if (q->chips + q->bet > 0 && !q->folded && (!need_act || !q->allin)) return j; }
  return i;
}
static void pk_post(PkGame *g, int i, int amt) {
  PkPlayer *q = &g->p[i]; if (amt > q->chips) amt = q->chips;
  q->chips -= amt; q->bet += amt; q->tot += amt; if (q->chips == 0) q->allin = true;
}
// seats with chips are dealt in; others sit out (folded). Returns false if fewer than 2 players have chips.
// money text, always with a dollar sign: $20, $1,000, $12,345,678 (v24)
static void pk_money(char *o, size_t n, int v) {
  const char *sg = v < 0 ? "-" : ""; unsigned u = v < 0 ? (unsigned)(-(long)v) : (unsigned)v;
  if (u >= 1000000u) snprintf(o, n, "%s$%u,%03u,%03u", sg, u / 1000000u, (u / 1000u) % 1000u, u % 1000u);
  else if (u >= 1000u) snprintf(o, n, "%s$%u,%03u", sg, u / 1000u, u % 1000u);
  else snprintf(o, n, "%s$%u", sg, u);
}
static bool pk_new_hand(PkGame *g) {
  int with = 0; for (int i = 0; i < g->n; i++) if (g->p[i].chips > 0) with++;
  if (with < 2) return false;
  pk_shuffle(g); g->nb = 0; g->street = 0; g->cur_bet = 0; g->min_raise = PK_BB; g->raises = 0; g->over = false; g->runout = false; g->showdown = false;
  g->result[0] = 0; g->winhand[0] = 0; g->winner = -1;
  for (int i = 0; i < g->n; i++) { PkPlayer *q = &g->p[i]; q->bet = q->tot = 0; q->allin = q->acted = false; q->folded = q->chips <= 0; q->last[0] = 0; q->won = 0; }
  int d = g->dealer; do { d = (d + 1) % g->n; } while (g->p[d].chips <= 0 && d != g->dealer); g->dealer = d;
  for (int i = 0; i < g->n; i++) if (!g->p[i].folded) { g->p[i].hole[0] = g->deck[g->dpos++]; g->p[i].hole[1] = g->deck[g->dpos++]; }
  int sb, bb;
  if (with == 2) { sb = d; bb = pk_next(g, d, false); }     // heads-up: dealer posts the small blind
  else { sb = pk_next(g, d, false); bb = pk_next(g, sb, false); }
  pk_post(g, sb, PK_SB); pk_post(g, bb, PK_BB); g->cur_bet = PK_BB;
  { char m[16]; pk_money(m, sizeof m, g->p[sb].bet); snprintf(g->p[sb].last, sizeof g->p[sb].last, "SB %s", m); pk_money(m, sizeof m, g->p[bb].bet); snprintf(g->p[bb].last, sizeof g->p[bb].last, "BB %s", m); }
  g->cur = pk_next(g, bb, true);
  return true;
}
static bool pk_round_done(const PkGame *g) {
  int ca = pk_can_act_n(g);
  if (pk_alive(g) <= 1) return true;
  if (ca == 0) return true;
  if (ca == 1) { for (int i = 0; i < g->n; i++) if (!g->p[i].folded && !g->p[i].allin) return g->p[i].bet >= g->cur_bet; }
  for (int i = 0; i < g->n; i++) { const PkPlayer *q = &g->p[i]; if (!q->folded && !q->allin && (!q->acted || q->bet != g->cur_bet)) return false; }
  return true;
}
static int pk_min_raise_to(const PkGame *g) { return g->cur_bet + g->min_raise; }
// legal "raise to" total for player i clamped to what he can afford; returns 0 if he cannot raise at all
static int pk_clamp_raise(const PkGame *g, int i, int to) {
  const PkPlayer *q = &g->p[i]; int maxto = q->bet + q->chips;
  if (maxto <= g->cur_bet) return 0;
  int mn = pk_min_raise_to(g); if (mn > maxto) mn = maxto;
  if (to < mn) to = mn; if (to > maxto) to = maxto; return to;
}
static int pk_size_raise(const PkGame *g, int i, int pct) {   // raise-to for pct of the pot (after calling), e.g. 50, 100
  int call = g->cur_bet - g->p[i].bet; int pot = pk_pot(g) + call;
  return pk_clamp_raise(g, i, g->cur_bet + pot * pct / 100);
}
static void pk_deal_street(PkGame *g) {
  int add = g->street == 1 ? 3 : 1; g->dpos++;               // burn
  for (int k = 0; k < add; k++) g->board[g->nb++] = g->deck[g->dpos++];
}
static void pk_showdown(PkGame *g) {
  g->over = true; g->showdown = pk_alive(g) > 1; g->cur = -1;
  uint32_t score[PK_MAXP] = {0};
  if (g->showdown) for (int i = 0; i < g->n; i++) if (!g->p[i].folded) {
    uint8_t c[7]; c[0] = g->p[i].hole[0]; c[1] = g->p[i].hole[1]; for (int k = 0; k < g->nb; k++) c[2 + k] = g->board[k];
    score[i] = pk_eval(c, 2 + g->nb);
  }
  // side pots by contribution level of the players still in
  int levels[PK_MAXP], nl = 0;
  for (int i = 0; i < g->n; i++) if (!g->p[i].folded && g->p[i].tot > 0) { int v = g->p[i].tot, f = 0; for (int k = 0; k < nl; k++) if (levels[k] == v) f = 1; if (!f) levels[nl++] = v; }
  for (int a = 0; a < nl; a++) for (int b = a + 1; b < nl; b++) if (levels[b] < levels[a]) { int t = levels[a]; levels[a] = levels[b]; levels[b] = t; }
  int prev = 0, main_winner = -1; uint32_t main_score = 0;
  for (int L = 0; L < nl; L++) {
    int lv = levels[L], pot = 0;
    for (int i = 0; i < g->n; i++) { int a = g->p[i].tot < lv ? g->p[i].tot : lv, b = g->p[i].tot < prev ? g->p[i].tot : prev; pot += a - b; }
    if (L == nl - 1) for (int i = 0; i < g->n; i++) if (g->p[i].tot > lv) pot += g->p[i].tot - lv;   // chips of players who folded after betting more
    int w[PK_MAXP], nw = 0; uint32_t best = 0; bool first = true;
    for (int i = 0; i < g->n; i++) if (!g->p[i].folded && g->p[i].tot >= lv) {
      if (first || score[i] > best) { best = score[i]; nw = 0; first = false; }
      if (score[i] == best) w[nw++] = i;
    }
    if (nw == 0) continue;
    int share = pot / nw, rem = pot - share * nw;
    for (int k = 0; k < nw; k++) { int amt = share + (k == 0 ? rem : 0); g->p[w[k]].chips += amt; g->p[w[k]].won += amt; }
    if (L == 0 || main_winner < 0) { main_winner = w[0]; main_score = best; }
    prev = lv;
  }
  // result text: the biggest winner of the hand
  int bw = -1; for (int i = 0; i < g->n; i++) if (g->p[i].won > 0 && (bw < 0 || g->p[i].won > g->p[bw].won)) bw = i;
  if (bw < 0) bw = main_winner;
  g->winner = bw;
  if (bw >= 0) {
    char m[16]; pk_money(m, sizeof m, g->p[bw].won);
    if (g->showdown) { snprintf(g->winhand, sizeof g->winhand, "%s", PK_HAND_NAME[pk_cat(score[bw])]); snprintf(g->result, sizeof g->result, "%s wins %s with %s", g->p[bw].human ? "You" : g->p[bw].name, m, g->winhand); }
    else snprintf(g->result, sizeof g->result, "%s wins %s", g->p[bw].human ? "You" : g->p[bw].name, m);
  }
  (void)main_score;
  for (int i = 0; i < g->n; i++) { g->p[i].bet = 0; }
}
// move on after a betting round (also called by the UI to run out the board when everyone is all-in)
static void pk_end_round(PkGame *g) {
  if (g->over) return;
  if (pk_alive(g) <= 1 || g->street >= 3) { pk_showdown(g); return; }
  g->street++; pk_deal_street(g);
  for (int i = 0; i < g->n; i++) { g->p[i].bet = 0; g->p[i].acted = false; if (!g->p[i].folded && !g->p[i].allin) g->p[i].last[0] = 0; }
  g->cur_bet = 0; g->min_raise = PK_BB; g->raises = 0;
  g->runout = pk_can_act_n(g) <= 1;
  g->cur = pk_next(g, g->dealer, true);
}
// apply an action for player i (must be g->cur). amount = raise-to total for PK_RAISE.
static void pk_act(PkGame *g, int i, int kind, int amount) {
  PkPlayer *q = &g->p[i];
  if (kind == PK_FOLD) { q->folded = true; snprintf(q->last, sizeof q->last, "Fold"); }
  else if (kind == PK_RAISE && pk_clamp_raise(g, i, amount) > 0) {
    int to = pk_clamp_raise(g, i, amount), add = to - q->bet; int old = g->cur_bet;
    pk_post(g, i, add);
    if (to - old >= g->min_raise) { g->min_raise = to - old; for (int k = 0; k < g->n; k++) if (k != i) g->p[k].acted = false; }   // full raise reopens the action
    g->cur_bet = to; g->raises++;
    char m[16]; pk_money(m, sizeof m, q->bet);
    if (q->allin) snprintf(q->last, sizeof q->last, "All-in %s", m); else snprintf(q->last, sizeof q->last, "%s %s", old ? "Raise" : "Bet", m);
  } else {
    int c = pk_to_call(g, i); pk_post(g, i, c);
    char m[16]; pk_money(m, sizeof m, q->allin ? q->bet : c);
    if (c == 0) snprintf(q->last, sizeof q->last, "Check"); else if (q->allin) snprintf(q->last, sizeof q->last, "All-in %s", m); else snprintf(q->last, sizeof q->last, "Call %s", m);
  }
  q->acted = true;
  if (pk_alive(g) <= 1) { pk_showdown(g); return; }
  if (pk_round_done(g)) { pk_end_round(g); return; }
  g->cur = pk_next(g, i, true);
}

// ---------------- bots ----------------
typedef struct { float margin, raise_rel, aggr, bluff; } PkPers;
static const PkPers PK_PERS[3] = { {0.07f, 1.90f, 0.35f, 0.03f}, {0.03f, 1.60f, 0.55f, 0.08f}, {-0.04f, 1.30f, 0.80f, 0.16f} };
static float pk_rf(void) { return (PK_RND() % 10000) / 10000.f; }
// Decide for bot i. Returns kind, sets *amount for raises. difficulty 0 easy / 1 normal / 2 hard.
static int pk_bot_decide(const PkGame *g, int i, int difficulty, int *amount, float *eq_out) {
  const PkPlayer *q = &g->p[i]; const PkPers *ps = &PK_PERS[q->pers];
  int nopp = 0; for (int k = 0; k < g->n; k++) if (k != i && !g->p[k].folded) nopp++;
  if (nopp < 1) nopp = 1;
  int call = pk_to_call(g, i), pot = pk_pot(g);
  float chen = pk_chen(q->hole[0], q->hole[1]);
  float rel = 0.45f + 0.115f * chen; if (rel < 0.3f) rel = 0.3f; if (rel > 2.6f) rel = 2.6f;
  float e_pre = rel / (nopp + 1); if (e_pre > 0.95f) e_pre = 0.95f;
  float e;
  if (g->street == 0) {
    e = e_pre;
    if (difficulty == 2) e = 0.5f * e_pre + 0.5f * pk_equity(q->hole, g->board, 0, nopp, 400, 60);
    else if (difficulty == 1) e = 0.7f * e_pre + 0.3f * pk_equity(q->hole, g->board, 0, nopp, 150, 40);
  } else if (difficulty == 0) {                                  // easy: only looks at the made hand
    uint8_t c[7]; c[0] = q->hole[0]; c[1] = q->hole[1]; for (int k = 0; k < g->nb; k++) c[2 + k] = g->board[k];
    static const float tab[9] = {0.12f, 0.34f, 0.58f, 0.68f, 0.76f, 0.80f, 0.90f, 0.96f, 0.99f};
    e = tab[pk_cat(pk_eval(c, 2 + g->nb))]; e = e / (1.f + 0.25f * (nopp - 1));
  } else e = pk_equity(q->hole, g->board, g->nb, nopp, difficulty == 2 ? 900 : 250, 60);
  float noise = difficulty == 0 ? 0.14f : difficulty == 1 ? 0.05f : 0.015f;
  e += (pk_rf() * 2 - 1) * noise; if (e < 0) e = 0; if (e > 1) e = 1;
  if (eq_out) *eq_out = e;
  float r = e * (nopp + 1);                                         // strength relative to a fair share
  float margin = ps->margin + (difficulty == 0 ? -0.08f : 0.f);
  float aggr = ps->aggr * (difficulty == 0 ? 0.7f : 1.f), bluff = ps->bluff * (difficulty == 0 ? 0.5f : difficulty == 2 ? 1.2f : 1.f);
  int stack = q->chips + q->bet; *amount = 0;
  bool can_raise = pk_clamp_raise(g, i, pk_min_raise_to(g)) > 0 && g->raises < 4;
  int pct = r > ps->raise_rel + 0.5f ? 100 : (pk_rf() < 0.5f ? 50 : 75);
  if (call == 0) {
    if (can_raise && r >= ps->raise_rel && pk_rf() < aggr && !(r > 2.4f && pk_rf() < 0.12f)) { *amount = pk_size_raise(g, i, pct); return PK_RAISE; }
    if (can_raise && g->street > 0 && r < 0.95f && nopp <= 2 && pk_rf() < bluff) { *amount = pk_size_raise(g, i, 40); return PK_RAISE; }   // bluff
    if (can_raise && g->street == 0 && r >= ps->raise_rel * 0.9f && pk_rf() < aggr) { *amount = pk_clamp_raise(g, i, PK_BB * (2 + (int)(PK_RND() % 2))); return PK_RAISE; }
    return PK_CALL;
  }
  float req = (float)call / (float)(pot + call);
  bool cheap = call * 12 <= stack;                                   // a small price relative to the stack
  if (e >= req + margin || (cheap && e >= req * 0.8f && ps->margin < 0.05f && difficulty < 2)) {
    if (can_raise && r >= ps->raise_rel + 0.15f && pk_rf() < aggr) {
      int to = g->street == 0 ? g->cur_bet * (2 + (int)(PK_RND() % 2)) + PK_BB : 0;
      *amount = g->street == 0 && r < ps->raise_rel + 0.8f ? pk_clamp_raise(g, i, to) : pk_size_raise(g, i, pct); return PK_RAISE;
    }
    return PK_CALL;
  }
  if (can_raise && g->street > 0 && r > 0.8f && call * 3 <= pot && pk_rf() < bluff * 0.5f) { *amount = pk_size_raise(g, i, 100); return PK_RAISE; }   // rare bluff-raise
  return PK_FOLD;
}
static const char *pk_rank_str(int c) { static const char *R[13] = {"2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"}; return R[c % 13]; }
