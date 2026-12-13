// ================= Settings page (v8): Android-style list + sub-screens, Notion-minimal palette =================
// Included from puck_ota.ino after the helpers it uses (g_bat from power.h, fmt_dur, want_check, status_txt, tv, dots).
#pragma once
#include <Preferences.h>
#include "wifi_ui.h"
#include "storage_ui.h"
#include "music_player.h"
#include "FFat.h"
#include "esp_ota_ops.h"
#include "esp_heap_caps.h"

static int g_bright = 60;   // v47: slider position 1..100 on the perceptual curve (Display_ST77916.cpp); was a linear duty % 10..100 until v46

static void settings_load() {   // call before rec_init() so the mic gain applies from boot
  Preferences p;
  if (p.begin("puck", true)) {
    g_spk_volume = p.getInt("vol2", 90); g_mic_gain = p.getInt("gain_db", 42);
    if (p.isKey("bright2")) g_bright = p.getInt("bright2", 60);
    else if (p.isKey("bright")) g_bright = Backlight_Pos_For_Duty((uint32_t)p.getInt("bright", 60) * 10);   // v47 migration: same duty as before = same look; the slider just reads differently
    p.end();
  }
  g_spk_volume = constrain((int)g_spk_volume, 0, 100); g_mic_gain = constrain((int)g_mic_gain, 0, 60); g_bright = constrain(g_bright, 1, 100);
  Set_Backlight_Pos(g_bright);
}
static void settings_save_int(const char *k, int v) { Preferences p; if (p.begin("puck", false)) { p.putInt(k, v); p.end(); } }

// ---------- list ----------
enum { SET_SOUND = 0, SET_MIC, SET_DISPLAY, SET_CLOCK, SET_STORAGE, SET_FILES, SET_WIFI, SET_NOTION, SET_BATTERY, SET_ABOUT, SET_N, SET_PLAB, SET_PSX };   // v60: SET_PSX = Power saver details (long-press Saver)   // v58: SET_PLAB is opened from Battery, not listed
static const char *SET_TITLE[SET_N] = {"Sound", "Microphone", "Display", "Date & time", "Storage", "Files", "Wi-Fi", "Notion", "Battery", "About"};
static const char *SET_ICON[SET_N] = {LV_SYMBOL_VOLUME_MAX, LV_SYMBOL_AUDIO, LV_SYMBOL_EYE_OPEN, LV_SYMBOL_BELL, LV_SYMBOL_SD_CARD, LV_SYMBOL_DIRECTORY, LV_SYMBOL_WIFI, LV_SYMBOL_UPLOAD, LV_SYMBOL_BATTERY_FULL, LV_SYMBOL_SETTINGS};
static lv_obj_t *set_sum[SET_N];
static lv_obj_t *sub = NULL;          // open sub-screen (NULL when closed)
static int sub_kind = -1;
static lv_obj_t *sub_val[10], *sub_lbl, *sub_slider, *sub_bar, *sub_hint;
static bool ota_crash_pending = false;   // v64: About shows the last core-dump summary in the status line
static lv_obj_t *ota_lbl = NULL;      // About: OTA status line (NULL when About is closed)
static void sub_open(int kind);

static void set_row_cb(lv_event_t *e) { sub_open((int)(intptr_t)lv_event_get_user_data(e)); }

static void settings_build(lv_obj_t *t) {
  ui_title(t, "Settings");
  ui_divider(t, 220, 62);
  lv_obj_t *list = lv_obj_create(t); lv_obj_remove_style_all(list);
  lv_obj_set_size(list, 250, 252); lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 64);   // inset so the round corners don't clip rows
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER); lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_style_pad_bottom(list, 40, 0);   // last rows can scroll up into the wide middle of the circle
  for (int i = 0; i < SET_N; i++) {
    lv_obj_t *r = lv_obj_create(list); lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 250, 52);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(C_PRESS), LV_STATE_PRESSED);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0); lv_obj_set_style_border_width(r, i < SET_N - 1 ? 1 : 0, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(C_DIV), 0);
    lv_obj_add_event_cb(r, set_row_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    lv_obj_t *ic = ui_label(r, &lv_font_montserrat_16, C_GREY, 0, SET_ICON[i]);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_t *ti = ui_label(r, &lv_font_montserrat_14, C_TEXT, 0, SET_TITLE[i]);
    lv_obj_set_style_text_align(ti, LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(ti, LV_ALIGN_TOP_LEFT, 48, 8);
    set_sum[i] = ui_label(r, &lv_font_montserrat_12, C_GREY, 180, "");
    lv_label_set_long_mode(set_sum[i], LV_LABEL_LONG_DOT); lv_obj_set_style_text_align(set_sum[i], LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(set_sum[i], LV_ALIGN_TOP_LEFT, 48, 28);
    lv_obj_t *ch = ui_label(r, &lv_font_montserrat_12, C_LINE, 0, LV_SYMBOL_RIGHT);
    lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -10, 0);
  }
}

