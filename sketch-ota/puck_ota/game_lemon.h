// Lemonade Stand for the puck Games list (v31). Header-only, UI prefix lu_; the rules live in lemon_logic.h (PC-tested, tests/lemon_test.c)
// and are a C port of the simulation of Gamez0/lemonade-tycoon (MIT, see the notice in lemon_logic.h). Art is original (LVGL shapes + lemon_icons.h).
// API: lemon_open(parent, on_exit), lemon_close(), lemon_running(). Progress persists in FAT /games/lemon.dat (magic LMN1).
// Daily loop: Morning (forecast, Shop, Recipe, Upgrades/location) -> Open stand (100 ms game ticks, 1x / 4x / Skip) -> Evening report -> next day.
// Round-screen rules: every control sits inside the safe circle (x 60..300 between y 70..300), >= 44 px touch targets (size + ext click area).
#pragma once
#include "games_common.h"
#include "lemon_logic.h"
#include "lemon_icons.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "lv_mem_puck.h"
#endif

enum { LUS_MENU = 0, LUS_MORNING, LUS_SHOP, LUS_RECIPE, LUS_UP, LUS_DAY, LUS_REPORT };
#define LU_FIGS 12
typedef struct { lv_obj_t *c, *bub, *bi; int16_t id; int16_t x, y, tx, ty; uint8_t mode; uint16_t ttl; } LuFig;   // mode 0 free, 1 queue, 2 leaving
typedef struct { lv_obj_t *g[3]; lv_obj_t *t; } LuWx;

static LmSave lu_s; static LmDay lu_d;
static int lu_state = LUS_MENU, lu_shop_item = 0, lu_speed = 1; static uint32_t lu_acc = 0, lu_end_t = 0, lu_msg_t = 0;
static bool lu_confirm_new = false, lu_bankrupt = false;
static void (*lu_exit_cb)(void) = NULL;
static lv_obj_t *lemon_root = NULL, *lu_p[8];   // panels indexed by LUS_*, [LUS_MENU] = start; [7] = settings
static GmStart lu_st; static GmPull lu_pull_m, lu_pull_d; static lv_timer_t *lu_tm = NULL;
// morning
static LuWx lu_wx[3]; static lv_obj_t *lu_m_title, *lu_m_loc, *lu_m_exp, *lu_m_stock, *lu_m_msg, *lu_m_goal, *lu_m_open, *lu_m_open_l;
// shop / recipe / upgrades
static lv_obj_t *lu_sh_cash, *lu_sh_info, *lu_sh_sel[4], *lu_sh_pk[3], *lu_sh_pk_l[3];
static lv_obj_t *lu_r_val[4], *lu_r_hint, *lu_r_hint2, *lu_u_sub[7], *lu_u_msg, *lu_set_sub;
// day
static lv_obj_t *lu_sky, *lu_hud1, *lu_hud2, *lu_bar, *lu_stock, *lu_sold, *lu_speed_l, *lu_awn[6], *lu_dec[3]; static LuWx lu_dwx; static LuFig lu_fig[LU_FIGS];
// report
static lv_obj_t *lu_rp_title, *lu_rp_l[7], *lu_rp_v[7], *lu_rp_note;

