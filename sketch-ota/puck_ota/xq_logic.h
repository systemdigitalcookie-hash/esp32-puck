// Xiangqi (Chinese chess) rules + alpha-beta AI. Pure C++ (no LVGL / Arduino), so it is unit-tested on a PC (tests/xq_test.cpp: perft).
// Board: 9 columns x 10 rows, index = row*9 + col, row 0 = top (Black side), row 9 = bottom (Red side, the player).
// Piece codes: Red = +1..+7, Black = -1..-7: 1 King(帥/將) 2 Advisor(仕/士) 3 Elephant(相/象) 4 Horse(傌/馬) 5 Rook(俥/車) 6 Cannon(炮/砲) 7 Pawn(兵/卒)
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#ifndef XQ_NOW_MS
#include <time.h>
static inline uint32_t xq_host_ms() { return (uint32_t)(clock() * 1000.0 / CLOCKS_PER_SEC); }
#define XQ_NOW_MS() xq_host_ms()
#endif
#ifndef XQ_YIELD
#define XQ_YIELD()
#endif
#ifndef XQ_RND
#define XQ_RND() ((uint32_t)rand())
#endif

enum { XQ_K = 1, XQ_A, XQ_E, XQ_H, XQ_R, XQ_C, XQ_P };
#define XQ_MAXM 128
#define XQ_MATE 30000
typedef struct { int8_t b[90]; int8_t stm; uint8_t ksq[2]; } XqPos;   // stm: +1 Red to move, -1 Black; ksq[0]=Red king, ksq[1]=Black king
typedef struct { uint8_t from, to; int8_t cap; } XqHist;
#define XQ_MV(f, t) ((uint16_t)(((f) << 8) | (t)))

static void xq_init(XqPos *p) {
  static const int8_t back[9] = {XQ_R, XQ_H, XQ_E, XQ_A, XQ_K, XQ_A, XQ_E, XQ_H, XQ_R};
  memset(p, 0, sizeof *p);
  for (int c = 0; c < 9; c++) { p->b[c] = -back[c]; p->b[81 + c] = back[c]; }
  p->b[2 * 9 + 1] = p->b[2 * 9 + 7] = -XQ_C; p->b[7 * 9 + 1] = p->b[7 * 9 + 7] = XQ_C;
  for (int c = 0; c < 9; c += 2) { p->b[3 * 9 + c] = -XQ_P; p->b[6 * 9 + c] = XQ_P; }
  p->stm = 1; p->ksq[0] = 9 * 9 + 4; p->ksq[1] = 4;
}
static void xq_find_kings(XqPos *p) { p->ksq[0] = p->ksq[1] = 255; for (int i = 0; i < 90; i++) { if (p->b[i] == XQ_K) p->ksq[0] = i; else if (p->b[i] == -XQ_K) p->ksq[1] = i; } }

static inline int xq_in_palace(int side, int r, int c) { return c >= 3 && c <= 5 && (side > 0 ? (r >= 7 && r <= 9) : (r >= 0 && r <= 2)); }