static void fmt_gb(char *o, size_t n, uint64_t b) {
  if (b >= 1000000000ULL) snprintf(o, n, "%.1f GB", b / 1e9); else snprintf(o, n, "%.0f MB", b / 1e6);
}

static void settings_summaries() {   // 1 Hz while the Settings page is visible
  char b[64];
  snprintf(b, sizeof b, "Volume %d", (int)g_spk_volume); ui_set_text(set_sum[SET_SOUND], b);
  snprintf(b, sizeof b, "Gain %d dB", (int)g_mic_gain); ui_set_text(set_sum[SET_MIC], b);
  snprintf(b, sizeof b, "Brightness %d%%", g_bright); ui_set_text(set_sum[SET_DISPLAY], b);
  { time_t tn = time(nullptr);
    if (tn > (time_t)EPOCH_2026) { struct tm tl; localtime_r(&tn, &tl); strftime(b, sizeof b, "%H:%M  %d %b %Y", &tl); } else snprintf(b, sizeof b, "Not set");
    ui_set_text(set_sum[SET_CLOCK], b); }
  char gb[16]; fmt_gb(gb, sizeof gb, rec_free_bytes());
  snprintf(b, sizeof b, "%s %s free, RAM %uK", rec.storage[0] ? rec.storage : "-", gb, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024)); ui_set_text(set_sum[SET_STORAGE], b);
  if (WiFi.status() == WL_CONNECTED) snprintf(b, sizeof b, "%s  %d dBm", WiFi.SSID().c_str(), (int)WiFi.RSSI()); else snprintf(b, sizeof b, "Not connected");
  ui_set_text(set_sum[SET_WIFI], b);
  if (!g_bat.ok) snprintf(b, sizeof b, "Gauge not responding");
  else if (!g_bat.present) snprintf(b, sizeof b, "No battery (USB power)");
  else { char lv[16]; bat_level_text(lv, sizeof lv); snprintf(b, sizeof b, "%s%s", lv, g_bat.charging ? ", charging" : ""); }
  ui_set_text(set_sum[SET_BATTERY], b);
  ui_set_text(set_sum[SET_FILES], fs_on ? "Sharing on" : "Share over Wi-Fi");
  nu_status_text(b, sizeof b); ui_set_text(set_sum[SET_NOTION], b);
  snprintf(b, sizeof b, "Firmware v%d", FW_VERSION); ui_set_text(set_sum[SET_ABOUT], b);
}

// ---------- sub-screens ----------
static int16_t *beep_buf = NULL, *mt_buf = NULL;
#define MT_SAMPLES (16000 * 3)
static int mt_state = 0;   // mic test: 0 idle, 1 recording, 2 playing
static uint32_t mt_t0 = 0;

static void sub_close() {
  if (!sub) return;
  if (mt_state == 1) talk_cap_stop();
  if (mt_state == 2 || talk_playing) talk_play_stop();
  mt_state = 0;
  if (sub_kind == SET_WIFI) wf_close();
  if (sub_kind == SET_NOTION) { nu_enter_req = 2; nu_forget_armed = 0; }
  if (sub_kind == SET_FILES) fs_req = 2;   // v28: the sharing page only lives while this screen is open   // the key page only lives while this screen is open
  lv_obj_del_async(sub); sub = NULL; st_sc = NULL; plab_closed(); psx_closed(); sub_kind = -1; ota_lbl = NULL; sub_slider = sub_bar = sub_hint = sub_lbl = NULL;
  for (int i = 0; i < NPAGES; i++) lv_obj_clear_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
}
static void sub_back_cb(lv_event_t *e) { sub_close(); }
static void sub_gesture_cb(lv_event_t *e) {
  lv_obj_t *act = lv_indev_get_obj_act();
  if (act && lv_obj_check_type(act, &lv_slider_class)) return;   // dragging a slider is not "back"
  if (lv_indev_get_gesture_dir(lv_indev_get_act()) == LV_DIR_RIGHT) sub_close();
}

