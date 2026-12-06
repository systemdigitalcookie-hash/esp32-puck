// Pikachu Tamagotchi host sim (v51): ./run.sh tama check|shots
// Visits every screen/state of game_tama.h with a fake wall clock (tm_sim_now) and runs the edge-tap check on each.
#define TM_SIM
#include "sim.h"
#include "game_lemon.h"   // gm_* helpers (FFat save) like the hub build
#include "game_tama.h"
static int fails = 0;
#define EXPECT(c, msg) do { if (!(c)) { printf("  TEST FAIL: %s\n", msg); fails++; } } while (0)
static bool exited = false;
static void on_exit_cb() { exited = true; }
static const int64_t DAY0 = 1767225600LL + 340LL * 86400;   // 2026-12-07 00:00 UTC = 08:00 MYT
static int64_t at(int hh, int mm, int day = 0) { return DAY0 + day * 86400LL + (hh - 8) * 3600LL + mm * 60; }   // MYT wall clock
static void reset_save() { system("mkdir -p /tmp/lemon_fat/games && rm -f /tmp/lemon_fat/games/tama*"); }
static void reopen() { tama_close(); tama_open(lv_scr_act(), on_exit_cb); run(400); }
static void visit(bool ov, bool shots) {
  #define V(n) do { run(250); check(n, ov); if (shots) shot(n); } while (0)
  reset_save(); tm_sim_now = at(10, 0);
  tama_open(lv_scr_act(), on_exit_cb); run(400);
  EXPECT(tm_state == TMS_MAIN && !tm_asleep(&tm_s, tm_now()), "opens awake on the pet screen in the day");
  V("t00_main_day");
  tm_s.poops = 2; tm_s.full = 18; tm_main_refresh(); V("t01_main_hungry_poops");
  fire(tm_menu_btn_cb); EXPECT(tm_state == TMS_MENU, "Menu opens the care menu"); V("t02_menu");
  fire(tm_menu_cb, 3); EXPECT(tm_s.poops == 0 && tm_state == TMS_MAIN, "Clean removes the poops");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 0); EXPECT(tm_state == TMS_FEED, "Feed opens"); V("t03_feed");
  float f0 = tm_s.full; fire(tm_food_cb, TMF_BERRY); run(300); EXPECT(tm_s.full > f0 + 20, "berry fills ~25"); V("t03b_feed_eating");
  fire(tm_food_cb, TMF_COOKIE); fire(tm_food_cb, TMF_COOKIE); fire(tm_food_cb, TMF_COOKIE); run(100); V("t03c_feed_full_toast");
  fire(tm_food_cb, TMF_TEA); EXPECT(tm_state == TMS_MAIN && tm_ov == TMO_TEA, "tea switches to the tea-time pet screen"); V("t04_tea_time");
  run(21000); EXPECT(tm_ov != TMO_TEA, "tea time ends by itself");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 5); EXPECT(tm_state == TMS_STATS, "Stats opens"); V("t05_stats");
  fire(tm_scene_cb); EXPECT(tm_s.scene == 1, "scene toggles to outdoor"); V("t05b_stats_outdoor");
  fire(tm_back_main_cb); V("t06_main_outdoor");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 1); EXPECT(tm_state == TMS_GAME && tm_g_on, "Play starts Berry Catch");
  run(4000); V("t07_game_playing");
  sim_px = 120; sim_py = 250; sim_pressed = true; run(600); sim_pressed = false; run(60); EXPECT(tm_g_px < 160, "dragging moves the pet");
  tm_g_score_n = 12; run(31000); EXPECT(!tm_g_on, "game ends after 30 s (or 3 bad berries)"); V("t08_game_result");
  fire(tm_g_quit_cb); EXPECT(tm_state == TMS_THUNDER, "score >= 10 -> Thunder reward"); V("t09_thunder");
  run(3500); EXPECT(tm_state == TMS_MAIN, "Thunder returns by itself");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 2); EXPECT(tm_asleep(&tm_s, tm_now()), "Sleep puts it to bed"); V("t10_bed_early");
  fire(tm_menu_btn_cb); EXPECT(!tm_asleep(&tm_s, tm_now()), "Wake up button wakes it");
  tm_s.scene = 0; tm_s.sick = 1; tm_s.happy = 20; tm_main_refresh(); V("t11_main_sick");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 1); EXPECT(tm_state == TMS_MAIN, "can't play while sick (toast)"); V("t11b_sick_refused_toast");
  fire(tm_menu_btn_cb); fire(tm_menu_cb, 4); EXPECT(!tm_s.sick, "Medicine cures");
  tm_sim_now = at(20, 30); tm_s.happy = 70; reopen(); V("t12_main_evening");
  tm_sim_now = at(23, 30); reopen(); EXPECT(tm_asleep(&tm_s, tm_now()), "auto-sleeps after 23:00 MYT"); V("t13_main_night_sleep");
  fire(tm_menu_btn_cb); EXPECT(!tm_asleep(&tm_s, tm_now()) && tm_s.wake_until, "woken at night: awake for 30 min");
  EXPECT(tm_anim == TMA_WAKE, "Wake up plays the wake-up transition"); run(100); check("t13b_wakeup_anim", ov); if (shots) shot("t13b_wakeup_anim");
  run(1500); EXPECT(tm_anim != TMA_WAKE, "wake-up transition ends"); V("t14_night_woken");
  tm_sim_now = at(6, 59, 1); tm_s.wake_until = 0; tm_s.bed = 0; reopen(); EXPECT(tm_asleep(&tm_s, tm_now()), "asleep at 06:59"); run(1200);
  tm_sim_now = at(7, 0, 1); run(1200); EXPECT(tm_anim == TMA_WAKE, "07:00: wakes up on its own with the transition"); run(1500); V("t14b_morning_awake");
  tm_s.full = tm_s.happy = tm_s.clean = 60; tm_action_done();   // leave it in fair shape, then stay away for 3 days
  tm_sim_now = at(9, 0, 3);
  reopen(); EXPECT(tm_s.full >= 15 && tm_s.happy >= 15, "3 days away: sad, not past the floor"); EXPECT(tm_mood(&tm_s, tm_now()) == TMM_SAD, "neglect -> sad"); V("t15_back_after_3_days");
  for (int i = 0; i < 5; i++) { fire(tm_pet_cb); run(100); }
  EXPECT(tm_state == TMS_THUNDER, "5 quick taps on the pet -> Thunder"); run(3500);
  fire(tm_menu_btn_cb); fire(tm_exit_btn_cb); EXPECT(exited, "Care menu Exit leaves the app");
  tama_close(); EXPECT(!tama_running(), "close frees the UI");
  tama_close();   // idempotent
}
int main(int argc, char **argv) {
  sim_init(); const char *mode = argc > 1 ? argv[1] : "check"; if (getenv("SIM_OUT")) sim_out = getenv("SIM_OUT");
  bool shots = !strcmp(mode, "shots");
  visit(shots, shots);
  printf("tama tests: %d failing\n", fails);
  int r = sim_summary(); return r || fails;
}