// pseudo-legal moves for the side to move (does not test own king safety). caps_only: captures only (for quiescence)
static int xq_gen(const XqPos *p, uint16_t *mv, bool caps_only) {
  int n = 0; const int s = p->stm;
#define XQ_ADD(to) do { int8_t _v = p->b[to]; if (_v == 0) { if (!caps_only) mv[n++] = XQ_MV(i, to); } else if ((_v > 0) != (s > 0)) mv[n++] = XQ_MV(i, to); } while (0)
  static const int8_t od[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  static const int8_t dd[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
  static const int8_t hd[8][4] = {{-2, -1, -1, 0}, {-2, 1, -1, 0}, {2, -1, 1, 0}, {2, 1, 1, 0}, {-1, -2, 0, -1}, {1, -2, 0, -1}, {-1, 2, 0, 1}, {1, 2, 0, 1}};
  for (int i = 0; i < 90; i++) {
    int v = p->b[i]; if (!v || (v > 0) != (s > 0)) continue;
    int r = i / 9, c = i % 9, t = v > 0 ? v : -v;
    switch (t) {
      case XQ_K: for (int d = 0; d < 4; d++) { int nr = r + od[d][0], nc = c + od[d][1]; if (xq_in_palace(s, nr, nc)) XQ_ADD(nr * 9 + nc); } break;
      case XQ_A: for (int d = 0; d < 4; d++) { int nr = r + dd[d][0], nc = c + dd[d][1]; if (xq_in_palace(s, nr, nc)) XQ_ADD(nr * 9 + nc); } break;
      case XQ_E: for (int d = 0; d < 4; d++) {
          int nr = r + 2 * dd[d][0], nc = c + 2 * dd[d][1];
          if (nr < 0 || nr > 9 || nc < 0 || nc > 8) continue;
          if (s > 0 ? nr < 5 : nr > 4) continue;                                  // cannot cross the river
          if (p->b[(r + dd[d][0]) * 9 + c + dd[d][1]]) continue;                  // elephant eye blocked
          XQ_ADD(nr * 9 + nc);
        } break;
      case XQ_H: for (int d = 0; d < 8; d++) {
          int nr = r + hd[d][0], nc = c + hd[d][1];
          if (nr < 0 || nr > 9 || nc < 0 || nc > 8) continue;
          if (p->b[(r + hd[d][2]) * 9 + c + hd[d][3]]) continue;                  // horse leg blocked
          XQ_ADD(nr * 9 + nc);
        } break;
      case XQ_R: for (int d = 0; d < 4; d++) {
          int nr = r + od[d][0], nc = c + od[d][1];
          while (nr >= 0 && nr <= 9 && nc >= 0 && nc <= 8) {
            int to = nr * 9 + nc; int8_t q = p->b[to];
            if (!q) { if (!caps_only) mv[n++] = XQ_MV(i, to); }
            else { if ((q > 0) != (s > 0)) mv[n++] = XQ_MV(i, to); break; }
            nr += od[d][0]; nc += od[d][1];
          }
        } break;
      case XQ_C: for (int d = 0; d < 4; d++) {
          int nr = r + od[d][0], nc = c + od[d][1]; bool screen = false;
          while (nr >= 0 && nr <= 9 && nc >= 0 && nc <= 8) {
            int to = nr * 9 + nc; int8_t q = p->b[to];
            if (!screen) { if (!q) { if (!caps_only) mv[n++] = XQ_MV(i, to); } else screen = true; }
            else if (q) { if ((q > 0) != (s > 0)) mv[n++] = XQ_MV(i, to); break; }
            nr += od[d][0]; nc += od[d][1];
          }
        } break;
      case XQ_P: {
          int fr = s > 0 ? -1 : 1, nr = r + fr;
          if (nr >= 0 && nr <= 9) XQ_ADD(nr * 9 + c);
          bool crossed = s > 0 ? r <= 4 : r >= 5;
          if (crossed) { if (c > 0) XQ_ADD(r * 9 + c - 1); if (c < 8) XQ_ADD(r * 9 + c + 1); }
        } break;
    }
  }
#undef XQ_ADD
  return n;
}

// is `side`'s king attacked? (includes the flying-general rule: facing kings with nothing between count as an attack)
static bool xq_in_check(const XqPos *p, int side) {
  int k = p->ksq[side > 0 ? 0 : 1]; if (k > 89) return true;
  int kr = k / 9, kc = k % 9, en = -side;
  static const int8_t od[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  for (int d = 0; d < 4; d++) {
    int r = kr + od[d][0], c = kc + od[d][1], screens = 0;
    while (r >= 0 && r <= 9 && c >= 0 && c <= 8) {
      int8_t v = p->b[r * 9 + c];
      if (v) {
        if (screens == 0) { if (v == en * XQ_R || v == en * XQ_K) return true; screens = 1; }
        else { if (v == en * XQ_C) return true; break; }
      }
      r += od[d][0]; c += od[d][1];
    }
  }
  static const int8_t kn[8][2] = {{-2, -1}, {-2, 1}, {2, -1}, {2, 1}, {-1, -2}, {1, -2}, {-1, 2}, {1, 2}};
  for (int j = 0; j < 8; j++) {
    int hr = kr + kn[j][0], hc = kc + kn[j][1];
    if (hr < 0 || hr > 9 || hc < 0 || hc > 8 || p->b[hr * 9 + hc] != en * XQ_H) continue;
    int lr = hr, lc = hc;
    if (kn[j][0] == -2 || kn[j][0] == 2) lr = hr - kn[j][0] / 2; else lc = hc - kn[j][1] / 2;   // leg square next to the horse, towards the king
    if (!p->b[lr * 9 + lc]) return true;
  }
  int fe = en > 0 ? -1 : 1;                                   // forward row step of an enemy pawn
  int pr = kr - fe; if (pr >= 0 && pr <= 9 && p->b[pr * 9 + kc] == en * XQ_P) return true;
  for (int dc = -1; dc <= 1; dc += 2) {
    int pc = kc + dc; if (pc < 0 || pc > 8 || p->b[kr * 9 + pc] != en * XQ_P) continue;
    if (en > 0 ? kr <= 4 : kr >= 5) return true;              // sideways attack only after the pawn crossed the river
  }
  return false;
}

static inline int8_t xq_make(XqPos *p, uint16_t m) {
  int f = m >> 8, t = m & 255; int8_t cap = p->b[t], v = p->b[f];
  p->b[t] = v; p->b[f] = 0; p->stm = -p->stm;
  if (v == XQ_K) p->ksq[0] = t; else if (v == -XQ_K) p->ksq[1] = t;
  return cap;
}
static inline void xq_unmake(XqPos *p, uint16_t m, int8_t cap) {
  int f = m >> 8, t = m & 255; int8_t v = p->b[t];
  p->b[f] = v; p->b[t] = cap; p->stm = -p->stm;
  if (v == XQ_K) p->ksq[0] = f; else if (v == -XQ_K) p->ksq[1] = f;
}
// fully legal moves (own king never left in check, flying general respected)
static int xq_legal(XqPos *p, uint16_t *out) {
  uint16_t tmp[XQ_MAXM]; int n = xq_gen(p, tmp, false), k = 0; int s = p->stm;
  for (int i = 0; i < n; i++) { int8_t cap = xq_make(p, tmp[i]); bool bad = xq_in_check(p, s); xq_unmake(p, tmp[i], cap); if (!bad) out[k++] = tmp[i]; }
  return k;
}
static bool xq_is_legal(XqPos *p, int from, int to) {
  uint16_t mv[XQ_MAXM]; int n = xq_legal(p, mv);
  for (int i = 0; i < n; i++) if (mv[i] == XQ_MV(from, to)) return true;
  return false;
}
// 0 playing, 1 side to move is checkmated (in check, no moves), 2 side to move is stalemated (no moves, not in check; a loss in xiangqi)
static int xq_end_state(XqPos *p) {
  uint16_t mv[XQ_MAXM]; if (xq_legal(p, mv) > 0) return 0;
  return xq_in_check(p, p->stm) ? 1 : 2;
}
static uint32_t xq_hash(const XqPos *p) { uint32_t h = 2166136261u; for (int i = 0; i < 90; i++) { h ^= (uint8_t)p->b[i]; h *= 16777619u; } h ^= (uint8_t)p->stm; h *= 16777619u; return h; }

// ---------------- evaluation + search ----------------
static const int XQ_VAL[8] = {0, 10000, 20, 20, 42, 92, 46, 10};
static int xq_eval(const XqPos *p) {   // score for the side to move
  int sc = 0;
  for (int i = 0; i < 90; i++) {
    int v = p->b[i]; if (!v) continue;
    int s = v > 0 ? 1 : -1, t = v > 0 ? v : -v, r = i / 9, c = i % 9, val = XQ_VAL[t];
    int rr = s > 0 ? r : 9 - r;                       // rank from the owner's side: 9 = own back row, 0 = far end
    int cc = c < 4 ? c : 8 - c;                       // 0 edge .. 4 centre
    switch (t) {
      case XQ_P: if (rr <= 4) val += 12 + (4 - rr) * 3 + (cc >= 2 ? 3 : 0); break;
      case XQ_H: val += cc * 2 + (rr <= 7 ? 4 : 0); break;
      case XQ_R: val += (rr <= 8 ? 4 : 0) + (cc >= 3 ? 2 : 0); break;
      case XQ_C: val += (cc == 4 ? 6 : 0) + (rr == 9 ? -4 : 0); break;
      case XQ_E: case XQ_A: val += (cc == 4 || (t == XQ_E && c == 2) || (t == XQ_E && c == 6)) ? 2 : 0; break;
    }
    sc += s * val;
  }
  return p->stm > 0 ? sc : -sc;
}

typedef struct {
  uint32_t t0, limit_ms, nodes; bool abort; XqPos *pos;
  uint16_t (*mv)[XQ_MAXM]; int16_t (*sc)[XQ_MAXM];     // [XQ_PLY][XQ_MAXM] per-ply move lists (heap, so deep search does not eat the task stack)
  volatile bool *cancel;
} XqSearch;
#define XQ_PLY 24

static inline bool xq_tick(XqSearch *s) {
  if ((++s->nodes & 4095) == 0) {
    XQ_YIELD();
    if (XQ_NOW_MS() - s->t0 > s->limit_ms || (s->cancel && *s->cancel)) s->abort = true;
  }
  return s->abort;
}
static void xq_order(XqSearch *s, int ply, int n, uint16_t first) {   // captures first (MVV-LVA), previous best move first
  XqPos *p = s->pos; uint16_t *m = s->mv[ply]; int16_t *sc = s->sc[ply];
  for (int i = 0; i < n; i++) {
    int8_t cap = p->b[m[i] & 255]; int8_t mover = p->b[m[i] >> 8];
    sc[i] = cap ? (int16_t)(XQ_VAL[cap > 0 ? cap : -cap] * 8 - XQ_VAL[mover > 0 ? mover : -mover] / 10 + 1000) : 0;
    if (m[i] == first) sc[i] = 30000;
  }
}
static inline void xq_pick(XqSearch *s, int ply, int i, int n) {
  uint16_t *m = s->mv[ply]; int16_t *sc = s->sc[ply]; int b = i;
  for (int j = i + 1; j < n; j++) if (sc[j] > sc[b]) b = j;
  if (b != i) { uint16_t tm = m[i]; m[i] = m[b]; m[b] = tm; int16_t ts = sc[i]; sc[i] = sc[b]; sc[b] = ts; }
}
static int xq_qs(XqSearch *s, int ply, int alpha, int beta, int qd) {
  if (xq_tick(s)) return 0;
  XqPos *p = s->pos; int side = p->stm;
  int stand = xq_eval(p);
  if (qd <= 0 || ply >= XQ_PLY - 1) return stand;
  if (stand >= beta) return stand;
  if (stand > alpha) alpha = stand;
  int n = xq_gen(p, s->mv[ply], true); xq_order(s, ply, n, 0);
  for (int i = 0; i < n; i++) {
    xq_pick(s, ply, i, n);
    uint16_t m = s->mv[ply][i]; int8_t cap = xq_make(p, m);
    if (xq_in_check(p, side)) { xq_unmake(p, m, cap); continue; }
    int v = -xq_qs(s, ply + 1, -beta, -alpha, qd - 1);
    xq_unmake(p, m, cap);
    if (s->abort) return 0;
    if (v >= beta) return v;
    if (v > alpha) alpha = v;
  }
  return alpha;
}
static int xq_search(XqSearch *s, int depth, int ply, int alpha, int beta) {
  if (xq_tick(s)) return 0;
  if (depth <= 0) return xq_qs(s, ply, alpha, beta, 5);
  XqPos *p = s->pos; int side = p->stm;
  int n = xq_gen(p, s->mv[ply], false); xq_order(s, ply, n, 0);
  int legal = 0, best = -XQ_MATE;
  for (int i = 0; i < n; i++) {
    xq_pick(s, ply, i, n);
    uint16_t m = s->mv[ply][i]; int8_t cap = xq_make(p, m);
    if (xq_in_check(p, side)) { xq_unmake(p, m, cap); continue; }
    legal++;
    int v = -xq_search(s, depth - 1, ply + 1, -beta, -alpha);
    xq_unmake(p, m, cap);
    if (s->abort) return 0;
    if (v > best) best = v;
    if (v > alpha) alpha = v;
    if (alpha >= beta) break;
  }
  if (!legal) return -XQ_MATE + ply;                         // no legal move = loss (checkmate or stalemate)
  return best;
}
// difficulty 0 easy / 1 normal / 2 hard. Returns the chosen move (0xFFFF if the side to move has no legal move).
static uint16_t xq_ai_move(const XqPos *root, int difficulty, volatile bool *cancel, int *depth_out, uint32_t *nodes_out) {
  XqPos pos = *root; XqSearch s; memset(&s, 0, sizeof s);
  s.mv = (uint16_t (*)[XQ_MAXM])malloc(sizeof(uint16_t) * XQ_MAXM * XQ_PLY);
  s.sc = (int16_t (*)[XQ_MAXM])malloc(sizeof(int16_t) * XQ_MAXM * XQ_PLY);
  if (!s.mv || !s.sc) { free(s.mv); free(s.sc); return 0xFFFF; }
  s.pos = &pos; s.cancel = cancel; s.t0 = XQ_NOW_MS();
  static const uint32_t LIMIT[3] = {300, 650, 1000}; static const int MAXD[3] = {1, 5, 8};
  s.limit_ms = LIMIT[difficulty];
  uint16_t rootm[XQ_MAXM]; int rn = xq_legal(&pos, rootm);
  uint16_t best = rn ? rootm[0] : 0xFFFF; int done_depth = 0;
  if (rn > 1) {
    int16_t rs[XQ_MAXM];
    if (difficulty == 0) {                          // easy: one ply + capture search, with random noise so it misses things and varies
      for (int i = 0; i < rn; i++) {
        int8_t cap = xq_make(&pos, rootm[i]);
        rs[i] = (int16_t)(-xq_qs(&s, 0, -XQ_MATE, XQ_MATE, 3) + (int)(XQ_RND() % 90) - 45);
        xq_unmake(&pos, rootm[i], cap);
      }
      int b = 0; for (int i = 1; i < rn; i++) if (rs[i] > rs[b]) b = i;
      best = rootm[b]; done_depth = 1;
    } else {
      for (int i = 0; i < rn; i++) rs[i] = 0;
      for (int d = 1; d <= MAXD[difficulty]; d++) {
        int alpha = -XQ_MATE, bestv = -XQ_MATE; uint16_t bm = rootm[0]; int nb = 0;
        // root: previous best first
        for (int i = 1; i < rn; i++) if (rootm[i] == best) { uint16_t t = rootm[0]; rootm[0] = rootm[i]; rootm[i] = t; break; }
        for (int i = 0; i < rn; i++) {
          int8_t cap = xq_make(&pos, rootm[i]);
          int v = -xq_search(&s, d - 1, 1, -XQ_MATE, -alpha);
          xq_unmake(&pos, rootm[i], cap);
          if (s.abort) break;
          if (v > bestv) { bestv = v; bm = rootm[i]; nb = 1; if (v > alpha) alpha = v; }
          else if (v == bestv && v > alpha - 1 && (XQ_RND() % (++nb)) == 0 && difficulty == 1) bm = rootm[i];   // normal: vary between equal moves
        }
        if (s.abort) break;
        best = bm; done_depth = d;
        if (bestv > XQ_MATE - 50) break;             // forced win found
        if (XQ_NOW_MS() - s.t0 > s.limit_ms / 2) break;   // next iteration would not finish
      }
    }
  }
  if (depth_out) *depth_out = done_depth; if (nodes_out) *nodes_out = s.nodes;
  free(s.mv); free(s.sc);
  return best;
}