static void kv_row(int i, const char *key) {
  int y = 76 + i * 34;
  lv_obj_t *k = ui_label(sub, &lv_font_montserrat_14, C_GREY, 0, key);
  lv_obj_align(k, LV_ALIGN_TOP_MID, -60, y);
  sub_val[i] = ui_label(sub, &lv_font_montserrat_14, C_TEXT, 140, "");
  lv_label_set_long_mode(sub_val[i], LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(sub_val[i], LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(sub_val[i], LV_ALIGN_TOP_MID, 48, y);
  ui_divider(sub, 236, y + 26);
}

// compact row (font 12, 25 px pitch) for the Storage & memory screen: key at the left, value right-aligned
static void kv_small(int i, const char *key) {
  int y = 70 + i * 22;   // v41: 22 px pitch (was 25) to leave room for the wrapped SD line
  lv_obj_t *k = ui_label(sub, &lv_font_montserrat_12, C_GREY, 0, key); lv_obj_set_style_text_align(k, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(k, 62, y + 3);
  sub_val[i] = ui_label(sub, &lv_font_montserrat_12, C_TEXT, 150, ""); lv_label_set_long_mode(sub_val[i], LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(sub_val[i], LV_TEXT_ALIGN_RIGHT, 0); lv_obj_set_pos(sub_val[i], 148, y + 3);
  ui_divider(sub, 236, y + 19);
}
static void fmt_mb(char *o, size_t n, uint64_t b) { if (b >= 1000000000ULL) snprintf(o, n, "%.1f GB", b / 1e9); else if (b >= 1000000ULL) snprintf(o, n, "%.1f MB", b / 1e6); else snprintf(o, n, "%u KB", (unsigned)(b / 1000)); }
static const char *rssi_word(int r) { return r > -55 ? "good" : r > -67 ? "ok" : r > -75 ? "weak" : "poor"; }
static uint64_t mem_fat_tot = 0, mem_fat_free = 0; static uint32_t mem_fat_t = 0;
static int sd_remount_n = 0; static bool st_err_scrolled = false;
static void sd_remount_cb(lv_event_t *e) {   // v33; v41: always shows something - "Mounting...", then the full result on the SD card line (with a try counter)
  lv_obj_t *l = (lv_obj_t *)lv_event_get_user_data(e); char m[520];
  ui_set_text(l, "Mounting..."); if (sub_val[ST_NROWS]) ui_set_text(sub_val[ST_NROWS], "Mounting the card, a few seconds..."); lv_refr_now(NULL);
  bool ok = rec_sd_remount(m, sizeof m);
  sd_remount_n++;
  char r[560]; snprintf(r, sizeof r, "[try %d] %s", sd_remount_n, m[0] ? m : "no result");
  if (sub_val[ST_NROWS]) { ui_set_text(sub_val[ST_NROWS], r); lv_obj_set_style_text_color(sub_val[ST_NROWS], lv_color_hex(ok ? C_TEXT : C_RED), 0); if (!ok) storage_scroll_to_text(); }
  ui_set_text(l, ok ? "SD mounted" : "Remount SD");
  lv_refr_now(NULL);
}
static lv_obj_t *mk_slider(int y, int lo, int hi, int v) {
  lv_obj_t *s = lv_slider_create(sub);
  lv_obj_set_size(s, 210, 6); lv_obj_align(s, LV_ALIGN_TOP_MID, 0, y);
  lv_slider_set_range(s, lo, hi); lv_slider_set_value(s, v, LV_ANIM_OFF);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_DIV), LV_PART_MAIN); lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_TEXT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_BG), LV_PART_KNOB);
  lv_obj_set_style_border_color(s, lv_color_hex(C_LINE), LV_PART_KNOB); lv_obj_set_style_border_width(s, 1, LV_PART_KNOB);
  lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB); lv_obj_set_style_pad_all(s, 8, LV_PART_KNOB);
  lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUSED); lv_obj_set_style_outline_width(s, 0, LV_STATE_FOCUS_KEY);
  lv_obj_set_ext_click_area(s, 16);
  return s;
}

static void vol_cb(lv_event_t *e) {
  lv_obj_t *s = lv_event_get_target(e);
  g_spk_volume = lv_slider_get_value(s);
  char b[24]; snprintf(b, sizeof b, "%d", (int)g_spk_volume); lv_label_set_text(sub_lbl, b);
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) settings_save_int("vol2", g_spk_volume);
}
static void gain_cb(lv_event_t *e) {
  lv_obj_t *s = lv_event_get_target(e);
  g_mic_gain = lv_slider_get_value(s) * 3;
  char b[24]; snprintf(b, sizeof b, "%d dB", (int)g_mic_gain); lv_label_set_text(sub_lbl, b);
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) settings_save_int("gain_db", g_mic_gain);
}
static void bright_cb(lv_event_t *e) {
  lv_obj_t *s = lv_event_get_target(e);
  g_bright = lv_slider_get_value(s); Set_Backlight_Pos(g_bright);
  char b[24]; snprintf(b, sizeof b, "%d%%", g_bright); lv_label_set_text(sub_lbl, b);
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) settings_save_int("bright2", g_bright);
}
static bool audio_free() { return rec.state == REC_IDLE && !rec_playing && !talk_playing; }

