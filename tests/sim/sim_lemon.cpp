// Lemonade Stand host sim: ./run.sh lemon check|shots|soak|fuzz [seed]|migrate1|migrate2
#include "sim.h"
#include "game_lemon.h"
static void on_exit_cb() {}
static void reset_save() { system("mkdir -p /tmp/lemon_fat/games && rm -f /tmp/lemon_fat/games/*"); }
static void rich() { lu_s.cash = 90000; lu_s.stock[0] = 40; lu_s.lem_b[0] = 20; lu_s.lem_b[1] = 20; lu_s.lem_b[2] = 0; lu_s.stock[1] = 30; lu_s.stock[2] = 150; lu_s.stock[3] = 120; lu_s.price = 150; }
// visit every Lemonade screen and state; `ov` also saves the hit-box overlay render of each
static void visit(bool ov, bool shots) {
  #define V(n) do { check(n, ov); if (shots) shot(n); } while (0)
  V("l00_start");
  fire(lu_settings_cb); V("l01_settings"); fire(lu_new_cb); V("l01b_settings_confirm"); fire(lu_set_done_cb);
  fire(lu_play_cb); V("l02_morning");
  gm_pull_show(&lu_pull_m, true); V("l02b_morning_pullmenu"); gm_pull_show(&lu_pull_m, false); run(300);
  rich(); lu_s.day = 6; lu_s.w_lem = 12; lu_s.w_sug = 2; lu_s.ev = LM_EV_RIVAL; lu_s.rival_days = 3; lu_s.rival_loc = lu_s.loc; lu_s.rival_price = 110; lu_go_morning(); V("l03_morning_event");
  for (int i = 0; i < 4; i++) { fire(lu_open_shop_cb); fire(lu_shop_sel_cb, i); char b[32]; snprintf(b, sizeof b, "l04_shop_%d", i); V(b); }
  fire(lu_shop_buy_cb, 0); fire(lu_done_cb);
  fire(lu_open_recipe_cb); V("l05_recipe"); fire(lu_preset_cb); V("l05b_recipe_preset"); fire(lu_done_cb);
  fire(lu_open_up_cb);
  for (int t = 0; t < 5; t++) { fire(lu_tab_cb, t); char b[32]; snprintf(b, sizeof b, "l06_upgrades_%d", t); V(b); }
  fire(lu_tab_cb, 4); V("l07_places"); fire(lu_pl_sel_cb, 2); V("l07b_places_locked"); fire(lu_pl_done_cb);
  lu_s.up[0] = 2; lu_s.up[1] = 2; lu_s.up[2] = 1; lu_s.up[3] = 2; lu_s.staff = 1; lu_s.ads = 1; lu_s.day = 7; lu_go_morning();
  lu_start_day(); run(4000); V("l08_day"); gm_pull_show(&lu_pull_d, true); V("l08b_day_pullmenu"); gm_pull_show(&lu_pull_d, false); run(300);
  run(6000); fire(lu_skip_cb); run(500); V("l09_results");
  fire(lu_next_cb); run(200);
  lu_s.up[0] = 3; lu_s.up[1] = 2; lu_s.up[2] = 2; lu_s.up[3] = 3; lu_s.staff = 2; lu_s.ads = 2; lu_s.loc = LM_STAD; lu_s.unlocked |= 0xF; lu_s.day = 13; lu_go_morning(); lu_start_day(); run(5000); V("l10_day_stadium");
  fire(lu_skip_cb); run(500); V("l11_results_stadium");
}
int main(int argc, char **argv) {
  sim_init(); const char *mode = argc > 1 ? argv[1] : "check"; if (getenv("SIM_OUT")) sim_out = getenv("SIM_OUT");
  reset_save();
  if (!strncmp(mode, "migrate", 7)) {
    FILE *f = fopen("/tmp/lemon_fat/games/lemon.dat", "wb");
    if (mode[7] == '1') { LmSaveV1 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC1; o.day = 9; o.cash = 31234; o.stock[0] = 33; o.stock[1] = 20; o.stock[3] = 90; o.up[0] = 2; o.loc = 1; o.unlocked = 3; o.sat[1] = 0.7f; o.recipe[0] = 6; o.recipe[1] = 3; o.recipe[2] = 3; o.price = 140; fwrite(&o, sizeof o, 1, f); }
    else { LmSaveV2 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC2; o.day = 21; o.cash = 61234; o.stock[0] = 47; o.stock[1] = 25; o.stock[3] = 140; o.up[0] = 2; o.loc = 2; o.unlocked = 7; o.sat[2] = 0.8f; o.recipe[0] = 6; o.recipe[1] = 3; o.recipe[2] = 3; o.price = 180; fwrite(&o, sizeof o, 1, f); }
    fclose(f);
    lemon_open(lv_scr_act(), on_exit_cb); run(200);
    f = fopen("/tmp/lemon_fat/games/lemon.dat", "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fclose(f);
    bool ok = sz == (long)sizeof(LmSave) && lu_s.lem_b[0] == lu_s.stock[0] && lu_s.lem_b[1] == 0 && lu_s.rep > 0.2f && lu_s.rep <= 1 && lu_s.day == (mode[7] == '1' ? 9 : 21);
    printf("%s: day %u cash %u lemons %u (fresh %u) rep %.2f file %ld B bak %s -> %s\n", mode, lu_s.day, lu_s.cash, lu_s.stock[0], lu_s.lem_b[0], lu_s.rep, sz,
           access(mode[7] == '1' ? "/tmp/lemon_fat/games/lemon_v1.bak" : "/tmp/lemon_fat/games/lemon_v2.bak", 0) == 0 ? "yes" : "no", ok ? "ok" : "FAIL");
    fire(lu_play_cb); lu_start_day(); fire(lu_skip_cb); run(300); ok = ok && lu_state == LUS_REPORT;
    lemon_close(); return ok ? 0 : 1;
  }
  lemon_open(lv_scr_act(), on_exit_cb); run(200);
  if (!strcmp(mode, "check")) { visit(false, false); lemon_close(); return sim_summary(); }
  if (!strcmp(mode, "shots")) { visit(true, true); lemon_close(); return sim_summary(); }
  if (!strcmp(mode, "soak")) {
    fire(lu_play_cb);
    for (int d = 0; d < 60; d++) {
      lu_s.cash += 500; lm_restock(&lu_s, 70); lu_s.price = 125; lu_go_morning();
      lu_start_day(); if (lu_state != LUS_DAY) { printf("could not open day %d\n", d); return 1; }
      if (d % 2) { run(4000); fire(lu_skip_cb); } else { lu_speed = 4; for (int k = 0; k < 4000 && lu_state == LUS_DAY; k++) run(50); }
      if (lu_state != LUS_REPORT) { printf("no report day %d (state %d)\n", d, lu_state); return 1; }
      fire(lu_next_cb);
    }
    printf("soak ok: day %d cash %u\n", lu_s.day, lu_s.cash); lemon_close(); return 0;
  }
  if (!strcmp(mode, "fuzz")) {
    int reopen = 0; srand(argc > 2 ? atoi(argv[2]) : 1);
    for (int i = 0; i < 6000; i++) { int r = rand() % 100;
      if (r < 85) tap(rand() % 360, rand() % 360); else if (r < 97) run(rand() % 2000);
      else { lemon_close(); lemon_open(lv_scr_act(), on_exit_cb); reopen++; }
      if (lu_s.cash > 4000000) lu_s.cash = 100000; }
    printf("fuzz ok: state %d day %d cash %u reopened %d\n", lu_state, lu_s.day, lu_s.cash, reopen); lemon_close(); return 0;
  }
  printf("unknown mode %s\n", mode); return 2;
}
