// v14 Games: simple Notion-minimal list (same look as Settings). Included from puck_ota.ino after nav_apply()/lock_game/ui_style.h.
// Each game module: <x>_open(lv_obj_t*, void(*on_exit)(void)), <x>_close() (idempotent), <x>_running().
// Crash-safety rules: a game's UI is never deleted from inside its own event handler. A module's Back button only calls on_exit;
// on_exit just queues an async job; that job calls <x>_close() (deletes the module UI) and THEN queues the container delete (FIFO).
#pragma once
#include <Preferences.h>
#include "game_sudoku.h"
#include "game_poker.h"      // v22
#include "game_xiangqi.h"    // v22
#include "game_lemon.h"      // v31
#include "game_tama.h"       // v51: Pikachu Tamagotchi
#include "games_icons.h"     // v24: 28x28 2-bit icons (tools_icons.py)

// light: a calm game (the pet) -> normal screen timeout, Power saver CPU speed and a 5 ms loop instead of the game boost (power_save.h, loop())
struct GhGame { const char *name; const lv_img_dsc_t *icon; void (*open)(lv_obj_t *, void (*)(void)); void (*close)(); bool light; };
static const GhGame gh_games[5] = {
  { "Pikachu", &tmi_hub, tama_open, tama_close, true },
  { "Sudoku", &ic_sudoku, sudoku_open, sudoku_close, false },
  { "Poker", &ic_poker, poker_open, poker_close, false },
  { "Chinese chess", &ic_xiangqi, xiangqi_open, xiangqi_close, false },
  { "Lemonade Stand", &ic_lemon, lemon_open, lemon_close, false },
};
#define GH_N 5
enum { GH_TAMA = 0, GH_SUDOKU, GH_POKER, GH_XQ, GH_LEMON };
static lv_obj_t *gh_sub[GH_N], *gh_title[GH_N], *gh_list = NULL, *gh_cont = NULL;
static int gh_cur = -1, gh_pending = -1;
static bool gh_light() { return gh_cur >= 0 && gh_games[gh_cur].light; }

