// Lemonade Stand for the puck Games list (v31, art + progression rebuilt in v42). Header-only, UI prefix lu_; the rules live in lemon_logic.h
// (PC-tested, tests/lemon_test.c) and are a C port of the simulation of Gamez0/lemonade-tycoon (MIT, see the notice in lemon_logic.h).
// All art is original: sprites drawn in tools_lemon_art/, converted by tools_png2lvgl4.py into lemon_sprites.h (LV_IMG_CF_INDEXED_4BIT, flash).
// API: lemon_open(parent, on_exit), lemon_close(), lemon_running(). Progress persists in FAT /games/lemon.dat (magic LMN2; LMN1 files migrate).
// Daily loop: Morning (forecast, Shop, Recipe, Upgrades / Places) -> Open stand (100 ms game ticks, 1x / 4x / Skip) -> Results -> next day.
// v42 day scene: sky + backdrop + ground + stand + gear + staff are baked into one RGB565 lv_canvas in PSRAM (360x360, 259 KB) at the
// start of each day period; only customers, bubbles, the day ring and the HUD are live objects. Without PSRAM it falls back to lv_img objects.
// Round-screen rules: every control sits inside the safe circle, >= 44 px touch targets (size + ext click area).
#pragma once
#include "games_common.h"
#include "lemon_logic.h"
#include "lemon_icons.h"
#include "lemon_sprites.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "lv_mem_puck.h"
#endif

enum { LUS_MENU = 0, LUS_MORNING, LUS_SHOP, LUS_RECIPE, LUS_UP, LUS_DAY, LUS_REPORT, LUS_SET, LUS_PLACES, LUS_N };
#define LU_FIGS 12
#define LU_BASE 240        // stand feet
#define LU_QFEET 266       // queue lane (feet y)
#define LU_PFEET 276       // passers-by lane
typedef struct { lv_obj_t *c, *sh, *bub; int16_t id; int16_t x, y, tx, ty; uint8_t mode, type, frame, anim; uint16_t ttl, hold; } LuFig;   // mode 0 free, 1 queue, 2 leaving
typedef struct { lv_obj_t *img; lv_obj_t *t; } LuWx;

static LmSave lu_s; static LmDay lu_d;
static int lu_state = LUS_MENU, lu_shop_item = 0, lu_speed = 1; static uint32_t lu_acc = 0, lu_end_t = 0;
static bool lu_confirm_new = false, lu_bankrupt = false;
static void (*lu_exit_cb)(void) = NULL;
static lv_obj_t *lemon_root = NULL, *lu_p[LUS_N];
static GmStart lu_st; static GmPull lu_pull_m, lu_pull_d; static lv_timer_t *lu_tm = NULL;
// morning
static LuWx lu_wx[3]; static lv_obj_t *lu_m_title, *lu_m_loc, *lu_m_exp, *lu_m_stock, *lu_m_msg, *lu_m_goal, *lu_m_open, *lu_m_open_l;
// shop / recipe
static lv_obj_t *lu_sh_cash, *lu_sh_info, *lu_sh_sel[4], *lu_sh_pk[3], *lu_sh_pk_l[3];
static lv_obj_t *lu_r_val[4], *lu_r_hint, *lu_r_hint2, *lu_set_sub;
// upgrades shop
static int lu_tab = 0, lu_item[4] = {0, 0, 0, 0};
static lv_obj_t *lu_u_cash, *lu_u_tab[5], *lu_u_now, *lu_u_next, *lu_u_none[2], *lu_u_glow, *lu_u_new, *lu_u_name, *lu_u_l1, *lu_u_l2, *lu_u_btn, *lu_u_btn_l, *lu_u_dots[4], *lu_u_strip[4], *lu_u_stripi[4], *lu_u_stripb[4], *lu_u_arr[2], *lu_u_nowl, *lu_u_nextl;
// places
static int lu_pl = 0;
static lv_obj_t *lu_pl_clip, *lu_pl_bd, *lu_pl_lock, *lu_pl_name, *lu_pl_desc, *lu_pl_rent, *lu_pl_foot[5], *lu_pl_unl, *lu_pl_bar, *lu_pl_btn, *lu_pl_btn_l, *lu_pl_th[4], *lu_pl_ring[4], *lu_pl_badge[4];
// day
static lv_obj_t *lu_day, *lu_cv = NULL, *lu_layer = NULL, *lu_arc, *lu_wx_img, *lu_wx_t, *lu_wx_p, *lu_news, *lu_dayb, *lu_cash_l, *lu_sold_l, *lu_st_l[4], *lu_speed_l, *lu_soldout;
static lv_color_t *lu_cvbuf = NULL; static int lu_baked_per = -1; static uint32_t lu_bake_ms = 0; static LuFig lu_fig[LU_FIGS];
// report
static lv_obj_t *lu_rp_rib, *lu_rp_rib_l, *lu_rp_star[3], *lu_rp_profit, *lu_rp_sub, *lu_rp_bar[LM_HOURS], *lu_rp_cups, *lu_rp_cv[4], *lu_rp_goal_l, *lu_rp_goal_v, *lu_rp_goal;

static void lu_money(char *b, size_t n, int32_t c) {
  bool neg = c < 0; if (neg) c = -c;
  if (c >= 100000) snprintf(b, n, "%s$%d,%03d.%02d", neg ? "-" : "", (int)(c / 100000), (int)((c / 100) % 1000), (int)(c % 100));
  else snprintf(b, n, "%s$%d.%02d", neg ? "-" : "", (int)(c / 100), (int)(c % 100));
}
static void lu_save() { lu_s.magic = LM_MAGIC2; gm_save("/games/lemon.dat", &lu_s, sizeof lu_s); }
// v42: LMN2 (4 places). An LMN1 file (v31..v41) is copied to /games/lemon_v1.bak, migrated and rewritten; anything else starts a new game.
static bool lu_read_save(LmSave *out, bool migrate) {
  static LmSave t; static LmSaveV1 o;
  if (gm_load("/games/lemon.dat", &t, sizeof t) && t.magic == LM_MAGIC2 && t.day >= 1 && t.day < 9999) { *out = t; return true; }
  if (gm_load("/games/lemon.dat", &o, sizeof o) && o.magic == LM_MAGIC1 && o.day >= 1 && o.day < 9999) {
    if (migrate) gm_save("/games/lemon_v1.bak", &o, sizeof o);
    lm_migrate_v1(&o, out); return true;
  }
  return false;
}
static void lu_load_file() {
  bool v1 = false; { LmSaveV1 o; v1 = gm_load("/games/lemon.dat", &o, sizeof o) && o.magic == LM_MAGIC1; }
  if (!lu_read_save(&lu_s, true)) { memset(&lu_s, 0, sizeof lu_s); lm_new(&lu_s, esp_random()); }
  else if (v1) lu_save();
  lu_s.pend = 0xFF; if (lu_s.price < 25 || lu_s.price > 500) lu_s.price = 150; if (lu_s.loc >= LM_NLOC) lu_s.loc = 0; lu_s.unlocked |= 1;
}
// one-line summary for the Games hub row (reads the small save file; called at boot and after a game closes)
static void lemon_hub_text(char *out, size_t n) {
  static LmSave t; char m[16];
  if (lu_read_save(&t, false)) { lu_money(m, sizeof m, (int32_t)t.cash); snprintf(out, n, "Day %d - %s - %s%s", t.day, m, LM_TIER_NAME[t.up[LM_STAND] & 3], t.won ? " - goal reached" : ""); }
  else snprintf(out, n, "Grow a cart into a lemon empire");
}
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
  for (int i = 0; i < LUS_N; i++) if (lu_p[i]) lv_obj_add_flag(lu_p[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(lu_p[st], LV_OBJ_FLAG_HIDDEN);
  lu_state = st; gm_pull_reset(&lu_pull_m); gm_pull_reset(&lu_pull_d);
}
// ---------- small sprite helpers ----------
static lv_obj_t *lu_img(lv_obj_t *p, const void *src, int x, int y) { lv_obj_t *o = lv_img_create(p); if (src) lv_img_set_src(o, src); lv_obj_set_pos(o, x, y); lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE); return o; }
static const lv_img_dsc_t *lu_wx_icon(int label) { return label == LM_SUNNY ? &lsp_i_sun18 : label == LM_CLOUDY ? &lsp_i_cloud20 : &lsp_i_rain20; }
static void lu_wx_set(LuWx *w, int label) { lv_img_set_src(w->img, lu_wx_icon(label)); }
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
// ---------- shared art geometry (matches the v2 mock-ups) ----------
static const int16_t LU_X0[4] = {70, 54, 60, 38};                 // stand x per tier (feet at LU_BASE)
static const int16_t LU_CY[4] = {62, 76, 92, 108};                // counter top inside the tier sprite
static const int16_t LU_OWN[4] = {40, 54, 38, 34}, LU_SRV[4] = {14, 80, 100, 108}, LU_JX[4] = {64, 106, 68, 62};
static const char *LU_TIER_DESC[4] = {"Wooden cart with a sun umbrella", "Striped awning, shelf, lemon crate", "Window, menu board, string lights", "Giant lemon roof, neon sign, LED base"};
static const lv_img_dsc_t *lu_staff_img(int s) { return s == 1 ? &lsp_server : s == 2 ? &lsp_host : &lsp_owner; }
static const lv_img_dsc_t *lu_ads_img(int a) { return a == 1 ? &lsp_ad1 : a == 2 ? &lsp_ad2 : &lsp_i_mega18; }
static const lv_img_dsc_t *lu_gear_img(int id, int lv) {
  if (lv <= 0) return NULL;
  if (id == LM_FRIDGE) return lv >= 2 ? &lsp_cool2 : &lsp_cool1;
  return id == LM_ICEMAKER ? &lsp_icem : &lsp_juice;
}
static lv_obj_t *lu_flex(lv_obj_t *p, uint32_t bg, lv_opa_t opa, int padx, int gap) {   // auto-width pill (HUD chips)
  lv_obj_t *o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_set_size(o, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_hor(o, padx, 0); lv_obj_set_style_pad_ver(o, 3, 0); lv_obj_set_style_pad_column(o, gap, 0);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0); lv_obj_set_style_bg_opa(o, opa, 0);
  lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE)); return o;
}
static lv_obj_t *lu_lbl(lv_obj_t *p, const lv_font_t *f, uint32_t col, const char *t) { lv_obj_t *l = ui_label(p, f, col, 0, t); lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE); return l; }
static void lu_hide(lv_obj_t *o, bool h) { if (h) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); }
static void lu_en(lv_obj_t *b, bool on) { if (on) lv_obj_clear_state(b, LV_STATE_DISABLED); else lv_obj_add_state(b, LV_STATE_DISABLED); }

