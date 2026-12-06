// Host test for playlist.h:  gcc -O2 -std=gnu11 -Wall tests/playlist_test.c -o /tmp/playlist_test && /tmp/playlist_test
#include <stdio.h>
#include <string.h>
#include "../sketch-ota/puck_ota/playlist.h"
static int bad = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s (line %d)\n", m, __LINE__); bad++; } } while (0)
static bool is_perm(const Playlist *p) { bool seen[PL_MAX] = {0}; for (int i = 0; i < p->n; i++) { if (p->order[i] >= p->n || seen[p->order[i]]) return false; seen[p->order[i]] = true; } return true; }
int main(void) {
  { Playlist p = {0}; pl_reset(&p, 0, 0, 0); CHECK(pl_cur(&p) == -1 && pl_next(&p, true) == -1 && pl_next(&p, false) == -1 && pl_prev(&p) == -1, "empty list"); pl_set_shuffle(&p, true); CHECK(pl_cur(&p) == -1, "empty shuffle"); }
  { Playlist p = {0}; pl_reset(&p, 1, 0, 0); CHECK(pl_cur(&p) == 0, "single");
    CHECK(pl_next(&p, true) == -1, "single: auto end"); p.repeat = PL_REP_ALL; CHECK(pl_next(&p, true) == 0, "single: repeat all"); CHECK(pl_prev(&p) == 0, "single prev"); }
  { Playlist p = {0}; pl_reset(&p, 5, 0, 0); CHECK(pl_cur(&p) == 0, "start 0");
    CHECK(pl_next(&p, false) == 1 && pl_next(&p, false) == 2 && pl_next(&p, true) == 3 && pl_next(&p, true) == 4, "sequential");
    CHECK(pl_next(&p, true) == -1 && pl_cur(&p) == 4, "end, repeat off: stops on last");
    CHECK(pl_next(&p, false) == -1 && pl_cur(&p) == 4, "Next on last, repeat off: stays");
    p.repeat = PL_REP_ALL; CHECK(pl_next(&p, false) == 0, "repeat all wraps");
    CHECK(pl_prev(&p) == 4, "prev from first wraps with repeat all");
    p.repeat = PL_REP_OFF; pl_select(&p, 0); CHECK(pl_prev(&p) == 0, "prev from first restarts");
    p.repeat = PL_REP_ONE; pl_select(&p, 2); CHECK(pl_next(&p, true) == 2 && pl_next(&p, true) == 2, "repeat one auto"); CHECK(pl_next(&p, false) == 3, "repeat one: Next button still advances");
    CHECK(pl_prev(&p) == 2, "prev");
    CHECK(!pl_select(&p, 5) && !pl_select(&p, -1) && pl_select(&p, 4) && pl_cur(&p) == 4, "select bounds");
    CHECK(pl_cycle_repeat(&p) == PL_REP_OFF && pl_cycle_repeat(&p) == PL_REP_ALL && pl_cycle_repeat(&p) == PL_REP_ONE, "repeat cycle"); }
  { Playlist p = {0}; pl_reset(&p, 10, 3, 0); CHECK(pl_cur(&p) == 3, "start at 3");
    pl_set_shuffle(&p, true); CHECK(pl_cur(&p) == 3 && p.pos == 0 && is_perm(&p), "shuffle on keeps current, first, is a permutation");
    bool seen[10] = {0}; seen[3] = true; int c = 1; for (int i = 0; i < 9; i++) { int t = pl_next(&p, true); CHECK(t >= 0 && !seen[t], "shuffle visits each track once"); if (t >= 0) { seen[t] = true; c++; } }
    CHECK(c == 10 && pl_next(&p, true) == -1, "shuffle: one full pass then stop (repeat off)");
    int before = pl_cur(&p); pl_set_shuffle(&p, false); CHECK(pl_cur(&p) == before && is_perm(&p) && p.order[p.pos] == before && p.order[0] == 0 && p.pos == before, "shuffle off keeps current, restores library order"); }
  { Playlist p = {0}; pl_reset(&p, 6, 0, 0); pl_set_shuffle(&p, true); p.repeat = PL_REP_ALL;
    for (int round = 0; round < 50; round++) { int last = p.order[p.n - 1]; p.pos = p.n - 1; int t = pl_next(&p, true); CHECK(t >= 0 && t != last && is_perm(&p) && p.pos == 0, "repeat-all reshuffle: valid, never the same track twice in a row"); }
    pl_select(&p, p.order[4]); CHECK(p.pos == 4, "select in shuffle moves pointer only"); }
  { Playlist p = {0}; pl_reset(&p, PL_MAX + 50, 0, 0); CHECK(p.n == PL_MAX, "capped at PL_MAX"); pl_set_shuffle(&p, true); CHECK(is_perm(&p), "big shuffle");
    pl_reset(&p, 20, 7, 0); CHECK(p.shuffle && pl_cur(&p) == 7 && p.pos == 0, "reset keeps shuffle setting, starts on the saved track"); }
  { int first[8] = {0}; for (int s = 1; s <= 800; s++) { Playlist p = {0}; pl_reset(&p, 8, 0, (uint32_t)s * 2654435761u | 1); p.repeat = PL_REP_ALL; p.pos = 7; p.shuffle = true; pl_next(&p, true); first[pl_cur(&p)]++; }
    for (int i = 0; i < 7; i++) { CHECK(first[i] > 70, "reshuffle start positions are spread"); }
    CHECK(first[7] == 0, "the track just played never starts the next shuffle pass"); }
  if (!bad) printf("playlist_test: all passed\n");
  return bad ? 1 : 0;
}
