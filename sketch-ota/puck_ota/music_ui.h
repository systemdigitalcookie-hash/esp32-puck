// ================= Music page (v25): now playing + controls, track list and volume overlays =================
// Included from puck_ota.ino after settings_ui.h (ui_btn, dots, fmt_mmss from recorder_ui.h). Engine: music_player.cpp.
// Page: title / artist, tap-to-seek progress bar, prev / play-pause / next, then shuffle, repeat, volume, track list.
// No sliders on the page itself (a horizontal drag there would swipe the pages); volume has its own overlay like Settings > Sound.
#pragma once
#include "music_player.h"

static lv_obj_t *mu_title, *mu_artist, *mu_bar, *mu_tap, *mu_t_pos, *mu_t_dur, *mu_play_lbl;
static lv_obj_t *mu_shuf, *mu_rep, *mu_rep_lbl, *mu_ctl[6];
static lv_obj_t *mu_ov = NULL;          // open overlay (track list or volume), NULL when closed
static int mu_ov_kind = 0;              // 1 list, 2 volume
static int mu_lpage = 0;
static lv_obj_t *mu_row[5], *mu_row_lbl[5], *mu_pg_lbl, *mu_vol_lbl;
static uint32_t mu_tap_t = 0, mu_scan_t = 0, mu_seen_seq = 0xFFFFFFFF;
static bool mu_built = false;
#define MU_ROWS 5

static bool mu_debounce() { uint32_t n = millis(); if (n - mu_tap_t < 250) return false; mu_tap_t = n; return true; }
// screen fonts have no accents/CJK: keep printable ASCII only
static void mu_ascii(char *o, size_t n, const char *s) { size_t j = 0; for (; *s && j < n - 1; s++) if ((uint8_t)*s >= 32 && (uint8_t)*s < 127) o[j++] = *s; o[j] = 0; }
static void mu_name(int i, char *o, size_t n, bool with_artist) {
  const MusicTrack *t = music_track(i);
  if (!t) { o[0] = 0; return; }
  char b[96];
  if (t->title[0]) snprintf(b, sizeof b, "%s", t->title);
  else { mu_ascii(b, sizeof b, t->name); char *d = strrchr(b, '.'); if (d) *d = 0; }
  if (!b[0]) snprintf(b, sizeof b, "Track %d", i + 1);
  if (with_artist && t->artist[0]) snprintf(o, n, "%s - %s", b, t->artist); else snprintf(o, n, "%s", b);
}