// ---------- upgrades shop: tabs Stand / Gear / Staff / Ads / Places, NOW -> NEXT preview ----------
static void lu_up_dots(int n, int filled, bool one) {
  for (int i = 0; i < 4; i++) {
    lu_hide(lu_u_dots[i], i >= n);
    bool on = one ? i == filled : i < filled;
    lv_obj_set_style_bg_color(lu_u_dots[i], lv_color_hex(on ? 0xF0B414 : 0xE1E0DC), 0);
    lv_obj_set_pos(lu_u_dots[i], 180 - (n * 11) / 2 + i * 11 + 1, 222);
  }
}
static void lu_up_pic(int k, const lv_img_dsc_t *src, const char *none) {   // k 0 = now, 1 = next
  lv_obj_t *im = k ? lu_u_next : lu_u_now; int cx = k ? 246 : 86;
  if (src) { lv_img_set_src(im, src); lv_obj_set_pos(im, cx - src->header.w / 2, 186 - src->header.h); lu_hide(im, false); lu_hide(lu_u_none[k], true); }
  else { lu_hide(im, true); ui_set_text(lu_u_none[k], none); lv_obj_align(lu_u_none[k], LV_ALIGN_TOP_MID, cx - 180, 148); lu_hide(lu_u_none[k], false); }
}
static void lu_up_refresh() {
  LmSave *g = &lu_s; char b[64], m[16], p[16];
  lu_money(m, sizeof m, (int32_t)g->cash); ui_set_text(lu_u_cash, m);
  for (int i = 0; i < 5; i++) lv_obj_set_style_bg_color(lu_u_tab[i], lv_color_hex(i == lu_tab ? C_TEXT : C_SURF), 0);
  for (int i = 0; i < 2; i++) lu_hide(lu_u_arr[i], lu_tab == 0);
  for (int i = 0; i < 4; i++) lu_hide(lu_u_strip[i], lu_tab != 0);
  lu_hide(lu_u_new, true); lu_hide(lu_u_glow, true); ui_set_text(lu_u_nowl, "NOW"); ui_set_text(lu_u_nextl, "NEXT");
  if (lu_tab == 0) {
    int t = g->up[LM_STAND] & 3; lu_up_pic(0, LSP_TIERP[t], "");
    for (int i = 0; i < 4; i++) lu_hide(lu_u_dots[i], true);
    for (int i = 0; i < 4; i++) {
      int st = i <= t ? 0 : i == t + 1 ? 1 : 2;
      lv_obj_set_style_bg_color(lu_u_strip[i], lv_color_hex(st == 0 ? 0xE2F4E2 : st == 1 ? 0xFFF4C8 : 0xECECE9), 0);
      lv_obj_set_style_border_color(lu_u_strip[i], lv_color_hex(st == 1 ? 0xF0B414 : C_LINE), 0); lv_obj_set_style_border_width(lu_u_strip[i], st == 1 ? 2 : 1, 0);
      lv_obj_set_style_img_opa(lu_u_stripi[i], st == 2 ? LV_OPA_50 : LV_OPA_COVER, 0);
      if (st == 1) lu_hide(lu_u_stripb[i], true); else { lv_img_set_src(lu_u_stripb[i], st == 0 ? &lsp_i_check10 : &lsp_i_lock10); lu_hide(lu_u_stripb[i], false); }
    }
    if (t < 3) {
      lu_up_pic(1, LSP_TIERP[t + 1], ""); lu_hide(lu_u_new, false); lu_hide(lu_u_glow, false);
      ui_set_text(lu_u_name, LM_TIER_NAME[t + 1]); ui_set_text(lu_u_l1, LU_TIER_DESC[t + 1]);
      snprintf(b, sizeof b, "Footfall +%d%%", (int)((LM_TIER_TRAFFIC[t + 1] - 1.0f) * 100 + 0.5f)); ui_set_text(lu_u_l2, b);
      uint32_t pr = lm_up_price(g, LM_STAND); lu_money(p, sizeof p, (int32_t)pr);
      snprintf(b, sizeof b, g->cash >= pr ? "Buy  %s" : "Need %s", p); lv_label_set_text(lu_u_btn_l, b); lu_en(lu_u_btn, g->cash >= pr);
    } else {
      lu_up_pic(1, NULL, "Top tier!"); ui_set_text(lu_u_name, LM_TIER_NAME[3]); ui_set_text(lu_u_l1, LU_TIER_DESC[3]); ui_set_text(lu_u_l2, "Footfall +32%");
      lv_label_set_text(lu_u_btn_l, "Maxed"); lu_en(lu_u_btn, false);
    }
  } else if (lu_tab == 1) {
    static const char *nm[3][3] = {{"Cooler", "Cooler", "Fridge"}, {"Ice maker", "Ice maker", "Ice maker x2"}, {"Juicer", "Juicer", "Fast juicer"}};
    static const char *eff[3][2] = {{"Keeps half of the leftover ice", "Keeps all of the leftover ice"}, {"+60 free ice every morning", "+120 free ice every morning"}, {"Serves 1 tick faster", "Serves 2 ticks faster"}};
    int id = lu_item[1] % 3, lv = g->up[id];
    lu_up_pic(0, lu_gear_img(id, lv), "None");
    if (lv < LM_UP_MAX[id]) {
      lu_up_pic(1, lu_gear_img(id, lv + 1), ""); lu_hide(lu_u_new, false); lu_hide(lu_u_glow, false);
      ui_set_text(lu_u_name, nm[id][lv + 1]); ui_set_text(lu_u_l1, eff[id][lv]); snprintf(b, sizeof b, "Level %d of %d", lv + 1, LM_UP_MAX[id]); ui_set_text(lu_u_l2, b);
      uint32_t pr = lm_up_price(g, id); lu_money(p, sizeof p, (int32_t)pr); snprintf(b, sizeof b, g->cash >= pr ? "Buy  %s" : "Need %s", p); lv_label_set_text(lu_u_btn_l, b); lu_en(lu_u_btn, g->cash >= pr);
    } else { lu_up_pic(1, NULL, "Maxed"); ui_set_text(lu_u_name, nm[id][2]); ui_set_text(lu_u_l1, eff[id][1]); ui_set_text(lu_u_l2, "Fully upgraded"); lv_label_set_text(lu_u_btn_l, "Maxed"); lu_en(lu_u_btn, false); }
    lu_up_dots(LM_UP_MAX[id], lv, false);
  } else if (lu_tab == 2 || lu_tab == 3) {
    bool st = lu_tab == 2; int cur = st ? g->staff : g->ads, opt = lu_item[lu_tab] % 3;
    lu_up_pic(0, st ? lu_staff_img(cur) : lu_ads_img(cur), ""); lu_up_pic(1, st ? lu_staff_img(opt) : lu_ads_img(opt), "");
    ui_set_text(lu_u_nextl, opt == cur ? "CURRENT" : "SWITCH TO");
    static const char *seff[3] = {"You run the stand alone", "Server: serves 2 ticks faster", "Queue host: people wait longer"};
    ui_set_text(lu_u_name, st ? LM_STAFF_NAME[opt] : LM_ADS_NAME[opt]);
    if (st) ui_set_text(lu_u_l1, seff[opt]); else { snprintf(b, sizeof b, "Footfall x%.2f", LM_ADS_TRAFFIC[opt]); ui_set_text(lu_u_l1, b); }
    uint16_t c = st ? LM_STAFF_WAGE[opt] : LM_ADS_COST[opt];
    if (c) { lu_money(p, sizeof p, c); snprintf(b, sizeof b, "%s per day you open", p); } else snprintf(b, sizeof b, "Free");
    ui_set_text(lu_u_l2, b);
    lv_label_set_text(lu_u_btn_l, opt == cur ? "Current" : opt == 0 ? (st ? "Go solo" : "Stop ads") : (st ? "Hire" : "Start ads")); lu_en(lu_u_btn, opt != cur);
    lu_up_dots(3, opt, true);
  }
}
static void lu_places_show();
static void lu_tab_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; int t = (int)(intptr_t)lv_event_get_user_data(e);
  if (t == 4) { lu_pl = lm_open_loc(&lu_s); lu_places_show(); return; }
  lu_tab = t; if (t == 2) lu_item[2] = (lu_s.staff + 1) % 3; if (t == 3) lu_item[3] = (lu_s.ads + 1) % 3; lu_up_refresh();
}
static void lu_arr_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; int d = (int)(intptr_t)lv_event_get_user_data(e); lu_item[lu_tab] = (lu_item[lu_tab] + 3 + d) % 3; lu_up_refresh(); }
static void lu_upbuy_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; LmSave *g = &lu_s;
  if (lu_tab == 0) lm_up_buy(g, LM_STAND);
  else if (lu_tab == 1) lm_up_buy(g, lu_item[1] % 3);
  else if (lu_tab == 2) g->staff = (uint8_t)(lu_item[2] % 3);
  else if (lu_tab == 3) g->ads = (uint8_t)(lu_item[3] % 3);
  lu_save(); lu_up_refresh();
}
static void lu_open_up_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_up_refresh(); lu_show(LUS_UP); }

