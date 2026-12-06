// Edge-tap report for the other games (v45): opens the Games hub and each game, checks the start screen and the first in-game screen.
// Report only: these apps are not changed in v45 (exit code is always 0 unless something crashes).
#include "sim.h"
#include "sim_rtos.h"
#include "games_hub.h"
static void noop() {}
static bool sim_click_label(lv_obj_t *o, const char *const *names) {   // click the first visible clickable object whose label matches
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE))
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) { lv_obj_t *c = lv_obj_get_child(o, i); if (!lv_obj_check_type(c, &lv_label_class)) continue;
      for (int n = 0; names[n]; n++) if (strstr(lv_label_get_text(c), names[n])) { lv_event_send(o, LV_EVENT_CLICKED, NULL); return true; } }
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) if (sim_click_label(lv_obj_get_child(o, i), names)) return true;
  return false;
}
int main(int argc, char **argv) {
  sim_init(); if (getenv("SIM_OUT")) sim_out = getenv("SIM_OUT"); bool ov = argc > 1 && !strcmp(argv[1], "shots");
  system("mkdir -p /tmp/lemon_fat/games");
  static const char *play[] = {"Play", "Continue", "New game", "Easy", NULL};
  struct { const char *n; void (*open)(lv_obj_t *, void (*)(void)); void (*close)(void); } g[] = {
    {"sudoku", sudoku_open, sudoku_close}, {"poker", poker_open, poker_close}, {"xiangqi", xiangqi_open, xiangqi_close}};
  { lv_obj_t *t = lv_obj_create(lv_scr_act()); lv_obj_set_size(t, 360, 360); lv_obj_set_pos(t, 0, 0); gh_build(t); check("hub", ov); lv_obj_del(t); }
  for (auto &x : g) {
    char b[48]; x.open(lv_scr_act(), noop); run(300); snprintf(b, sizeof b, "%s_start", x.n); check(b, ov);
    if (sim_click_label(lv_scr_act(), play)) { run(800); snprintf(b, sizeof b, "%s_game", x.n); check(b, ov); }
    x.close(); run(200);
  }
  sim_summary(); return 0;
}