// ---------- overlays ----------
static void mu_close_overlay() {
  if (!mu_ov) return;
  lv_obj_del_async(mu_ov); mu_ov = NULL; mu_ov_kind = 0;
  for (int i = 0; i < NPAGES; i++) lv_obj_clear_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
}
static void mu_back_cb(lv_event_t *e) { mu_close_overlay(); }
static void mu_list_fill() {
  int pages = (mus.count + MU_ROWS - 1) / MU_ROWS; if (pages < 1) pages = 1;
  if (mu_lpage >= pages) mu_lpage = pages - 1; if (mu_lpage < 0) mu_lpage = 0;
  for (int r = 0; r < MU_ROWS; r++) {
    int i = mu_lpage * MU_ROWS + r;
    if (i >= mus.count) { lv_obj_add_flag(mu_row[r], LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_clear_flag(mu_row[r], LV_OBJ_FLAG_HIDDEN);
    char b[140], nm[100]; mu_name(i, nm, sizeof nm, true);
    snprintf(b, sizeof b, "%s%s", i == mus.cur ? LV_SYMBOL_AUDIO "  " : "", nm);
    ui_set_text(mu_row_lbl[r], b);
    lv_obj_set_style_bg_opa(mu_row[r], i == mus.cur ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  }
  char pb[24]; snprintf(pb, sizeof pb, "%d / %d", mu_lpage + 1, pages); ui_set_text(mu_pg_lbl, pb);
}
static void mu_row_cb(lv_event_t *e) {
  if (!mu_debounce()) return;
  int i = mu_lpage * MU_ROWS + (int)(intptr_t)lv_event_get_user_data(e);
  if (i < 0 || i >= mus.count) return;
  if (!(mus.playing && i == mus.cur)) music_play(i, i == mus.cur ? -1 : 0);
  mu_close_overlay();
}
static void mu_page_cb(lv_event_t *e) { mu_lpage += (int)(intptr_t)lv_event_get_user_data(e); mu_list_fill(); }
static void mu_list_gesture_cb(lv_event_t *e) {
  lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_get_act());
  if (d == LV_DIR_RIGHT) mu_close_overlay();
  else if (d == LV_DIR_TOP) { mu_lpage++; mu_list_fill(); }
  else if (d == LV_DIR_BOTTOM) { mu_lpage--; mu_list_fill(); }
}
static lv_obj_t *mu_overlay_open(const char *title, lv_event_cb_t gesture_cb) {
  mu_ov = lv_obj_create(lv_scr_act()); lv_obj_remove_style_all(mu_ov);
  lv_obj_set_size(mu_ov, 360, 360); lv_obj_set_pos(mu_ov, 0, 0);
  lv_obj_set_style_bg_opa(mu_ov, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(mu_ov, lv_color_hex(C_BG), 0);
  lv_obj_clear_flag(mu_ov, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(mu_ov, gesture_cb, LV_EVENT_GESTURE, NULL);
  for (int i = 0; i < NPAGES; i++) lv_obj_add_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_t *bk = ui_btn(mu_ov, 36, 36, LV_SYMBOL_LEFT, NULL);
  lv_obj_set_style_radius(bk, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_border_width(bk, 0, 0);
  lv_obj_align(bk, LV_ALIGN_TOP_MID, -92, 22); lv_obj_set_ext_click_area(bk, 10);
  lv_obj_add_event_cb(bk, mu_back_cb, LV_EVENT_CLICKED, NULL);
  ui_title(mu_ov, title);
  ui_divider(mu_ov, 220, 62);
  return mu_ov;
}
static void mu_list_open() {
  if (mu_ov) return;
  mu_overlay_open("Tracks", mu_list_gesture_cb); mu_ov_kind = 1;
  for (int r = 0; r < MU_ROWS; r++) {
    mu_row[r] = ui_btn(mu_ov, 250, 38, "", &mu_row_lbl[r]);
    lv_obj_set_style_border_width(mu_row[r], 1, 0); lv_obj_set_style_border_side(mu_row[r], LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(mu_row[r], lv_color_hex(C_DIV), 0); lv_obj_set_style_radius(mu_row[r], 0, 0);
    lv_obj_set_style_bg_color(mu_row[r], lv_color_hex(C_SURF), 0); lv_obj_set_style_bg_opa(mu_row[r], LV_OPA_TRANSP, 0);
    lv_obj_align(mu_row[r], LV_ALIGN_TOP_MID, 0, 66 + r * 40);
    lv_label_set_long_mode(mu_row_lbl[r], LV_LABEL_LONG_DOT); lv_obj_set_width(mu_row_lbl[r], 232);
    lv_obj_set_style_text_align(mu_row_lbl[r], LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(mu_row_lbl[r], LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_add_event_cb(mu_row[r], mu_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)r);
  }
  lv_obj_t *up = ui_btn(mu_ov, 56, 32, LV_SYMBOL_UP, NULL); lv_obj_align(up, LV_ALIGN_TOP_MID, -78, 276);
  lv_obj_add_event_cb(up, mu_page_cb, LV_EVENT_CLICKED, (void *)(intptr_t)-1);
  lv_obj_t *dn = ui_btn(mu_ov, 56, 32, LV_SYMBOL_DOWN, NULL); lv_obj_align(dn, LV_ALIGN_TOP_MID, 78, 276);
  lv_obj_add_event_cb(dn, mu_page_cb, LV_EVENT_CLICKED, (void *)(intptr_t)1);
  mu_pg_lbl = ui_label(mu_ov, &lv_font_montserrat_12, C_GREY, 0, ""); lv_obj_align(mu_pg_lbl, LV_ALIGN_TOP_MID, 0, 284);
  mu_lpage = mus.cur >= 0 ? mus.cur / MU_ROWS : 0;
  mu_list_fill();
}
static void mu_vol_cb(lv_event_t *e) {
  lv_obj_t *s = lv_event_get_target(e); int v = lv_slider_get_value(s);
  char b[8]; snprintf(b, sizeof b, "%d", v); lv_label_set_text(mu_vol_lbl, b);
  music_set_volume(v, lv_event_get_code(e) == LV_EVENT_RELEASED);
}
static void mu_vol_gesture_cb(lv_event_t *e) {
  lv_obj_t *act = lv_indev_get_obj_act();
  if (act && lv_obj_check_type(act, &lv_slider_class)) return;
  if (lv_indev_get_gesture_dir(lv_indev_get_act()) == LV_DIR_RIGHT) mu_close_overlay();
}
static void mu_vol_open() {
  if (mu_ov) return;
  mu_overlay_open("Volume", mu_vol_gesture_cb); mu_ov_kind = 2;
  char b[8]; snprintf(b, sizeof b, "%d", (int)mus.vol);
  mu_vol_lbl = ui_label(mu_ov, &lv_font_montserrat_48, C_TEXT, 0, b); lv_obj_align(mu_vol_lbl, LV_ALIGN_TOP_MID, 0, 110);
  lv_obj_t *s = lv_slider_create(mu_ov);
  lv_obj_set_size(s, 210, 6); lv_obj_align(s, LV_ALIGN_TOP_MID, 0, 214);
  lv_slider_set_range(s, 0, 100); lv_slider_set_value(s, mus.vol, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_DIV), LV_PART_MAIN); lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_TEXT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_BG), LV_PART_KNOB);
  lv_obj_set_style_border_color(s, lv_color_hex(C_LINE), LV_PART_KNOB); lv_obj_set_style_border_width(s, 1, LV_PART_KNOB);
  lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB); lv_obj_set_style_pad_all(s, 8, LV_PART_KNOB);
  lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUSED); lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUS_KEY);
  lv_obj_set_ext_click_area(s, 16);
  lv_obj_add_event_cb(s, mu_vol_cb, LV_EVENT_VALUE_CHANGED, NULL); lv_obj_add_event_cb(s, mu_vol_cb, LV_EVENT_RELEASED, NULL);
  lv_obj_t *h = ui_label(mu_ov, &lv_font_montserrat_12, C_GREY, 0, "Music volume"); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 250);
}