// ---------- places ----------
static const char *LU_PL_DESC[LM_NLOC] = {"Quiet street, friendly neighbours", "Families, joggers and tourists", "Busy office crowd, hates rain", "Huge crowds on match days"};
static const uint8_t LU_PL_FOOT[LM_NLOC] = {2, 3, 4, 5};
static const uint32_t LU_PL_SKY[LM_NLOC] = {0xBADEF5, 0xBADEF5, 0xB0C4DE, 0xFABE8C};
static void lu_places_refresh() {
  LmSave *g = &lu_s; char b[72], m[16]; int i = lu_pl, cur = lm_open_loc(g); bool un = (g->unlocked >> i) & 1; const LmLoc *L = &LM_LOC[i];
  lv_obj_set_style_bg_color(lu_pl_clip, lv_color_hex(LU_PL_SKY[i]), 0);
  lv_img_set_src(lu_pl_bd, LSP_BD[i]); lv_obj_set_pos(lu_pl_bd, -60, 96 - LSP_BD[i]->header.h);
  lu_hide(lu_pl_lock, un);
  ui_set_text(lu_pl_name, L->name); ui_set_text(lu_pl_desc, LU_PL_DESC[i]);
  if (L->rent) { lu_money(m, sizeof m, L->rent); snprintf(b, sizeof b, "Rent %s/day", m); } else snprintf(b, sizeof b, "Rent free");
  ui_set_text(lu_pl_rent, b);
  for (int k = 0; k < 5; k++) lv_obj_set_style_bg_color(lu_pl_foot[k], lv_color_hex(k < LU_PL_FOOT[i] ? 0xF0B414 : 0xE1E0DC), 0);
  if (un) {
    lu_hide(lu_pl_bar, true);
    if (i == cur) snprintf(b, sizeof b, i == g->loc ? "Your stand is here" : "You open here next");
    else if (i != g->loc && L->move) { lu_money(m, sizeof m, L->move); snprintf(b, sizeof b, "Moving costs %s once", m); }
    else snprintf(b, sizeof b, "Unlocked");
    ui_set_text(lu_pl_unl, b);
    lv_label_set_text(lu_pl_btn_l, i == cur ? "You're here" : "Move here"); lu_en(lu_pl_btn, i != cur);
  } else {
    snprintf(b, sizeof b, "Unlock: day %d - $%d sales - %d%% happy", L->days, L->revenue / 100, (int)(L->sat * 100 + 0.5f)); ui_set_text(lu_pl_unl, b);
    float f1 = g->day >= L->days ? 1.f : (float)g->day / L->days, f2 = g->lifetime >= L->revenue ? 1.f : (float)g->lifetime / (L->revenue ? L->revenue : 1), f3 = g->sat[g->loc] >= L->sat ? 1.f : g->sat[g->loc] / L->sat;
    lv_bar_set_value(lu_pl_bar, (int)((f1 + f2 + f3) * 100 / 3), LV_ANIM_OFF); lu_hide(lu_pl_bar, false);
    snprintf(b, sizeof b, g->day < L->days ? "Reach day %d" : "Locked", L->days); lv_label_set_text(lu_pl_btn_l, b); lu_en(lu_pl_btn, false);
  }
  for (int k = 0; k < LM_NLOC; k++) { lu_hide(lu_pl_ring[k], k != i); lv_img_set_src(lu_pl_badge[k], ((g->unlocked >> k) & 1) ? &lsp_i_check10 : &lsp_i_lock10); }
}
static void lu_places_show() { lu_places_refresh(); lu_show(LUS_PLACES); }
static void lu_pl_sel_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_pl = (int)(intptr_t)lv_event_get_user_data(e); lu_places_refresh(); }
static void lu_pl_arr_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_pl = (lu_pl + LM_NLOC + (int)(intptr_t)lv_event_get_user_data(e)) % LM_NLOC; lu_places_refresh(); }
static void lu_pl_go_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; LmSave *g = &lu_s;
  if ((g->unlocked >> lu_pl) & 1) { g->pend = lu_pl == g->loc ? 0xFF : (uint8_t)lu_pl; lu_save(); }
  lu_places_refresh();
}
static void lu_pl_done_cb(lv_event_t *e) { if (lv_event_get_code(e) != LV_EVENT_CLICKED) return; lu_save(); lu_up_refresh(); lu_show(LUS_UP); }

// ---------- day scene: static layer (canvas in PSRAM, or lv_img fallback) ----------
static void lu_l_rect(int x, int y, int w, int h, uint32_t c, lv_opa_t opa, int r, uint32_t c2) {
  if (lu_cvbuf) {
    lv_draw_rect_dsc_t dd; lv_draw_rect_dsc_init(&dd); dd.bg_color = lv_color_hex(c); dd.bg_opa = opa; dd.radius = r;
    if (c2 != 0xFFFFFFFFu) { dd.bg_grad.dir = LV_GRAD_DIR_VER; dd.bg_grad.stops_count = 2; dd.bg_grad.stops[0].color = lv_color_hex(c); dd.bg_grad.stops[0].frac = 0; dd.bg_grad.stops[1].color = lv_color_hex(c2); dd.bg_grad.stops[1].frac = 255; }
    lv_canvas_draw_rect(lu_cv, x, y, w, h, &dd);
  } else {
    lv_obj_t *o = gm_box(lu_layer, x, y, w, h, c, r, 0, 0); lv_obj_set_style_bg_opa(o, opa, 0);
    if (c2 != 0xFFFFFFFFu) { lv_obj_set_style_bg_grad_color(o, lv_color_hex(c2), 0); lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0); }
  }
}
static void lu_l_img(const lv_img_dsc_t *src, int x, int y) {
  if (lu_cvbuf) { lv_draw_img_dsc_t dd; lv_draw_img_dsc_init(&dd); lv_canvas_draw_img(lu_cv, x, y, src, &dd); } else lu_img(lu_layer, src, x, y);
}
static void lu_l_line(int x1, int y1, int x2, int y2, uint32_t c, lv_opa_t opa, int w) {   // canvas only (cosmetic)
  if (!lu_cvbuf) return; lv_draw_line_dsc_t dd; lv_draw_line_dsc_init(&dd); dd.color = lv_color_hex(c); dd.opa = opa; dd.width = (lv_coord_t)w;
  lv_point_t p[2] = {{(lv_coord_t)x1, (lv_coord_t)y1}, {(lv_coord_t)x2, (lv_coord_t)y2}}; lv_canvas_draw_line(lu_cv, p, 2, &dd);
}
static const uint32_t LU_SKY2[3][3][2] = {   // [weather][period] top, bottom
  {{0xA0D2F0, 0xECF6FA}, {0x68B6EC, 0xCEE8F8}, {0x786EBE, 0xFFC48C}}, {{0xB0BECC, 0xDEE4EA}, {0xA0B2C6, 0xD8E0E8}, {0x8C82A0, 0xECBEA0}}, {{0x707E92, 0xAAB4C2}, {0x66768C, 0xA0ACBC}, {0x5A607C, 0x9696AA}}};