static void gh_mem(const char *tag) {
  Serial.printf("[games] %s heap=%u (min %u, largest block %u) psram=%u\n", tag, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
    (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
static int gh_get_int(const char *key) {
  Preferences p; int v = 0;
  if (p.begin("games", true)) {
    if (p.isKey(key)) switch (p.getType(key)) {
      case PT_I32: v = p.getInt(key, 0); break;
      case PT_U32: v = (int)p.getUInt(key, 0); break;
      default: break;
    }
    p.end();
  }
  return v;
}
static void gh_refresh() {   // v51: short one-line subtitles (the row clips with "..." anyway)
  char t[48];
  for (int i = 0; i < GH_N; i++) {
    if (!gh_sub[i]) continue;
    if (i == GH_TAMA) tama_hub_text(t, sizeof t);
    else if (i == GH_POKER) snprintf(t, sizeof t, "Hold'em vs bots");
    else if (i == GH_XQ) snprintf(t, sizeof t, "Xiangqi vs the puck");
    else if (i == GH_LEMON) lemon_hub_text(t, sizeof t);
    else {   // Sudoku: best times per difficulty
      const char *k[3] = {"sdk_e", "sdk_m", "sdk_h"}; char a[3][8];
      for (int d = 0; d < 3; d++) { int s = gh_get_int(k[d]); if (s) snprintf(a[d], 8, "%d:%02d", s / 60, s % 60); else strcpy(a[d], "--"); }
      if (!gh_get_int(k[0]) && !gh_get_int(k[1]) && !gh_get_int(k[2])) snprintf(t, sizeof t, "Classic 9x9 puzzles"); else snprintf(t, sizeof t, "Best %s %s %s", a[0], a[1], a[2]);
    }
    lv_label_set_text(gh_sub[i], t);
  }
}
static void gh_del_cont_async(void *o) { lv_obj_del((lv_obj_t *)o); }
static void gh_teardown() {
  if (gh_cur < 0) return;
  Serial.printf("[games] close %s\n", gh_games[gh_cur].name);
  gh_games[gh_cur].close();                                              // deletes the module's own UI (idempotent)
  if (gh_cont) { lv_async_call(gh_del_cont_async, gh_cont); gh_cont = NULL; }   // container goes last, outside any event
  gh_cur = -1; lock_game = false; nav_apply(); gh_refresh();
  gh_mem("after close");
}
static void gh_exit_async(void *) { gh_teardown(); }
static void gh_on_exit() { lv_async_call(gh_exit_async, NULL); }   // called from the game's button event: only queue work
static void gh_launch_async(void *) {
  int i = gh_pending; gh_pending = -1;
  if (i < 0 || gh_cur >= 0) return;
  gh_cont = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(gh_cont);
  lv_obj_set_size(gh_cont, 360, 360); lv_obj_set_pos(gh_cont, 0, 0);
  lv_obj_set_style_bg_color(gh_cont, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(gh_cont, LV_OPA_COVER, 0);
  lv_obj_clear_flag(gh_cont, LV_OBJ_FLAG_SCROLLABLE);
  gh_cur = i; lock_game = true; nav_apply();
  gh_mem("before open"); Serial.printf("[games] open %s\n", gh_games[i].name);
  gh_games[i].open(gh_cont, gh_on_exit);
  gh_mem("after open");
}
static void gh_row_cb(lv_event_t *e) {
  if (gh_cur >= 0 || gh_pending >= 0) return;
  gh_pending = (int)(intptr_t)lv_event_get_user_data(e);
  lv_async_call(gh_launch_async, NULL);
}
// Self-test: long-press the "Games" title -> opens/closes every game 10x, logging heap (serial 115200)
static int gh_stress = 0; static uint32_t gh_stress_t = 0;
static void gh_stress_cb(lv_event_t *e) { if (!gh_stress && gh_cur < 0) { gh_stress = 1; gh_stress_t = millis(); Serial.println("[games] stress test start"); gh_mem("stress start"); } }
static void gh_stress_step() {
  if (!gh_stress || millis() - gh_stress_t < 500) return;
  gh_stress_t = millis();
  int idx = (gh_stress - 1) / 2;
  if (idx >= GH_N * 10) { gh_stress = 0; gh_mem("stress done"); Serial.println("[games] stress test done"); return; }
  if (gh_stress & 1) { gh_pending = idx % GH_N; gh_launch_async(NULL); } else gh_teardown();
  gh_stress++;
}
#define GH_LIST_W 230
#define GH_LIST_H 192    // 4 rows visible; corners (65,84) / (295,276): 148.7 px from the centre
#define GH_LIST_Y 84
#define GH_ROW_H 48
#define GH_TXT_X 46
#define GH_TXT_W (GH_LIST_W - GH_TXT_X - 24)   // up to the chevron
static void gh_build(lv_obj_t *t) {
  { Preferences p; if (p.begin("puck", false)) { p.remove("g_best"); p.remove("g_axis"); p.end(); } }                 // Drive game keys (v12)
  { Preferences p; if (p.begin("games", false)) { p.remove("2048"); p.remove("flappy"); p.remove("snake"); p.end(); } }   // old game scores (2048 v14, Flappy/Snake v20)
  lv_obj_t *h = ui_title(t, "Games");
  { // hidden dev stress test: long-press the heading. v49: a 120x44 invisible hit box just below the heading (inside the safe circle), not the old 110x62 box that reached y 26
    lv_obj_t *hb = lv_obj_create(t); lv_obj_remove_style_all(hb); lv_obj_set_size(hb, 120, 44); lv_obj_set_pos(hb, 120, 46);
    lv_obj_add_flag(hb, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(hb, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_event_cb(hb, gh_stress_cb, LV_EVENT_LONG_PRESSED, NULL); }
  ui_divider(t, 220, 62);
  // v51: 5+ games -> a vertically scrolling list. The list box (230x192 at y 84) has every corner inside the 150 px safe circle, and rows are
  // clipped to it, so whatever part of a row is visible (and tappable) is inside the circle. Rows are 48 px: title (16 px font) at y 5,
  // subtitle (12 px) at y 27, both single-line with a fixed width and "..." (v49 bug: the subtitle's align call sat inside a comment, so it
  // was drawn at the row's top-left over the title).
  gh_list = lv_obj_create(t); lv_obj_t *list = gh_list; lv_obj_remove_style_all(list);
  lv_obj_set_size(list, GH_LIST_W, GH_LIST_H); lv_obj_set_pos(list, (360 - GH_LIST_W) / 2, GH_LIST_Y);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_scroll_dir(list, LV_DIR_VER); lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ON);
  lv_obj_set_style_bg_opa(list, LV_OPA_60, LV_PART_SCROLLBAR); lv_obj_set_style_bg_color(list, lv_color_hex(C_GREY), LV_PART_SCROLLBAR);   // always-on thin bar: "more below"
  lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR); lv_obj_set_style_radius(list, 2, LV_PART_SCROLLBAR); lv_obj_set_style_pad_right(list, 1, LV_PART_SCROLLBAR);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE); lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC); lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLL_MOMENTUM);
  for (int i = 0; i < GH_N; i++) {
    lv_obj_t *r = lv_obj_create(list); lv_obj_remove_style_all(r);
    lv_obj_set_size(r, GH_LIST_W, GH_ROW_H);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_flag(r, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(C_PRESS), LV_STATE_PRESSED);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0); lv_obj_set_style_border_width(r, i < GH_N - 1 ? 1 : 0, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(C_DIV), 0);
    lv_obj_add_event_cb(r, gh_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_t *ic = lv_img_create(r); lv_img_set_src(ic, gh_games[i].icon); lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE); lv_obj_align(ic, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_t *ti = gh_title[i] = ui_label(r, &lv_font_montserrat_16, C_TEXT, 0, gh_games[i].name);
    lv_label_set_long_mode(ti, LV_LABEL_LONG_DOT); lv_obj_set_size(ti, GH_TXT_W, 20);
    lv_obj_set_style_text_align(ti, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(ti, GH_TXT_X, 5);
    gh_sub[i] = ui_label(r, &lv_font_montserrat_12, C_GREY, 0, "");
    lv_label_set_long_mode(gh_sub[i], LV_LABEL_LONG_DOT); lv_obj_set_size(gh_sub[i], GH_TXT_W, 16);
    lv_obj_set_style_text_align(gh_sub[i], LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(gh_sub[i], GH_TXT_X, 27);
    lv_obj_t *ch = ui_label(r, &lv_font_montserrat_12, C_LINE, 0, LV_SYMBOL_RIGHT); lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -8, 0);
  }
  gh_refresh();
}
// every loop; closes a running game when the page is left
static void gh_tick(bool visible) {
  gh_stress_step();
  if (gh_cur >= 0 && !visible) gh_teardown();
  // v16: best scores are cached in the row labels (read at boot + after every game closes); no NVS reads mid-swipe
}