static void test_spk_cb(lv_event_t *e) {
  if (!beep_buf) beep_buf = (int16_t *)heap_caps_malloc(16000 * 2, MALLOC_CAP_SPIRAM);
  if (!beep_buf || !audio_free()) { lv_label_set_text(sub_hint, "Audio busy"); return; }
  // two short tones (660 Hz, 880 Hz) with soft edges
  for (int i = 0; i < 16000; i++) {
    float f = i < 8000 ? 660.f : 880.f; int k = i % 8000;
    float env = k < 400 ? k / 400.f : (k > 6800 ? max(0.f, (7600 - k) / 800.f) : 1.f);
    beep_buf[i] = (int16_t)(9000 * env * sinf(2 * PI * f * i / 16000.f));
  }
  if (talk_play_start(beep_buf, 16000)) lv_label_set_text(sub_hint, "Playing test tone");
  else lv_label_set_text(sub_hint, "Speaker failed");
}
static void mic_test_cb(lv_event_t *e) {
  if (mt_state) return;
  if (!mt_buf) mt_buf = (int16_t *)heap_caps_malloc(MT_SAMPLES * 2, MALLOC_CAP_SPIRAM);
  if (!mt_buf || !audio_free()) { lv_label_set_text(sub_hint, "Audio busy"); return; }
  if (!talk_cap_start(mt_buf, MT_SAMPLES)) { lv_label_set_text(sub_hint, "Mic start failed"); return; }
  mt_state = 1; mt_t0 = millis(); lv_label_set_text(sub_hint, "Speak now (3 s)...");
}
static void plab_open_cb(lv_event_t *e) { sub_close(); sub_open(SET_PLAB); }
static void pw_sleep_cb(lv_event_t *e) { pw_request_sleep("Settings > Battery"); }   // handled in loop() by pw_tick()
static void ps_scr_cb(lv_event_t *e) { ps_cycle_screen(); lv_label_set_text((lv_obj_t *)lv_event_get_user_data(e), ps_screen_text()); }
static void psx_open_cb(lv_event_t *e) { sub_close(); sub_open(SET_PSX); }   // v60: long-press "Saver"
static void psx_cb(lv_event_t *e) { ps_toggle_psx(1 << (int)(intptr_t)lv_event_get_user_data(e)); psx_update(ps_psx_get()); }
static void ps_saver_cb(lv_event_t *e) { ps_toggle_saver(); lv_label_set_text((lv_obj_t *)lv_event_get_user_data(e), ps_saver_text()); }
static void ps_poff_cb(lv_event_t *e) { ps_cycle_poff(); lv_label_set_text((lv_obj_t *)lv_event_get_user_data(e), ps_poff_text()); }
static void pw_sleep_btn_cb(lv_event_t *e) { pw_request_sleep("Sleep button"); }   // v63: deep sleep now ("Sleeping - press BOOT to wake")
// ---------- Date & time (v20): +/- pickers, written to the system clock and the RTC chip ----------
static int cs_f[5];                 // 0 day, 1 month, 2 year, 3 hour, 4 minute
static lv_obj_t *cs_lbl[5];
static int cs_dim(int y, int m) { static const int d[12] = {31,28,31,30,31,30,31,31,30,31,30,31}; return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : d[m - 1]; }
static void cs_show() {
  char b[8];
  for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, i == 2 ? "%04d" : "%02d", cs_f[i]); lv_label_set_text(cs_lbl[i], b); }
}
static void cs_step_cb(lv_event_t *e) {
  int v = (int)(intptr_t)lv_event_get_user_data(e), f = v >> 1, dir = (v & 1) ? -1 : 1;
  static const int lo[5] = {1, 1, 2026, 0, 0}, hi[5] = {31, 12, 2099, 23, 59};
  int mx = f == 0 ? cs_dim(cs_f[2], cs_f[1]) : hi[f];
  cs_f[f] += dir; if (cs_f[f] > mx) cs_f[f] = lo[f]; if (cs_f[f] < lo[f]) cs_f[f] = mx;
  if (cs_f[0] > cs_dim(cs_f[2], cs_f[1])) cs_f[0] = cs_dim(cs_f[2], cs_f[1]);   // e.g. 31 -> Feb
  cs_show();
  if (sub_hint) lv_label_set_text(sub_hint, "");
}
static void cs_save_cb(lv_event_t *e) {
  bool ok = clock_set_local(cs_f[2], cs_f[1], cs_f[0], cs_f[3], cs_f[4]);
  if (sub_hint) lv_label_set_text(sub_hint, ok ? "Saved. Clock keeps time without Wi-Fi" : "Could not set the time");
}
static void cs_col(int f, int x, int y, const char *cap, int w) {
  lv_obj_t *l = ui_label(sub, &lv_font_montserrat_12, C_GREY, 0, cap); lv_obj_align(l, LV_ALIGN_TOP_MID, x, y);
  for (int k = 0; k < 2; k++) {   // k 0 = +, 1 = -
    lv_obj_t *b = ui_btn(sub, w, 26, k ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS, NULL);
    lv_obj_align(b, LV_ALIGN_TOP_MID, x, y + (k ? 62 : 14));
    lv_obj_add_event_cb(b, cs_step_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(f * 2 + k));
    lv_obj_add_event_cb(b, cs_step_cb, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(f * 2 + k));   // hold to run
  }
  cs_lbl[f] = ui_label(sub, &lv_font_montserrat_16, C_TEXT, 0, ""); lv_obj_align(cs_lbl[f], LV_ALIGN_TOP_MID, x, y + 41);
}
static void cs_build() {
  time_t tn = time(nullptr); struct tm tl;
  if (tn > (time_t)EPOCH_2026) localtime_r(&tn, &tl); else { tl = {}; tl.tm_year = 126; tl.tm_mon = 0; tl.tm_mday = 1; }
  cs_f[0] = tl.tm_mday; cs_f[1] = tl.tm_mon + 1; cs_f[2] = tl.tm_year + 1900; cs_f[3] = tl.tm_hour; cs_f[4] = tl.tm_min;
  cs_col(0, -82, 66, "Day", 60); cs_col(1, 0, 66, "Month", 60); cs_col(2, 82, 66, "Year", 60);
  cs_col(3, -42, 158, "Hour", 60); cs_col(4, 42, 158, "Min", 60);
  cs_show();
  lv_obj_t *t = ui_btn(sub, 130, 32, "Set time", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 252); lv_obj_add_event_cb(t, cs_save_cb, LV_EVENT_CLICKED, NULL);
  sub_hint = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, ""); lv_obj_align(sub_hint, LV_ALIGN_TOP_MID, 0, 290);
}