static const uint32_t LU_GND[LM_NLOC][2] = {{0xE2D8C6, 0xCEC4B2}, {0xE4D4AE, 0xD0C098}, {0xB0B4BE, 0x969AA4}, {0xC4C2C6, 0xAAA8AE}};
static uint32_t lu_darker(uint32_t c, int d) { int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255; r = r > d ? r - d : 0; g = g > d ? g - d : 0; b = b > d ? b - d : 0; return (uint32_t)(r << 16 | g << 8 | b); }
static void lu_bake(int per) {
  lu_baked_per = per; uint32_t t0 = millis();
  const LmSave *g = &lu_d.g; int loc = lu_d.loc, lab = lu_d.act_label[per], tier = g->up[LM_STAND] & 3;
  if (!lu_cvbuf) lv_obj_clean(lu_layer);
  // sky, sun or clouds
  lu_l_rect(0, 0, 360, 232, LU_SKY2[lab][per][0], LV_OPA_COVER, 0, LU_SKY2[lab][per][1]);
  if (lab == LM_SUNNY) {
    static const float sp[3] = {0.15f, 0.5f, 0.85f}; float a = (180.0f + 180.0f * sp[per]) * 3.14159265f / 180.0f; int cx = 180 + (int)(cosf(a) * 150), cy = 120 + (int)(sinf(a) * 90);
    lu_l_rect(cx - 46, cy - 46, 92, 92, 0xFFEB96, 30, 46, 0xFFFFFFFFu); lu_l_rect(cx - 34, cy - 34, 68, 68, 0xFFEB96, 50, 34, 0xFFFFFFFFu); lu_l_rect(cx - 24, cy - 24, 48, 48, 0xFFEB96, 90, 24, 0xFFFFFFFFu);
    lu_l_rect(cx - 16, cy - 16, 32, 32, 0xFABE3C, LV_OPA_COVER, 16, 0xFFFFFFFFu); lu_l_rect(cx - 14, cy - 14, 28, 28, 0xFFE878, LV_OPA_COVER, 14, 0xFFFFFFFFu);
    lu_l_img(&lsp_c_w28, 40, 96); lu_l_img(&lsp_c_w28, 250, 140);
  } else {
    bool r = lab == LM_RAINY; lu_l_img(r ? &lsp_c_g38 : &lsp_c_w38, 26, 84); lu_l_img(r ? &lsp_c_g38 : &lsp_c_w38, 206, 70); lu_l_img(r ? &lsp_c_g28 : &lsp_c_w28, 120, 112); lu_l_img(r ? &lsp_c_g28 : &lsp_c_w28, 276, 120);
  }
  lu_l_img(LSP_BD[loc], 0, 106 + LSP_BD_OY[loc]);
  // ground: pavers, kerb, lane marks
  uint32_t g0 = LU_GND[loc][0], g1 = LU_GND[loc][1];
  lu_l_rect(0, 230, 360, 130, g0, LV_OPA_COVER, 0, 0xFFFFFFFFu);
  static const int16_t rows[4] = {246, 262, 282, 306};
  for (int i = 0; i < 4; i++) lu_l_rect(0, rows[i], 360, 1, g1, LV_OPA_COVER, 0, 0xFFFFFFFFu);
  for (int b = 0, off = 0; b < 3; b++) { off = (off + 14) % 28; for (int x = -off; x < 360; x += 28) if (x >= 0) lu_l_line(x, rows[b], x, rows[b + 1], g1, LV_OPA_COVER, 1); }
  if (loc == LM_STAD) lu_l_rect(0, 292, 360, 4, 0xD65A50, LV_OPA_COVER, 0, 0xFFFFFFFFu);
  if (loc == LM_DOWN) for (int x = 0; x < 360; x += 40) lu_l_rect(x, 300, 22, 3, 0xF0F0E8, LV_OPA_COVER, 0, 0xFFFFFFFFu);
  lu_l_rect(0, 228, 360, 4, lu_darker(g0, 30), LV_OPA_COVER, 0, 0xFFFFFFFFu);
  // stand + gear + staff
  const lv_img_dsc_t *t = LSP_TIER[tier]; int x0 = LU_X0[tier], w = t->header.w, y0 = LU_BASE - t->header.h, cy = y0 + LU_CY[tier];
  lu_l_rect(x0 - 5, LU_BASE - 4, w + 10, 9, 0x1E1C28, 70, 5, 0xFFFFFFFFu);
  if (g->ads) { const lv_img_dsc_t *a = lu_ads_img(g->ads); lu_l_img(a, x0 - a->header.w - 2, LU_BASE + 4 - a->header.h); }
  lu_l_img(t, x0, y0);
  lu_l_img(&lsp_owner, x0 + LU_OWN[tier], cy - lsp_owner.header.h + 5);
  if (g->staff == 1) lu_l_img(&lsp_server, x0 + LU_SRV[tier], cy - lsp_server.header.h + 5);
  lu_l_img(LSP_TIERF[tier], x0, cy - 2);
  if (g->up[LM_BLENDER]) lu_l_img(&lsp_juice, x0 + LU_JX[tier], cy - lsp_juice.header.h + 1);
  if (g->up[LM_ICEMAKER] && tier == 3) lu_l_img(&lsp_icem, x0 + 140, cy - lsp_icem.header.h + 1);
  int gx = x0 + w + 3;
  if (g->up[LM_FRIDGE]) { const lv_img_dsc_t *c = lu_gear_img(LM_FRIDGE, g->up[LM_FRIDGE]); lu_l_rect(gx - 2, LU_BASE, c->header.w + 4, 5, 0x1E1C28, 60, 2, 0xFFFFFFFFu); lu_l_img(c, gx, LU_BASE + 3 - c->header.h); gx += c->header.w + 3; }
  if (g->up[LM_ICEMAKER] && tier != 3) { lu_l_rect(gx - 2, LU_BASE, lsp_icem.header.w + 4, 5, 0x1E1C28, 60, 2, 0xFFFFFFFFu); lu_l_img(&lsp_icem, gx, LU_BASE + 3 - lsp_icem.header.h); gx += lsp_icem.header.w + 3; }
  if (tier == 3) {
    int nx = x0 + w + 14; lu_l_rect(nx - 6, 112, 92, 40, 0xFF5AAA, 70, 14, 0xFFFFFFFFu); lu_l_rect(nx + 37, 146, 2, LU_BASE - 146, 0x37352F, LV_OPA_COVER, 0, 0xFFFFFFFFu); lu_l_img(&lsp_neon, nx, 118);
  }
  if (g->staff == 2) lu_l_img(&lsp_host, tier == 3 ? 224 : x0 + w - 30, LU_QFEET - 2 - lsp_host.header.h + 1);
  // weather / time-of-day tints and the dark band behind the HUD
  if (lab == LM_RAINY) {
    lu_l_rect(0, 0, 360, 360, 0x3C4664, 40, 0, 0xFFFFFFFFu);
    uint32_t sd = 3u + (uint32_t)lu_d.g.day; for (int i = 0; i < 70; i++) { int rx = (int)(lm_rnd(&sd) * 380) - 10, ry = (int)(lm_rnd(&sd) * 330); lu_l_line(rx, ry, rx - 4, ry + 12, 0xD2E6FF, 150, 1); }
  }
  if (per == 2) { lu_l_rect(0, 0, 360, 360, 0xFF9650, 38, 0, 0xFFFFFFFFu); if (loc == LM_STAD) lu_l_rect(0, 0, 360, 360, 0x462878, 40, 0, 0xFFFFFFFFu); }
  for (int i = 0; i < 4; i++) lu_l_rect(0, 280 + i * 20, 360, 20, 0x1E1C18, (lv_opa_t)(20 + i * 30), 0, 0xFFFFFFFFu);
  if (lu_cv) lv_obj_invalidate(lu_cv);
  lu_bake_ms = millis() - t0;
}

