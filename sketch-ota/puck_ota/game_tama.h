// Pikachu Tamagotchi (v51) for the Games hub. Header-only, UI prefix tm_; rules in tama_logic.h (host-tested, tests/tama_test.c),
// art in tama_art.h (tools_tama_art.py from art/pikachu/: 34 frames of 56x56 4-bit fan art, personal use at Thomas's request).
// API: tama_open(parent, on_exit), tama_close(), tama_hub_text(). Save: FAT /games/tama.dat (TmSave, magic TAM2 + CRC), survives Check update.
// Battery: nothing runs while the app is closed; on open the missed time is replayed (tm_advance, capped at 48 h, floors -> sad at worst).
// While open, one 125 ms LVGL timer advances the pet animation (frames change every 120-700 ms, so 1.5-8 redraws/s of one 168 px box) and a
// 1 s check runs the rules; Berry Catch adds a 50 ms timer only while it is being played. LVGL (and so these timers) stops when the screen is off.
// Pet drawing: one RGB565+alpha buffer (224x224 max, PSRAM) filled by a nearest-neighbour blit of the current frame at 2x/3x/4x.
// Round-screen rule (ui_safe_tap.h): every hit area is inside the 150 px safe circle and >= 44x44 (tests/sim/run.sh tama check).
#pragma once
#include <time.h>
#include "games_common.h"
#include "ui_safe_tap.h"
#include "tama_logic.h"
#include "tama_art.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

enum { TMS_MAIN = 0, TMS_MENU, TMS_FEED, TMS_STATS, TMS_GAME, TMS_THUNDER, TMS_N };
enum { TMO_NONE = 0, TMO_EAT, TMO_TEA, TMO_HAPPY, TMO_PLAY, TMO_WAKE };
#define TM_WAKE_MS 1050   // wake-up: the sleep frame, then happy's sitting pose with sleepy eyes (sleep v3)
#define TM_SAVE "/games/tama.dat"
#define TM_BUFW (56 * 4)
#ifdef TM_SIM
static int64_t tm_sim_now = 0;
static int64_t tm_now() { return tm_sim_now; }
#else
static int64_t tm_now() { time_t t = time(nullptr); return (int64_t)t > TM_EPOCH_MIN ? (int64_t)t : 0; }
#endif
typedef struct { lv_obj_t *img; lv_img_dsc_t dsc; int scale; } TmPet;
static TmSave tm_s; static bool tm_dirty = false; static uint32_t tm_save_ms = 0;
static lv_obj_t *tama_root = NULL, *tm_p[TMS_N]; static int tm_state = TMS_MAIN;
static void (*tm_exit_cb)(void) = NULL;
static lv_timer_t *tm_tm = NULL, *tm_gtm = NULL;
static uint8_t *tm_buf = NULL; static lv_color_t tm_col[16];
static TmPet tm_pmain, tm_pfeed, tm_pgame, tm_pthun, *tm_vis = NULL;
static int tm_anim = -1, tm_fi = 0, tm_drawn = -1; static uint32_t tm_ft = 0;
static int tm_ov = TMO_NONE; static uint32_t tm_ov_until = 0, tm_tick_ms = 0, tm_toast_until = 0, tm_thun_until = 0;
static int tm_taps = 0; static uint32_t tm_tap_t = 0;
// scene (one instance behind the transparent panels)
static lv_obj_t *tm_sc_room, *tm_sc_wall, *tm_sc_corner, *tm_sc_base, *tm_sc_plank[14], *tm_sc_glow[3], *tm_sc_table, *tm_sc_tshadow;
static lv_obj_t *tm_sc_out, *tm_sc_sky, *tm_sc_grass, *tm_sc_grass2, *tm_sc_sun, *tm_sc_moon, *tm_sc_cloud[4];
// main
static lv_obj_t *tm_m_icon[4], *tm_m_pip[4][4], *tm_m_poop[4], *tm_m_bub, *tm_m_bubi, *tm_m_btn, *tm_m_btn_l, *tm_m_title, *tm_m_sub, *tm_m_toast, *tm_m_shadow, *tm_m_cush[2], *tm_m_hit;
static int tm_m_btn_mode = 0;   // 0 Menu, 1 Wake up, 2 Back (tea)
// feed / stats / game / thunder
static lv_obj_t *tm_f_bar, *tm_f_fill, *tm_f_lbl, *tm_f_toast;
static lv_obj_t *tm_s_sub, *tm_s_fill[4], *tm_s_val[4], *tm_s_age, *tm_s_care, *tm_s_scene_l;
static lv_obj_t *tm_g_score, *tm_g_heart[3], *tm_g_berry[6], *tm_g_res, *tm_g_res_l, *tm_g_again, *tm_g_quit_l, *tm_g_cover;
static int tm_g_on = 0, tm_g_score_n = 0, tm_g_lives = 3, tm_g_px = 180, tm_g_tx = 180; static uint32_t tm_g_t0 = 0, tm_g_spawn = 0;
typedef struct { int16_t x, y, v; uint8_t on, bad; } TmBerry; static TmBerry tm_gb[6];