// ---------- page ----------
static void mu_play_cb(lv_event_t *e) { if (mu_debounce()) music_toggle(); }
static void mu_prev_cb(lv_event_t *e) { if (mu_debounce()) music_prev(); }
static void mu_next_cb(lv_event_t *e) { if (mu_debounce()) music_next(); }
static void mu_shuf_cb(lv_event_t *e) { if (mu_debounce()) music_toggle_shuffle(); mu_seen_seq = 0xFFFFFFFF; }
static void mu_rep_cb(lv_event_t *e) { if (mu_debounce()) music_cycle_repeat(); mu_seen_seq = 0xFFFFFFFF; }
static void mu_vol_btn_cb(lv_event_t *e) { if (mu_debounce()) mu_vol_open(); }
static void mu_list_btn_cb(lv_event_t *e) { if (mu_debounce() && mus.lib == MLIB_OK) mu_list_open(); }
static void mu_seek_cb(lv_event_t *e) {
  if (mus.lib != MLIB_OK || !mus.dur_ms) return;
  lv_point_t p; lv_indev_get_point(lv_indev_get_act(), &p);
  lv_area_t a; lv_obj_get_coords(mu_bar, &a);
  int w = a.x2 - a.x1; if (w <= 0) return;
  music_seek_permille((p.x - a.x1) * 1000 / w);
}
static lv_obj_t *mu_icon(lv_obj_t *p, int w, int h, const char *sym, const lv_font_t *f, bool outlined, lv_event_cb_t cb, lv_obj_t **lbl = NULL) {
  lv_obj_t *l; lv_obj_t *b = ui_btn(p, w, h, sym, &l);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_radius(b, h >= 60 ? LV_RADIUS_CIRCLE : 10, 0);
  if (!outlined) lv_obj_set_style_border_width(b, 0, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL); lv_obj_set_ext_click_area(b, 6);
  if (lbl) *lbl = l;
  return b;
}
static void mu_build(lv_obj_t *t) {
  mu_title = ui_label(t, &lv_font_montserrat_16, C_TEXT, 230, "Music");
  lv_label_set_long_mode(mu_title, LV_LABEL_LONG_DOT); lv_obj_set_height(mu_title, 22); lv_obj_align(mu_title, LV_ALIGN_TOP_MID, 0, 50);
  mu_artist = ui_label(t, &lv_font_montserrat_12, C_GREY, 230, "");
  lv_obj_align(mu_artist, LV_ALIGN_TOP_MID, 0, 78);
  mu_bar = lv_bar_create(t); lv_obj_set_size(mu_bar, 220, 4); lv_obj_align(mu_bar, LV_ALIGN_TOP_MID, 0, 128);
  lv_bar_set_range(mu_bar, 0, 1000);
  lv_obj_set_style_bg_color(mu_bar, lv_color_hex(C_DIV), LV_PART_MAIN); lv_obj_set_style_bg_opa(mu_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(mu_bar, lv_color_hex(C_TEXT), LV_PART_INDICATOR); lv_obj_set_style_bg_opa(mu_bar, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(mu_bar, 2, LV_PART_MAIN); lv_obj_set_style_radius(mu_bar, 2, LV_PART_INDICATOR);
  mu_tap = lv_obj_create(t); lv_obj_remove_style_all(mu_tap);   // invisible, taller touch target over the bar: tap = seek
  lv_obj_set_size(mu_tap, 240, 34); lv_obj_align(mu_tap, LV_ALIGN_TOP_MID, 0, 113); lv_obj_clear_flag(mu_tap, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(mu_tap, mu_seek_cb, LV_EVENT_CLICKED, NULL);
  mu_t_pos = ui_label(t, &lv_font_montserrat_12, C_GREY, 60, "0:00"); lv_obj_set_style_text_align(mu_t_pos, LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(mu_t_pos, LV_ALIGN_TOP_MID, -80, 140);
  mu_t_dur = ui_label(t, &lv_font_montserrat_12, C_GREY, 60, "--:--"); lv_obj_set_style_text_align(mu_t_dur, LV_TEXT_ALIGN_RIGHT, 0); lv_obj_align(mu_t_dur, LV_ALIGN_TOP_MID, 80, 140);
  mu_ctl[0] = mu_icon(t, 52, 52, LV_SYMBOL_PREV, &lv_font_montserrat_20, false, mu_prev_cb); lv_obj_align(mu_ctl[0], LV_ALIGN_TOP_MID, -80, 172);
  mu_ctl[1] = mu_icon(t, 68, 68, LV_SYMBOL_PLAY, &lv_font_montserrat_28, true, mu_play_cb, &mu_play_lbl); lv_obj_align(mu_ctl[1], LV_ALIGN_TOP_MID, 0, 164);
  mu_ctl[2] = mu_icon(t, 52, 52, LV_SYMBOL_NEXT, &lv_font_montserrat_20, false, mu_next_cb); lv_obj_align(mu_ctl[2], LV_ALIGN_TOP_MID, 80, 172);
  mu_shuf = mu_icon(t, 50, 38, LV_SYMBOL_SHUFFLE, &lv_font_montserrat_16, false, mu_shuf_cb); lv_obj_align(mu_shuf, LV_ALIGN_TOP_MID, -90, 254);
  mu_rep = mu_icon(t, 50, 38, LV_SYMBOL_LOOP, &lv_font_montserrat_16, false, mu_rep_cb, &mu_rep_lbl); lv_obj_align(mu_rep, LV_ALIGN_TOP_MID, -30, 254);
  mu_ctl[3] = mu_icon(t, 50, 38, LV_SYMBOL_VOLUME_MID, &lv_font_montserrat_16, false, mu_vol_btn_cb); lv_obj_align(mu_ctl[3], LV_ALIGN_TOP_MID, 30, 254);
  mu_ctl[4] = mu_icon(t, 50, 38, LV_SYMBOL_LIST, &lv_font_montserrat_16, false, mu_list_btn_cb); lv_obj_align(mu_ctl[4], LV_ALIGN_TOP_MID, 90, 254);
  mu_built = true;
}
static void mu_toggle_style(lv_obj_t *b, bool on) {
  lv_obj_set_style_bg_color(b, lv_color_hex(on ? C_TEXT : C_BG), 0);
  lv_obj_set_style_text_color(b, lv_color_hex(on ? C_BG : C_GREY), 0);
}
static void mu_refresh() {
  char b[96];
  bool ok = mus.lib == MLIB_OK;
  // text
  if (ok) {
    mu_name(mus.cur, b, sizeof b, false); ui_set_text(mu_title, b);
    const MusicTrack *t = music_track(mus.cur);
    if (mus.msg[0]) { ui_set_text(mu_artist, mus.msg); lv_obj_set_style_text_color(mu_artist, lv_color_hex(C_RED), 0); }
    else { ui_set_text(mu_artist, t && t->artist[0] ? t->artist : ""); lv_obj_set_style_text_color(mu_artist, lv_color_hex(C_GREY), 0); }
  } else {
    const char *l1 = mus.lib == MLIB_NOCARD ? "No SD card" : mus.lib == MLIB_EMPTY ? "No music found" : "Loading...";
    const char *l2 = mus.lib == MLIB_NOCARD ? "Insert a card with a music folder" : mus.lib == MLIB_EMPTY ? "Copy MP3 files into the music folder on the SD card" : "";
    ui_set_text(mu_title, l1); ui_set_text(mu_artist, l2); lv_obj_set_style_text_color(mu_artist, lv_color_hex(C_GREY), 0);
  }
  // progress
  uint32_t pos = ok ? mus.pos_ms : 0, dur = ok ? mus.dur_ms : 0;
  int pm = dur ? (int)((uint64_t)pos * 1000 / dur) : 0; if (pm > 1000) pm = 1000;
  if (lv_bar_get_value(mu_bar) != pm) lv_bar_set_value(mu_bar, pm, LV_ANIM_OFF);
  char s[16]; fmt_mmss(s, sizeof s, pos / 1000); if (s[0] == '0' && s[1] != ':' && s[2] == ':' ) memmove(s, s + 1, strlen(s)); ui_set_text(mu_t_pos, s);
  if (dur) { fmt_mmss(s, sizeof s, dur / 1000); if (s[0] == '0' && s[1] != ':' && s[2] == ':') memmove(s, s + 1, strlen(s)); ui_set_text(mu_t_dur, s); } else ui_set_text(mu_t_dur, "--:--");
  // buttons
  ui_set_text(mu_play_lbl, mus.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
  mu_toggle_style(mu_shuf, mus.shuffle);
  mu_toggle_style(mu_rep, mus.repeat != 0);
  ui_set_text(mu_rep_lbl, mus.repeat == 2 ? LV_SYMBOL_LOOP "1" : LV_SYMBOL_LOOP);
  lv_opa_t o = ok ? LV_OPA_COVER : LV_OPA_40;
  for (int i = 0; i < 5; i++) lv_obj_set_style_opa(mu_ctl[i], o, 0);
  lv_obj_set_style_opa(mu_shuf, o, 0); lv_obj_set_style_opa(mu_rep, o, 0);
  mu_seen_seq = mus.seq;
}
// call every loop; visible = the Music page is the one on screen (and the screen is on)
static void mu_tick(bool visible, uint32_t now) {
  if (!mu_built) return;
  static uint32_t last = 0;
  if (now - last < 250) return;
  last = now;
  if (visible && mus.lib == MLIB_NONE) { music_scan_async(); mu_scan_t = now; }
  if (fs_music_changed && !mus.playing && mus.lib != MLIB_SCANNING) { fs_music_changed = false; music_scan_async(); mu_scan_t = now; }   // v28: files changed over the browser
  if (visible && !mus.playing && mus.lib != MLIB_SCANNING && mu_scan_t && now - mu_scan_t > 120000 && !mu_ov) { music_scan_async(); mu_scan_t = now; }   // pick up changed SD contents
  if (mu_ov_kind == 1 && mu_ov) { static int seen_meta = -1; if (seen_meta != mus.meta_done || mu_seen_seq != mus.seq) { seen_meta = mus.meta_done; mu_seen_seq = mus.seq; mu_list_fill(); } }
  if (visible && !mu_ov) mu_refresh();
}