// ---------- customers ----------
static int lu_ptype(int id, int profile) { if (lu_d.loc == LM_STAD && (id % 2)) return 5; return (profile * 3 + id) % 5; }
static int lu_qx(int slot) { int t = lu_d.g.up[LM_STAND] & 3; return LU_X0[t] + LSP_TIER[t]->header.w / 2 - 15 + (slot > 7 ? 7 : slot) * 27 + (slot > 7 ? (slot % 2) * 6 : 0); }
static void lu_fig_place(LuFig *f) {
  lv_obj_set_pos(f->c, f->x, f->y); lv_obj_set_pos(f->sh, f->x + 4, f->y + 44);
  lv_obj_set_pos(f->bub, f->x + 3, f->y - (f->type == 0 ? 17 : 25));
}
static void lu_fig_frame(LuFig *f, int fr) { if (f->frame != fr) { f->frame = (uint8_t)fr; lv_img_set_src(f->c, LSP_PPL[f->type][fr]); } }
static LuFig *lu_find(int id) { for (int i = 0; i < LU_FIGS; i++) if (lu_fig[i].mode && lu_fig[i].id == id) return &lu_fig[i]; return NULL; }
static LuFig *lu_spawn(int id, int profile, int feet) {
  for (int i = 0; i < LU_FIGS; i++) if (!lu_fig[i].mode) {
    LuFig *f = &lu_fig[i]; f->id = (int16_t)id; f->mode = 1; f->x = 336; f->y = (int16_t)(feet - 47); f->tx = f->x; f->ty = f->y; f->ttl = 0; f->hold = 0; f->anim = 0;
    f->type = (uint8_t)lu_ptype(id, profile); f->frame = 255; lu_fig_frame(f, 0);
    lu_hide(f->bub, true); lu_fig_place(f); lu_hide(f->c, false); lu_hide(f->sh, false); return f;
  }
  return NULL;
}
static void lu_fig_free(LuFig *f) { f->mode = 0; lu_hide(f->c, true); lu_hide(f->sh, true); lu_hide(f->bub, true); }
static void lu_figs_clear() { for (int i = 0; i < LU_FIGS; i++) if (lu_fig[i].mode) lu_fig_free(&lu_fig[i]); }
static void lu_react(LuFig *f, const LmEvent *e) {
  int b = -1;
  if (e->kind == LM_K_BOUGHT) b = e->sat == 100 ? ((e->id & 1) ? 1 : 0) : 5;
  else if (e->kind == LM_K_PRICE) b = 2; else if (e->kind == LM_K_SOLDOUT) b = 3; else if (e->kind == LM_K_ABANDONED) b = 4;
  if (b >= 0) { lv_img_set_src(f->bub, LSP_BUB[b]); lu_hide(f->bub, false); } else lu_hide(f->bub, true);
  f->mode = 2; f->ttl = 400; f->hold = e->kind == LM_K_BOUGHT ? 16 : 4;
  f->tx = -34; f->ty = (int16_t)((e->kind == LM_K_BOUGHT ? 271 : f->y + 47 >= LU_PFEET ? LU_PFEET : 271) - 47);
  if (e->kind == LM_K_BOUGHT) lu_fig_frame(f, 3);
  lu_fig_place(f);
}
static void lu_day_events(const LmEvent *ev, int n) {
  for (int i = 0; i < n; i++) {
    LuFig *f = lu_find(ev[i].id);
    if (!f) { f = lu_spawn(ev[i].id, ev[i].profile, LU_PFEET); if (!f) continue; }   // passed by / priced out: walks past without queueing
    lu_react(f, &ev[i]);
  }
}
static void lu_day_sync() {   // queue slots follow lu_d.wait / lu_d.sv
  int slot = 0; LuFig *f; int qy = LU_QFEET - 47;
  if (lu_d.serving) { f = lu_find(lu_d.sv.id); if (!f) f = lu_spawn(lu_d.sv.id, lu_d.sv.profile, LU_QFEET); if (f && f->mode == 1) { f->tx = (int16_t)lu_qx(0); f->ty = (int16_t)qy; } slot = 1; }
  for (int i = 0; i < lu_d.nwait; i++, slot++) {
    f = lu_find(lu_d.wait[i].v.id); if (!f) f = lu_spawn(lu_d.wait[i].v.id, lu_d.wait[i].v.profile, LU_QFEET);
    if (f && f->mode == 1) { f->tx = (int16_t)lu_qx(slot); f->ty = (int16_t)qy; }
  }
}
static void lu_figs_step() {   // every 50 ms frame: walk, animate, expire
  int st = 5 * (lu_speed > 1 ? 2 : 1);
  for (int i = 0; i < LU_FIGS; i++) {
    LuFig *f = &lu_fig[i]; if (!f->mode) continue;
    if (f->hold) { f->hold--; if (f->frame != 3) lu_fig_frame(f, 2); continue; }
    int dx = f->tx - f->x, dy = f->ty - f->y;
    if (dx || dy) {
      f->x += (int16_t)LM_CLAMP(dx, -st, st); f->y += (int16_t)LM_CLAMP(dy, -st, st); f->anim++;
      lu_fig_frame(f, (f->anim / 3) & 1); lu_fig_place(f);
    } else if (f->mode == 2) { lu_fig_free(f); continue; }
    else lu_fig_frame(f, 2);
    if (f->mode == 2 && f->ttl && --f->ttl == 0) lu_fig_free(f);
  }
}
// ---------- day HUD ----------
static void lu_day_hud() {
  char b[48], m[16]; int per = lu_d.arrived ? lm_cur_period(&lu_d) : 0;
  if (per != lu_baked_per) lu_bake(per);
  lv_img_set_src(lu_wx_img, lu_wx_icon(lu_d.act_label[per]));
  snprintf(b, sizeof b, "%dC", lu_d.act_temp[per]); ui_set_text(lu_wx_t, b);
  static const char *pn[3] = {"Morning", "Noon", "Evening"}; ui_set_text(lu_wx_p, pn[per]);
  lu_money(m, sizeof m, (int32_t)lu_d.g.cash); ui_set_text(lu_cash_l, m);
  snprintf(b, sizeof b, "%d sold", lu_d.d.sold); ui_set_text(lu_sold_l, b);
  for (int i = 0; i < 4; i++) { snprintf(b, sizeof b, "%d", lu_d.g.stock[i]); ui_set_text(lu_st_l[i], b); }
  lv_arc_set_value(lu_arc, lu_d.traffic ? lu_d.d.visitors * 100 / lu_d.traffic : 0);
  lu_hide(lu_soldout, !(lm_capacity(&lu_d) == 0 && lu_d.d.sold > 0));
}
static void lu_report_show();
static void lu_start_day() {
  if (!lm_open_day(&lu_d, &lu_s)) return;
  lu_figs_clear(); lu_acc = 0; lu_end_t = 0; lu_speed = 1; lv_label_set_text(lu_speed_l, "x1");
  char b[16]; snprintf(b, sizeof b, "Day %d", lu_d.g.day); ui_set_text(lu_dayb, b); lv_label_set_text(lu_news, lm_news(lu_d.g.day)->text);
  lu_baked_per = -1; lu_day_hud(); lu_show(LUS_DAY);
#ifdef ESP_PLATFORM
  Serial.printf("[lemon] day %d baked in %u ms (%s)\n", lu_d.g.day, (unsigned)lu_bake_ms, lu_cvbuf ? "PSRAM canvas" : "lv_img fallback");
#endif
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
    lu_figs_step();
  }
  gm_pull_tick(&lu_pull_m); gm_pull_tick(&lu_pull_d);
}
// ---------- results ----------
static void lu_report_show() {
  char b[96], m[16]; LmDaily *d = &lu_d.d; lu_figs_clear();
  int32_t pr = lm_profit(&lu_d); int missed = d->price_rej + d->sold_out + d->abandoned;
  int happy = d->sold ? (int)(d->sat_total / d->sold) : 0;
  int stars = pr > 0 ? 1 : 0; if (stars && happy >= 60) stars = 2; if (stars == 2 && missed * 100 <= (int)d->visitors * 20) stars = 3;
  static const char *rib[4] = {"TOUGH DAY", "GOOD DAY", "GREAT DAY!", "PERFECT DAY!"};
  lv_label_set_text(lu_rp_rib_l, rib[stars]); lv_obj_set_style_bg_color(lu_rp_rib, lv_color_hex(stars ? 0xF6C428 : 0xD9D8D4), 0);
  for (int i = 0; i < 3; i++) lv_img_set_src(lu_rp_star[i], i == 1 ? (stars >= 2 ? &lsp_i_star34 : &lsp_i_star34off) : ((i == 0 ? stars >= 1 : stars >= 3) ? &lsp_i_star26 : &lsp_i_star26off));
  lu_money(m, sizeof m, pr); snprintf(b, sizeof b, "%s%s", pr > 0 ? "+" : "", m); ui_set_text(lu_rp_profit, b);
  lv_obj_set_style_text_color(lu_rp_profit, lv_color_hex(pr >= 0 ? 0x248C54 : C_RED), 0);
  int top = 0; for (int i = 1; i < LM_NCOMPLAINT; i++) if (d->complaints[i] > d->complaints[top]) top = i;
  if (lu_d.g.cash >= LM_GOAL && !lu_s.won) snprintf(b, sizeof b, "Goal reached! You can keep playing.");
  else if (lu_d.unlock_new) { int l = 1; while (l < LM_NLOC && !((lu_d.unlock_new >> l) & 1)) l++; snprintf(b, sizeof b, "New place unlocked: %s!", LM_LOC[l < LM_NLOC ? l : 1].name); }
  else if (d->complaints[top] >= 2) snprintf(b, sizeof b, "Customers said it was %s", LM_COMPLAINT[top]);
  else if (pr > 0 && pr > lu_s.best_profit) snprintf(b, sizeof b, "profit today - new best!");
  else snprintf(b, sizeof b, "profit today - %s", LM_LOC[lu_d.loc].name);
  ui_set_text(lu_rp_sub, b);
  int mx = 1; for (int i = 0; i < LM_HOURS; i++) if (d->hour[i] > mx) mx = d->hour[i];
  for (int i = 0; i < LM_HOURS; i++) {
    int h = 3 + 24 * d->hour[i] / mx; lv_obj_set_size(lu_rp_bar[i], 14, h); lv_obj_set_y(lu_rp_bar[i], 189 - h);
    bool pk = d->hour[i] == mx && d->sold; lv_obj_set_style_bg_color(lu_rp_bar[i], lv_color_hex(pk ? 0xF6C428 : 0xFAE282), 0); lv_obj_set_style_border_width(lu_rp_bar[i], pk ? 1 : 0, 0);
  }
  snprintf(b, sizeof b, "%d of %d cups", d->sold, d->visitors); ui_set_text(lu_rp_cups, b);
  lu_money(m, sizeof m, (int32_t)d->revenue); ui_set_text(lu_rp_cv[0], m);
  snprintf(b, sizeof b, "%d%%", d->revenue ? (int)(((int32_t)d->revenue - (int32_t)d->cost) * 100 / (int32_t)d->revenue) : 0); ui_set_text(lu_rp_cv[1], b);
  snprintf(b, sizeof b, "%d%%", happy); ui_set_text(lu_rp_cv[2], b);
  snprintf(b, sizeof b, "%d", missed); ui_set_text(lu_rp_cv[3], b);
  int t = lu_d.g.up[LM_STAND] & 3; uint32_t cash = lu_d.g.cash, need;
  if (t < 3) { need = LM_STAND_PRICE[t]; snprintf(b, sizeof b, "Next: %s", LM_TIER_NAME[t + 1]); } else { need = LM_GOAL; snprintf(b, sizeof b, cash >= LM_GOAL ? "Goal reached!" : "Goal"); }
  ui_set_text(lu_rp_goal_l, b);
  if (cash >= need) snprintf(b, sizeof b, t < 3 ? "Ready!" : "Done!"); else snprintf(b, sizeof b, "$%u / $%u", (unsigned)(cash / 100), (unsigned)(need / 100));
  ui_set_text(lu_rp_goal_v, b);
  lv_bar_set_value(lu_rp_goal, (int)(cash >= need ? 100 : cash * 100 / need), LV_ANIM_OFF);
  lu_show(LUS_REPORT);
}
static void lu_next_cb(lv_event_t *e) {
  if (lv_event_get_code(e) != LV_EVENT_CLICKED || lu_state != LUS_REPORT) return;
  lm_next_day(&lu_d, &lu_s); lu_save(); lu_go_morning();
}
// ---------- menu / start ----------
static void lu_start_refresh() {
  char b[64], m[16]; lu_money(m, sizeof m, (int32_t)lu_s.cash);
  if (lu_s.best_days) snprintf(b, sizeof b, "Day %d - %s - best: goal in %d days", lu_s.day, m, lu_s.best_days); else snprintf(b, sizeof b, "Day %d - %s - %s", lu_s.day, m, LM_TIER_NAME[lu_s.up[LM_STAND] & 3]);
  lv_label_set_text(lu_st.info, b); lv_label_set_text(lu_st.play_l, lu_s.day == 1 && lu_s.cash == LM_START_CASH ? "Play" : "Continue");
  ui_set_text(lu_set_sub, lu_confirm_new ? "Tap again" : "");
}
static void lu_play_cb(lv_event_t *) { lu_go_morning(); }
static void lu_settings_cb(lv_event_t *) { lu_confirm_new = false; lu_start_refresh(); lu_show(LUS_SET); lu_state = LUS_MENU; }
static void lu_set_done_cb(lv_event_t *) { lu_confirm_new = false; lu_start_refresh(); lu_show(LUS_MENU); }
static void lu_new_cb(lv_event_t *) {
  if (!lu_confirm_new) { lu_confirm_new = true; lu_start_refresh(); return; }
  uint32_t best = lu_s.best_days; lm_new(&lu_s, esp_random()); lu_s.best_days = best; lu_save(); lu_confirm_new = false; lu_start_refresh(); lu_show(LUS_MENU);
}
static void lu_exit_btn_cb(lv_event_t *) { void (*cb)(void) = lu_exit_cb; if (cb) cb(); }
static void lu_menu_cb(lv_event_t *) { lu_figs_clear(); lu_start_refresh(); lu_show(LUS_MENU); }   // leaving a day early cancels it: nothing was saved or charged
bool lemon_running(void) { return lemon_root && lu_state != LUS_MENU; }
static void lu_cv_free() {
  if (lu_cvbuf) {
#ifdef ESP_PLATFORM
    heap_caps_free(lu_cvbuf);
#else
    free(lu_cvbuf);
#endif
  }
  lu_cvbuf = NULL; lu_cv = NULL;
}
void lemon_close(void) {
  if (lemon_root && lu_state != LUS_DAY && lu_state != LUS_REPORT) lu_save();   // an unfinished day is simply dropped
  lu_state = LUS_MENU;
  if (lu_tm) { lv_timer_del(lu_tm); lu_tm = NULL; }
  if (lemon_root) { lv_obj_t *r = lemon_root; lemon_root = NULL; lv_obj_del(r); }
  lu_cv_free(); lu_exit_cb = NULL;
}
// ---------- build ----------
static lv_obj_t *lu_circbtn(lv_obj_t *p, int cx, int cy, int d, lv_event_cb_t cb, int arg) {
  lv_obj_t *b = lv_obj_create(p); lv_obj_remove_style_all(b); lv_obj_set_size(b, d, d); lv_obj_set_pos(b, cx - d / 2, cy - d / 2);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(b, lv_color_hex(C_SURF), 0);
  lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_border_color(b, lv_color_hex(C_LINE), 0); lv_obj_set_style_bg_color(b, lv_color_hex(C_PRESS), LV_STATE_PRESSED);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE); lv_obj_set_ext_click_area(b, 5);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)arg); return b;
}
static void lu_build_upgrades(lv_obj_t *u) {
  lv_obj_set_style_bg_color(u, lv_color_hex(0xFFF9E2), 0); lv_obj_set_style_bg_grad_color(u, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_bg_grad_dir(u, LV_GRAD_DIR_VER, 0);
  ui_title(u, "Upgrades");
  { lv_obj_t *c = lu_flex(u, C_SURF, LV_OPA_COVER, 8, 5); lv_obj_set_style_border_width(c, 1, 0); lv_obj_set_style_border_color(c, lv_color_hex(C_LINE), 0); lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 52);
    lu_img(c, &lsp_i_coin14, 0, 0); lu_u_cash = lu_lbl(c, &lv_font_montserrat_12, 0x2E8250, ""); }
  static const lv_img_dsc_t *ti[5] = {&lsp_i_stand18, &lsp_i_gear18, &lsp_i_staff18, &lsp_i_mega18, &lsp_i_pin18};
  for (int i = 0; i < 5; i++) { lu_u_tab[i] = lu_circbtn(u, 92 + i * 44, 92, 34, lu_tab_cb, i); lv_obj_t *im = lu_img(lu_u_tab[i], ti[i], 0, 0); lv_obj_center(im); }
  lv_obj_t *card = gm_box(u, 40, 114, 280, 80, C_SURF, 14, 1, C_LINE);
  lu_u_nowl = lu_lbl(card, &lv_font_montserrat_12, C_GREY, "NOW"); lv_obj_align(lu_u_nowl, LV_ALIGN_TOP_MID, 46 - 140, 2);
  lu_u_nextl = lu_lbl(card, &lv_font_montserrat_12, 0x2E8250, "NEXT"); lv_obj_align(lu_u_nextl, LV_ALIGN_TOP_MID, 206 - 140, 2);
  lu_u_glow = gm_box(u, 246 - 48, 132, 96, 58, 0xFFE878, 29, 0, 0); lv_obj_set_style_bg_opa(lu_u_glow, 110, 0);
  lu_u_now = lu_img(u, NULL, 0, 0); lu_u_next = lu_img(u, NULL, 0, 0);
  for (int k = 0; k < 2; k++) lu_u_none[k] = lu_lbl(u, &lv_font_montserrat_14, C_GREY, "");
  { lv_obj_t *a = gm_box(u, 154, 142, 24, 24, C_TEXT, 12, 0, 0); lv_obj_t *l = lu_lbl(a, &lv_font_montserrat_12, 0xFFFFFF, LV_SYMBOL_RIGHT); lv_obj_center(l); }
  lu_u_new = gm_box(u, 278, 116, 38, 15, 0xE6463C, 7, 0, 0); { lv_obj_t *l = lu_lbl(lu_u_new, &lv_font_montserrat_12, 0xFFFFFF, "NEW"); lv_obj_center(l); }
  for (int i = 0; i < 2; i++) { lu_u_arr[i] = lu_circbtn(u, i ? 318 : 42, 154, 26, lu_arr_cb, i ? 1 : -1); lv_obj_t *l = lu_lbl(lu_u_arr[i], &lv_font_montserrat_12, C_TEXT, i ? LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT); lv_obj_center(l); }
  lu_u_name = lu_txt(u, &lv_font_montserrat_16, C_TEXT, 0, 198, "");
  for (int i = 0; i < 4; i++) lu_u_dots[i] = gm_box(u, 0, 222, 7, 7, 0xE1E0DC, 4, 0, 0);
  for (int i = 0; i < 4; i++) {
    lu_u_strip[i] = gm_box(u, 96 + i * 46, 216, 40, 22, 0xECECE9, 7, 1, C_LINE);
    const lv_img_dsc_t *t = LSP_TIERT[i]; lu_u_stripi[i] = lu_img(lu_u_strip[i], t, 19 - t->header.w / 2, 10 - t->header.h / 2);
    lu_u_stripb[i] = lu_img(lu_u_strip[i], &lsp_i_check10, 28, 0); lv_obj_add_flag(lu_u_strip[i], LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  }
  lu_u_l1 = lu_txt(u, &lv_font_montserrat_12, C_GREY, 250, 242, ""); lu_u_l2 = lu_txt(u, &lv_font_montserrat_12, 0x2E8250, 250, 258, "");
  lu_u_btn = lu_btn(u, 100, 276, 160, 32, "", &lu_u_btn_l, lu_upbuy_cb, 0); lu_dark(lu_u_btn, lu_u_btn_l);
  lu_btn(u, 140, 314, 80, 26, "Done", NULL, lu_done_cb, 0);
}
static void lu_build_places(lv_obj_t *p) {
  lv_obj_set_style_bg_color(p, lv_color_hex(0xE2F0FC), 0); lv_obj_set_style_bg_grad_color(p, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_bg_grad_dir(p, LV_GRAD_DIR_VER, 0);
  ui_title(p, "Places");
  lv_obj_t *card = gm_box(p, 58, 54, 244, 188, 0xFFFFFF, 16, 1, C_LINE);
  lu_pl_clip = gm_box(card, 1, 1, 240, 96, 0xBADEF5, 14, 0, 0); lv_obj_set_style_clip_corner(lu_pl_clip, true, 0);
  lu_pl_bd = lu_img(lu_pl_clip, &lsp_bd0, -60, 0);
  lu_pl_lock = gm_box(lu_pl_clip, 0, 0, 240, 96, 0x1E1C32, 0, 0, 0); lv_obj_set_style_bg_opa(lu_pl_lock, 120, 0);
  { lv_obj_t *c = gm_box(lu_pl_lock, 104, 32, 32, 32, 0xFFFFFF, 16, 0, 0); lv_obj_t *im = lu_img(c, &lsp_i_lock18, 0, 0); lv_obj_center(im); }
  lu_pl_name = lu_txt(card, &lv_font_montserrat_16, C_TEXT, 0, 100, ""); lu_pl_desc = lu_txt(card, &lv_font_montserrat_12, C_GREY, 230, 120, "");
  { lv_obj_t *c = gm_box(card, 6, 138, 100, 22, C_SURF, 11, 1, C_LINE); lu_pl_rent = lu_lbl(c, &lv_font_montserrat_12, C_TEXT, ""); lv_obj_center(lu_pl_rent);
    lv_obj_t *f = gm_box(card, 112, 138, 124, 22, C_SURF, 11, 1, C_LINE); lv_obj_t *l = lu_lbl(f, &lv_font_montserrat_12, C_GREY, "Footfall"); lv_obj_align(l, LV_ALIGN_LEFT_MID, 8, 0);
    for (int k = 0; k < 5; k++) lu_pl_foot[k] = gm_box(f, 70 + k * 9, 8, 6, 6, 0xE1E0DC, 3, 0, 0); }
  lu_pl_unl = lu_txt(card, &lv_font_montserrat_12, C_GREY, 236, 164, "");
  lu_pl_bar = lv_bar_create(card); lv_obj_set_size(lu_pl_bar, 168, 5); lv_obj_align(lu_pl_bar, LV_ALIGN_TOP_MID, 0, 180); lv_bar_set_range(lu_pl_bar, 0, 100);
  lv_obj_set_style_bg_color(lu_pl_bar, lv_color_hex(0xE9E8E4), 0); lv_obj_set_style_bg_color(lu_pl_bar, lv_color_hex(0xF6C428), LV_PART_INDICATOR);
  for (int i = 0; i < 2; i++) { lv_obj_t *a = lu_circbtn(p, i ? 318 : 42, 104, 26, lu_pl_arr_cb, i ? 1 : -1); lv_obj_t *l = lu_lbl(a, &lv_font_montserrat_12, C_TEXT, i ? LV_SYMBOL_RIGHT : LV_SYMBOL_LEFT); lv_obj_center(l); }
  lu_pl_btn = lu_btn(p, 100, 248, 160, 32, "", &lu_pl_btn_l, lu_pl_go_cb, 0); lu_dark(lu_pl_btn, lu_pl_btn_l);
  for (int k = 0; k < LM_NLOC; k++) {
    int cx = 108 + k * 48; lu_pl_ring[k] = gm_box(p, cx - 18, 286, 36, 36, 0xFFFFFFFFu, 18, 2, C_TEXT);
    lu_pl_th[k] = lu_img(p, LSP_LOC[k], cx - 15, 289); lv_obj_add_flag(lu_pl_th[k], LV_OBJ_FLAG_CLICKABLE); lv_obj_set_ext_click_area(lu_pl_th[k], 7);
    lv_obj_add_event_cb(lu_pl_th[k], lu_pl_sel_cb, LV_EVENT_CLICKED, (void *)(intptr_t)k);
    lv_obj_t *bd = gm_box(p, cx + 4, 308, 14, 14, 0xFFFFFF, 7, 1, C_LINE); lu_pl_badge[k] = lu_img(bd, &lsp_i_check10, 1, 1);
  }
  lu_btn(p, 140, 328, 80, 24, "Done", NULL, lu_pl_done_cb, 0);
}
static void lu_build_day(lv_obj_t *d) {
  lu_day = d; lu_layer = gm_box(d, 0, 0, 360, 360, 0xFFFFFFFFu, 0, 0, 0);
#ifdef ESP_PLATFORM
  lu_cvbuf = (lv_color_t *)heap_caps_malloc(360 * 360 * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  lu_cvbuf = getenv("LU_NO_CANVAS") ? NULL : (lv_color_t *)malloc(360 * 360 * sizeof(lv_color_t));
#endif
  if (lu_cvbuf) { lu_cv = lv_canvas_create(lu_layer); lv_canvas_set_buffer(lu_cv, lu_cvbuf, 360, 360, LV_IMG_CF_TRUE_COLOR); lv_obj_set_pos(lu_cv, 0, 0); lv_canvas_fill_bg(lu_cv, lv_color_hex(0xCFE9F7), LV_OPA_COVER); }
  for (int i = 0; i < LU_FIGS; i++) {
    LuFig *f = &lu_fig[i]; f->sh = gm_box(d, 0, 0, 22, 6, 0x1E1C28, 3, 0, 0); lv_obj_set_style_bg_opa(f->sh, 60, 0);
    f->c = lu_img(d, LSP_PPL[0][2], 0, 0); f->frame = 2; lu_hide(f->c, true); lu_hide(f->sh, true);
  }
  for (int i = 0; i < LU_FIGS; i++) { lu_fig[i].bub = lu_img(d, LSP_BUB[0], 0, 0); lu_hide(lu_fig[i].bub, true); }
  lu_soldout = gm_box(d, 112, 196, 92, 24, C_RED, 6, 0, 0); { lv_obj_t *l = lu_lbl(lu_soldout, &lv_font_montserrat_14, 0xFFFFFF, "SOLD OUT"); lv_obj_center(l); } lu_hide(lu_soldout, true);
  lu_arc = lv_arc_create(d); lv_obj_set_size(lu_arc, 348, 348); lv_obj_set_pos(lu_arc, 6, 6); lv_arc_set_bg_angles(lu_arc, 180, 360); lv_arc_set_rotation(lu_arc, 0);
  lv_arc_set_range(lu_arc, 0, 100); lv_arc_set_value(lu_arc, 0); lv_obj_clear_flag(lu_arc, LV_OBJ_FLAG_CLICKABLE); lv_obj_remove_style(lu_arc, NULL, LV_PART_KNOB);
  lv_obj_set_style_arc_width(lu_arc, 4, 0); lv_obj_set_style_arc_color(lu_arc, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_arc_opa(lu_arc, 110, 0);
  lv_obj_set_style_arc_width(lu_arc, 4, LV_PART_INDICATOR); lv_obj_set_style_arc_color(lu_arc, lv_color_hex(0xFAC828), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(lu_arc, LV_OPA_COVER, LV_PART_KNOB); lv_obj_set_style_bg_color(lu_arc, lv_color_hex(0xFFE26E), LV_PART_KNOB); lv_obj_set_style_pad_all(lu_arc, 4, LV_PART_KNOB);
  lv_obj_set_style_border_width(lu_arc, 2, LV_PART_KNOB); lv_obj_set_style_border_color(lu_arc, lv_color_hex(0xFAA01E), LV_PART_KNOB); lv_obj_set_style_radius(lu_arc, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  { lv_obj_t *w = lu_flex(d, 0x28261F, 180, 10, 6); lv_obj_align(w, LV_ALIGN_TOP_MID, 0, 20);
    lu_wx_img = lu_img(w, &lsp_i_sun18, 0, 0); lu_wx_t = lu_lbl(w, &lv_font_montserrat_14, 0xFFFFFF, ""); lu_wx_p = lu_lbl(w, &lv_font_montserrat_12, 0xFFECA0, ""); }
  { lv_obj_t *t = gm_box(d, 62, 47, 236, 22, 0xFFFAE8, 11, 1, 0xE2D6B4); lv_obj_set_style_bg_opa(t, 235, 0);
    lv_obj_t *db = gm_box(t, 1, 1, 46, 18, C_TEXT, 9, 0, 0); lu_dayb = lu_lbl(db, &lv_font_montserrat_12, 0xFFFFFF, "Day 1"); lv_obj_center(lu_dayb);
    lu_img(t, &lsp_i_mega14, 51, 3);
    lu_news = ui_label(t, &lv_font_montserrat_12, C_TEXT, 0, ""); lv_label_set_long_mode(lu_news, LV_LABEL_LONG_SCROLL_CIRCULAR); lv_obj_set_width(lu_news, 166); lv_obj_set_pos(lu_news, 68, 2);
    lv_obj_set_style_anim_speed(lu_news, 24, 0); }
  { lv_obj_t *c = lu_flex(d, 0x28261F, 180, 8, 6); lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 74);
    lu_img(c, &lsp_i_coin14, 0, 0); lu_cash_l = lu_lbl(c, &lv_font_montserrat_14, 0xAAF0A0, ""); lu_sold_l = lu_lbl(c, &lv_font_montserrat_12, 0xE6E6E0, ""); }
  { lv_obj_t *s = lu_flex(d, 0x28261F, 190, 10, 4); lv_obj_align(s, LV_ALIGN_TOP_MID, 0, 289);
    static const lv_img_dsc_t *si[4] = {&lsp_i_lemon, &lsp_i_sugar, &lsp_i_ice, &lsp_i_cup};
    for (int i = 0; i < 4; i++) { lu_img(s, si[i], 0, 0); lu_st_l[i] = lu_lbl(s, &lv_font_montserrat_12, 0xFFFFFF, "0"); if (i < 3) lv_obj_set_style_pad_right(lu_st_l[i], 6, 0); } }
  { lv_obj_t *b1 = lu_btn(d, 100, 318, 70, 28, "x1", &lu_speed_l, lu_speed_cb, 0); lv_obj_set_style_radius(b1, 14, 0); lv_obj_set_ext_click_area(b1, 8);
    lv_obj_t *b2 = lu_btn(d, 190, 318, 70, 28, "Skip", NULL, lu_skip_cb, 0); lv_obj_set_style_radius(b2, 14, 0); lv_obj_set_ext_click_area(b2, 8); }
  gm_pull_build(&lu_pull_d, d); gm_pull_btn(&lu_pull_d, 92, LV_SYMBOL_LIST "  Menu", lu_menu_cb); gm_pull_btn(&lu_pull_d, 92, LV_SYMBOL_CLOSE "  Exit", lu_exit_btn_cb);
}
static void lu_build_report(lv_obj_t *p) {
  lv_obj_set_style_bg_color(p, lv_color_hex(0xFFF4CE), 0); lv_obj_set_style_bg_grad_color(p, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_bg_grad_dir(p, LV_GRAD_DIR_VER, 0);
  gm_box(p, 98, 30, 14, 22, 0xD69614, 2, 0, 0); gm_box(p, 248, 30, 14, 22, 0xD69614, 2, 0, 0);
  lu_rp_rib = gm_box(p, 108, 22, 144, 26, 0xF6C428, 6, 1, 0xC88C14); lu_rp_rib_l = lu_lbl(lu_rp_rib, &lv_font_montserrat_14, C_TEXT, ""); lv_obj_center(lu_rp_rib_l);
  lu_rp_star[0] = lu_img(p, &lsp_i_star26, 127, 60); lu_rp_star[1] = lu_img(p, &lsp_i_star34, 163, 54); lu_rp_star[2] = lu_img(p, &lsp_i_star26, 207, 60);
  lu_img(p, &lsp_i_coin16, 66, 78); lu_img(p, &lsp_i_coin16, 280, 74); lu_img(p, &lsp_i_coin14, 60, 112); lu_img(p, &lsp_i_coin14, 292, 112);
  lu_rp_profit = lu_txt(p, &lv_font_montserrat_28, 0x248C54, 0, 92, ""); lu_rp_sub = lu_txt(p, &lv_font_montserrat_12, C_GREY, 240, 126, "");
  { lv_obj_t *l = lu_lbl(p, &lv_font_montserrat_12, C_GREY, "Sales by hour"); lv_obj_set_pos(l, 74, 143); lu_rp_cups = lu_lbl(p, &lv_font_montserrat_12, C_TEXT, ""); lv_obj_align(lu_rp_cups, LV_ALIGN_TOP_RIGHT, -74, 143); }
  for (int i = 0; i < LM_HOURS; i++) { lu_rp_bar[i] = gm_box(p, 74 + i * 18, 186, 14, 3, 0xFAE282, 3, 0, 0xD69614); }
  gm_box(p, 72, 189, 218, 1, C_LINE, 0, 0, 0);
  { static const char *ax[3] = {"AM", "Noon", "PM"}; for (int i = 0; i < 3; i++) { lv_obj_t *l = lu_lbl(p, &lv_font_montserrat_12, C_GREY, ax[i]); lv_obj_align(l, LV_ALIGN_TOP_MID, -72 + i * 72, 191); } }
  { static const lv_img_dsc_t *ci[4] = {&lsp_i_coin14, &lsp_i_trophy14, &lsp_i_smile14, &lsp_i_cup14}; static const char *cn[4] = {"Sales", "Margin", "Happy", "Missed"};
    static const uint32_t cc[4] = {C_TEXT, C_TEXT, 0x248C54, 0xC84632};
    for (int i = 0; i < 4; i++) { int x = 62 + (i % 2) * 124, y = 210 + (i / 2) * 28; lv_obj_t *c = gm_box(p, x, y, 120, 24, C_SURF, 12, 1, C_LINE);
      lu_img(c, ci[i], 5, 4); lv_obj_t *l = lu_lbl(c, &lv_font_montserrat_12, C_GREY, cn[i]); lv_obj_align(l, LV_ALIGN_LEFT_MID, 23, 0);
      lu_rp_cv[i] = lu_lbl(c, &lv_font_montserrat_14, cc[i], ""); lv_obj_align(lu_rp_cv[i], LV_ALIGN_RIGHT_MID, -7, 0); } }
  lu_rp_goal_l = lu_lbl(p, &lv_font_montserrat_12, C_GREY, ""); lv_obj_set_pos(lu_rp_goal_l, 82, 268);
  lu_rp_goal_v = lu_lbl(p, &lv_font_montserrat_12, C_TEXT, ""); lv_obj_align(lu_rp_goal_v, LV_ALIGN_TOP_RIGHT, -82, 268);
  lu_rp_goal = lv_bar_create(p); lv_obj_set_size(lu_rp_goal, 196, 7); lv_obj_set_pos(lu_rp_goal, 82, 285); lv_bar_set_range(lu_rp_goal, 0, 100);
  lv_obj_set_style_bg_color(lu_rp_goal, lv_color_hex(0xE9E8E4), 0); lv_obj_set_style_bg_color(lu_rp_goal, lv_color_hex(0xF6C428), LV_PART_INDICATOR);
  { lv_obj_t *nl; lv_obj_t *nb = lu_btn(p, 105, 300, 150, 36, "Next day", &nl, lu_next_cb, 0); lu_dark(nb, nl); lv_obj_set_style_radius(nb, 18, 0); }
}
void lemon_open(lv_obj_t *parent, void (*on_exit)(void)) {
  lemon_close(); lu_exit_cb = on_exit; lu_state = LUS_MENU; lu_confirm_new = false; memset(lu_fig, 0, sizeof lu_fig); memset(lu_p, 0, sizeof lu_p);
  lu_load_file(); lu_tab = 0;
#ifdef ESP_PLATFORM
  size_t lu_i0 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL); unsigned lu_ps0 = lv_puck_ps_bytes;
#endif
  lemon_root = lv_obj_create(parent); lv_obj_remove_style_all(lemon_root);
  lv_obj_set_size(lemon_root, 360, 360); lv_obj_set_pos(lemon_root, 0, 0); lv_obj_clear_flag(lemon_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(lemon_root, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(lemon_root, LV_OPA_COVER, 0);
  // ---- start + settings ----
  lu_p[LUS_MENU] = gm_panel(lemon_root);
  gm_start_build(&lu_st, lu_p[LUS_MENU], "Lemonade Stand", "Grow a cart into a lemon booth. Reach $1,500. In a game, swipe down from the top for the menu.", lu_play_cb, lu_settings_cb, lu_exit_btn_cb);
  lu_p[LUS_SET] = gm_panel(lemon_root);
  { lv_obj_t *list = gm_settings_build(lu_p[LUS_SET], "Stand settings", lu_set_done_cb); gm_row(list, "New game (erase)", 1, lu_new_cb, &lu_set_sub);
    lv_obj_t *h = ui_label(lu_p[LUS_SET], &lv_font_montserrat_12, C_GREY, 220, "Your best time to the goal is kept."); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 120); }
  // ---- morning ----
  lv_obj_t *m = lu_p[LUS_MORNING] = gm_panel(lemon_root);
  lu_m_title = ui_title(m, "Day 1"); ui_divider(m, 220, 62);
  lu_m_loc = lu_txt(m, &lv_font_montserrat_12, C_GREY, 270, 68, ""); lv_label_set_long_mode(lu_m_loc, LV_LABEL_LONG_DOT);
  for (int i = 0; i < 3; i++) { lu_wx[i].img = lu_img(m, &lsp_i_sun18, 112 + i * 68 - 10, 92); lu_wx[i].t = ui_label(m, &lv_font_montserrat_12, C_TEXT, 0, ""); lv_obj_align(lu_wx[i].t, LV_ALIGN_TOP_MID, (i - 1) * 68, 118); }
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
  // ---- upgrades, places, day, results ----
  lu_build_upgrades(lu_p[LUS_UP] = gm_panel(lemon_root));
  lu_build_places(lu_p[LUS_PLACES] = gm_panel(lemon_root));
  lu_build_day(lu_p[LUS_DAY] = gm_panel(lemon_root));
  lu_build_report(lu_p[LUS_REPORT] = gm_panel(lemon_root));
  lu_tm = lv_timer_create([](lv_timer_t *) { lu_day_timer(); }, 50, NULL);
  lu_start_refresh(); lu_show(LUS_MENU);
#ifdef ESP_PLATFORM   // v33: how much the screens cost and where LVGL put them
  Serial.printf("[lemon] built: internal %d B used (now %u free, max %u), LVGL PSRAM +%u B, canvas %s\n", (int)(lu_i0 - heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), lv_puck_ps_bytes - lu_ps0, lu_cvbuf ? "PSRAM" : "none");
#endif
}
