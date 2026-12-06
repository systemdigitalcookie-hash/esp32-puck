// Playlist order logic for the music player. Plain C (usable from the sketch's C++ and from the host test tests/playlist_test.c,
// like poker_logic.h / xq_logic.h): no Arduino/ESP dependencies.
// Tracks are indexes 0..n-1 in library order. With shuffle on, the play order is a random permutation; the current track is always
// placed first, so turning shuffle on never skips or restarts what is playing.
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define PL_MAX 400
enum { PL_REP_OFF = 0, PL_REP_ALL = 1, PL_REP_ONE = 2 };

typedef struct {
  int n;               // number of tracks
  int pos;             // position in order[]
  bool shuffle;
  int repeat;          // PL_REP_*
  uint16_t order[PL_MAX];
  uint32_t rng;
} Playlist;

static inline uint32_t pl_rnd(Playlist *p) { p->rng ^= p->rng << 13; p->rng ^= p->rng >> 17; p->rng ^= p->rng << 5; return p->rng; }   // xorshift32
static inline int pl_cur(const Playlist *p) { return p->n > 0 ? p->order[p->pos] : -1; }
static inline void pl_ident(Playlist *p) { for (int i = 0; i < p->n; i++) p->order[i] = (uint16_t)i; }
// random permutation (Fisher-Yates); `first` (>= 0) is moved to position 0; else `not_first` (>= 0) is kept off position 0 when n > 1
static inline void pl_reshuffle(Playlist *p, int first, int not_first) {
  for (int i = p->n - 1; i > 0; i--) { int j = (int)(pl_rnd(p) % (uint32_t)(i + 1)); uint16_t t = p->order[i]; p->order[i] = p->order[j]; p->order[j] = t; }
  if (first >= 0) { for (int i = 0; i < p->n; i++) if (p->order[i] == first) { p->order[i] = p->order[0]; p->order[0] = (uint16_t)first; break; } }
  else if (not_first >= 0 && p->n > 1 && p->order[0] == not_first) { uint16_t t = p->order[0]; p->order[0] = p->order[1]; p->order[1] = t; }
  p->pos = 0;
}
// new library of `count` tracks, pointer on track `start`. Keeps the shuffle/repeat settings.
static inline void pl_reset(Playlist *p, int count, int start, uint32_t seed) {
  p->n = count < 0 ? 0 : (count > PL_MAX ? PL_MAX : count);
  if (seed) p->rng = seed; else if (!p->rng) p->rng = 12345;
  if (start < 0 || start >= p->n) start = 0;
  pl_ident(p);
  if (p->shuffle && p->n > 0) pl_reshuffle(p, start, -1); else p->pos = start;
}
static inline void pl_set_shuffle(Playlist *p, bool on) {
  if (on == p->shuffle) return;
  int c = pl_cur(p); p->shuffle = on;
  if (p->n == 0) return;
  if (on) pl_reshuffle(p, c, -1); else { pl_ident(p); p->pos = c; }
}
static inline int pl_cycle_repeat(Playlist *p) { p->repeat = (p->repeat + 1) % 3; return p->repeat; }
// jump to a track chosen by hand (keeps the shuffle order, just moves the pointer)
static inline bool pl_select(Playlist *p, int idx) {
  if (idx < 0 || idx >= p->n) return false;
  for (int i = 0; i < p->n; i++) if (p->order[i] == idx) { p->pos = i; return true; }
  return false;
}
// next track. auto_adv = the track ended by itself (repeat-one repeats it); false = the Next button.
// Returns the track index, or -1 when there is nothing next (repeat off, last track): the pointer stays on the last track.
static inline int pl_next(Playlist *p, bool auto_adv) {
  if (p->n == 0) return -1;
  if (auto_adv && p->repeat == PL_REP_ONE) return pl_cur(p);
  if (p->pos + 1 < p->n) { p->pos++; return pl_cur(p); }
  if (p->repeat == PL_REP_OFF) return -1;
  if (p->shuffle && p->n > 1) pl_reshuffle(p, -1, p->order[p->n - 1]); else p->pos = 0;   // wrap; new shuffle order never starts with the track just played
  return pl_cur(p);
}
// previous track (the player restarts the current track instead when it is more than a few seconds in)
static inline int pl_prev(Playlist *p) {
  if (p->n == 0) return -1;
  if (p->pos > 0) { p->pos--; return pl_cur(p); }
  if (p->repeat == PL_REP_ALL) { p->pos = p->n - 1; return pl_cur(p); }
  return pl_cur(p);   // first track: restart it
}