static void tm_save() { tm_seal(&tm_s); gm_save(TM_SAVE, &tm_s, sizeof tm_s); tm_dirty = false; tm_save_ms = millis(); }
static bool tm_read(TmSave *o) { return gm_load(TM_SAVE, o, sizeof *o) && tm_valid(o); }
static const char *tm_mood_word(const TmSave *s, int64_t now) {
  int m = tm_mood(s, now);
  if (m == TMM_SLEEP) return "sleeping"; if (m == TMM_SICK) return "sick";
  if (m == TMM_SAD) return s->full < TM_SAD ? "hungry" : s->energy < 15 ? "tired" : s->clean < 20 ? "messy" : "sad";
  return s->happy > 70 ? "happy" : "ok";
}
// one-line hub subtitle (short: the row is single-line)
static void tama_hub_text(char *out, size_t n) {
  static TmSave t; int64_t now = tm_now();
  if (!tm_read(&t)) { snprintf(out, n, "Raise your Pikachu"); return; }
  tm_advance(&t, now, 1);
  snprintf(out, n, "Day %d - %s%s", tm_age_days(&t, now) + 1, tm_mood_word(&t, now), tm_attention(&t) ? " (!)" : "");
}
// ---------- pet sprite ----------
static void tm_pet_init(TmPet *p, lv_obj_t *parent, int scale, int cx, int ground) {
  p->scale = scale; int W = TM_ART_W * scale;
  memset(&p->dsc, 0, sizeof p->dsc); p->dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA; p->dsc.header.w = W; p->dsc.header.h = W;
  p->dsc.data_size = W * W * LV_IMG_PX_SIZE_ALPHA_BYTE; p->dsc.data = tm_buf;
  p->img = lv_img_create(parent); lv_obj_clear_flag(p->img, LV_OBJ_FLAG_CLICKABLE);
  if (tm_buf) lv_img_set_src(p->img, &p->dsc);
  lv_obj_set_size(p->img, W, W); lv_obj_set_pos(p->img, cx - W / 2, ground - TM_ART_BOTTOM * scale);
}
static void tm_pet_move(TmPet *p, int cx, int ground) { int W = TM_ART_W * p->scale; lv_obj_set_pos(p->img, cx - W / 2, ground - TM_ART_BOTTOM * p->scale); }
static void tm_blit(TmPet *p, int frame) {
  if (!tm_buf || !p) return;
  const int S = p->scale, W = TM_ART_W * S; const TmFrame *f = &tm_frames[frame]; const int stride = (f->w + 1) / 2;
  memset(tm_buf, 0, (size_t)W * W * LV_IMG_PX_SIZE_ALPHA_BYTE);
  for (int y = 0; y < f->h; y++) for (int x = 0; x < f->w; x++) {
    uint8_t b = f->d[y * stride + (x >> 1)], v = (x & 1) ? (b & 15) : (b >> 4); if (!v) continue;
    for (int dy = 0; dy < S; dy++) {
      uint8_t *o = tm_buf + ((size_t)((f->y + y) * S + dy) * W + (f->x + x) * S) * LV_IMG_PX_SIZE_ALPHA_BYTE;
      for (int dx = 0; dx < S; dx++, o += LV_IMG_PX_SIZE_ALPHA_BYTE) { memcpy(o, &tm_col[v], sizeof(lv_color_t)); o[LV_IMG_PX_SIZE_ALPHA_BYTE - 1] = 255; }
    }
  }
  lv_img_cache_invalidate_src(&p->dsc); lv_obj_invalidate(p->img); tm_drawn = frame;
}
static void tm_set_anim(int a) { if (a == tm_anim) return; tm_anim = a; tm_fi = 0; tm_ft = millis(); if (tm_vis) tm_blit(tm_vis, tm_anims[a].first); }
static void tm_use_pet(TmPet *p) { tm_vis = p; tm_drawn = -1; if (p && tm_anim >= 0) tm_blit(p, tm_anims[tm_anim].first + tm_fi); }
static int tm_base_anim() {
  int m = tm_mood(&tm_s, tm_now());
  return m == TMM_SLEEP ? TMA_SLEEP : m == TMM_SICK ? TMA_SICK : m == TMM_SAD ? TMA_SAD : TMA_IDLE;
}
static int tm_prev_sl = -1;   // asleep at the last rules tick (-1 = just opened): asleep -> awake plays the wake-up
static int tm_want_anim() {
  if (tm_ov != TMO_NONE && (int32_t)(millis() - tm_ov_until) < 0)
    return tm_ov == TMO_EAT ? TMA_EAT : tm_ov == TMO_TEA ? TMA_TEA : tm_ov == TMO_HAPPY ? TMA_HAPPY : tm_ov == TMO_WAKE ? TMA_WAKE : TMA_PLAY;
  return tm_base_anim();
}
// ---------- small builders ----------
static lv_obj_t *tm_rect(lv_obj_t *p, int x, int y, int w, int h, uint32_t col, lv_opa_t opa, int r) {
  lv_obj_t *o = gm_box(p, x, y, w, h, col, r, 0, 0); lv_obj_set_style_bg_opa(o, opa, 0); return o;
}
static lv_obj_t *tm_img(lv_obj_t *p, const lv_img_dsc_t *src, int x, int y) { lv_obj_t *o = lv_img_create(p); lv_img_set_src(o, src); lv_obj_set_pos(o, x, y); lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE); return o; }
static lv_obj_t *tm_lbl(lv_obj_t *p, const lv_font_t *f, uint32_t col, int y, const char *t) {
  lv_obj_t *l = ui_label(p, f, col, 0, t); lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y); return l;
}
static void tm_hide(lv_obj_t *o, bool h) { if (!o) return; if (h) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); }
// buttons: exact box, no extra pad (all are >= 44 px), dark pill on the scenes
static lv_obj_t *tm_btn(lv_obj_t *p, int cx, int cy, int w, int h, const char *t, lv_obj_t **lbl, lv_event_cb_t cb, int arg, uint32_t fill = 0x1E2446) {
  lv_obj_t *l = NULL; lv_obj_t *b = ui_btn(p, w, h, t, &l); lv_obj_set_pos(b, cx - w / 2, cy - h / 2); lv_obj_set_ext_click_area(b, 0);
  lv_obj_set_style_radius(b, h / 2 < 22 ? h / 2 : 22, 0); lv_obj_set_style_bg_color(b, lv_color_hex(fill), 0); lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_90, 0); lv_obj_set_style_bg_color(b, lv_color_hex(0x3A4580), LV_STATE_PRESSED);
  lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)arg);
  if (lbl) *lbl = l; return b;
}
static lv_obj_t *tm_tile(lv_obj_t *p, int cx, int cy, int w, int h, const lv_img_dsc_t *ic, const char *t, lv_event_cb_t cb, int arg) {
  lv_obj_t *b = lv_obj_create(p); lv_obj_remove_style_all(b); lv_obj_set_size(b, w, h); lv_obj_set_pos(b, cx - w / 2, cy - h / 2);
  lv_obj_set_style_radius(b, 16, 0); lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(b, lv_color_hex(0x2E3A76), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(0x4A5AA8), LV_STATE_PRESSED); lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *i = tm_img(b, ic, 0, 0); lv_obj_align(i, LV_ALIGN_CENTER, 0, h > 64 ? -10 : -8);
  lv_obj_t *l = ui_label(b, h > 64 ? &lv_font_montserrat_12 : &lv_font_montserrat_12, 0xFFFFFF, 0, t); lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, h > 64 ? -6 : -3);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)arg); return b;
}
static lv_obj_t *tm_grad(lv_obj_t *p, uint32_t top, uint32_t bot) {
  lv_obj_t *o = gm_panel(p); lv_obj_set_style_bg_color(o, lv_color_hex(top), 0); lv_obj_set_style_bg_grad_color(o, lv_color_hex(bot), 0); lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0); return o;
}
static lv_obj_t *tm_clear_panel(lv_obj_t *p) { lv_obj_t *o = gm_panel(p); lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, 0); return o; }
// ---------- scene: cosy room (default) or outdoor; day / night from the clock ----------
static bool tm_night_look() { int64_t t = tm_now(); if (!t) return false; int h = tm_hour(t); return h >= 19 || h < 7; }
static void tm_build_scene(lv_obj_t *p) {
  tm_sc_room = gm_panel(p);
  tm_sc_wall = tm_rect(tm_sc_room, 0, 0, 360, 246, 0xF6ECDC, LV_OPA_COVER, 0); lv_obj_set_style_bg_grad_dir(tm_sc_wall, LV_GRAD_DIR_VER, 0);
  tm_sc_corner = tm_rect(tm_sc_room, 300, 0, 60, 246, 0x000000, 24, 0);
  for (int i = 0; i < 3; i++) { int r = 120 - i * 30; tm_sc_glow[i] = tm_rect(tm_sc_room, 70 - r, 110 - r, 2 * r, 2 * r, 0xFFC878, 18 + 4 * i, LV_RADIUS_CIRCLE); }
  tm_sc_base = tm_rect(tm_sc_room, 0, 238, 360, 8, 0xFCF6EA, LV_OPA_COVER, 0);
  { int k = 0; const int y0[3] = {246, 270, 304}, y1[3] = {270, 304, 360}, w[3] = {96, 128, 170}, off[3] = {0, 40, 80};
    for (int r = 0; r < 3; r++) for (int x = -off[r]; x < 360 && k < 14; x += w[r]) {
      tm_sc_plank[k] = tm_rect(tm_sc_room, x, y0[r], w[r] - 1, y1[r] - y0[r] - 1, 0xDEA676, LV_OPA_COVER, 0); lv_obj_set_user_data(tm_sc_plank[k], (void *)(intptr_t)((k + r) % 3)); k++; }
    for (; k < 14; k++) tm_sc_plank[k] = NULL; }
  tm_sc_tshadow = tm_rect(tm_sc_room, 16, 262, 112, 14, 0x000000, 55, LV_RADIUS_CIRCLE);
  tm_sc_table = tm_img(tm_sc_room, &tmi_table, 22, 262 - 93 + 10);
  tm_sc_out = gm_panel(p);
  tm_sc_sky = tm_rect(tm_sc_out, 0, 0, 360, 262, 0x8FD0F8, LV_OPA_COVER, 0); lv_obj_set_style_bg_grad_dir(tm_sc_sky, LV_GRAD_DIR_VER, 0);
  tm_sc_sun = tm_rect(tm_sc_out, 59, 135, 30, 30, 0xFFE05A, LV_OPA_COVER, LV_RADIUS_CIRCLE);
  tm_sc_moon = tm_rect(tm_sc_out, 55, 133, 34, 34, 0xFFF4BE, LV_OPA_COVER, LV_RADIUS_CIRCLE);
  { const int cx[4] = {270, 290, 246, 258}, cy[4] = {138, 132, 150, 144}, w[4] = {52, 30, 36, 20}; for (int i = 0; i < 4; i++) tm_sc_cloud[i] = tm_rect(tm_sc_out, cx[i] - w[i] / 2, cy[i] - 8, w[i], 16, 0xFFFFFF, 235, 8); }
  tm_sc_grass = tm_rect(tm_sc_out, 0, 262, 360, 98, 0x7AC96F, LV_OPA_COVER, 0);
  tm_sc_grass2 = tm_rect(tm_sc_out, 0, 262, 360, 5, 0x60AA58, LV_OPA_COVER, 0);
}
static void tm_scene_set(int which, bool night, bool table) {   // which: 0 room, 1 outdoor, 2 none
  tm_hide(tm_sc_room, which != 0); tm_hide(tm_sc_out, which != 1);
  if (which == 0) {
    lv_obj_set_style_bg_color(tm_sc_wall, lv_color_hex(night ? 0x363052 : 0xF6ECDC), 0); lv_obj_set_style_bg_grad_color(tm_sc_wall, lv_color_hex(night ? 0x282240 : 0xECDEC8), 0);
    lv_obj_set_style_bg_color(tm_sc_base, lv_color_hex(night ? 0x463C5A : 0xFCF6EA), 0);
    static const uint32_t dc[3] = {0xDEA676, 0xD69C6C, 0xE6B080}, nc[3] = {0x6E5456, 0x644C50, 0x785C5C};
    for (int k = 0; k < 14; k++) if (tm_sc_plank[k]) { int c = (int)(intptr_t)lv_obj_get_user_data(tm_sc_plank[k]); lv_obj_set_style_bg_color(tm_sc_plank[k], lv_color_hex(night ? nc[c] : dc[c]), 0); }
    for (int i = 0; i < 3; i++) tm_hide(tm_sc_glow[i], !night);
    tm_hide(tm_sc_table, !table); tm_hide(tm_sc_tshadow, !table);
  } else if (which == 1) {
    lv_obj_set_style_bg_color(tm_sc_sky, lv_color_hex(night ? 0x1A2256 : 0x8FD0F8), 0); lv_obj_set_style_bg_grad_color(tm_sc_sky, lv_color_hex(night ? 0x2C3A7A : 0xD8F0FF), 0);
    lv_obj_set_style_bg_color(tm_sc_grass, lv_color_hex(night ? 0x285446 : 0x7AC96F), 0); lv_obj_set_style_bg_color(tm_sc_grass2, lv_color_hex(night ? 0x1E4038 : 0x60AA58), 0);
    tm_hide(tm_sc_sun, night); tm_hide(tm_sc_moon, !night); for (int i = 0; i < 4; i++) tm_hide(tm_sc_cloud[i], night);
  }
}
// ---------- main screen ----------
static const int tm_icon_th[4] = {130, 103, 77, 50};
static const lv_img_dsc_t *const tm_st_icons[4] = {&tmi_st_food, &tmi_st_heart, &tmi_st_energy, &tmi_st_clean};
static const int tm_poop_xy[4][2] = {{270, 262}, {96, 250}, {232, 290}, {130, 286}};
static void tm_toast(lv_obj_t *l, const char *t) { if (!l) return; lv_label_set_text(l, t); tm_hide(l, false); tm_toast_until = millis() + 2200; }
static uint32_t tm_pip_col(float v) { return v >= 50 ? 0x5AD264 : v >= 25 ? 0xFAC83C : 0xF0463C; }
static void tm_main_refresh() {
  int64_t now = tm_now(); bool sl = tm_asleep(&tm_s, now); const float v[4] = {tm_s.full, tm_s.happy, tm_s.energy, tm_s.clean};
  for (int k = 0; k < 4; k++) { int n = (int)((v[k] + 12.4f) / 25); for (int i = 0; i < 4; i++) {
      lv_obj_set_style_bg_color(tm_m_pip[k][i], lv_color_hex(i < n ? tm_pip_col(v[k]) : 0x000000), 0); lv_obj_set_style_bg_opa(tm_m_pip[k][i], i < n ? LV_OPA_COVER : 70, 0); } }
  for (int i = 0; i < 4; i++) tm_hide(tm_m_poop[i], i >= tm_s.poops);
  const lv_img_dsc_t *bi = NULL;
  if (!sl) { if (tm_s.sick) bi = &tmi_m_med; else if (tm_s.full < TM_SAD) bi = &tmi_f_berry; else if (tm_s.poops >= 2 || tm_s.clean < 20) bi = &tmi_m_clean; else if (tm_s.energy < 15) bi = &tmi_m_sleep; }
  tm_hide(tm_m_bub, bi == NULL); if (bi) lv_img_set_src(tm_m_bubi, bi);
  int mode = sl ? 1 : (tm_ov == TMO_TEA && (int32_t)(millis() - tm_ov_until) < 0) ? 2 : 0;
  if (mode != tm_m_btn_mode) {
    tm_m_btn_mode = mode; lv_label_set_text(tm_m_btn_l, mode == 1 ? "Wake up" : mode == 2 ? "Back" : "Menu");
    int w = mode == 1 ? 100 : 88; lv_obj_set_width(tm_m_btn, w); lv_obj_set_x(tm_m_btn, 180 - w / 2);
  }
  tm_hide(tm_m_title, mode == 0); tm_hide(tm_m_sub, mode == 0);
  if (mode == 1) { char b[48]; lv_label_set_text(tm_m_title, "Sleeping"); snprintf(b, sizeof b, "Energy %d%%  -  wakes %s", (int)tm_s.energy, tm_s.bed ? "07:00" : tm_is_night(now) ? "07:00" : "soon"); lv_label_set_text(tm_m_sub, b); }
  else if (mode == 2) { lv_label_set_text(tm_m_title, "Tea time"); lv_label_set_text(tm_m_sub, "mood +10"); }
  uint32_t tc = (tm_night_look() || mode == 1) ? 0xF0F0FF : 0x503428; lv_obj_set_style_text_color(tm_m_title, lv_color_hex(tc), 0); lv_obj_set_style_text_color(tm_m_sub, lv_color_hex(tc), 0);
  tm_hide(tm_m_cush[0], !sl); tm_hide(tm_m_cush[1], !sl); tm_hide(tm_m_shadow, sl);
  tm_pet_move(&tm_pmain, sl ? 186 : 204, 262);
}
static void tm_scene_for_state() {
  bool night = tm_night_look() || tm_asleep(&tm_s, tm_now());
  if (tm_state == TMS_MAIN) tm_scene_set(tm_s.scene ? 1 : 0, night, !tm_s.scene);
  else if (tm_state == TMS_FEED) tm_scene_set(tm_s.scene ? 1 : 0, night, false);
  else if (tm_state == TMS_GAME) tm_scene_set(1, false, false);
  else tm_scene_set(2, false, false);
}
static void tm_feed_refresh();
static void tm_stats_refresh();
static void tm_show(int st) {
  for (int i = 0; i < TMS_N; i++) tm_hide(tm_p[i], i != st);
  tm_state = st; tm_scene_for_state();
  if (st == TMS_MAIN) { tm_main_refresh(); tm_use_pet(&tm_pmain); }
  else if (st == TMS_FEED) { tm_feed_refresh(); tm_use_pet(&tm_pfeed); }
  else if (st == TMS_STATS) { tm_stats_refresh(); tm_use_pet(NULL); }
  else if (st == TMS_GAME) tm_use_pet(&tm_pgame);
  else if (st == TMS_THUNDER) { tm_set_anim(TMA_THUNDER); tm_use_pet(&tm_pthun); }
  else tm_use_pet(NULL);
}
static void tm_action_done() { tm_dirty = true; tm_save(); }
static void tm_menu_btn_cb(lv_event_t *) {
  if (tm_m_btn_mode == 1) { int r = tm_wake(&tm_s, tm_now()); if (r == TMR_OK) { tm_action_done(); tm_ov = TMO_WAKE; tm_ov_until = millis() + TM_WAKE_MS; tm_prev_sl = 0; } tm_main_refresh(); return; }
  if (tm_m_btn_mode == 2) { tm_ov = TMO_NONE; tm_main_refresh(); return; }
  tm_show(TMS_MENU);
}
static void tm_thunder_go() { tm_show(TMS_THUNDER); tm_thun_until = millis() + 3000; }
static void tm_pet_cb(lv_event_t *) {
  int64_t now = tm_now();
  if (tm_asleep(&tm_s, now)) { tm_toast(tm_m_toast, "Shh... sleeping"); return; }
  uint32_t ms = millis(); if (ms - tm_tap_t > 1500) tm_taps = 0; tm_tap_t = ms; tm_taps++;
  if (tm_pet(&tm_s, now)) tm_dirty = true;
  if (tm_taps >= 5) { tm_taps = 0; int r = tm_thunder(&tm_s); if (r == TMR_OK) { tm_action_done(); tm_thunder_go(); return; } tm_toast(tm_m_toast, tm_reason(r)); }
  if (!tm_s.sick) { tm_ov = TMO_HAPPY; tm_ov_until = ms + 2000; }
}
static void tm_build_main(lv_obj_t *p) {
  for (int k = 0; k < 4; k++) {
    float th = tm_icon_th[k] * 3.14159265f / 180; int cx = 180 + (int)lroundf(138 * cosf(th)), cy = 180 - (int)lroundf(138 * sinf(th)) + 4;
    const lv_img_dsc_t *ic = tm_st_icons[k]; tm_m_icon[k] = tm_img(p, ic, cx - ic->header.w / 2, cy - ic->header.h - 6);
    for (int i = 0; i < 4; i++) tm_m_pip[k][i] = tm_rect(p, cx - 14 + i * 7, cy + 8, 5, 5, 0x000000, 70, 1);
  }
  tm_m_title = tm_lbl(p, &lv_font_montserrat_20, 0x503428, 80, "Sleeping"); tm_m_sub = tm_lbl(p, &lv_font_montserrat_12, 0x503428, 103, "");   // above the pet's ears and Zz
  for (int i = 0; i < 4; i++) tm_m_poop[i] = tm_img(p, &tmi_poop, tm_poop_xy[i][0] - tmi_poop.header.w / 2, tm_poop_xy[i][1] - tmi_poop.header.h / 2);
  tm_m_cush[0] = tm_m_cush[1] = NULL;   // sleep v3: no cushion, he sleeps on the floor (tm_hide ignores NULL)
  tm_m_shadow = tm_rect(p, 204 - 57, 258, 114, 13, 0x000000, 50, LV_RADIUS_CIRCLE);
  tm_pet_init(&tm_pmain, p, 3, 204, 262);
  tm_m_bub = tm_rect(p, 256, 104, 44, 40, 0xFFFFFF, 245, 12); tm_m_bubi = tm_img(tm_m_bub, &tmi_f_berry, 2, 0); lv_obj_center(tm_m_bubi);
  tm_m_hit = lv_obj_create(p); lv_obj_remove_style_all(tm_m_hit); lv_obj_set_size(tm_m_hit, 150, 150); lv_obj_set_pos(tm_m_hit, 204 - 75, 190 - 75);
  lv_obj_add_flag(tm_m_hit, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(tm_m_hit, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_event_cb(tm_m_hit, tm_pet_cb, LV_EVENT_CLICKED, NULL);
  tm_m_toast = tm_lbl(p, &lv_font_montserrat_14, 0xFFFFFF, 150, ""); lv_obj_set_style_bg_color(tm_m_toast, lv_color_hex(0x1E2446), 0); lv_obj_set_style_bg_opa(tm_m_toast, LV_OPA_80, 0);
  lv_obj_set_style_pad_hor(tm_m_toast, 10, 0); lv_obj_set_style_pad_ver(tm_m_toast, 4, 0); lv_obj_set_style_radius(tm_m_toast, 10, 0); tm_hide(tm_m_toast, true);
  tm_m_btn = tm_btn(p, 180, 298, 88, 44, "Menu", &tm_m_btn_l, tm_menu_btn_cb, 0); tm_m_btn_mode = 0;
}
// ---------- care menu ----------
static void tm_back_main_cb(lv_event_t *) { tm_show(TMS_MAIN); }
static void tm_exit_btn_cb(lv_event_t *) { void (*cb)(void) = tm_exit_cb; if (cb) cb(); }   // Care menu > Exit: back to the Games list
static void tm_game_start();
static void tm_menu_cb(lv_event_t *e) {
  int id = (int)(intptr_t)lv_event_get_user_data(e); int64_t now = tm_now(); int r = TMR_OK;
  switch (id) {
    case 0: tm_show(TMS_FEED); return;
    case 1: if (tm_asleep(&tm_s, now)) r = TMR_ASLEEP; else if (tm_s.sick) r = TMR_SICK; else if (tm_s.energy < 10) r = TMR_TIRED;
            if (r == TMR_OK) { tm_show(TMS_GAME); tm_game_start(); return; } break;
    case 2: r = tm_sleep(&tm_s, now); break;
    case 3: r = tm_clean(&tm_s); break;
    case 4: r = tm_medicine(&tm_s); break;
    case 5: tm_show(TMS_STATS); return;
  }
  if (r == TMR_OK) { tm_action_done(); if (id != 2) { tm_ov = TMO_HAPPY; tm_ov_until = millis() + 1800; } }
  tm_show(TMS_MAIN); if (r != TMR_OK) tm_toast(tm_m_toast, tm_reason(r));
}
static void tm_build_menu(lv_obj_t *p) {
  tm_lbl(p, &lv_font_montserrat_20, 0xFFFFFF, 52, "Care");
  static const char *nm[6] = {"Feed", "Play", "Sleep", "Clean", "Medicine", "Stats"};
  const lv_img_dsc_t *ic[6] = {&tmi_m_feed, &tmi_m_play, &tmi_m_sleep, &tmi_m_clean, &tmi_m_med, &tmi_m_stats};
  for (int i = 0; i < 6; i++) tm_tile(p, 180 + (i % 3 - 1) * 82, i < 3 ? 128 : 204, 76, 72, ic[i], nm[i], tm_menu_cb, i);   // corners <= 149 px from the centre
  tm_btn(p, 136, 282, 80, 44, "Back", NULL, tm_back_main_cb, 0, 0x3A4580);
  tm_btn(p, 224, 282, 80, 44, "Exit", NULL, tm_exit_btn_cb, 0, 0x5A3A50);
}
// ---------- feeding ----------
static void tm_feed_refresh() {
  char b[32]; int v = (int)tm_s.full; snprintf(b, sizeof b, "%s %d%%", v < TM_SAD ? "Hungry" : v > 90 ? "Full" : "Fullness", v); lv_label_set_text(tm_f_lbl, b);
  lv_obj_set_width(tm_f_fill, 2 + 174 * v / 100); lv_obj_set_style_bg_color(tm_f_fill, lv_color_hex(v < TM_SAD ? 0xF0463C : v < 50 ? 0xFAC83C : 0x5AD264), 0);
}
static void tm_food_cb(lv_event_t *e) {
  int f = (int)(intptr_t)lv_event_get_user_data(e); int r = tm_feed(&tm_s, f, tm_now());
  if (r != TMR_OK) { tm_toast(tm_f_toast, tm_reason(r)); return; }
  tm_action_done();
  if (f == TMF_TEA) { tm_ov = TMO_TEA; tm_ov_until = millis() + 20000; tm_show(TMS_MAIN); return; }
  tm_ov = TMO_EAT; tm_ov_until = millis() + 1400; tm_anim = -1; tm_feed_refresh();
}
static void tm_build_feed(lv_obj_t *p) {
  tm_f_bar = tm_rect(p, 90, 38, 180, 14, 0x000000, 70, 7); tm_f_fill = tm_rect(p, 92, 40, 60, 10, 0xF0463C, LV_OPA_COVER, 5);
  tm_f_lbl = tm_lbl(p, &lv_font_montserrat_14, 0x463228, 58, "");
  tm_pet_init(&tm_pfeed, p, 2, 190, 194);
  static const char *nm[4] = {"Berry", "Cookie", "Candy", "Tea"}; const lv_img_dsc_t *ic[4] = {&tmi_f_berry, &tmi_f_cookie, &tmi_f_candy, &tmi_f_tea};
  for (int i = 0; i < 4; i++) tm_tile(p, 90 + i * 60, 224, 56, 60, ic[i], nm[i], tm_food_cb, i);
  tm_f_toast = tm_lbl(p, &lv_font_montserrat_14, 0xFFFFFF, 80, ""); lv_obj_set_style_bg_color(tm_f_toast, lv_color_hex(0x1E2446), 0); lv_obj_set_style_bg_opa(tm_f_toast, LV_OPA_80, 0);
  lv_obj_set_style_pad_hor(tm_f_toast, 10, 0); lv_obj_set_style_pad_ver(tm_f_toast, 4, 0); lv_obj_set_style_radius(tm_f_toast, 10, 0); tm_hide(tm_f_toast, true);
  tm_btn(p, 180, 298, 88, 44, "Back", NULL, tm_back_main_cb, 0);
}
// ---------- stats ----------
static void tm_stats_refresh() {
  int64_t now = tm_now(); char b[64]; const float v[4] = {tm_s.full, tm_s.happy, tm_s.energy, tm_s.clean};
  snprintf(b, sizeof b, "Day %d  -  %s", tm_age_days(&tm_s, now) + 1, tm_mood_word(&tm_s, now)); lv_label_set_text(tm_s_sub, b);
  for (int i = 0; i < 4; i++) { lv_obj_set_width(tm_s_fill[i], 2 + (int)(78 * v[i] / 100)); snprintf(b, sizeof b, "%d%%", (int)v[i]); lv_label_set_text(tm_s_val[i], b); }
  int age_h = now > tm_s.born_ts ? (int)((now - tm_s.born_ts) / 3600) : 0;
  snprintf(b, sizeof b, "Age %d d %d h  -  Weight %d.%d kg", age_h / 24, age_h % 24, tm_s.weight_dg / 10, tm_s.weight_dg % 10); lv_label_set_text(tm_s_age, b);
  snprintf(b, sizeof b, "Care score %d%%", tm_care_score(&tm_s)); lv_label_set_text(tm_s_care, b);
  lv_label_set_text(tm_s_scene_l, tm_s.scene ? "Outdoor" : "Room");
}
static void tm_scene_cb(lv_event_t *) { tm_s.scene = !tm_s.scene; tm_action_done(); tm_stats_refresh(); }
static void tm_build_stats(lv_obj_t *p) {
  tm_lbl(p, &lv_font_montserrat_20, 0xFFFFFF, 46, "Pikachu"); tm_s_sub = tm_lbl(p, &lv_font_montserrat_12, 0xC8CDFF, 72, "");
  static const char *nm[4] = {"Hunger", "Happy", "Energy", "Hygiene"}; static const uint32_t col[4] = {0xF0963C, 0xFF6482, 0xFADC46, 0x5AB4FA};
  for (int i = 0; i < 4; i++) {
    int y = 106 + i * 28; const lv_img_dsc_t *ic = tm_st_icons[i];
    tm_img(p, ic, 108 - ic->header.w / 2, y - ic->header.h / 2);
    lv_obj_t *l = ui_label(p, &lv_font_montserrat_12, 0xFFFFFF, 0, nm[i]); lv_obj_set_pos(l, 124, y - 8);
    tm_rect(p, 184, y - 5, 80, 10, 0x000000, 90, 5); tm_s_fill[i] = tm_rect(p, 184, y - 5, 40, 10, col[i], LV_OPA_COVER, 5);
    tm_s_val[i] = ui_label(p, &lv_font_montserrat_12, 0xFFFFFF, 0, ""); lv_obj_set_pos(tm_s_val[i], 270, y - 8);
  }
  tm_s_age = tm_lbl(p, &lv_font_montserrat_12, 0xC8CDFF, 214, ""); tm_s_care = tm_lbl(p, &lv_font_montserrat_12, 0xC8CDFF, 232, "");
  tm_btn(p, 136, 278, 80, 44, "Room", &tm_s_scene_l, tm_scene_cb, 0, 0x3A4580);
  tm_btn(p, 224, 278, 80, 44, "Back", NULL, tm_back_main_cb, 0, 0x3A4580);
}
// ---------- Berry Catch (outdoor): drag anywhere, catch red berries, avoid purple ones, 3 hearts, 30 s ----------
#define TM_G_GROUND 262
#define TM_G_LEN 30000
static void tm_g_hud() {
  char b[24]; snprintf(b, sizeof b, "Score %d", tm_g_score_n); lv_label_set_text(tm_g_score, b);
  for (int i = 0; i < 3; i++) lv_obj_set_style_img_opa(tm_g_heart[i], i < tm_g_lives ? LV_OPA_COVER : LV_OPA_30, 0);
}
static void tm_g_end();
static void tm_g_tick() {
  if (!tm_g_on) return;
  uint32_t now = millis(), el = now - tm_g_t0;
  int d = tm_g_tx - tm_g_px; tm_g_px += d > 9 ? 9 : d < -9 ? -9 : d; tm_pet_move(&tm_pgame, tm_g_px, TM_G_GROUND);
  if ((int32_t)(now - tm_g_spawn) >= 0) {
    for (int i = 0; i < 6; i++) if (!tm_gb[i].on) {
      TmBerry *b = &tm_gb[i]; b->on = 1; b->bad = (esp_random() % 4) == 0; b->x = 80 + esp_random() % 200; b->y = 60; b->v = 3 + (int)(el / 8000) + esp_random() % 2;
      lv_img_set_src(tm_g_berry[i], b->bad ? &tmi_f_bad : &tmi_f_berry); tm_hide(tm_g_berry[i], false); break; }
    tm_g_spawn = now + 900 - (el > 20000 ? 400 : el / 50);
  }
  for (int i = 0; i < 6; i++) {
    TmBerry *b = &tm_gb[i]; if (!b->on) continue; b->y += b->v;
    if (b->y >= TM_G_GROUND - 96 && b->y <= TM_G_GROUND - 50 && abs(b->x - tm_g_px) < 38) {
      b->on = 0; tm_hide(tm_g_berry[i], true);
      if (b->bad) { tm_g_lives--; tm_ov = TMO_NONE; tm_set_anim(TMA_SAD); tm_ov_until = now + 600; } else { tm_g_score_n++; tm_set_anim(TMA_HAPPY); tm_ov_until = now + 500; }
      tm_g_hud(); continue;
    }
    if (b->y > TM_G_GROUND + 10) { b->on = 0; tm_hide(tm_g_berry[i], true); continue; }
    lv_obj_set_pos(tm_g_berry[i], b->x - 20, b->y - 20);
  }
  if ((int32_t)(now - tm_ov_until) >= 0 && tm_anim != TMA_PLAY) tm_set_anim(TMA_PLAY);
  if (tm_g_lives <= 0 || el >= TM_G_LEN) tm_g_end();
}
static void tm_game_start() {
  tm_g_on = 1; tm_g_score_n = 0; tm_g_lives = 3; tm_g_px = tm_g_tx = 180; tm_g_t0 = millis(); tm_g_spawn = tm_g_t0 + 600; tm_ov = TMO_NONE; tm_ov_until = 0;
  for (int i = 0; i < 6; i++) { tm_gb[i].on = 0; tm_hide(tm_g_berry[i], true); }
  tm_hide(tm_g_res, true); tm_hide(tm_g_again, true); lv_label_set_text(tm_g_quit_l, "Quit"); tm_g_hud(); tm_pet_move(&tm_pgame, 180, TM_G_GROUND); tm_set_anim(TMA_PLAY);
  if (!tm_gtm) tm_gtm = lv_timer_create([](lv_timer_t *) { tm_g_tick(); }, 50, NULL);
}
static void tm_g_stop_timer() { if (tm_gtm) { lv_timer_del(tm_gtm); tm_gtm = NULL; } }
static void tm_g_end() {
  tm_g_on = 0; tm_g_stop_timer(); for (int i = 0; i < 6; i++) { tm_gb[i].on = 0; tm_hide(tm_g_berry[i], true); }
  float h0 = tm_s.happy; int r = tm_play(&tm_s, tm_g_score_n, tm_now()); if (r == TMR_OK) tm_action_done();
  char b[48]; if (r == TMR_OK) snprintf(b, sizeof b, "Score %d\nHappy +%d", tm_g_score_n, (int)lroundf(tm_s.happy - h0)); else snprintf(b, sizeof b, "Score %d\n%s", tm_g_score_n, tm_reason(r));
  lv_label_set_text(tm_g_res_l, b); tm_hide(tm_g_res, false); tm_hide(tm_g_again, false); lv_label_set_text(tm_g_quit_l, "Done");
  tm_set_anim(tm_g_score_n >= 5 ? TMA_HAPPY : TMA_IDLE);
}
static void tm_g_drag_cb(lv_event_t *e) {
  if (!tm_g_on) return; lv_indev_t *in = lv_indev_get_act(); if (!in) return; lv_point_t pt; lv_indev_get_point(in, &pt);
  tm_g_tx = pt.x < 70 ? 70 : pt.x > 290 ? 290 : pt.x;
}
static void tm_g_quit_cb(lv_event_t *) {
  bool reward = !tm_g_on && tm_g_score_n >= 10;
  if (tm_g_on) { tm_g_on = 0; tm_g_stop_timer(); }   // quitting mid-game: no reward, no energy cost
  tm_ov = TMO_NONE; if (reward && tm_thunder(&tm_s) == TMR_OK) { tm_action_done(); tm_thunder_go(); } else tm_show(TMS_MAIN);
}
static void tm_g_again_cb(lv_event_t *) {
  int r = tm_s.energy < 10 ? TMR_TIRED : TMR_OK; if (r != TMR_OK) { lv_label_set_text(tm_g_res_l, tm_reason(r)); return; }
  tm_game_start();
}
static void tm_build_game(lv_obj_t *p) {
  tm_g_cover = lv_obj_create(p); lv_obj_remove_style_all(tm_g_cover); lv_obj_set_size(tm_g_cover, 360, 360); lv_obj_add_flag(tm_g_cover, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(tm_g_cover, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_event_cb(tm_g_cover, tm_g_drag_cb, LV_EVENT_PRESSING, NULL); lv_obj_add_event_cb(tm_g_cover, tm_g_drag_cb, LV_EVENT_PRESSED, NULL);
  tm_g_score = tm_lbl(p, &lv_font_montserrat_20, 0xFFFFFF, 46, "Score 0");
  for (int i = 0; i < 3; i++) tm_g_heart[i] = tm_img(p, &tmi_st_heart, 180 - 39 + i * 26, 74);
  tm_rect(p, 180 - 57, TM_G_GROUND - 4, 114, 12, 0x000000, 40, LV_RADIUS_CIRCLE);
  tm_pet_init(&tm_pgame, p, 2, 180, TM_G_GROUND);
  for (int i = 0; i < 6; i++) { tm_g_berry[i] = tm_img(p, &tmi_f_berry, 0, 0); tm_hide(tm_g_berry[i], true); }
  tm_g_res = tm_rect(p, 110, 104, 140, 64, 0x1E2446, 225, 14); tm_g_res_l = ui_label(tm_g_res, &lv_font_montserrat_16, 0xFFFFFF, 130, ""); lv_obj_center(tm_g_res_l);
  tm_g_again = tm_btn(p, 180, 200, 110, 44, "Again", NULL, tm_g_again_cb, 0);
  tm_btn(p, 180, 298, 88, 44, "Quit", &tm_g_quit_l, tm_g_quit_cb, 0);
  tm_hide(tm_g_res, true); tm_hide(tm_g_again, true);
}
// ---------- Thunder cheer (reward): tap anywhere or wait 3 s ----------
static void tm_thun_cb(lv_event_t *) { tm_thun_until = 0; tm_show(TMS_MAIN); }
static void tm_build_thunder(lv_obj_t *p) {
  lv_obj_t *ring = gm_box(p, 8, 8, 344, 344, 0xFFFFFFFFu, LV_RADIUS_CIRCLE, 7, 0xFFF482); (void)ring;
  tm_pet_init(&tm_pthun, p, 4, 186, 270);
  tm_lbl(p, &lv_font_montserrat_20, 0xFFF06E, 290, "Thunder!");
  lv_obj_t *c = lv_obj_create(p); lv_obj_remove_style_all(c); lv_obj_set_size(c, 360, 360); lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(c, tm_thun_cb, LV_EVENT_CLICKED, NULL);
}
// ---------- timers ----------
static void tm_tick() {
  uint32_t now = millis();
  if (tm_toast_until && (int32_t)(now - tm_toast_until) >= 0) { tm_toast_until = 0; tm_hide(tm_m_toast, true); tm_hide(tm_f_toast, true); }
  if (tm_state == TMS_THUNDER && tm_thun_until && (int32_t)(now - tm_thun_until) >= 0) { tm_thun_until = 0; tm_show(TMS_MAIN); }
  if (now - tm_tick_ms >= 1000) {          // rules: once a second (one step per 5 min of clock time)
    tm_tick_ms = now; bool was_ov = tm_ov != TMO_NONE && (int32_t)(now - tm_ov_until) < 0;
    if (tm_advance(&tm_s, tm_now(), 0)) tm_dirty = true;
    if (tm_ov != TMO_NONE && !was_ov) tm_ov = TMO_NONE;
    { int sl = tm_asleep(&tm_s, tm_now()); if (tm_prev_sl == 1 && !sl && tm_ov == TMO_NONE) { tm_ov = TMO_WAKE; tm_ov_until = now + TM_WAKE_MS; } tm_prev_sl = sl; }   // 07:00: wakes up on its own
    if (tm_state == TMS_MAIN) { tm_main_refresh(); tm_scene_for_state(); }
    if (tm_dirty && now - tm_save_ms > 600000) tm_save();   // at most every 10 min (actions save at once)
  }
  if (tm_state != TMS_GAME) { int want = tm_state == TMS_THUNDER ? TMA_THUNDER : tm_want_anim(); if (want != tm_anim) tm_set_anim(want); }
  if (tm_vis && tm_anim >= 0) {
    const TmAnimDef *a = &tm_anims[tm_anim]; const TmFrame *f = &tm_frames[a->first + tm_fi];
    if (now - tm_ft >= f->ms) { tm_ft = now; if (tm_fi + 1 < a->n) tm_fi++; else if (a->loop) tm_fi = 0; }
    if (tm_drawn != a->first + tm_fi) tm_blit(tm_vis, a->first + tm_fi);
  }
}
void tama_close(void) {
  tm_g_stop_timer(); tm_g_on = 0;
  if (tm_tm) { lv_timer_del(tm_tm); tm_tm = NULL; }
  if (tama_root) { tm_save(); lv_obj_t *r = tama_root; tama_root = NULL; lv_obj_del(r); }
  if (tm_buf) {
#ifdef ESP_PLATFORM
    heap_caps_free(tm_buf);
#else
    free(tm_buf);
#endif
    tm_buf = NULL; }
  tm_vis = NULL; tm_anim = -1; tm_exit_cb = NULL;
}
void tama_open(lv_obj_t *parent, void (*on_exit)(void)) {
  tama_close(); tm_exit_cb = on_exit;
  for (int i = 0; i < 16; i++) tm_col[i] = lv_color_hex(tm_pal[i]);
  size_t bn = (size_t)TM_BUFW * TM_BUFW * LV_IMG_PX_SIZE_ALPHA_BYTE;
#ifdef ESP_PLATFORM
  tm_buf = (uint8_t *)heap_caps_malloc(bn, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  tm_buf = (uint8_t *)malloc(bn);
#endif
  int64_t now = tm_now();
  if (!tm_read(&tm_s)) tm_new(&tm_s, now);
  int n = tm_advance(&tm_s, now, 1); if (n) tm_dirty = true;   // catch-up for the time the app was closed
  if (tm_s.born_ts < TM_EPOCH_MIN && now) tm_s.born_ts = now;
  tm_save();
  Serial.printf("[tama] open: caught up %d steps, full %.0f happy %.0f energy %.0f clean %.0f sick %u poops %u\n", n, tm_s.full, tm_s.happy, tm_s.energy, tm_s.clean, tm_s.sick, tm_s.poops);
  tama_root = lv_obj_create(parent); lv_obj_remove_style_all(tama_root); lv_obj_set_size(tama_root, 360, 360); lv_obj_set_pos(tama_root, 0, 0);
  lv_obj_clear_flag(tama_root, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_style_bg_color(tama_root, lv_color_hex(0x10142C), 0); lv_obj_set_style_bg_opa(tama_root, LV_OPA_COVER, 0);
  tm_build_scene(tama_root);
  tm_build_main(tm_p[TMS_MAIN] = tm_clear_panel(tama_root));
  tm_build_menu(tm_p[TMS_MENU] = tm_grad(tama_root, 0x1C2248, 0x0E122C));
  tm_build_feed(tm_p[TMS_FEED] = tm_clear_panel(tama_root));
  tm_build_stats(tm_p[TMS_STATS] = tm_grad(tama_root, 0x1C2248, 0x0E122C));
  tm_build_game(tm_p[TMS_GAME] = tm_clear_panel(tama_root));
  tm_build_thunder(tm_p[TMS_THUNDER] = tm_grad(tama_root, 0x1E1A46, 0x463282));
  tm_anim = -1; tm_ov = TMO_NONE; tm_tick_ms = millis(); tm_m_btn_mode = -1; tm_prev_sl = -1;
  tm_show(TMS_MAIN);
  tm_tm = lv_timer_create([](lv_timer_t *) { tm_tick(); }, 125, NULL);
}
bool tama_running(void) { return tama_root != NULL; }
