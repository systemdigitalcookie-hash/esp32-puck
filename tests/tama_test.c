// Host test for tama_logic.h (v51): gcc -O2 tests/tama_test.c -o /tmp/tama_test && /tmp/tama_test
#include <stdio.h>
#include <math.h>
#include "../sketch-ota/puck_ota/tama_logic.h"
static int fails = 0, checks = 0;
#define EXPECT(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
// 2026-12-07 00:00 MYT = 2026-12-06 16:00 UTC
#define DAY0 1796572800LL
static int64_t at(int day, int h, int m) { return DAY0 + (int64_t)day * 86400 + h * 3600 + m * 60; }
int main(void) {
  TmSave s; int64_t t;
  EXPECT(tm_hour(at(0, 0, 0)) == 0 && tm_hour(at(0, 23, 30)) == 23 && tm_hour(at(1, 7, 0)) == 7, "MYT hour");
  EXPECT(tm_is_night(at(0, 23, 0)) && tm_is_night(at(0, 3, 0)) && tm_is_night(at(0, 6, 59)) && !tm_is_night(at(0, 7, 0)) && !tm_is_night(at(0, 22, 59)), "night window 23:00-07:00");
  // fullness: full to empty in about 20 h awake (live, no floors)
  tm_new(&s, at(0, 8, 0)); s.full = 100; s.happy = 100; s.energy = 100; s.clean = 100;
  t = at(0, 8, 0); int hrs = 0; while (s.full > 0 && hrs < 40) { t += 3600; tm_advance(&s, t, 0); s.energy = 100; s.happy = 100; s.clean = 100; s.sick = 0; hrs++; if (tm_is_night(t)) { s.wake_until = t + 7200; } }
  EXPECT(hrs >= 19 && hrs <= 21, "full -> empty awake takes %d h (want ~20)", hrs);
  // auto sleep: asleep at 23:30 and 03:00, awake at 07:05; energy refills overnight
  tm_new(&s, at(0, 22, 0)); s.energy = 20;
  tm_advance(&s, at(0, 23, 30), 0); EXPECT(tm_mood(&s, at(0, 23, 30)) == TMM_SLEEP, "asleep at 23:30");
  tm_advance(&s, at(1, 3, 0), 0); EXPECT(tm_mood(&s, at(1, 3, 0)) == TMM_SLEEP, "asleep at 03:00");
  tm_advance(&s, at(1, 7, 5), 0); EXPECT(tm_mood(&s, at(1, 7, 5)) != TMM_SLEEP, "awake at 07:05");
  EXPECT(s.energy > 95, "energy refilled overnight (%.1f)", s.energy);
  EXPECT(s.full > 80 - 2 * 5 - 8 * 1.5 - 1, "slow hunger while asleep (%.1f)", s.full);
  // feeding refused while asleep, wake at night = 30 min awake then asleep again
  EXPECT(tm_feed(&s, TMF_BERRY, at(1, 7, 10)) == TMR_OK, "feed in the morning");
  tm_new(&s, at(2, 0, 0)); EXPECT(tm_feed(&s, TMF_BERRY, at(2, 0, 10)) == TMR_ASLEEP, "no feeding while asleep");
  EXPECT(tm_wake(&s, at(2, 0, 10)) == TMR_OK && tm_mood(&s, at(2, 0, 20)) != TMM_SLEEP, "woken at night");
  tm_advance(&s, at(2, 0, 45), 0); EXPECT(tm_mood(&s, at(2, 0, 45)) == TMM_SLEEP, "back to sleep 30 min later");
  // early bedtime by hand, ends at 07:00
  tm_new(&s, at(3, 20, 0)); EXPECT(tm_sleep(&s, at(3, 20, 0)) == TMR_OK && tm_mood(&s, at(3, 21, 0)) == TMM_SLEEP, "bed early");
  tm_advance(&s, at(4, 7, 30), 0); EXPECT(!s.bed && tm_mood(&s, at(4, 7, 30)) != TMM_SLEEP, "early bed ends in the morning");
  // catch-up: a week away -> capped at 48 h, sad + hungry but floored, never sick, never "dead"
  tm_new(&s, at(5, 9, 0)); s.poops = 3; s.clean = 30;
  int n = tm_advance(&s, at(12, 9, 0), 1);
  EXPECT(n == TM_CATCHUP_MAX / TM_STEP, "catch-up capped at 48 h (%d steps)", n);
  EXPECT(!s.sick, "no sickness from catch-up");
  EXPECT(s.full >= TM_CATCHUP_FLOOR - 0.01f && s.happy >= TM_CATCHUP_FLOOR - 0.01f && s.clean >= TM_CATCHUP_FLOOR - 0.01f, "floors hold (%.1f %.1f %.1f)", s.full, s.happy, s.clean);
  EXPECT(tm_mood(&s, at(12, 9, 0)) == TMM_SAD, "comes back sad, not worse (mood %d)", tm_mood(&s, at(12, 9, 0)));
  EXPECT(s.last_ts == at(12, 9, 0), "caught up to now");
  // catch-up is deterministic (same as living through it, minus sickness)
  TmSave a, b; tm_new(&a, at(20, 10, 0)); b = a; tm_advance(&a, at(21, 10, 0), 1);
  for (int k = 1; k <= 24; k++) tm_advance(&b, at(20, 10, 0) + k * 3600, 1);
  EXPECT(fabsf(a.full - b.full) < 0.01f && a.steps == b.steps && a.poops == b.poops, "one long catch-up == hourly catch-ups");
  // live neglect can make it sick (never dies); medicine cures
  tm_new(&s, at(30, 8, 0)); s.clean = 10; s.poops = 4; int sick_at = -1;
  for (int k = 1; k <= 14 && sick_at < 0; k++) { tm_advance(&s, at(30, 8, 0) + k * 3600, 0); if (s.sick) sick_at = k; }
  EXPECT(sick_at > 0, "dirty pet gets sick within a day of live time");
  EXPECT(tm_medicine(&s) == TMR_OK && !s.sick, "medicine cures"); EXPECT(tm_medicine(&s) == TMR_NOT_SICK, "medicine needs a sick pet");
  for (int k = 0; k < 24 * 10; k++) tm_advance(&s, at(31, 0, 0) + k * 3600, 0);
  EXPECT(s.full >= 0 && s.happy >= 0 && s.energy >= 0 && s.clean >= 0, "stats stay in range after 10 days of live neglect");
  // clock not set / going backwards
  tm_new(&s, at(40, 9, 0)); float f0 = s.full; EXPECT(tm_advance(&s, 1000, 0) == 0 && s.full == f0, "no clock -> no change");
  tm_advance(&s, at(39, 9, 0), 0); EXPECT(s.last_ts == at(39, 9, 0) && s.full == f0, "clock moved back -> restart from now");
  // actions
  tm_new(&s, at(50, 10, 0)); s.full = 50; EXPECT(tm_feed(&s, TMF_BERRY, at(50, 10, 0)) == TMR_OK && fabsf(s.full - 75) < 0.01f, "berry +25");
  EXPECT(tm_feed(&s, TMF_COOKIE, at(50, 10, 0)) == TMR_OK && s.full == 100, "cookie +40 capped");
  EXPECT(tm_feed(&s, TMF_BERRY, at(50, 10, 0)) == TMR_FULL, "too full");
  EXPECT(s.poop_in >= 24 && s.poop_in <= 48, "poop due 2-4 h after feeding (%u steps)", s.poop_in);
  { int ok = 0; for (int k = 0; k < 4; k++) ok += tm_feed(&s, TMF_TEA, at(50, 15, k)) == TMR_OK; EXPECT(ok == 3, "tea at most 3 a day (%d)", ok); }
  EXPECT(tm_feed(&s, TMF_TEA, at(51, 15, 0)) == TMR_OK, "tea again the next day");
  s.energy = 50; float h0 = s.happy = 40; EXPECT(tm_play(&s, 7, at(51, 15, 0)) == TMR_OK && fabsf(s.happy - (h0 + 17)) < 0.01f && fabsf(s.energy - 40) < 0.01f, "play: happy +10+score, energy -10");
  s.energy = 5; EXPECT(tm_play(&s, 5, at(51, 15, 0)) == TMR_TIRED, "too tired to play");
  s.happy = 50; { int c = 0; for (int k = 0; k < 8; k++) c += tm_pet(&s, at(51, 16, k)); EXPECT(c == 5 && fabsf(s.happy - 55) < 0.01f, "petting caps at +5/h"); }
  EXPECT(tm_pet(&s, at(51, 17, 1)) == 1, "petting counts again next hour");
  s.poops = 2; s.clean = 30; EXPECT(tm_clean(&s) == TMR_OK && s.poops == 0 && fabsf(s.clean - 70) < 0.01f, "clean");
  // save integrity
  tm_seal(&s); EXPECT(tm_valid(&s), "sealed save valid"); s.happy += 1; EXPECT(!tm_valid(&s), "corrupt save detected");
  EXPECT(sizeof(TmSave) <= 96, "save is small (%zu B)", sizeof(TmSave));
  // poop appears from feeding and sickness chance is ~25%/h when dirty
  tm_new(&s, at(60, 8, 0)); tm_feed(&s, TMF_BERRY, at(60, 8, 0)); tm_advance(&s, at(60, 12, 30), 0); EXPECT(s.poops == 1, "a poop 2-4 h after feeding (%u)", s.poops);
  printf("tama_test: %d checks, %d failed -> %s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails ? 1 : 0;
}
