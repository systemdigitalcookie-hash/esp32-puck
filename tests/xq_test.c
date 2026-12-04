#include <stdio.h>
#include "../sketch-ota/puck_ota/xq_logic.h"
static long perft(XqPos *p, int d) {
  if (d == 0) return 1; uint16_t mv[XQ_MAXM]; int n = xq_legal(p, mv); if (d == 1) return n; long t = 0;
  for (int i = 0; i < n; i++) { int8_t c = xq_make(p, mv[i]); t += perft(p, d - 1); xq_unmake(p, mv[i], c); } return t;
}
int main() {
  XqPos p; xq_init(&p);
  long exp[5] = {1, 44, 1920, 79666, 3290240}; int bad = 0;
  for (int d = 1; d <= 4; d++) { long r = perft(&p, d); printf("perft(%d)=%ld expected %ld %s\n", d, r, exp[d], r == exp[d] ? "OK" : "FAIL"); if (r != exp[d]) bad++; }
  for (int diff = 0; diff < 3; diff++) {
    XqPos q; xq_init(&q); volatile bool cancel = false; uint32_t t0 = XQ_NOW_MS(); int d; uint32_t nodes;
    uint16_t m = xq_ai_move(&q, diff, &cancel, &d, &nodes);
    printf("diff %d: move %d->%d depth %d nodes %u in %u ms\n", diff, m >> 8, m & 255, d, nodes, XQ_NOW_MS() - t0);
  }
  // self-play: hard vs normal until the end (max 200 plies), check legality + end detection
  { XqPos q; xq_init(&q); int ply = 0; volatile bool cancel = false;
    for (; ply < 300; ply++) {
      int es = xq_end_state(&q); if (es) { printf("game over after %d plies: side %d to move, state %d\n", ply, q.stm, es); break; }
      uint16_t m = xq_ai_move(&q, q.stm > 0 ? 1 : 0, &cancel, NULL, NULL);
      if (!xq_is_legal(&q, m >> 8, m & 255)) { printf("ILLEGAL MOVE from AI\n"); bad++; break; }
      xq_make(&q, m);
    }
    if (ply == 300) printf("self-play: no end in 300 plies\n"); }
  // a few hand-made positions: flying general, cannon screen, horse leg, elephant eye/river, checkmate
  { XqPos q; memset(&q, 0, sizeof q); q.b[4] = -XQ_K; q.b[85] = XQ_K; q.stm = 1; xq_find_kings(&q);      // kings on file 4 facing? red king at row9 col4
    q.b[85] = 0; q.b[9*9+4] = XQ_K; xq_find_kings(&q);
    printf("kings facing: red in_check=%d (expect 1)\n", xq_in_check(&q, 1));
    q.b[6*9+4] = XQ_P; printf("with a pawn between: in_check=%d (expect 0)\n", xq_in_check(&q, 1)); if (xq_in_check(&q,1)) bad++;
    uint16_t mv[XQ_MAXM]; // pinned pawn: moving sideways off the file would expose flying general
    q.b[6*9+4] = XQ_R; q.b[6*9+4]=XQ_R; int n = xq_legal(&q, mv); int off = 0; for (int i = 0; i < n; i++) if ((mv[i] >> 8) == 6*9+4 && (mv[i] & 255) % 9 != 4) off++;
    printf("pinned rook sideways moves: %d (expect 0)\n", off); if (off) bad++; }
  printf(bad ? "FAILURES\n" : "ALL OK\n"); return bad;
}
