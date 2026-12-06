// Pikachu Tamagotchi rules (v51). Plain C, no LVGL / Arduino, host-tested by tests/tama_test.c.
// Settled with Thomas: never dies or runs away (neglect only makes it sad or sick), sleeps by itself 23:00-07:00 MYT, no evolution,
// fullness goes from full to empty in about 20 h. Time is Unix seconds; the puck runs on MYT (UTC+8, no DST), so local hour = (t + 8 h) mod 24 h.
// Simulation: one step = 5 min. While the app is closed or the puck is off nothing runs; on open tm_advance() replays the missed steps
// ("catch-up", capped at 48 h) with floors so a long absence leaves Pikachu sad and hungry but never sick or worse.
#pragma once
#include <stdint.h>
#include <string.h>
#define TM_MAGIC 0x324D4154u          // "TAM2"
#define TM_STEP 300                   // seconds per simulation step
#define TM_CATCHUP_MAX (48 * 3600)    // longest absence that is replayed; older time is skipped
#define TM_CATCHUP_FLOOR 15.0f        // catch-up never takes a stat below this (sad starts at 25)
#define TM_SAD 25.0f
#define TM_TZ (8 * 3600)
#define TM_EPOCH_MIN 1767225600LL     // 2026-01-01: anything earlier means the clock is not set
enum { TMF_BERRY = 0, TMF_COOKIE, TMF_CANDY, TMF_TEA, TMF_N };
enum { TMM_OK = 0, TMM_SLEEP, TMM_SICK, TMM_SAD };
enum { TMR_OK = 0, TMR_ASLEEP, TMR_FULL, TMR_SICK, TMR_TIRED, TMR_TEA_LIMIT, TMR_NOT_SICK, TMR_CLEAN, TMR_AWAKE };
typedef struct {
  uint32_t magic; uint16_t crc, size;
  int64_t last_ts;             // time simulated up to
  int64_t born_ts;
  float full, happy, energy, clean;   // 0..100
  uint8_t sick, poops, bed, scene;    // bed: put to bed early by hand; scene: 0 room, 1 outdoor
  uint32_t steps;              // 5-minute step counter (also the RNG seed: catch-up gives the same result as living through it)
  uint32_t care_sum, care_n;   // hourly lowest stat, for the care score
  uint16_t weight_dg;          // weight in 0.1 kg
  uint16_t poop_in;            // steps until the next poop (0 = none due)
  int64_t wake_until;          // "Wake up" at night: stay awake until this time
  uint16_t tea_day; uint8_t tea_n, candy;   // teas given on local day tea_day (max 3), recent candies
  uint32_t pet_hour; uint8_t pet_n, pad[3]; // taps that counted this hour (max 5)
} TmSave;
static inline float tm_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int tm_hour(int64_t t) { return (int)(((t + TM_TZ) % 86400 + 86400) % 86400 / 3600); }
static inline int tm_mday(int64_t t) { return (int)((t + TM_TZ) / 86400); }   // local day number
static inline int tm_is_night(int64_t t) { int h = tm_hour(t); return h >= 23 || h < 7; }
static inline uint32_t tm_rng(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static inline int tm_asleep(const TmSave *s, int64_t t) { if (s->bed) return 1; if (s->wake_until && t < s->wake_until) return 0; return tm_is_night(t); }
static inline float tm_low(const TmSave *s) { float m = s->full; if (s->happy < m) m = s->happy; if (s->energy < m) m = s->energy; if (s->clean < m) m = s->clean; return m; }
static uint16_t tm_crc(const TmSave *s) {
  TmSave c = *s; c.crc = 0; const uint8_t *p = (const uint8_t *)&c; uint16_t h = 0xFFFF;
  for (size_t i = 0; i < sizeof c; i++) { h ^= p[i]; for (int k = 0; k < 8; k++) h = (h & 1) ? (h >> 1) ^ 0xA001 : h >> 1; }
  return h;
}
static void tm_seal(TmSave *s) { s->magic = TM_MAGIC; s->size = sizeof(TmSave); s->crc = tm_crc(s); }
static int tm_valid(const TmSave *s) { return s->magic == TM_MAGIC && s->size == sizeof(TmSave) && s->crc == tm_crc(s) && s->full >= 0 && s->full <= 100; }
static void tm_new(TmSave *s, int64_t now) {
  memset(s, 0, sizeof *s); s->full = 80; s->happy = 80; s->energy = 90; s->clean = 100; s->weight_dg = 60;
  s->born_ts = now; s->last_ts = now; tm_seal(s);
}
// one 5-minute step at time t (end of the step). offline: catch-up after an absence (floors, no new sickness)
static void tm_step(TmSave *s, int64_t t, int offline) {
  const float h = TM_STEP / 3600.0f; int sl = tm_asleep(s, t);
  if (s->bed && tm_hour(t) == 7) s->bed = 0;                       // early bedtime ends in the morning like a normal night
  if (s->wake_until && t >= s->wake_until) s->wake_until = 0;
  float f, hp, en, cl;
  if (sl) { f = -1.5f; hp = -0.3f; en = 12.5f; cl = -0.5f; }
  else {
    f = -5.0f; hp = -3.0f; en = -4.0f; cl = -2.0f - 3.0f * s->poops;
    if (s->poops) hp -= 2.0f;
    if (s->sick) { hp -= 5.0f; en -= 2.0f; }
    if (s->full < 10) hp -= 2.0f;
  }
  float lo = offline ? TM_CATCHUP_FLOOR : 0.0f;
  #define TM_APPLY(field, rate) do { float o = s->field, v = o + (rate) * h; if (v < o && v < lo) v = o < lo ? o : lo; s->field = tm_clampf(v, 0, 100); } while (0)
  TM_APPLY(full, f); TM_APPLY(happy, hp); TM_APPLY(energy, en); TM_APPLY(clean, cl);
  #undef TM_APPLY
  if (!sl && s->poop_in) { if (--s->poop_in == 0 && s->poops < 4) s->poops++; }
  s->steps++;
  if (s->steps % 12 == 0) {                                        // once per simulated hour
    s->care_sum += (uint32_t)tm_low(s); s->care_n++;
    if (s->candy) s->candy--;
    if (!offline && !s->sick && !sl && (s->clean < 25 || s->full < 10 || s->poops >= 3 || s->candy >= 3) && tm_rng(s->steps * 2654435761u) % 4 == 0) s->sick = 1;
    if ((s->steps / 12) % 24 == 0 && s->weight_dg > 60) s->weight_dg--;   // drifts back toward 6 kg
  }
}
// bring the pet up to `now`. Returns the number of steps run. Clock not set (or gone backwards) -> nothing happens.
static int tm_advance(TmSave *s, int64_t now, int offline) {
  if (now < TM_EPOCH_MIN) return 0;
  if (s->last_ts < TM_EPOCH_MIN || now < s->last_ts) { s->last_ts = now; return 0; }
  if (now - s->last_ts > TM_CATCHUP_MAX) s->last_ts = now - TM_CATCHUP_MAX;
  int n = 0;
  while (s->last_ts + TM_STEP <= now) { s->last_ts += TM_STEP; tm_step(s, s->last_ts, offline); n++; }
  return n;
}
static int tm_mood(const TmSave *s, int64_t now) {
  if (tm_asleep(s, now)) return TMM_SLEEP;
  if (s->sick) return TMM_SICK;
  if (s->full < TM_SAD || s->happy < TM_SAD || s->energy < 15 || s->clean < 20) return TMM_SAD;
  return TMM_OK;
}
static int tm_attention(const TmSave *s) { return s->sick || s->poops >= 2 || tm_low(s) < TM_SAD; }
static int tm_care_score(const TmSave *s) { return s->care_n ? (int)(s->care_sum / s->care_n) : (int)tm_low(s); }
static int tm_age_days(const TmSave *s, int64_t now) { return now > s->born_ts ? (int)((now - s->born_ts) / 86400) : 0; }
// ---------- actions (return TMR_OK or why not) ----------
static int tm_feed(TmSave *s, int food, int64_t now) {
  if (tm_asleep(s, now)) return TMR_ASLEEP;
  if (food == TMF_TEA) {
    if (s->sick) return TMR_SICK;
    if (s->tea_day != (uint16_t)tm_mday(now)) { s->tea_day = (uint16_t)tm_mday(now); s->tea_n = 0; }
    if (s->tea_n >= 3) return TMR_TEA_LIMIT;
    s->tea_n++; s->happy = tm_clampf(s->happy + 10, 0, 100); s->energy = tm_clampf(s->energy + 5, 0, 100); return TMR_OK;
  }
  if (s->full >= 95 && food != TMF_CANDY) return TMR_FULL;
  if (food == TMF_BERRY) { s->full += 25; s->happy += 2; s->weight_dg += 1; }
  else if (food == TMF_COOKIE) { if (s->full > 80) s->happy -= 2; s->full += 40; s->weight_dg += 2; }
  else { s->happy += 15; s->full += 10; s->candy++; s->weight_dg += 1; }
  s->full = tm_clampf(s->full, 0, 100); s->happy = tm_clampf(s->happy, 0, 100); if (s->weight_dg > 99) s->weight_dg = 99;
  if (!s->poop_in) s->poop_in = (uint16_t)(24 + tm_rng(s->steps + 77u) % 25);   // a poop 2 to 4 h later
  return TMR_OK;
}
static int tm_play(TmSave *s, int score, int64_t now) {
  if (tm_asleep(s, now)) return TMR_ASLEEP;
  if (s->sick) return TMR_SICK;
  if (s->energy < 10) return TMR_TIRED;
  if (score < 0) score = 0; if (score > 15) score = 15;
  s->happy = tm_clampf(s->happy + 10 + score, 0, 100); s->energy = tm_clampf(s->energy - 10, 0, 100); s->full = tm_clampf(s->full - 3, 0, 100);
  return TMR_OK;
}
static int tm_clean(TmSave *s) { if (!s->poops && s->clean >= 95) return TMR_CLEAN; s->poops = 0; s->clean = tm_clampf(s->clean + 40, 0, 100); return TMR_OK; }
static int tm_medicine(TmSave *s) { if (!s->sick) return TMR_NOT_SICK; s->sick = 0; s->happy = tm_clampf(s->happy - 5, 0, 100); return TMR_OK; }
static int tm_sleep(TmSave *s, int64_t now) { if (tm_asleep(s, now)) return TMR_ASLEEP; s->bed = 1; s->wake_until = 0; return TMR_OK; }
static int tm_wake(TmSave *s, int64_t now) {
  if (!tm_asleep(s, now)) return TMR_AWAKE;
  s->bed = 0; if (tm_is_night(now)) s->wake_until = now + 30 * 60;   // woken at night: back to sleep after 30 min
  return TMR_OK;
}
static int tm_pet(TmSave *s, int64_t now) {                         // +1 happiness, at most +5 per hour
  uint32_t hr = (uint32_t)(now / 3600); if (s->pet_hour != hr) { s->pet_hour = hr; s->pet_n = 0; }
  if (s->pet_n >= 5) return 0;
  s->pet_n++; s->happy = tm_clampf(s->happy + 1, 0, 100); return 1;
}
static int tm_thunder(TmSave *s) { if (s->energy < 20) return TMR_TIRED; s->energy -= 5; s->happy = tm_clampf(s->happy + 5, 0, 100); return TMR_OK; }
static const char *tm_reason(int r) {
  switch (r) { case TMR_ASLEEP: return "Pikachu is asleep"; case TMR_FULL: return "Too full"; case TMR_SICK: return "Needs medicine first";
    case TMR_TIRED: return "Too tired"; case TMR_TEA_LIMIT: return "Enough tea today"; case TMR_NOT_SICK: return "Not sick";
    case TMR_CLEAN: return "Already clean"; case TMR_AWAKE: return "Already awake"; default: return ""; }
}