#include "notion_ui.h"   // Settings > Notion sub-screen (build + live refresh)
#include "files_ui.h"    // v28: Settings > Files sub-screen

static void sub_refresh() {   // 1 Hz live values
  if (!sub) return;
  char b[520];   // v50/v52: the SD line can be long (exact mismatch, raw probe)
  if (sub_kind == SET_STORAGE) {
    char f[24], t[24];
    // v33: was "SD card" whenever rec.sd had any text - including "No SD card"; now says where recordings really go and why
    snprintf(b, sizeof b, "%s, %d files", !strcmp(rec.storage, "SD") ? "SD card" : !strncmp(rec.sd, "No SD", 5) ? "No SD - internal" : !strncmp(rec.sd, "SD err", 6) ? "SD error - internal" : "Internal", rec.count);
    ui_set_text(sub_val[0], b);
    fmt_mb(f, sizeof f, rec_free_bytes()); fmt_mb(t, sizeof t, rec_total_bytes()); snprintf(b, sizeof b, "%s of %s free", f, t); ui_set_text(sub_val[1], b);
    fmt_dur(f, sizeof f, rec.free_secs); snprintf(b, sizeof b, "%s left", f); ui_set_text(sub_val[2], b);
    if (millis() - mem_fat_t > 4000 || !mem_fat_t) { mem_fat_t = millis(); mem_fat_tot = FFat.totalBytes(); mem_fat_free = FFat.freeBytes(); }   // FAT free-space scan is not free: every 4 s
    if (mem_fat_tot) { fmt_mb(f, sizeof f, mem_fat_tot - mem_fat_free); fmt_mb(t, sizeof t, mem_fat_free); snprintf(b, sizeof b, "%s used, %s free", f, t); } else snprintf(b, sizeof b, "%s", !strcmp(rec.storage, "SD") ? "not in use (SD)" : "not mounted");   // v34: was "not mounted" (read as SD)
    ui_set_text(sub_val[3], b);
    { uint64_t cs, tot, fr;   // v34: explicit SD card row
      if (rec_sd_info(&cs, &tot, &fr)) {
        if (tot) { fmt_mb(f, sizeof f, fr); fmt_mb(t, sizeof t, tot); snprintf(b, sizeof b, "OK %s, %s free of %s%s", rec_sd_mode(), f, t, !strncmp(rec.sd, "SD WARN", 7) ? " - WARN: write test was flaky, press Remount SD for details" : ""); }
        else { char e[48]; rec_sd_fs_text(e, sizeof e); fmt_mb(t, sizeof t, cs); snprintf(b, sizeof b, "%s card, %s", t, e[0] ? e : "size unreadable - check card on a PC"); }   // v35
      }
      else snprintf(b, sizeof b, "%s", rec.sd[0] ? rec.sd : "not checked yet");
      { char d[640], mf[80]; music_diag(mf, sizeof mf); bool mfail = !strncmp(mf, "FAIL", 4);   // v55: the last reason music could not start, in full
        if (sd_remount_n) snprintf(d, sizeof d, "[try %d] %s", sd_remount_n, b); else snprintf(d, sizeof d, "%s", b);
        if (mfail) { size_t l = strlen(d); snprintf(d + l, sizeof d - l, "\nMusic %s", mf); }
        ui_set_text(sub_val[ST_NROWS], d); lv_obj_set_style_text_color(sub_val[ST_NROWS], lv_color_hex(!strncmp(b, "OK", 2) && !mfail ? C_TEXT : C_RED), 0);
        ui_set_text(sub_val[8], mfail ? "FAILED (see text)" : mf); lv_obj_set_style_text_color(sub_val[8], lv_color_hex(mfail ? C_RED : C_TEXT), 0);
        if ((strncmp(b, "OK", 2) || mfail) && !st_err_scrolled) { st_err_scrolled = true; storage_scroll_to_text(); } } }   // v52: show the error first, once
    uint32_t hf = heap_caps_get_free_size(MALLOC_CAP_INTERNAL), hl = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    snprintf(b, sizeof b, "%u KB, max %u KB", (unsigned)(hf / 1024), (unsigned)(hl / 1024)); ui_set_text(sub_val[4], b);
    lv_obj_set_style_text_color(sub_val[4], lv_color_hex(hl < 45000 ? C_RED : C_TEXT), 0);   // below ~45 KB a TLS update may not fit
    { char m[64]; rec_mem_text(m, sizeof m); char *bar = strchr(m, '|'); if (bar) bar[-1] = 0;   // v32: recorder write block + largest DMA block
      snprintf(b, sizeof b, "low %uK, %s, DMA %uK", (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024), m, (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024)); ui_set_text(sub_val[5], b); }
    size_t ps_t = heap_caps_get_total_size(MALLOC_CAP_SPIRAM), ps_f = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    snprintf(b, sizeof b, "%.1f of %.1f MB free", ps_f / 1048576.0, ps_t / 1048576.0); ui_set_text(sub_val[6], b);
    const esp_partition_t *rp = esp_ota_get_running_partition(); uint32_t slot = rp ? rp->size : 0, used = ESP.getSketchSize();
    if (slot) snprintf(b, sizeof b, "%.2f of %.2f MB (%u%%)", used / 1048576.0, slot / 1048576.0, (unsigned)(used * 100ULL / slot)); else snprintf(b, sizeof b, "%.2f MB", used / 1048576.0);
    ui_set_text(sub_val[7], b);
  } else if (sub_kind == SET_NOTION) {
    nu_ui_refresh();
  } else if (sub_kind == SET_FILES) {
    fu_ui_refresh();
  } else if (sub_kind == SET_WIFI) {
    wf_status();
  } else if (sub_kind == SET_BATTERY) {
    if (g_bat.ok && g_bat.present) {
      char lv[16]; bat_level_text(lv, sizeof lv); snprintf(b, sizeof b, "%s  %.2f V", lv, g_bat.mv / 1000.f); ui_set_text(sub_val[0], b);
      snprintf(b, sizeof b, "%+d mA (avg %+d)", g_bat.ma, g_bat.avg_ma); ui_set_text(sub_val[1], b);   // v44: was swallowed by a comment, so the current never showed
    } else { ui_set_text(sub_val[0], g_bat.ok ? "None" : "--"); ui_set_text(sub_val[1], "-"); }
    bat_state_text(b, sizeof b); ui_set_text(sub_val[2], b);
    if (sub_hint) {   // v57: last-hour drain + what was active; the third line says what keeps the puck from deep sleep (or what it is doing now)
      char h[200], hr[96], nw[72]; ps_hour_text(hr, sizeof hr);
      const char *blk = ps_block_reason();
      if (strcmp(g_bat_prof, "gauge: 500 mAh OK")) snprintf(nw, sizeof nw, "%s", g_bat_prof);
      else if (ps_storm_on()) snprintf(nw, sizeof nw, "Tap-wake off: wake storm (use BOOT)");   // v60
      else if (blk[0]) snprintf(nw, sizeof nw, "Blocks sleep: %s", blk); else ps_now_text(nw, sizeof nw);
      char el1[64]; el_line(el1, sizeof el1); char *nl = strchr(hr, '\n'); if (nl) *nl = 0;   // v58: since-unplug drain + hours left, last hour, blocker/now
      snprintf(h, sizeof h, "%s\n%s\n%s", el1, hr, nw);
      ui_set_text(sub_hint, h);
    }
  } else if (sub_kind == SET_PLAB) {
    plab_refresh();
  } else if (sub_kind == SET_ABOUT) {
    if (WiFi.status() == WL_CONNECTED) { int r = WiFi.RSSI(); snprintf(b, sizeof b, "%d dBm (%s)", r, rssi_word(r)); } else snprintf(b, sizeof b, "not connected");
    ui_set_text(sub_val[3], b);
  }
}

