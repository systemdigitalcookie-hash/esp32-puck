// Lemonade Stand host sim: ./run.sh lemon check|shots|soak|fuzz [seed]|migrate1|migrate2|migrate3
// v53 UI: one canvas + invisible hit objects, so the sim taps by hit id (the real touch path: LVGL pointer -> hit object -> lu_act).
#include "sim.h"
#include "game_lemon.h"
static void on_exit_cb() {}
static void reset_save() { system("mkdir -p /tmp/lemon_fat/games && rm -f /tmp/lemon_fat/games/*"); }
static void rich() { lu_s.cash = 90000; lu_s.stock[0] = 40; lu_s.lem_b[0] = 20; lu_s.lem_b[1] = 20; lu_s.lem_b[2] = 0; lu_s.stock[1] = 30; lu_s.stock[2] = 150; lu_s.stock[3] = 120; lu_s.price = 150; }
static bool tapid(int id) {   // tap the centre of the visible hit object with this id
  for (int i = 0; i < lu_nht; i++) if (lu_ht[i].id == id && !lv_obj_has_flag(lu_ht[i].o, LV_OBJ_FLAG_HIDDEN)) { lv_area_t a; lv_obj_get_coords(lu_ht[i].o, &a); tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); run(100); return true; }
  printf("  (no hit %d on state %d)\n", id, lu_state); return false;
}
static void unlock_all() { lu_s.unlocked = 0x3F; }
static void place_day(int loc, bool ov, bool shots, const char *tag) {
  lu_s.loc = (uint8_t)loc; lu_s.pend = 0xFF; unlock_all(); rich(); lu_s.up[0] = loc % 4; lu_s.up[1] = 1; lu_s.staff = loc % 3; lu_s.ads = loc % 3; lu_s.day = (uint16_t)(2 + loc);
  lu_go_morning(); run(200); lu_start_day(); run(5200); char b[48]; snprintf(b, sizeof b, "%s_day_%d", tag, loc); if (shots) shot(b); check(b, ov);
}
// visit every Lemonade screen and state; `ov` also saves the hit-box overlay render of each
static void visit(bool ov, bool shots) {
  #define V(n) do { if (shots) shot(n); check(n, ov); } while (0)
  V("l00_start");
  tapid(LUH_SETB); V("l01_settings"); tapid(LUH_NEW); V("l01b_settings_confirm"); tapid(LUH_SETDONE);
  tapid(LUH_PLAY); V("l02_morning");
  gm_pull_show(&lu_pull, true); V("l02b_morning_pullmenu"); gm_pull_show(&lu_pull, false); run(300);
  rich(); lu_s.day = 6; lu_s.w_lem = 12; lu_s.w_sug = 2; lu_s.ev = LM_EV_RIVAL; lu_s.rival_days = 3; lu_s.rival_loc = lu_s.loc; lu_s.rival_price = 110; lu_ev_seen = -1; lu_go_morning(); V("l03_morning_event");
  tapid(LUH_SHOP); for (int i = 0; i < 4; i++) { tapid(LUH_TAB + i); char b[32]; snprintf(b, sizeof b, "l04_shop_%d", i); V(b); }
  tapid(LUH_BUY); tapid(LUH_DONE);
  tapid(LUH_RECIPE); V("l05_recipe"); tapid(LUH_PRESET); V("l05b_recipe_preset"); tapid(LUH_REC + 1); tapid(LUH_REC + 6); tapid(LUH_DONE);
  tapid(LUH_UPG);
  for (int t = 0; t < 4; t++) { tapid(LUH_TAB + t); char b[32]; snprintf(b, sizeof b, "l06_upgrades_%d", t); V(b); if (t >= 1) { tapid(LUH_ARR + 1); snprintf(b, sizeof b, "l06_upgrades_%db", t); V(b); } }
  tapid(LUH_DONE);
  tapid(LUH_PLACES); V("l07_places"); for (int n = 1; n < LM_NLOC; n++) { tapid(LUH_NODE + n); char b[32]; snprintf(b, sizeof b, "l07_places_%d", n); V(b); }
  unlock_all(); tapid(LUH_NODE + 3); tapid(LUH_REGS); V("l07r_regulars"); tapid(LUH_BACK); tapid(LUH_NODE + 0); tapid(LUH_GO);
  lu_s.up[0] = 2; lu_s.up[1] = 2; lu_s.up[2] = 1; lu_s.up[3] = 2; lu_s.staff = 1; lu_s.ads = 1; lu_s.day = 7; lu_go_morning();
  lu_start_day(); run(4000); V("l08_day"); gm_pull_show(&lu_pull, true); V("l08b_day_pullmenu"); gm_pull_show(&lu_pull, false); run(300);
  run(6000); if (lu_state == LUS_DAY) tapid(LUH_SKIP); run(500); V("l09_results"); tapid(LUH_NEXT); run(200);
  lu_s.ev = LM_EV_FEST; lu_s.ev_loc = 3; lu_s.loc = 3; lu_s.unlocked = 0x3F; lu_s.pend = 0xFF; lu_ev_seen = -1; lu_s.day = 10; lu_go_morning(); V("l10_event_card"); tapid(LUH_GOTIT); V("l10b_morning_fest");
  for (int loc = 0; loc < LM_NLOC; loc++) { place_day(loc, ov, shots, "l11"); tapid(LUH_SKIP); run(500); if (loc == 0 || loc == 5) { char b[32]; snprintf(b, sizeof b, "l12_results_%d", loc); V(b); } tapid(LUH_NEXT); run(200); }
}
int main(int argc, char **argv) {
  sim_init(); const char *mode = argc > 1 ? argv[1] : "check"; if (getenv("SIM_OUT")) sim_out = getenv("SIM_OUT");
  reset_save();
  if (!strncmp(mode, "migrate", 7)) {
    FILE *f = fopen("/tmp/lemon_fat/games/lemon.dat", "wb"); char v = mode[7];
    if (v == '1') { LmSaveV1 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC1; o.day = 9; o.cash = 31234; o.stock[0] = 33; o.stock[1] = 20; o.stock[3] = 90; o.up[0] = 2; o.loc = 1; o.unlocked = 3; for (int i = 0; i < 3; i++) o.sat[i] = 0.7f; o.recipe[0] = 6; o.recipe[1] = 3; o.recipe[2] = 3; o.price = 140; fwrite(&o, sizeof o, 1, f); }
    else if (v == '2') { LmSaveV2 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC2; o.day = 21; o.cash = 61234; o.stock[0] = 47; o.stock[1] = 25; o.stock[3] = 140; o.up[0] = 2; o.loc = 2; o.unlocked = 7; for (int i = 0; i < 4; i++) o.sat[i] = 0.8f; o.recipe[0] = 6; o.recipe[1] = 3; o.recipe[2] = 3; o.price = 180; fwrite(&o, sizeof o, 1, f); }
    else { LmSaveV3 o; memset(&o, 0, sizeof o); o.magic = LM_MAGIC3; o.day = 33; o.cash = 91234; o.stock[0] = 47; o.lem_b[0] = 47; o.stock[1] = 25; o.stock[3] = 140; o.up[0] = 3; o.loc = 2; o.pend = 0xFF; o.unlocked = 15; for (int i = 0; i < 4; i++) { o.sat[i] = 0.8f; o.pop[i] = 0.6f; } o.rep = 0.75f; o.recipe[0] = 6; o.recipe[1] = 3; o.recipe[2] = 3; o.price = 180; fwrite(&o, sizeof o, 1, f); }
    fclose(f);
    lemon_open(lv_scr_act(), on_exit_cb); run(200);
    f = fopen("/tmp/lemon_fat/games/lemon.dat", "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fclose(f);
    int day = v == '1' ? 9 : v == '2' ? 21 : 33; const char *bak = v == '1' ? "/tmp/lemon_fat/games/lemon_v1.bak" : v == '2' ? "/tmp/lemon_fat/games/lemon_v2.bak" : "/tmp/lemon_fat/games/lemon_v3.bak";
    bool ok = lu_s.magic == LM_MAGIC4 && lu_s.day == day && lu_s.rep > 0.2f && lu_s.rep <= 1 && lu_s.loc < 4 && (lu_s.unlocked & 1) && lu_s.psat[2][3] == 128 && lu_s.sat[5] > 0.2f;
    if (v == '3') ok = ok && lu_s.cash == 91234 && lu_s.up[0] == 3 && lu_s.loc == 2 && lu_s.unlocked == 15;
    printf("%s: day %u cash %u lemons %u rep %.2f file %ld B (LmSave %zu) bak %s -> %s\n", mode, lu_s.day, lu_s.cash, lu_s.stock[0], lu_s.rep, sz, sizeof(LmSave), access(bak, 0) == 0 ? "yes" : "no", ok ? "ok" : "FAIL");
    ok = ok && access(bak, 0) == 0;
    tapid(LUH_PLAY); check("migrated_morning", false); lu_s.stock[1] = 30; lu_s.stock[2] = 100; lu_s.stock[3] = 90; lu_s.cash += 5000; lu_start_day(); run(1000); if (lu_state == LUS_DAY) tapid(LUH_SKIP); run(500); ok = ok && lu_state == LUS_REPORT; printf("  report reached: %s\n", lu_state == LUS_REPORT ? "yes" : "NO");
    lemon_close(); return ok && !sim_fail ? 0 : 1;
  }
  lemon_open(lv_scr_act(), on_exit_cb); run(200);
  if (!strcmp(mode, "check")) { visit(false, false); lemon_close(); return sim_summary(); }
  if (!strcmp(mode, "shots")) { visit(true, true); lemon_close(); return sim_summary(); }
  if (!strcmp(mode, "soak")) {
    tapid(LUH_PLAY);
    for (int d = 0; d < 60; d++) {
      lu_s.cash += 500; lm_restock(&lu_s, 70); lu_s.price = 125; lu_go_morning();
      lu_start_day(); if (lu_state != LUS_DAY) { printf("could not open day %d\n", d); return 1; }
      if (d % 2) { run(4000); tapid(LUH_SKIP); } else { lu_speed = 4; for (int k = 0; k < 4000 && lu_state == LUS_DAY; k++) run(50); }
      run(300); if (lu_state != LUS_REPORT) { printf("no report day %d (state %d)\n", d, lu_state); return 1; }
      tapid(LUH_NEXT);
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