static void lu_money(char *b, size_t n, int32_t c) {
  bool neg = c < 0; if (neg) c = -c;
  if (c >= 100000) snprintf(b, n, "%s$%d,%03d.%02d", neg ? "-" : "", (int)(c / 100000), (int)((c / 100) % 1000), (int)(c % 100));
  else snprintf(b, n, "%s$%d.%02d", neg ? "-" : "", (int)(c / 100), (int)(c % 100));
}
static void lu_save() { lu_s.magic = 0x4C4D4E31u; gm_save("/games/lemon.dat", &lu_s, sizeof lu_s); }
static void lu_load_file() {
  LmSave t;
  if (gm_load("/games/lemon.dat", &t, sizeof t) && t.magic == 0x4C4D4E31u && t.day >= 1 && t.day < 9999) lu_s = t; else { memset(&lu_s, 0, sizeof lu_s); lm_new(&lu_s, esp_random()); }
  lu_s.pend = 0xFF; if (lu_s.price < 25 || lu_s.price > 500) lu_s.price = 150;
}
// one-line summary for the Games hub row (reads the small save file; called at boot and after a game closes)
static void lemon_hub_text(char *out, size_t n) {
  LmSave t; char m[16];
  if (gm_load("/games/lemon.dat", &t, sizeof t) && t.magic == 0x4C4D4E31u) { lu_money(m, sizeof m, (int32_t)t.cash); snprintf(out, n, "Day %d - %s%s", t.day, m, t.won ? " - goal reached" : ""); }
  else snprintf(out, n, "Run a stand, reach $500");
}
// ---------- small widget helpers ----------
static lv_obj_t *lu_btn(lv_obj_t *p, int x, int y, int w, int h, const char *t, lv_obj_t **lbl, lv_event_cb_t cb, int arg) {
  lv_obj_t *b = ui_btn(p, w, h, t, lbl); lv_obj_set_pos(b, x, y); lv_obj_set_ext_click_area(b, 5);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_ALL, (void *)(intptr_t)arg);
  lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED); return b;
}
static void lu_dark(lv_obj_t *b, lv_obj_t *l) {
  lv_obj_set_style_bg_color(b, lv_color_hex(C_TEXT), 0); lv_obj_set_style_border_width(b, 0, 0); lv_obj_set_style_bg_color(b, lv_color_hex(0x55534C), LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(b, lv_color_hex(0xB9B8B3), LV_STATE_DISABLED); lv_obj_set_style_opa(b, LV_OPA_COVER, LV_STATE_DISABLED);   // disabled: light grey, text still readable
  if (l) lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
}
static lv_obj_t *lu_txt(lv_obj_t *p, const lv_font_t *f, uint32_t col, int w, int y, const char *t) { lv_obj_t *l = ui_label(p, f, col, w, t); lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y); return l; }
static bool lu_click(lv_event_t *e) { lv_event_code_t c = lv_event_get_code(e); return c == LV_EVENT_CLICKED || c == LV_EVENT_LONG_PRESSED_REPEAT; }
static void lu_show(int st) {
  for (int i = 0; i < 8; i++) if (lu_p[i]) lv_obj_add_flag(lu_p[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lu_p[st], LV_OBJ_FLAG_HIDDEN);
  lu_state = st; gm_pull_reset(&lu_pull_m); gm_pull_reset(&lu_pull_d);
}
// ---------- weather icons (made of shapes) ----------
static void lu_wx_build(LuWx *w, lv_obj_t *p, int cx, int y) {
  lv_obj_t *s = gm_box(p, cx - 18, y, 36, 30, 0xFFFFFFFFu, 0, 0, 0); w->g[0] = s;   // sun
  gm_box(s, 8, 4, 20, 20, 0xF5B700, 10, 0, 0); gm_box(s, 16, 0, 4, 5, 0xF5B700, 1, 0, 0); gm_box(s, 16, 25, 4, 5, 0xF5B700, 1, 0, 0); gm_box(s, 1, 13, 5, 4, 0xF5B700, 1, 0, 0); gm_box(s, 30, 13, 5, 4, 0xF5B700, 1, 0, 0);
  lv_obj_t *c = gm_box(p, cx - 18, y, 36, 30, 0xFFFFFFFFu, 0, 0, 0); w->g[1] = c;   // cloud
  gm_box(c, 3, 10, 14, 14, 0xB4BCC8, 7, 0, 0); gm_box(c, 10, 4, 18, 18, 0xB4BCC8, 9, 0, 0); gm_box(c, 21, 10, 13, 14, 0xB4BCC8, 7, 0, 0); gm_box(c, 8, 14, 22, 10, 0xB4BCC8, 3, 0, 0);
  lv_obj_t *r = gm_box(p, cx - 18, y, 36, 30, 0xFFFFFFFFu, 0, 0, 0); w->g[2] = r;   // rain
  gm_box(r, 3, 4, 14, 12, 0x8E9AAB, 6, 0, 0); gm_box(r, 10, 0, 18, 16, 0x8E9AAB, 8, 0, 0); gm_box(r, 21, 4, 13, 12, 0x8E9AAB, 6, 0, 0); gm_box(r, 8, 8, 22, 8, 0x8E9AAB, 3, 0, 0);
  gm_box(r, 9, 20, 3, 8, 0x4A90D9, 1, 0, 0); gm_box(r, 17, 21, 3, 8, 0x4A90D9, 1, 0, 0); gm_box(r, 25, 20, 3, 8, 0x4A90D9, 1, 0, 0);
  w->t = NULL;
}
static void lu_wx_set(LuWx *w, int label) { for (int i = 0; i < 3; i++) { if (i == label) lv_obj_clear_flag(w->g[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(w->g[i], LV_OBJ_FLAG_HIDDEN); } }
// ---------- morning ----------
static void lu_missing_text(char *b, size_t n) {
  int m[LM_NITEMS]; lm_missing(&lu_s, m); b[0] = 0; const char *nm[4] = {"lemons", "sugar", "ice", "cups"}; int c = 0;
  for (int i = 0; i < 4; i++) if (m[i] > 0) { size_t l = strlen(b); snprintf(b + l, n - l, "%s%s", c++ ? ", " : "Need: ", nm[i]); }
}
static void lu_morning_refresh() {
  char b[80], m[16]; LmSave *g = &lu_s;
  lu_money(m, sizeof m, (int32_t)g->cash); snprintf(b, sizeof b, "Day %d   %s", g->day, m); ui_set_text(lu_m_title, b);
  snprintf(b, sizeof b, "%s - %s", LM_LOC[lm_open_loc(g)].name, lm_news(g->day)->text); ui_set_text(lu_m_loc, b);
  static const char *pn[3] = {"AM", "Noon", "PM"};
  for (int i = 0; i < 3; i++) { lu_wx_set(&lu_wx[i], g->fc_label[i]); snprintf(b, sizeof b, "%s %dC", pn[i], g->fc_temp[i]); ui_set_text(lu_wx[i].t, b); }
  snprintf(b, sizeof b, "About %d customers expected", lm_expected_customers(g)); ui_set_text(lu_m_exp, b);
  snprintf(b, sizeof b, "Lemon %d  Sugar %d  Ice %d  Cup %d", g->stock[0], g->stock[1], g->stock[2] + lm_open_ice(g), g->stock[3]); ui_set_text(lu_m_stock, b);
  lu_bankrupt = lm_bankrupt(g);
  if (lu_bankrupt) { ui_set_text(lu_m_msg, "Out of cash for supplies. Start a new stand."); lv_label_set_text(lu_m_open_l, "New game"); lv_obj_clear_state(lu_m_open, LV_STATE_DISABLED); }
  else {
    lv_label_set_text(lu_m_open_l, "Open stand");
    bool ok = lm_can_open(g);
    if (ok) lv_obj_clear_state(lu_m_open, LV_STATE_DISABLED); else lv_obj_add_state(lu_m_open, LV_STATE_DISABLED);
    if (ok) { snprintf(b, sizeof b, "Ready: %d cups", lm_ready_cups(g)); ui_set_text(lu_m_msg, b); }
    else if (lm_ready_cups(g) == 0) { lu_missing_text(b, sizeof b); ui_set_text(lu_m_msg, b[0] ? b : "Buy supplies in the Shop"); }
    else { char f[16]; lu_money(f, sizeof f, (int32_t)lm_open_fees(g)); snprintf(b, sizeof b, "Can't pay today's costs (%s)", f); ui_set_text(lu_m_msg, b); }
  }
  lu_money(m, sizeof m, LM_GOAL);
  if (g->won) snprintf(b, sizeof b, "Goal %s reached in %d days!", m, g->best_days); else snprintf(b, sizeof b, "Goal: %s  (%d%%)", m, (int)(g->cash >= LM_GOAL ? 100 : g->cash * 100 / LM_GOAL));
  ui_set_text(lu_m_goal, b);
}
static void lu_go_morning() { lu_morning_refresh(); lu_show(LUS_MORNING); }
// ---------- shop ----------
static void lu_shop_refresh() {
  char b[64], m[16]; lu_money(m, sizeof m, (int32_t)lu_s.cash); snprintf(b, sizeof b, "Cash %s", m); ui_set_text(lu_sh_cash, b);
  int it = lu_shop_item;
  snprintf(b, sizeof b, "%s in stock: %d%s", LM_ITEM_NAME[it], lu_s.stock[it], it == LM_ICE ? "  (melts overnight)" : ""); ui_set_text(lu_sh_info, b);
  for (int i = 0; i < 4; i++) {
    lv_obj_set_style_bg_color(lu_sh_sel[i], lv_color_hex(i == it ? C_TEXT : C_BG), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(lu_sh_sel[i], 0), lv_color_hex(i == it ? 0xFFFFFF : C_TEXT), 0);
  }
  for (int k = 0; k < 3; k++) {
    snprintf(b, sizeof b, "+%d    ", LM_PACK_QTY[it][k]); char p[16]; lu_money(p, sizeof p, LM_PACK_PRICE[it][k]); strncat(b, p, sizeof b - strlen(b) - 1);
    lv_label_set_text(lu_sh_pk_l[k], b);
    if (lm_can_buy(&lu_s, it, k)) lv_obj_clear_state(lu_sh_pk[k], LV_STATE_DISABLED); else lv_obj_add_state(lu_sh_pk[k], LV_STATE_DISABLED);
  }
}
static void lu_shop_sel_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_shop_item = (int)(intptr_t)lv_event_get_user_data(e); lu_shop_refresh(); }
static void lu_shop_buy_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; if (lm_buy(&lu_s, lu_shop_item, (int)(intptr_t)lv_event_get_user_data(e))) lu_save(); lu_shop_refresh(); }
static void lu_open_shop_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_shop_refresh(); lu_show(LUS_SHOP); }
static void lu_done_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_save(); lu_go_morning(); }
// ---------- recipe ----------
static void lu_recipe_refresh() {
  char b[80], m[16];
  for (int i = 0; i < 3; i++) { snprintf(b, sizeof b, "%d", lu_s.recipe[i]); ui_set_text(lu_r_val[i], b); }
  lu_money(m, sizeof m, lu_s.price); ui_set_text(lu_r_val[3], m);
  int t = lm_avg_forecast_temp(&lu_s); LmTaste ta = lm_taste(lu_s.recipe, t);
  if (ta.ncomp == 0) snprintf(b, sizeof b, "Taste at %dC: just right", t);
  else if (ta.ncomp == 1) snprintf(b, sizeof b, "Taste at %dC: %s", t, LM_COMPLAINT[ta.comp[0]]);
  else snprintf(b, sizeof b, "Taste at %dC: %s, %s", t, LM_COMPLAINT[ta.comp[0]], LM_COMPLAINT[ta.comp[1]]);
  ui_set_text(lu_r_hint, b);
  int pc = lm_cups_per_pitcher(lu_s.recipe); int cost = (lu_s.recipe[0] * 8 + lu_s.recipe[1] * 4) / pc + lu_s.recipe[2] * 2 + 6;
  snprintf(b, sizeof b, "Pitcher = %d cups, cost ~%dc/cup. Best ice at %dC: %d", pc, cost, t, ta.pref_ice); ui_set_text(lu_r_hint2, b);
}
static void lu_rec_cb(lv_event_t *e) {
  if (!lu_click(e)) return; int id = (int)(intptr_t)lv_event_get_user_data(e); int row = id >> 1, dir = (id & 1) ? 1 : -1;
  if (row == 3) { int p = (int)lu_s.price + dir * 5; lu_s.price = (uint16_t)LM_CLAMP(p, 25, 500); }
  else { static const int mx[3] = {20, 10, 7}; int v = (int)lu_s.recipe[row] + dir; lu_s.recipe[row] = (uint8_t)LM_CLAMP(v, 0, mx[row]); }
  lu_recipe_refresh();
}
static void lu_open_recipe_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_recipe_refresh(); lu_show(LUS_RECIPE); }
// ---------- upgrades / location / staff / marketing ----------
static void lu_up_refresh() {
  char b[48], m[16]; LmSave *g = &lu_s;
  { int l = lm_open_loc(g); uint32_t fee = LM_LOC[l].rent + (l == g->loc ? 0 : LM_LOC[l].move); if (fee) { lu_money(m, sizeof m, fee); snprintf(b, sizeof b, "%s  %s", LM_LOC[l].name, m); } else snprintf(b, sizeof b, "%s  free", LM_LOC[l].name); ui_set_text(lu_u_sub[0], b); }
  if (LM_ADS_COST[g->ads]) { lu_money(m, sizeof m, LM_ADS_COST[g->ads]); snprintf(b, sizeof b, "%s  %s/day", LM_ADS_NAME[g->ads], m); } else snprintf(b, sizeof b, "%s", LM_ADS_NAME[g->ads]); ui_set_text(lu_u_sub[1], b);
  if (LM_STAFF_WAGE[g->staff]) { lu_money(m, sizeof m, LM_STAFF_WAGE[g->staff]); snprintf(b, sizeof b, "%s  %s/day", LM_STAFF_NAME[g->staff], m); } else snprintf(b, sizeof b, "%s", LM_STAFF_NAME[g->staff]); ui_set_text(lu_u_sub[2], b);
  for (int i = 0; i < 4; i++) {
    if (g->up[i] >= LM_UP_MAX[i]) snprintf(b, sizeof b, "Lv %d  maxed", g->up[i]);
    else { lu_money(m, sizeof m, (int32_t)lm_up_price(g, i)); snprintf(b, sizeof b, "Lv %d/%d  %s", g->up[i], LM_UP_MAX[i], m); }
    ui_set_text(lu_u_sub[3 + i], b);
  }
}
static void lu_up_msg(const char *t) { ui_set_text(lu_u_msg, t); }
static void lu_up_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; int id = (int)(intptr_t)lv_event_get_user_data(e); LmSave *g = &lu_s; char b[64];
  if (id == 0) {   // location: next unlocked one; show how to unlock the rest
    int cur = lm_open_loc(g), n = cur;
    for (int k = 1; k <= LM_NLOC; k++) { int c = (cur + k) % LM_NLOC; if ((g->unlocked >> c) & 1) { n = c; break; } }
    g->pend = n == g->loc ? 0xFF : (uint8_t)n;
    if (g->unlocked == (uint8_t)((1 << LM_NLOC) - 1)) snprintf(b, sizeof b, "Rent is paid each day you open there.");
    else { int l = (g->unlocked & 2) ? 2 : 1; snprintf(b, sizeof b, "%s unlocks: day %d, $%d sales, %d%% happy", LM_LOC[l].name, LM_LOC[l].days, LM_LOC[l].revenue / 100, (int)(LM_LOC[l].sat * 100)); }
    lu_up_msg(b);
  } else if (id == 1) { g->ads = (g->ads + 1) % 3; snprintf(b, sizeof b, "More passers-by: x%.2f traffic", LM_ADS_TRAFFIC[g->ads]); lu_up_msg(b); }
  else if (id == 2) { g->staff = (g->staff + 1) % 3; lu_up_msg(g->staff == 1 ? "Server: faster service" : g->staff == 2 ? "Host: customers wait longer" : "You run the stand alone"); }
  else {
    int u = id - 3; static const char *eff[4] = {"Cooler keeps leftover ice", "Ice maker: free ice each day", "Juicer: faster service", "Stand: prestige look"};
    if (g->up[u] >= LM_UP_MAX[u]) lu_up_msg("Fully upgraded");
    else if (lm_up_buy(g, u)) { snprintf(b, sizeof b, "Bought! %s", eff[u]); lu_up_msg(b); }
    else { char m[16]; lu_money(m, sizeof m, (int32_t)lm_up_price(g, u)); snprintf(b, sizeof b, "Need %s. %s", m, eff[u]); lu_up_msg(b); }
  }
  lu_save(); lu_up_refresh();
}
static void lu_open_up_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_up_refresh(); lu_up_msg("Swipe the list up for more"); lu_show(LUS_UP); }
// ---------- stand scene ----------
static const uint32_t LU_SKY[3] = {0xCFE9F7, 0xD9DDE3, 0xB2BFCC};
static const uint32_t LU_PCOL[11] = {0x3A6EA5, 0x8E44AD, 0xC0392B, 0x16A085, 0xD35400, 0x2C3E50, 0x27AE60, 0xB9770E, 0x7F8C8D, 0x884EA0, 0x2E86C1};
static void lu_style_stand() {
  int lv = lu_s.up[LM_STAND]; uint32_t a = lv == 0 ? 0xF4D03F : lv == 1 ? 0xE74C3C : lv == 2 ? 0xF4D03F : 0x9AA3AD;
  for (int i = 0; i < 6; i++) lv_obj_set_style_bg_color(lu_awn[i], lv_color_hex(i & 1 ? 0xFFFFFF : a), 0);
  for (int i = 0; i < 3; i++) lv_obj_add_flag(lu_dec[i], LV_OBJ_FLAG_HIDDEN);
  if (lv == 1) lv_obj_clear_flag(lu_dec[0], LV_OBJ_FLAG_HIDDEN);   // flag
  if (lv == 2) lv_obj_clear_flag(lu_dec[1], LV_OBJ_FLAG_HIDDEN);   // lemon on the roof
  if (lv >= 3) lv_obj_clear_flag(lu_dec[2], LV_OBJ_FLAG_HIDDEN);   // battlements
}
static LuFig *lu_find(int id) { for (int i = 0; i < LU_FIGS; i++) if (lu_fig[i].mode && lu_fig[i].id == id) return &lu_fig[i]; return NULL; }
static LuFig *lu_spawn(int id, int profile, int ty) {
  for (int i = 0; i < LU_FIGS; i++) if (!lu_fig[i].mode) {
    LuFig *f = &lu_fig[i]; f->id = (int16_t)id; f->mode = 1; f->x = 336; f->y = (int16_t)ty; f->tx = f->x; f->ty = f->y; f->ttl = 0;
    lv_obj_set_style_bg_color(lv_obj_get_child(f->c, 1), lv_color_hex(LU_PCOL[profile % 11]), 0);
    lv_obj_add_flag(f->bub, LV_OBJ_FLAG_HIDDEN); lv_obj_set_pos(f->c, f->x, f->y); lv_obj_clear_flag(f->c, LV_OBJ_FLAG_HIDDEN); return f;
  }
  return NULL;
}
static void lu_fig_free(LuFig *f) { f->mode = 0; lv_obj_add_flag(f->c, LV_OBJ_FLAG_HIDDEN); }
static void lu_figs_clear() { for (int i = 0; i < LU_FIGS; i++) if (lu_fig[i].mode) lu_fig_free(&lu_fig[i]); }
static void lu_react(LuFig *f, const LmEvent *e) {
  bool up = e->kind == LM_K_BOUGHT && e->sat == 100;
  lv_img_set_src(f->bi, up ? &ic_thumb_up : &ic_thumb_dn); lv_obj_clear_flag(f->bub, LV_OBJ_FLAG_HIDDEN);
  f->mode = 2; f->ttl = (e->kind == LM_K_BOUGHT || f->y < 230) ? LM_WALK_TICKS * 2 : 64;   // in 50 ms frames; passers need longer to cross
  int dir = (e->id & 1) ? 1 : -1; f->tx = (int16_t)LM_CLAMP(f->x + dir * 70, 40, 320); f->ty = e->kind == LM_K_BOUGHT || f->y < 230 ? 244 : f->y;
}
static void lu_day_events(const LmEvent *ev, int n) {
  for (int i = 0; i < n; i++) {
    LuFig *f = lu_find(ev[i].id);
    if (!f) { f = lu_spawn(ev[i].id, ev[i].profile, 244); if (!f) continue; f->x = 330; f->tx = f->x; }   // passed by / priced out: walks past without queueing
    lu_react(f, &ev[i]);
    if (ev[i].kind != LM_K_BOUGHT && f->y >= 230) f->tx = 24;
  }
}
static void lu_day_sync() {   // queue slots follow lu_d.wait / lu_d.sv
  int slot = 0; LuFig *f;
  if (lu_d.serving) { f = lu_find(lu_d.sv.id); if (!f) f = lu_spawn(lu_d.sv.id, lu_d.sv.profile, 206); if (f && f->mode == 1) { f->tx = 182; f->ty = 206; } slot = 1; }
  for (int i = 0; i < lu_d.nwait; i++, slot++) {
    f = lu_find(lu_d.wait[i].v.id); if (!f) f = lu_spawn(lu_d.wait[i].v.id, lu_d.wait[i].v.profile, 206);
    if (f && f->mode == 1) { f->tx = (int16_t)(182 + (slot > 5 ? 5 : slot) * 27 + (slot > 5 ? (slot % 2) * 8 : 0)); f->ty = 206; }
  }
}
static void lu_day_hud() {
  char b[64], m[16]; int per = lu_d.arrived ? lm_cur_period(&lu_d) : 0;
  snprintf(b, sizeof b, "Day %d  %s %dC", lu_d.g.day, LM_WX_NAME[lu_d.act_label[per]], lu_d.act_temp[per]); ui_set_text(lu_hud1, b);
  lu_money(m, sizeof m, (int32_t)lu_d.d.revenue); snprintf(b, sizeof b, "Sold %d   %s", lu_d.d.sold, m); ui_set_text(lu_hud2, b);
  lv_bar_set_value(lu_bar, lu_d.traffic ? lu_d.d.visitors * 100 / lu_d.traffic : 0, LV_ANIM_OFF);
  lu_wx_set(&lu_dwx, lu_d.act_label[per]);
  snprintf(b, sizeof b, "Cups left %d   Ice %d", lu_d.g.stock[LM_CUP] < lm_capacity(&lu_d) ? lu_d.g.stock[LM_CUP] : lm_capacity(&lu_d), lu_d.g.stock[LM_ICE]); ui_set_text(lu_stock, b);
  if (lm_capacity(&lu_d) == 0 && lu_d.d.sold > 0) lv_obj_clear_flag(lu_sold, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(lu_sold, LV_OBJ_FLAG_HIDDEN);
}
static void lu_report_show();
static void lu_start_day() {
  if (!lm_open_day(&lu_d, &lu_s)) return;
  lu_figs_clear(); lu_acc = 0; lu_end_t = 0; lu_speed = 1; lv_label_set_text(lu_speed_l, "x1");
  lv_obj_set_style_bg_color(lu_sky, lv_color_hex(LU_SKY[lu_d.act_label[0]]), 0); lu_style_stand(); lu_day_hud(); lu_show(LUS_DAY);
}
static void lu_open_stand_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
  if (lu_bankrupt) { uint32_t best = lu_s.best_days; lm_new(&lu_s, esp_random()); lu_s.best_days = best; lu_save(); lu_go_morning(); return; }
  lu_start_day();
}
static void lu_speed_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_speed = lu_speed == 1 ? 4 : 1; lv_label_set_text(lu_speed_l, lu_speed == 1 ? "x1" : "x4"); }
static void lu_skip_cb(lv_event_t *e) { if ((e && lv_event_get_code(e) != LV_EVENT_CLICKED) || lu_state != LUS_DAY) return; lm_finish(&lu_d); lu_day_hud(); lu_report_show(); }
static void lu_day_timer() {
  if (lu_state == LUS_DAY) {
    if (!lu_d.finished) {
      lu_acc += 50 * lu_speed; LmEvent ev[8];
      while (lu_acc >= 100 && !lu_d.finished) { lu_acc -= 100; int n = lm_tick(&lu_d, ev, 8); if (n) lu_day_events(ev, n); lu_day_sync(); }
      lu_day_hud(); if (lu_d.finished) lu_end_t = millis() + 1800 / lu_speed;
    } else if (millis() >= lu_end_t) { lu_report_show(); return; }
    for (int i = 0; i < LU_FIGS; i++) {   // walk toward the target; thumbs bubble + leaving figures expire
      LuFig *f = &lu_fig[i]; if (!f->mode) continue; int st = 5 * (lu_speed > 1 ? 2 : 1);
      int dx = f->tx - f->x, dy = f->ty - f->y; f->x += (int16_t)LM_CLAMP(dx, -st, st); f->y += (int16_t)LM_CLAMP(dy, -st, st); lv_obj_set_pos(f->c, f->x, f->y);
      if (f->mode == 2 && f->ttl && --f->ttl == 0) lu_fig_free(f);
    }
  }
  gm_pull_tick(&lu_pull_m); gm_pull_tick(&lu_pull_d);
}
// ---------- evening report ----------
static void lu_report_show() {
  char b[96], m[16]; LmDaily *d = &lu_d.d; lu_figs_clear();
  snprintf(b, sizeof b, "Day %d results", lu_d.g.day); ui_set_text(lu_rp_title, b);
  int cnt = d->sold + d->price_rej + d->sold_out + d->abandoned;
  snprintf(b, sizeof b, "%d of %d", d->sold, d->visitors); ui_set_text(lu_rp_v[0], b);
  lu_money(m, sizeof m, (int32_t)d->revenue); ui_set_text(lu_rp_v[1], m);
  lu_money(m, sizeof m, (int32_t)d->cost); ui_set_text(lu_rp_v[2], m);
  uint32_t fx = d->rent + d->move + d->wages + d->ads; if (fx) lu_money(m, sizeof m, (int32_t)fx); else strcpy(m, "-"); ui_set_text(lu_rp_v[3], m);
  int32_t pr = lm_profit(&lu_d); lu_money(m, sizeof m, pr); ui_set_text(lu_rp_v[4], m); lv_obj_set_style_text_color(lu_rp_v[4], lv_color_hex(pr >= 0 ? 0x2E8B57 : C_RED), 0);
  snprintf(b, sizeof b, "%d%%", cnt && d->sold ? (int)(d->sat_total / cnt) : 0); ui_set_text(lu_rp_v[5], b);
  snprintf(b, sizeof b, "%d%%", (int)(lu_d.g.pop[lu_d.loc] * 100 + 0.5f)); ui_set_text(lu_rp_v[6], b);
  // one helpful note: goal / unlock / what went wrong
  int top = 0; for (int i = 1; i < LM_NCOMPLAINT; i++) if (d->complaints[i] > d->complaints[top]) top = i;
  if (lu_d.g.cash >= LM_GOAL && !lu_s.won) snprintf(b, sizeof b, "Goal reached! You can keep playing.");
  else if (lu_d.unlock_new) snprintf(b, sizeof b, "New place unlocked: %s! Pick it in Upgrades.", LM_LOC[(lu_d.unlock_new & 2) ? LM_PARK : LM_DOWN].name);
  else if (d->complaints[top] >= 2) snprintf(b, sizeof b, "Customers said the lemonade was %s. Try the Recipe.", LM_COMPLAINT[top]);
  else if (d->price_rej + d->sold_out + d->abandoned > 0) snprintf(b, sizeof b, "Lost: %d too pricey, %d sold out, %d gave up. Ice melted: %d.", d->price_rej, d->sold_out, d->abandoned, lm_melted(&lu_d));
  else snprintf(b, sizeof b, "A smooth day. Ice melted: %d.", lm_melted(&lu_d));
  ui_set_text(lu_rp_note, b); lu_show(LUS_REPORT);
}
static void lu_next_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED || lu_state != LUS_REPORT) return;
  lm_next_day(&lu_d, &lu_s); lu_save(); lu_go_morning();
}
// ---------- menu / start ----------
static void lu_start_refresh() {
  char b[64], m[16]; lu_money(m, sizeof m, (int32_t)lu_s.cash);
  if (lu_s.best_days) snprintf(b, sizeof b, "Day %d - %s - best: goal in %d days", lu_s.day, m, lu_s.best_days); else snprintf(b, sizeof b, "Day %d - %s", lu_s.day, m);
  lv_label_set_text(lu_st.info, b); lv_label_set_text(lu_st.play_l, lu_s.day == 1 && lu_s.cash == LM_START_CASH ? "Play" : "Continue");
  ui_set_text(lu_set_sub, lu_confirm_new ? "Tap again" : "");
}
static void lu_play_cb(lv_event_t *) { lu_go_morning(); }
static void lu_settings_cb(lv_event_t *) { lu_confirm_new = false; lu_start_refresh(); lu_show(7); lu_state = LUS_MENU; }
static void lu_set_done_cb(lv_event_t *) { lu_confirm_new = false; lu_start_refresh(); lu_show(LUS_MENU); }
static void lu_new_cb(lv_event_t *) {
  if (!lu_confirm_new) { lu_confirm_new = true; lu_start_refresh(); return; }
  uint32_t best = lu_s.best_days; lm_new(&lu_s, esp_random()); lu_s.best_days = best; lu_save(); lu_confirm_new = false; lu_start_refresh(); lu_show(LUS_MENU);
}
static void lu_exit_btn_cb(lv_event_t *) { void (*cb)(void) = lu_exit_cb; if (cb) cb(); }
static void lu_menu_cb(lv_event_t *) { lu_figs_clear(); lu_start_refresh(); lu_show(LUS_MENU); }   // leaving a day early cancels it: nothing was saved or charged
bool lemon_running(void) { return lemon_root && lu_state != LUS_MENU; }
void lemon_close(void) {
  if (lemon_root && lu_state != LUS_DAY && lu_state != LUS_REPORT) lu_save();   // an unfinished day is simply dropped
  lu_state = LUS_MENU;
  if (lu_tm) { lv_timer_del(lu_tm); lu_tm = NULL; }
  if (lemon_root) { lv_obj_t *r = lemon_root; lemon_root = NULL; lv_obj_del(r); }
  lu_exit_cb = NULL;
}
// ---------- build ----------
static lv_obj_t *lu_row(lv_obj_t *list, const char *name, int id, lv_obj_t **sub) { return gm_row(list, name, id, lu_up_cb, sub); }
void lemon_open(lv_obj_t *parent, void (*on_exit)(void)) {
  lemon_close(); lu_exit_cb = on_exit; lu_state = LUS_MENU; lu_confirm_new = false; memset(lu_fig, 0, sizeof lu_fig); memset(lu_p, 0, sizeof lu_p);
  lu_load_file();
#ifdef ESP_PLATFORM
  size_t lu_i0 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL); unsigned lu_ps0 = lv_puck_ps_bytes;