// ~30 Hz while a sub-screen is open: mic test state machine + live meter
static void sub_tick() {
  if (!sub) return;
  if (sub_kind == SET_WIFI) wf_tick();
  if (sub_bar) lv_bar_set_value(sub_bar, talk_level, LV_ANIM_OFF);
  if (sub_kind == SET_MIC) {
    if (mt_state == 1 && (talk_cap_n >= MT_SAMPLES || millis() - mt_t0 > 3200)) {
      uint32_t n = talk_cap_stop();
      if (n > 1600 && talk_play_start(mt_buf, n)) { mt_state = 2; lv_label_set_text(sub_hint, "Playing back"); }
      else { mt_state = 0; lv_label_set_text(sub_hint, "Playback failed"); }
    } else if (mt_state == 2 && !talk_playing) { mt_state = 0; lv_label_set_text(sub_hint, ""); }
  }
  if (sub_kind == SET_SOUND && !talk_playing && sub_hint && !strcmp(lv_label_get_text(sub_hint), "Playing test tone")) lv_label_set_text(sub_hint, "");
}

static void sub_open(int kind) {
  if (sub) return;
  sub_kind = kind;
  sub = lv_obj_create(lv_scr_act()); lv_obj_remove_style_all(sub);
  lv_obj_set_size(sub, 360, 360); lv_obj_set_pos(sub, 0, 0);
  lv_obj_set_style_bg_opa(sub, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(sub, lv_color_hex(C_BG), 0);
  lv_obj_clear_flag(sub, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(sub, sub_gesture_cb, LV_EVENT_GESTURE, NULL);
  for (int i = 0; i < NPAGES; i++) lv_obj_add_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
  // header: back arrow + title
  lv_obj_t *bk = ui_btn(sub, 36, 36, LV_SYMBOL_LEFT, NULL);
  lv_obj_set_style_radius(bk, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_border_width(bk, 0, 0);
  lv_obj_align(bk, LV_ALIGN_TOP_MID, -92, 22); lv_obj_set_ext_click_area(bk, 10);
  lv_obj_add_event_cb(bk, sub_back_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *ti = ui_title(sub, kind == SET_PLAB ? "Power lab" : kind == SET_PSX ? "Saver details" : SET_TITLE[kind]);
  lv_obj_align(ti, LV_ALIGN_TOP_MID, 0, 28);
  ui_divider(sub, 220, 62);
  char b[48];
  switch (kind) {
    case SET_SOUND:
      ui_label(sub, &lv_font_montserrat_14, C_GREY, 0, "Volume"); lv_obj_align(lv_obj_get_child(sub, -1), LV_ALIGN_TOP_MID, -70, 92);
      snprintf(b, sizeof b, "%d", (int)g_spk_volume);
      sub_lbl = ui_label(sub, &lv_font_montserrat_14, C_TEXT, 0, b); lv_obj_align(sub_lbl, LV_ALIGN_TOP_MID, 80, 92);
      sub_slider = mk_slider(128, 0, 100, g_spk_volume);
      lv_obj_add_event_cb(sub_slider, vol_cb, LV_EVENT_VALUE_CHANGED, NULL); lv_obj_add_event_cb(sub_slider, vol_cb, LV_EVENT_RELEASED, NULL);
      { lv_obj_t *t = ui_btn(sub, 150, 36, "Test speaker", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 176); lv_obj_add_event_cb(t, test_spk_cb, LV_EVENT_CLICKED, NULL); }
      sub_hint = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, ""); lv_obj_align(sub_hint, LV_ALIGN_TOP_MID, 0, 226);
      break;
    case SET_MIC:
      ui_label(sub, &lv_font_montserrat_14, C_GREY, 0, "Gain"); lv_obj_align(lv_obj_get_child(sub, -1), LV_ALIGN_TOP_MID, -76, 92);
      snprintf(b, sizeof b, "%d dB", (int)g_mic_gain);
      sub_lbl = ui_label(sub, &lv_font_montserrat_14, C_TEXT, 0, b); lv_obj_align(sub_lbl, LV_ALIGN_TOP_MID, 74, 92);
      sub_slider = mk_slider(128, 0, 20, g_mic_gain / 3);   // 0..60 dB in 3 dB steps
      lv_obj_add_event_cb(sub_slider, gain_cb, LV_EVENT_VALUE_CHANGED, NULL); lv_obj_add_event_cb(sub_slider, gain_cb, LV_EVENT_RELEASED, NULL);
      ui_label(sub, &lv_font_montserrat_12, C_GREY, 0, "Level"); lv_obj_align(lv_obj_get_child(sub, -1), LV_ALIGN_TOP_MID, 0, 158);
      sub_bar = lv_bar_create(sub); lv_obj_set_size(sub_bar, 210, 6); lv_obj_align(sub_bar, LV_ALIGN_TOP_MID, 0, 178);
      lv_bar_set_range(sub_bar, 0, 100);
      lv_obj_set_style_bg_color(sub_bar, lv_color_hex(C_DIV), LV_PART_MAIN); lv_obj_set_style_bg_opa(sub_bar, LV_OPA_COVER, LV_PART_MAIN);
      lv_obj_set_style_bg_color(sub_bar, lv_color_hex(C_TEXT), LV_PART_INDICATOR);
      { lv_obj_t *t = ui_btn(sub, 150, 36, "Mic test", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 200); lv_obj_add_event_cb(t, mic_test_cb, LV_EVENT_CLICKED, NULL); }
      sub_hint = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, "Records 3 s, then plays it back");
      lv_obj_align(sub_hint, LV_ALIGN_TOP_MID, 0, 248);
      break;
    case SET_DISPLAY:
      ui_label(sub, &lv_font_montserrat_14, C_GREY, 0, "Brightness"); lv_obj_align(lv_obj_get_child(sub, -1), LV_ALIGN_TOP_MID, -60, 92);
      snprintf(b, sizeof b, "%d%%", g_bright);
      sub_lbl = ui_label(sub, &lv_font_montserrat_14, C_TEXT, 0, b); lv_obj_align(sub_lbl, LV_ALIGN_TOP_MID, 80, 92);
      sub_slider = mk_slider(128, 1, 100, g_bright);
      lv_obj_add_event_cb(sub_slider, bright_cb, LV_EVENT_VALUE_CHANGED, NULL); lv_obj_add_event_cb(sub_slider, bright_cb, LV_EVENT_RELEASED, NULL);
      { lv_obj_t *l = NULL; lv_obj_t *t = ui_btn(sub, 170, 36, ps_screen_text(), &l); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 150); lv_obj_add_event_cb(t, ps_scr_cb, LV_EVENT_CLICKED, l); }   // v30
      { lv_obj_t *h = ui_label(sub, &lv_font_montserrat_12, C_GREY, 230, "Dims at half the time. Stays on while charging or recording."); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 196); }
      { lv_obj_t *h = ui_label(sub, &lv_font_montserrat_12, C_TEXT, 220, "BOOT button: press = screen on/off, double press = record/stop, hold = home, hold 3 s = sleep"); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 236); }   // v48
      break;
    case SET_CLOCK:
      cs_build();
      break;
    case SET_STORAGE:   // v52: scroll area + fixed button (storage_ui.h)
      { lv_obj_t *l = NULL; st_err_scrolled = false; storage_build(sub, sub_val, sd_remount_cb, &l); }
      break;
    case SET_WIFI:
      wf_build(sub);
      break;
    case SET_NOTION:
      nu_ui_build();
      break;
    case SET_FILES:
      fu_ui_build();
      break;
    case SET_BATTERY:   // v44: 3 rows + 2x2 buttons, all inside the 150 px safe circle (buttons 104x40 + 4 px ext. click area = 112x48 hit area)
      kv_row(0, "Level"); kv_row(1, "Current"); kv_row(2, "State");
      { lv_obj_t *t = ui_btn(sub, 104, 40, "Power lab", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, -58, 186); lv_obj_set_ext_click_area(t, 4); lv_obj_add_event_cb(t, plab_open_cb, LV_EVENT_CLICKED, NULL); }   // v58: was "Sleep now" (BOOT held 3 s still sleeps)
      { lv_obj_t *t = ui_btn(sub, 104, 40, LV_SYMBOL_POWER " Sleep", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, 58, 186); lv_obj_set_ext_click_area(t, 4); lv_obj_add_event_cb(t, pw_sleep_btn_cb, LV_EVENT_CLICKED, NULL); }   // v63: was "Auto: 30 s" (screen-off deep sleep removed)
      { lv_obj_t *l = NULL; lv_obj_t *t = ui_btn(sub, 104, 40, ps_saver_text(), &l); lv_obj_align(t, LV_ALIGN_TOP_MID, -58, 234); lv_obj_set_ext_click_area(t, 4); lv_obj_add_event_cb(t, ps_saver_cb, LV_EVENT_SHORT_CLICKED, l); lv_obj_add_event_cb(t, psx_open_cb, LV_EVENT_LONG_PRESSED, NULL); }   // v60: long-press = details
      { lv_obj_t *l = NULL; lv_obj_t *t = ui_btn(sub, 104, 40, ps_poff_text(), &l); lv_obj_align(t, LV_ALIGN_TOP_MID, 58, 234); lv_obj_set_ext_click_area(t, 4); lv_obj_add_event_cb(t, ps_poff_cb, LV_EVENT_CLICKED, l); }   // v57: idle power-off (the screen timeout stays in Settings > Display)
      sub_hint = ui_label(sub, &lv_font_montserrat_12, C_GREY, 200, g_bat_prof); lv_obj_align(sub_hint, LV_ALIGN_TOP_MID, 0, 281);
      break;
    case SET_PLAB:   // v58
      plab_build(sub);
      break;
    case SET_PSX:   // v60
      psx_build(sub, ps_psx_get(), ps_master_on(), psx_cb);
      break;
    case SET_ABOUT:
      kv_row(0, "Firmware"); kv_row(1, "Last restart"); kv_row(2, g_cd_row[0] ? "Last crash" : "Device"); kv_row(3, "Wi-Fi signal");   // v64: crash PC + task when a core dump was seen   // v63: "Built" -> why the puck last (re)started
      snprintf(b, sizeof b, "v%d", FW_VERSION); lv_label_set_text(sub_val[0], b);
      lv_label_set_text(sub_val[1], g_rst_short);   // v63 (power.h rr_boot)
      if (g_cd_row[0]) lv_label_set_text(sub_val[2], g_cd_row);
      else { String m = WiFi.macAddress(); m.replace(":", ""); lv_label_set_text(sub_val[2], m.c_str()); }
      { lv_obj_t *t = ui_btn(sub, 150, 36, "Check update", NULL); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 212); lv_obj_add_event_cb(t, btn_cb, LV_EVENT_CLICKED, NULL); }
      ota_lbl = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, status_txt);   // wraps to 3 lines: progress %, or the real error + RSSI + free RAM
      lv_label_set_long_mode(ota_lbl, LV_LABEL_LONG_WRAP); lv_obj_align(ota_lbl, LV_ALIGN_TOP_MID, 0, 254);
      ota_crash_pending = g_cd_full[0] != 0;
      { const esp_partition_t *rp = esp_ota_get_running_partition();   // v24: 6 MB slots; a puck still on the old 3 MB table (OTA'd) says so
        if (rp && rp->size < 0x500000 && !ota_active) { lv_label_set_text(ota_lbl, "Old layout: USB flash recommended"); lv_obj_set_style_text_color(ota_lbl, lv_color_hex(C_RED), 0); } }
      break;
  }
  sub_refresh();
}
