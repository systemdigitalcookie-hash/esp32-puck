// Edge-tap check + behaviour tests for the Games hub and the other games (v49): ./run.sh apps [shots]
// Visits every screen/state of the hub, Sudoku, Poker and Chinese chess, runs ui_safe_tap on each, and plays a little through real taps.
#include "sim.h"
#include "sim_rtos.h"
#include "games_hub.h"
static void noop() {}
static int fails = 0;
#define EXPECT(c, msg) do { if (!(c)) { printf("  TEST FAIL: %s\n", msg); fails++; } } while (0)
static bool ov = false;
static void V(const char *n) { check(n, ov); if (ov) shot(n); }
static bool click_label(lv_obj_t *o, const char *name) {   // click the first visible clickable object whose label contains `name`
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE))
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) { lv_obj_t *c = lv_obj_get_child(o, i);
      if (lv_obj_check_type(c, &lv_label_class) && strstr(lv_label_get_text(c), name)) { lv_event_send(o, LV_EVENT_CLICKED, NULL); run(150); return true; } }
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) if (click_label(lv_obj_get_child(o, i), name)) return true;
  return false;
}
static bool tap_label(lv_obj_t *o, const char *name) {   // REAL touch at the centre of the object's click area
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) { lv_obj_t *c = lv_obj_get_child(o, i);
    if (lv_obj_check_type(c, &lv_label_class) && lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && strstr(lv_label_get_text(c), name)) {
      lv_area_t a; lv_obj_get_click_area(o, &a); tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); return true; } }
  for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) if (tap_label(lv_obj_get_child(o, i), name)) return true;
  return false;
}
static void hub() {
  // same container as the firmware: a tile of a 360x360 tileview (puck_ota.ino)
  lv_obj_t *tv = lv_tileview_create(lv_scr_act()); lv_obj_set_size(tv, 360, 360); lv_obj_set_pos(tv, 0, 0); lv_obj_set_style_bg_color(tv, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(tv, LV_OPA_COVER, 0);
  lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF); lv_obj_t *t = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT); gh_build(t); V("a00_hub"); lv_obj_del(tv); run(100);
}
// ---------------- Sudoku ----------------
static void sudoku() {
  // an existing (v46-format) save must still load: write one the way v46 did, then Continue
  { SdkSave s; memset(&s, 0, sizeof s); s.magic = 0x5344; s.secs = 123; s.diff = 1; sudoku_generate(1, s.sol, s.giv); memcpy(s.val, s.giv, 81);
    int fill = 0; for (int i = 0; i < 81 && fill < 10; i++) if (!s.giv[i]) { s.val[i] = s.sol[i]; fill++; }
    Preferences p; p.begin("games", false); p.putBytes("sdk_s", &s, sizeof s); p.end(); }
  sudoku_open(lv_scr_act(), noop); run(300); V("b00_sudoku_start");
  EXPECT(click_label(lv_scr_act(), "Continue"), "Continue row present");
  EXPECT(sdk_playing && sdk_diff == 1 && sdk_secs >= 123, "old save loads (Medium, time kept)");
  int filled = 0; for (int i = 0; i < 81; i++) if (sdk_val[i] && !sdk_giv[i]) filled++; EXPECT(filled == 10, "old save keeps the 10 entered digits");
  run(300); V("b01_sudoku_board");
  // real taps: box 4 (centre) -> zoom; pick the first empty cell; digit
  tap(SDK_BX + SDK_BOXW + SDK_BOXW / 2, SDK_BY + SDK_BOXW + SDK_BOXW / 2); run(300);
  EXPECT(sdk_zbox == 4, "tap on the centre box zooms to box 4"); V("b02_sudoku_zoom");
  int emp = -1; for (int j = 0; j < 9; j++) { int i = sdk_zcell(4, j); if (!sdk_giv[i] && !sdk_val[i]) { emp = j; break; } }
  if (emp >= 0) { int i = sdk_zcell(4, emp); tap(SDK_ZX + (emp % 3) * SDK_ZC + 22, SDK_ZY + (emp / 3) * SDK_ZC + 22); EXPECT(sdk_sel == i, "tap on a big cell selects it");
    int d = sdk_sol[i]; tap(SDK_PX + ((d - 1) % 5) * 44 + 22, SDK_PY + ((d - 1) / 5) * 44 + 22); EXPECT(sdk_val[i] == d, "pad digit enters the value");
    V("b03_sudoku_zoom_filled");
    tap(SDK_PX + 4 * 44 + 22, SDK_PY + 44 + 22); EXPECT(sdk_val[i] == 0, "Erase clears it"); }
  tap(250 + 22, 84 + 22); run(300); EXPECT(sdk_zbox == 5, "next-box arrow"); tap(66 + 22, 84 + 22); run(300); EXPECT(sdk_zbox == 4, "previous-box arrow");
  tap(66 + 22, 132 + 22); run(300); EXPECT(sdk_zbox == -1, "Board button returns to the board"); V("b04_sudoku_board_after");
  // play the whole puzzle through the zoom view -> win
  for (int b = 0; b < 9 && sdk_playing; b++) { tap(SDK_BX + (b % 3) * SDK_BOXW + 33, SDK_BY + (b / 3) * SDK_BOXW + 33);
    for (int j = 0; j < 9; j++) { int i = sdk_zcell(b, j); if (sdk_giv[i] || sdk_val[i] == sdk_sol[i]) continue;
      tap(SDK_ZX + (j % 3) * SDK_ZC + 22, SDK_ZY + (j / 3) * SDK_ZC + 22); int d = sdk_sol[i]; tap(SDK_PX + ((d - 1) % 5) * 44 + 22, SDK_PY + ((d - 1) / 5) * 44 + 22); if (!sdk_playing) break; }
    if (sdk_playing) { tap(66 + 22, 132 + 22); run(100); } }
  EXPECT(!sdk_playing, "solving through the zoom view wins"); run(300); V("b05_sudoku_win");
  sudoku_close(); run(100);
  // a fresh game, plain start with all three difficulty rows + Continue (save exists again after a new game)
  { Preferences p; p.begin("games", false); p.remove("sdk_s"); p.end(); }
  sudoku_open(lv_scr_act(), noop); run(300); V("b06_sudoku_start_nosave");
  fire(sdk_row_cb, 0); run(300); V("b07_sudoku_new_board"); fire(sdk_box_cb, 0); V("b08_sudoku_zoom_new"); sudoku_close(); run(100);
}
// ---------------- Poker ----------------
static void poker() {
  poker_open(lv_scr_act(), noop); run(300); V("c00_poker_start");
  fire(pk_settings_cb); V("c01_poker_settings"); fire(pk_set_done_cb);
  fire(pk_play_cb); run(300);
  for (int k = 0; k < 400 && pk_state != PKS_PLAYER && pk_state != PKS_OVER; k++) run(100);
  EXPECT(pk_state == PKS_PLAYER, "poker reaches the player's turn"); V("c02_poker_turn");
  gm_pull_show(&pk_pull, true); V("c03_poker_pullmenu"); gm_pull_show(&pk_pull, false); run(300);
  tap_label(lv_scr_act(), "Raise"); run(200); EXPECT(pk_raise_open, "Raise opens the size row (real tap)"); V("c04_poker_raise_sizes");
  EXPECT(click_label(lv_scr_act(), LV_SYMBOL_CLOSE), "cancel"); EXPECT(!pk_raise_open, "cancel closes the size row"); run(200);
  uint32_t before = pk_state; (void)before;
  tap_label(lv_scr_act(), "Fold"); run(200);
  for (int k = 0; k < 400 && pk_state != PKS_OVER; k++) run(100);
  EXPECT(pk_state == PKS_OVER, "hand ends after a fold"); V("c05_poker_next_hand");
  // knockout overlay
  pk_gover = 1; pk_place = 3; pk_refresh(); V("c06_poker_out");
  pk_gover = 0; poker_close(); run(100);
}
// ---------------- Xiangqi ----------------
static void xiangqi() {
  xiangqi_open(lv_scr_act(), noop); run(300); V("d00_xq_start");
  fire(xq_settings_cb); V("d01_xq_settings"); fire(xq_set_done_cb);
  fire(xq_play_cb); run(300); V("d02_xq_board");
  // every intersection and the grid corners must sit inside the safe circle
  { int worst = 0; for (int q = 0; q < 90; q++) { int dx = xq_px(q % 9) - 180, dy = xq_py(q / 9) - 180; int d2 = dx * dx + dy * dy; if (d2 > worst) worst = d2; }
    printf("  xiangqi: farthest intersection %.0f px from the centre (limit %d)\n", sqrt((double)worst), UI_SAFE_R); EXPECT(worst <= UI_SAFE_R * UI_SAFE_R, "all 90 points inside the safe circle"); }
  // real taps with a few px of error: select the red cannon at (row 7, col 1), then a legal target
  { int sq = 7 * 9 + 1; tap(xq_px(1) + 7, xq_py(7) - 6); EXPECT(xq_sel == sq, "tap ~9 px off a piece still selects it"); V("d03_xq_selected");
    EXPECT(xq_ntg > 0, "legal moves shown"); int tg = xq_tg[0]; tap(xq_px(tg % 9) - 8, xq_py(tg / 9) + 8); run(300);
    EXPECT(xq_sel == -1 && xq_pos.b[tg] > 0, "tap ~11 px off a dot plays the move"); }
  for (int k = 0; k < 400 && xq_ai_busy; k++) run(100);
  run(400); V("d04_xq_after_move");
  gm_pull_show(&xq_pull, true); V("d05_xq_pullmenu"); 
  { lv_obj_t *u = xq_undo_btn; EXPECT(u && !lv_obj_has_state(u, LV_STATE_DISABLED), "Undo enabled in the pill"); if (u) { lv_area_t a; lv_obj_get_click_area(u, &a); tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); run(300); } }
  EXPECT(xq_s.nh == 0, "Undo (real tap in the pull menu) takes the move back"); EXPECT(!xq_pull.shown, "pill closes after Undo");
  xiangqi_close(); run(100);
}
static void fuzz(int seed) {   // random taps on every screen of every game (ASAN catches crashes / leaks of widgets)
  srand(seed);
  struct { void (*open)(lv_obj_t *, void (*)(void)); void (*close)(void); } g[] = {{sudoku_open, sudoku_close}, {poker_open, poker_close}, {xiangqi_open, xiangqi_close}};
  for (auto &x : g) { x.open(lv_scr_act(), noop); run(200);
    for (int i = 0; i < 500; i++) { int r = rand() % 100; if (r < 88) tap(rand() % 360, rand() % 360); else if (r < 98) run(rand() % 1500); else { x.close(); x.open(lv_scr_act(), noop); } }
    x.close(); run(100); }
  printf("apps fuzz ok (seed %d)\n", seed);
}
int main(int argc, char **argv) {
  sim_init(); if (getenv("SIM_OUT")) sim_out = getenv("SIM_OUT"); ov = argc > 1 && !strcmp(argv[1], "shots");
  system("mkdir -p /tmp/lemon_fat/games && rm -f /tmp/lemon_fat/games/*");
  if (argc > 1 && !strcmp(argv[1], "fuzz")) { fuzz(argc > 2 ? atoi(argv[2]) : 1); return 0; }
  hub(); sudoku(); poker(); xiangqi();
  printf("behaviour tests: %s\n", fails ? "FAIL" : "ok");
  return (sim_summary() || fails) ? 1 : 0;
}