#endif
  lemon_root = lv_obj_create(parent); lv_obj_remove_style_all(lemon_root);
  lv_obj_set_size(lemon_root, 360, 360); lv_obj_set_pos(lemon_root, 0, 0); lv_obj_clear_flag(lemon_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(lemon_root, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(lemon_root, LV_OPA_COVER, 0);
  // ---- start + settings ----
  lu_p[LUS_MENU] = gm_panel(lemon_root);
  gm_start_build(&lu_st, lu_p[LUS_MENU], "Lemonade Stand", "Buy, mix, price, sell. Reach $500. In a game, swipe down from the top for the menu.", lu_play_cb, lu_settings_cb, lu_exit_btn_cb);
  lu_p[7] = gm_panel(lemon_root);
  { lv_obj_t *list = gm_settings_build(lu_p[7], "Stand settings", lu_set_done_cb); gm_row(list, "New game (erase)", 1, lu_new_cb, &lu_set_sub);
    lv_obj_t *h = ui_label(lu_p[7], &lv_font_montserrat_12, C_GREY, 220, "Your best time to the goal is kept."); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 120); }
  // ---- morning ----
  lv_obj_t *m = lu_p[LUS_MORNING] = gm_panel(lemon_root);
  lu_m_title = ui_title(m, "Day 1"); ui_divider(m, 220, 62);
  lu_m_loc = lu_txt(m, &lv_font_montserrat_12, C_GREY, 270, 68, ""); lv_label_set_long_mode(lu_m_loc, LV_LABEL_LONG_DOT);
  for (int i = 0; i < 3; i++) { lu_wx_build(&lu_wx[i], m, 112 + i * 68, 86); lu_wx[i].t = ui_label(m, &lv_font_montserrat_12, C_TEXT, 0, ""); lv_obj_align(lu_wx[i].t, LV_ALIGN_TOP_MID, (i - 1) * 68, 118); }
  lu_m_exp = lu_txt(m, &lv_font_montserrat_12, C_GREY, 240, 137, ""); lu_m_stock = lu_txt(m, &lv_font_montserrat_12, C_TEXT, 270, 153, "");
  lu_btn(m, 72, 174, 100, 44, "Shop", NULL, lu_open_shop_cb, 0); lu_btn(m, 188, 174, 100, 44, "Recipe", NULL, lu_open_recipe_cb, 0);
  lu_btn(m, 72, 224, 100, 44, "Upgrades", NULL, lu_open_up_cb, 0);
  lu_m_open = lu_btn(m, 188, 224, 100, 44, "Open stand", &lu_m_open_l, lu_open_stand_cb, 0); lu_dark(lu_m_open, lu_m_open_l);
  lu_m_msg = lu_txt(m, &lv_font_montserrat_12, C_GREY, 240, 276, ""); lu_m_goal = lu_txt(m, &lv_font_montserrat_12, C_GREY, 220, 296, "");
  gm_pull_build(&lu_pull_m, m); gm_pull_btn(&lu_pull_m, 92, LV_SYMBOL_LIST "  Menu", lu_menu_cb); gm_pull_btn(&lu_pull_m, 92, LV_SYMBOL_CLOSE "  Exit", lu_exit_btn_cb);
  // ---- shop ----
  lv_obj_t *s = lu_p[LUS_SHOP] = gm_panel(lemon_root);
  ui_title(s, "Shop"); ui_divider(s, 220, 62); lu_sh_cash = lu_txt(s, &lv_font_montserrat_14, C_TEXT, 0, 68, ""); lu_sh_info = lu_txt(s, &lv_font_montserrat_12, C_GREY, 240, 88, "");
  { static const char *sn[4] = {"Lemon", "Sugar", "Ice", "Cups"};
    for (int i = 0; i < 4; i++) { lu_sh_sel[i] = lu_btn(s, 70 + i * 56, 108, 52, 36, sn[i], NULL, lu_shop_sel_cb, i); lv_obj_set_style_text_font(lu_sh_sel[i], &lv_font_montserrat_12, 0); }
    for (int k = 0; k < 3; k++) lu_sh_pk[k] = lu_btn(s, 80, 150 + k * 44, 200, 40, "", &lu_sh_pk_l[k], lu_shop_buy_cb, k); }
  lu_btn(s, 130, 284, 100, 34, "Done", NULL, lu_done_cb, 0);
  // ---- recipe ----
  lv_obj_t *r = lu_p[LUS_RECIPE] = gm_panel(lemon_root);
  ui_title(r, "Recipe"); ui_divider(r, 220, 62);
  { static const char *rn[4] = {"Lemons", "Sugar", "Ice", "Price"}; static const char *ru[4] = {"/pitcher", "/pitcher", "/cup", "/cup"};
    for (int i = 0; i < 4; i++) {
      int y = 68 + i * 44; lv_obj_t *l = ui_label(r, &lv_font_montserrat_14, C_TEXT, 0, rn[i]); lv_obj_set_pos(l, 64, y + 6);
      lv_obj_t *u = ui_label(r, &lv_font_montserrat_12, C_GREY, 0, ru[i]); lv_obj_set_pos(u, 64, y + 23);
      lu_btn(r, 144, y, 44, 40, "-", NULL, lu_rec_cb, i * 2); lu_r_val[i] = ui_label(r, &lv_font_montserrat_16, C_TEXT, 52, "0"); lv_obj_set_pos(lu_r_val[i], 192, y + 11); lu_btn(r, 248, y, 44, 40, "+", NULL, lu_rec_cb, i * 2 + 1);
    } }
  lu_r_hint = lu_txt(r, &lv_font_montserrat_12, C_TEXT, 240, 244, ""); lu_r_hint2 = lu_txt(r, &lv_font_montserrat_12, C_GREY, 230, 260, "");
  lu_btn(r, 130, 290, 100, 32, "Done", NULL, lu_done_cb, 0);
  // ---- upgrades ----
  lv_obj_t *u = lu_p[LUS_UP] = gm_panel(lemon_root);
  ui_title(u, "Upgrades"); ui_divider(u, 220, 62);
  { lv_obj_t *list = lv_obj_create(u); lv_obj_remove_style_all(list); lv_obj_set_size(list, 250, 178); lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 66);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_scroll_dir(list, LV_DIR_VER); lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ON);
    lv_obj_set_style_bg_color(list, lv_color_hex(C_LINE), LV_PART_SCROLLBAR); lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR); lv_obj_set_style_width(list, 4, LV_PART_SCROLLBAR); lv_obj_set_style_radius(list, 2, LV_PART_SCROLLBAR);
    static const char *nm[7] = {"Location", "Marketing", "Staff", "Cooler", "Ice maker", "Juicer", "Stand"};
    for (int i = 0; i < 7; i++) { lv_obj_t *row = lu_row(list, nm[i], i, &lu_u_sub[i]); lv_obj_set_size(row, 236, 44); lv_obj_t *n = lv_obj_get_child(row, 0); lv_obj_align(n, LV_ALIGN_TOP_LEFT, 8, 4); lv_obj_align(lu_u_sub[i], LV_ALIGN_BOTTOM_LEFT, 8, -3); } }
  lu_u_msg = lu_txt(u, &lv_font_montserrat_12, C_GREY, 230, 246, ""); lu_btn(u, 130, 290, 100, 32, "Done", NULL, lu_done_cb, 0);
  // ---- stand scene ----
  lv_obj_t *d = lu_p[LUS_DAY] = gm_panel(lemon_root); lu_sky = d;
  gm_box(d, 0, 200, 360, 160, 0xEAE4D2, 0, 0, 0); gm_box(d, 0, 200, 360, 3, 0xCFC6AE, 0, 0, 0);
  gm_box(d, 70, 134, 4, 68, 0x8B6B3A, 1, 0, 0); gm_box(d, 158, 134, 4, 68, 0x8B6B3A, 1, 0, 0);   // poles
  gm_box(d, 108, 136, 12, 12, 0xF1C9A5, 6, 0, 0); gm_box(d, 104, 148, 20, 18, 0x3498DB, 4, 0, 0);   // vendor
  gm_box(d, 60, 160, 112, 42, 0xF4D03F, 4, 2, 0xB7950B);                                                                        // counter
  { lv_obj_t *l = ui_label(d, &lv_font_montserrat_12, 0x7D6608, 0, "LEMONADE"); lv_obj_set_pos(l, 82, 173); }
  gm_box(d, 138, 146, 10, 14, 0xFFF6B0, 2, 1, 0xB7950B);                                                                        // pitcher
  for (int i = 0; i < 6; i++) lu_awn[i] = gm_box(d, 50 + i * 22, 112, 22, 22, 0xF4D03F, 0, 1, 0xB7950B);                        // striped awning
  lu_dec[0] = gm_box(d, 160, 74, 3, 38, 0x8B6B3A, 1, 0, 0); gm_box(lu_dec[0], 3, 0, 18, 11, 0xE74C3C, 1, 0, 0);                  // lvl 1: flag
  lu_dec[1] = gm_box(d, 96, 88, 40, 24, 0xF4D03F, 12, 2, 0xB7950B); gm_box(lu_dec[1], 28, -4, 10, 6, 0x5CA046, 3, 0, 0);       // lvl 2: lemon
  lu_dec[2] = gm_box(d, 50, 100, 132, 12, 0x9AA3AD, 0, 0, 0); for (int i = 0; i < 5; i++) gm_box(lu_dec[2], 4 + i * 28, -8, 16, 8, 0x9AA3AD, 0, 0, 0);   // lvl 3: castle
  lu_sold = gm_box(d, 70, 170, 92, 26, C_RED, 6, 0, 0); { lv_obj_t *l = ui_label(lu_sold, &lv_font_montserrat_14, 0xFFFFFF, 0, "SOLD OUT"); lv_obj_center(l); lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE); } lv_obj_add_flag(lu_sold, LV_OBJ_FLAG_HIDDEN);
  lu_hud1 = lu_txt(d, &lv_font_montserrat_14, C_TEXT, 0, 24, ""); lu_hud2 = lu_txt(d, &lv_font_montserrat_14, C_TEXT, 0, 44, "");
  lu_wx_build(&lu_dwx, d, 258, 34); lu_bar = lv_bar_create(d); lv_obj_set_size(lu_bar, 120, 6); lv_obj_align(lu_bar, LV_ALIGN_TOP_MID, 0, 68); lv_bar_set_range(lu_bar, 0, 100);
  lv_obj_set_style_bg_color(lu_bar, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_bg_color(lu_bar, lv_color_hex(0xF5B700), LV_PART_INDICATOR); lv_obj_set_style_radius(lu_bar, 3, 0); lv_obj_set_style_radius(lu_bar, 3, LV_PART_INDICATOR);
  lu_stock = lu_txt(d, &lv_font_montserrat_12, C_GREY, 0, 80, "");
  for (int i = 0; i < LU_FIGS; i++) {   // customer pool: head, body, thumbs bubble
    LuFig *f = &lu_fig[i]; f->c = gm_box(d, 0, 0, 16, 28, 0xFFFFFFFFu, 0, 0, 0); lv_obj_add_flag(f->c, LV_OBJ_FLAG_HIDDEN);
    gm_box(f->c, 3, 0, 10, 10, 0xF1C9A5, 5, 0, 0); gm_box(f->c, 1, 10, 14, 16, 0x3A6EA5, 4, 0, 0);
    f->bub = gm_box(f->c, -4, -24, 24, 22, 0xFFFFFF, 6, 1, C_LINE); f->bi = lv_img_create(f->bub); lv_img_set_src(f->bi, &ic_thumb_up); lv_obj_align(f->bi, LV_ALIGN_CENTER, 0, 0); lv_obj_clear_flag(f->bi, LV_OBJ_FLAG_CLICKABLE); lv_obj_add_flag(f->bub, LV_OBJ_FLAG_HIDDEN);
  }
  { lv_obj_t *b1 = lu_btn(d, 100, 290, 76, 36, "x1", &lu_speed_l, lu_speed_cb, 0); (void)b1; lu_btn(d, 184, 290, 76, 36, "Skip", NULL, lu_skip_cb, 0); }
  gm_pull_build(&lu_pull_d, d); gm_pull_btn(&lu_pull_d, 92, LV_SYMBOL_LIST "  Menu", lu_menu_cb); gm_pull_btn(&lu_pull_d, 92, LV_SYMBOL_CLOSE "  Exit", lu_exit_btn_cb);
  // ---- report ----
  lv_obj_t *p = lu_p[LUS_REPORT] = gm_panel(lemon_root);
  lu_rp_title = ui_title(p, "Day 1 results"); ui_divider(p, 220, 62);
  { static const char *rn[7] = {"Cups sold", "Revenue", "Ingredients", "Rent, staff, ads", "Profit", "Satisfaction", "Popularity"};
    for (int i = 0; i < 7; i++) {
      lu_rp_l[i] = ui_label(p, &lv_font_montserrat_14, i == 4 ? C_TEXT : C_GREY, 0, rn[i]); lv_obj_set_style_text_align(lu_rp_l[i], LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(lu_rp_l[i], 66, 70 + i * 22);
      lu_rp_v[i] = ui_label(p, &lv_font_montserrat_14, C_TEXT, 90, ""); lv_obj_set_style_text_align(lu_rp_v[i], LV_TEXT_ALIGN_RIGHT, 0); lv_obj_set_pos(lu_rp_v[i], 204, 70 + i * 22);
    } }
  lu_rp_note = lu_txt(p, &lv_font_montserrat_12, C_GREY, 226, 228, "");
  { lv_obj_t *nl; lv_obj_t *nb = lu_btn(p, 105, 282, 150, 40, "Next day", &nl, lu_next_cb, 0); lu_dark(nb, nl); }
  lu_tm = lv_timer_create([](lv_timer_t *) { lu_day_timer(); }, 50, NULL);
  lu_start_refresh(); lu_show(LUS_MENU);
#ifdef ESP_PLATFORM   // v33: how much the screens cost and where LVGL put them
  Serial.printf("[lemon] built: internal %d B used (now %u free, max %u), LVGL PSRAM +%u B\n", (int)(lu_i0 - heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), lv_puck_ps_bytes - lu_ps0);
#endif
}
