// Demo + Wi-Fi captive portal (WiFiManager) + HTTPS OTA pull. Prototype.
// Version shown on screen. Updates: GitHub releases/latest/download/{version.txt,firmware.bin}.
#include "Display_ST77916.h"
#include "LVGL_Driver.h"
#include "I2C_Driver.h"
#include <WiFi.h>
#include <FFat.h>
#include <WiFiManager.h>
#include <WiFiClientSecure.h>
#include <HTTPUpdate.h>
#include "wifi_net.h"
#include "recorder.h"
#include "music_player.h"   // v25 music player engine (SD card /music)
#if __has_include("headset_img.h")
#include "headset_img.h"   // personal asset (gitignored): animated headset character, LVGL indexed 2-bit frames
#define HAVE_HEADSET 1
#endif
#include "headset_anim.h"   // v46: packed Nosey frames (ROM inflate into PSRAM while the Recorder page is open)
#include "ui_style.h"

#include "version.h"
#include "certs.h"
#define _S(x) #x
#define S(x) _S(x)
#define FW_STR S(FW_VERSION)
#include <time.h>
#include <sys/time.h>
#include "esp_sntp.h"
// Server hosts: <base>/version.txt (integer) and <base>/firmware.bin (app-only .ino.bin)
#define OTA_REPO "systemdigitalcookie-hash/esp32-puck"
#define OTA_BASE "https://github.com/" OTA_REPO "/releases/latest/download"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // v15: was 8 KB; LVGL event chains + game logic run on loopTask

static char status_txt[96] = "v" FW_STR " booting";
static volatile bool want_check = false;
static lv_obj_t *tv, *dots[5], *lbl_clock, *lbl_date, *lbl_tsrc, *lbl_bat;
#define NPAGES 5   // 0 Recorder (+ recordings), 1 Clock (home), 2 Music, 3 Games, 4 Settings   (v21: Tauke page removed, v25: Music added)
#define PG_CLOCK 1
#define PG_MUSIC 2
#define PG_GAME 3
#define PG_STATUS 4
// one place decides whether pages can be swiped (recording and playing the game lock it)
static bool lock_rec = false, lock_game = false;
static bool ui_settled = true;   // v16: tileview at rest (not mid-swipe); slow SD/I2C work waits for this
static void nav_apply() {
  if (lock_rec || lock_game) lv_obj_clear_flag(tv, LV_OBJ_FLAG_SCROLLABLE);
  else lv_obj_add_flag(tv, LV_OBJ_FLAG_SCROLLABLE);
}
#include "recorder_ui.h"

static void btn_cb(lv_event_t *e) { want_check = true; }

// ================= OTA (v23) =================
// Root cause of "update failed" after a good version.txt check (v22): the version check and the download shared ONE WiFiClientSecure.
// version.txt is served via a redirect to release-assets.githubusercontent.com, whose server (Azure Blob) answers "Connection: keep-alive".
// HTTPClient::end() leaves a keep-alive connection open, and HTTPClient::connect() reuses ANY still-connected client, so the firmware
// request ("Host: github.com", a different server) was written onto the old release-assets socket -> wrong HTTP code -> "update failed".
// Fix: every request gets its own fresh client and is closed (stop()) afterwards; no keep-alive reuse. Also: Wi-Fi power save off while
// updating, real error text, progress %, 3 automatic tries, and the screen/battery auto-sleep is blocked while an update runs.
static volatile bool ota_active = false;
static volatile int ota_pct = -1;
static int ota_target = 0;
static char ota_err[72];
static void ota_heap(char *o, size_t n) {
  snprintf(o, n, "RAM %uK (max %uK)", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
}
static void ota_progress_cb(int cur, int total) {
  if (total <= 0) return;
  int p = (int)((int64_t)cur * 100 / total);
  if (p != ota_pct) { ota_pct = p; snprintf(status_txt, sizeof status_txt, "Downloading v%d  %d%%", ota_target, p); }
}
// 0 = installed (restarts), 1 = up to date, 2 = failed (ota_err says why)
static int ota_once() {
  int remote = -1, code = 0, tl = 0; char eb[48] = "";
  {  // 1) version.txt with its own client; closed completely before the download starts
    WiFiClientSecure c; c.setCACert(GH_ROOT_CAS); c.setTimeout(15);
    HTTPClient h; h.setReuse(false); h.setConnectTimeout(10000); h.setTimeout(15000); h.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    if (!h.begin(c, String(OTA_BASE) + "/version.txt")) { snprintf(ota_err, sizeof ota_err, "Check failed: bad URL"); return 2; }
    code = h.GET();
    if (code == 200) remote = h.getString().toInt(); else if (code < 0) tl = c.lastError(eb, sizeof eb);
    h.end(); c.stop();
  }
  if (code != 200) { snprintf(ota_err, sizeof ota_err, "Check failed: %s (%d%s)", code < 0 ? HTTPClient::errorToString(code).c_str() : "HTTP", code, tl ? ", tls" : ""); if (tl) Serial.printf("[ota] tls error %d: %s\n", tl, eb); return 2; }
  if (remote <= FW_VERSION) return 1;
  ota_target = remote; ota_pct = -1;
  snprintf(status_txt, sizeof status_txt, "Downloading v%d...", remote);
  char hp[40]; ota_heap(hp, sizeof hp); Serial.printf("[ota] v%d -> v%d, %s, min free %uK\n", FW_VERSION, remote, hp, (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  WiFiClientSecure c; c.setCACert(GH_ROOT_CAS); c.setTimeout(30);   // 2) fresh client for the firmware (HTTPUpdate uses HTTP/1.0 + close)
  HTTPUpdate hu(30000);
  hu.rebootOnUpdate(false); hu.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS); hu.onProgress(ota_progress_cb);
  t_httpUpdate_return r = hu.update(c, String(OTA_BASE) + "/firmware.bin");
  if (r == HTTP_UPDATE_OK) {
    snprintf(status_txt, sizeof status_txt, "Installed v%d - restarting", remote); Serial.println("[ota] done, restarting");
    vTaskDelay(pdMS_TO_TICKS(1200)); ESP.restart(); return 0;
  }
  tl = c.lastError(eb, sizeof eb);
  snprintf(ota_err, sizeof ota_err, "%s (%d%s)", hu.getLastErrorString().c_str(), hu.getLastError(), tl ? ", tls" : "");
  if (hu.getLastError() == HTTP_UE_TOO_LESS_SPACE) snprintf(ota_err, sizeof ota_err, "Too big for this flash layout - USB flash merged.bin");   // v24: 6 MB image vs old 3 MB slot
  Serial.printf("[ota] update failed: %s tls=%d %s\n", ota_err, tl, eb);
  return 2;
}
static void ota_run() {
  ota_active = true;
  if (wn_wm) wn_portal_end("update");   // v29: setup portal (WebServer + DNS) is not needed once an update runs
  if (music_active()) { Serial.println("[ota] pausing music"); music_pause(); }   // v29: frees the audio task stack + buffers (~45 KB internal) before TLS
  { char hp[40]; ota_heap(hp, sizeof hp); Serial.printf("[ota] before TLS: %s, 8-bit largest %uK\n", hp, (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024)); }
  wifi_ps_type_t ps = WiFi.getSleep(); WiFi.setSleep(false);   // power save makes long downloads stall
  int res = 2;
  for (int a = 1; a <= 3 && res == 2; a++) {
    if (WiFi.status() != WL_CONNECTED) { snprintf(ota_err, sizeof ota_err, "No Wi-Fi"); }
    else { snprintf(status_txt, sizeof status_txt, a == 1 ? "Checking..." : "Checking... (try %d/3)", a); res = ota_once(); }
    if (res == 2 && a < 3) { snprintf(status_txt, sizeof status_txt, "%s - retry %d/3", ota_err, a + 1); vTaskDelay(pdMS_TO_TICKS(2500 * a)); }
  }
  WiFi.setSleep(ps);
  if (res == 1) snprintf(status_txt, sizeof status_txt, "Up to date (v%d)", FW_VERSION);
  else if (res == 2) { char hp[40]; ota_heap(hp, sizeof hp); snprintf(status_txt, sizeof status_txt, "%s, %d dBm, %s", ota_err, (int)WiFi.RSSI(), hp); }
  ota_active = false;
}

static void nu_service();   // notion_sync.h
static bool nu_fast();
static void fs_service();   // files_share.h
static bool fs_active();
static bool fs_hot();
static volatile bool pw_down = false, pw_net_parked = false;   // v64: power.h pw_sleep_now() asks net_task to park before Wi-Fi goes down
static void net_task(void *) {
  // v11: saved networks (strongest known first) -> WiFiManager portal "Puck-Setup" only as the fallback
  bool online = wn_boot("Puck-Setup", status_txt, sizeof status_txt);
  if (online) { wn_time_once(); snprintf(status_txt, sizeof status_txt, "%s", WiFi.localIP().toString().c_str()); }
  for (;;) {
    if (pw_down) { pw_net_parked = true; for (;;) vTaskDelay(pdMS_TO_TICKS(1000)); }   // v64: deep sleep coming, never touch Wi-Fi again
    if (wn_service()) snprintf(status_txt, sizeof status_txt, "%s", WiFi.localIP().toString().c_str());
    if (want_check) {
      want_check = false;
      if (rec.state != REC_IDLE) { snprintf(status_txt, sizeof status_txt, "stop recording first"); continue; }
      ota_run();
    }
    nu_service();   // Notion upload of pending recordings + key entry page
    fs_service();   // v28: file sharing page
    vTaskDelay(pdMS_TO_TICKS(fs_hot() ? 2 : fs_active() ? 25 : (nu_fast() || wn_wm) ? 10 : 200));   // v38: 2 ms while file sharing (was 10)   // fast while a web page (key entry or setup portal) is open
  }
}

static void fmt_dur(char *out, size_t n, uint32_t s) {
  if (s >= 3600) snprintf(out, n, "%luh%02lum", (unsigned long)(s / 3600), (unsigned long)((s % 3600) / 60));
  else snprintf(out, n, "%lum%02lus", (unsigned long)(s / 60), (unsigned long)(s % 60));
}

// ================= RTC (PCF85063 @0x51), local time MYT-8 =================
#define TZ_MYT "MYT-8"
#define RTC_ADDR 0x51
#define EPOCH_2026 1767225600UL
static uint8_t bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static int unbcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
static void ensure_tz() {
  const char *tz = getenv("TZ");
  if (!tz || strcmp(tz, TZ_MYT)) { setenv("TZ", TZ_MYT, 1); tzset(); }   // net_task's configTime(0,0) resets TZ; re-apply
}
static bool rtc_read_epoch(time_t *out) {
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x04);
  if (Wire.endTransmission(true)) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)7) != 7) return false;
  uint8_t r[7]; for (int i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return false;                    // oscillator-stop flag: time not trustworthy
  struct tm t = {};
  t.tm_sec = unbcd(r[0] & 0x7F); t.tm_min = unbcd(r[1] & 0x7F); t.tm_hour = unbcd(r[2] & 0x3F);
  t.tm_mday = unbcd(r[3] & 0x3F); t.tm_mon = unbcd(r[5] & 0x1F) - 1; t.tm_year = 100 + unbcd(r[6]);
  ensure_tz(); t.tm_isdst = 0;
  time_t e = mktime(&t);
  if (e < (time_t)EPOCH_2026) return false;
  *out = e; return true;
}
static void rtc_init_ctrl() {   // v20: same as Waveshare's demo: oscillator running, 24 h mode, 12.5 pF crystal load (keeps better time than the 7 pF default)
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x00); Wire.write(0x01); Wire.endTransmission(true);
}
static void rtc_write_epoch(time_t e) {
  ensure_tz();
  struct tm t; localtime_r(&e, &t);
  Wire.beginTransmission(RTC_ADDR); Wire.write(0x04);
  Wire.write(bcd(t.tm_sec)); Wire.write(bcd(t.tm_min)); Wire.write(bcd(t.tm_hour)); Wire.write(bcd(t.tm_mday));
  Wire.write(t.tm_wday & 7); Wire.write(bcd(t.tm_mon + 1)); Wire.write(bcd(t.tm_year % 100));
  Wire.endTransmission(true);
}
static const char *time_src = "none";
// v20: set date+time by hand (Settings > Date & time): local Kuala Lumpur time -> system clock and clock chip
static bool clock_set_local(int y, int mo, int d, int h, int mi) {
  ensure_tz();
  struct tm t = {}; t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = 0; t.tm_isdst = 0;
  time_t e = mktime(&t);
  if (e < (time_t)EPOCH_2026) return false;
  struct timeval tvv = { e, 0 }; settimeofday(&tvv, NULL);
  rtc_write_epoch(e); time_src = "set by hand";
  return true;
}
static volatile int fs_req = 0;      // v28 file sharing: UI -> net task, 1 start, 2 stop
static volatile bool fs_on = false;   // v28: sharing page is up (pauses the Notion uploader)
#include "power.h"   // v19: real battery level (BQ27220 gauge, 500 mAh profile), deep sleep, auto sleep
#include "notion_sync.h"   // v25: Notion upload (uses ota_active, g_bat, rec)
#include "files_share.h"   // v28: browser file sharing (music upload, downloads, deletes)

static void time_tick() {
  ensure_tz();
  time_t now = time(nullptr);
  if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED && now > (time_t)EPOCH_2026) {
    rtc_write_epoch(now); time_src = "Wi-Fi time";
  }
  char tb[16], db[40], sb[48];
  if (now > (time_t)EPOCH_2026) {
    struct tm t; localtime_r(&now, &t);
    strftime(tb, sizeof tb, "%H:%M", &t); strftime(db, sizeof db, "%a, %d %b %Y", &t);
    sb[0] = 0;   // v24: no clock-source text on the Clock page (time_src is still tracked)
  } else { strcpy(tb, "--:--"); strcpy(db, "Not set"); strcpy(sb, "Settings > Date & time"); }
  ui_set_text(lbl_clock, tb); ui_set_text(lbl_date, db); ui_set_text(lbl_tsrc, sb);   // v16: no redraw when unchanged
  { char bb[32]; bat_icon_text(bb, sizeof bb); ui_set_text(lbl_bat, bb);   // v19
    lv_obj_set_style_text_color(lbl_bat, lv_color_hex(g_bat.present && !g_bat.charging && g_bat.pct <= 15 ? C_RED : C_GREY), 0); }
}

static volatile bool plab_on = false;   // v58 power lab running (power_lab.h)
static void plab_build(lv_obj_t *parent); static void plab_refresh(); static void plab_closed(); static void el_line(char *o, size_t n); static void el_sleep(); static void el_tick(uint32_t now);
static void ps_now_text(char *o, size_t n);   // power_save.h (v55)
static void ps_hour_text(char *o, size_t n); static const char *ps_block_reason(); static void ps_cycle_poff(); static const char *ps_poff_text();   // v57
static void ps_cycle_screen();   // power_save.h (included after the game hub)
static const char *ps_screen_text();
static void ps_toggle_saver();   // v44
static const char *ps_saver_text();
#include "psx_ui.h"     // v60 Power saver details page
static int ps_psx_get(); static bool ps_master_on(); static bool ps_storm_on(); static void ps_toggle_psx(int bit);   // power_save.h (v60)
#include "settings_ui.h"
#include "games_hub.h"
#include "music_ui.h"   // v25
#include "screen_btn.h"
#include "power_lab.h"    // v58: power lab + energy log
#include "power_save.h"   // v30: screen dim/off timeout, CPU 80 MHz + Wi-Fi max modem sleep while off and idle

// v18 screen button (BOOT): long press = close whatever is open and go to the Clock page
static void btn_before_off() {}
// v19 deep sleep hooks (power.h): leave games (Sudoku saves on close) and stop any playback before everything is shut down
static void pw_before_sleep() {
  if (gh_cur >= 0) gh_teardown();
  if (talk_playing) talk_play_stop();   // Settings speaker/mic test
  music_pause();                        // v25: saves the track + position
  ps_touch_on();                        // v61: power.h sends the touch chip its deep-sleep command; an auto-sleeping chip would not hear it
  el_sleep();                           // v58: energy log: deep sleep starts now (mAh is measured at the next wake)
}
static bool pw_deep_extras() { extern bool ps_saver_on(); return ps_saver_on(); }   // v59: Power saver off = the v58 deep sleep
static bool pw_busy() { return plab_on || ota_active || nu_active || wn_portal_client() || fs_active() || sb_raw || sb_level || sb_pend; }   // v23: never auto-sleep during an update; v25: nor during a Notion upload; v30: nor while a phone is on the Puck-Setup hotspot (an unused hotspot no longer keeps the puck awake)
const char *rec_power_note() {   // v52: for the SD diagnostics (a card write can fail when the supply sags)
  static char b[40];
  if (!g_bat.ok || !g_bat.present) snprintf(b, sizeof b, "power: USB, no battery"); else snprintf(b, sizeof b, "power: %.2fV %+dmA %s", g_bat.mv / 1000.f, g_bat.ma, g_bat.charging ? "chg" : g_bat.usb ? "usb" : "batt");
  return b;
}
static void btn_home() {
  if (gh_cur >= 0) gh_teardown();                    // game (Sudoku saves on close)
  if (rd) rd_close();                                // recording detail (stops playback)
  sub_close();                                       // Settings sub-screen, Wi-Fi picker/keyboard, mic test
  mu_close_overlay();                                // v25: music track list / volume (music keeps playing)
  if (talk_playing) talk_play_stop();
  if (ru == RU_ERROR) ru_set(RU_READY);
  if (!lock_rec) lv_obj_set_tile_id(tv, PG_CLOCK, 0, LV_ANIM_OFF);   // a running recording keeps its page
}

// v48: small message on the top layer, gone after ~1.8 s (not clickable, so it never blocks a tap)
static lv_obj_t *toast_o = NULL;
static void ui_toast(const char *t, uint32_t col) {
  if (toast_o) { lv_obj_del(toast_o); toast_o = NULL; }
  toast_o = lv_label_create(lv_layer_top());
  lv_obj_set_style_text_font(toast_o, &lv_font_montserrat_16, 0); lv_obj_set_style_text_color(toast_o, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_bg_color(toast_o, lv_color_hex(col), 0); lv_obj_set_style_bg_opa(toast_o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(toast_o, 18, 0); lv_obj_set_style_pad_hor(toast_o, 16, 0); lv_obj_set_style_pad_ver(toast_o, 8, 0);
  lv_obj_set_style_max_width(toast_o, 240, 0); lv_label_set_long_mode(toast_o, LV_LABEL_LONG_WRAP); lv_obj_set_style_text_align(toast_o, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(toast_o, t); lv_obj_clear_flag(toast_o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(toast_o, LV_ALIGN_CENTER, 0, 96);   // inside the round panel's safe circle
  lv_timer_t *tm = lv_timer_create([](lv_timer_t *t) { if (toast_o) { lv_obj_del(toast_o); toast_o = NULL; } lv_timer_del(t); }, 1800, NULL);
  (void)tm;
}
// v48: BOOT double press = the recorder's own Record / Stop buttons (ru_start / the ru_stop_cb path), from any screen
static void btn_double() {
  bool was_off = sb_off;
  if (was_off) sb_screen(true);   // light up just long enough to show the result (screen_btn.h turns it off again)
  char m[96];
  if (rec.state == REC_RECORDING || rec.state == REC_PAUSED) {
    ru_saved_secs = rec.secs; rec_stop(); ru_set(RU_SAVING);
    ui_toast(LV_SYMBOL_STOP "  Recording stopped", 0x444444);
  } else if (rec.state == REC_FINALIZING || ru == RU_SAVING) {
    ui_toast("Still saving the last recording", 0x444444);
  } else {
    if (gh_cur >= 0 || rd || sub) btn_home();   // close a game / detail / settings screen first (same as a long press)
    if (ru != RU_READY) ru_set(RU_READY);       // from Saved / error: like the Retry button
    ru_start();
    if (rec.state == REC_RECORDING) ui_toast(LV_SYMBOL_AUDIO "  Recording started", 0xD0453B);
    else { snprintf(m, sizeof m, "Can't record: %s", rec.msg[0] ? rec.msg : "unknown error"); ui_toast(m, 0x444444); }   // the error page shows the details
  }
  lv_refr_now(NULL);
  if (was_off) sb_reoff_at = millis() + 2500;
}

static void build_ui() {
  ui_styles_init();
  lv_obj_t *scr = lv_scr_act();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
  lv_obj_set_style_text_color(scr, lv_color_hex(C_TEXT), 0);
  lv_obj_set_style_text_font(scr, &lv_font_montserrat_14, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  tv = lv_tileview_create(scr);
  lv_obj_set_size(tv, 360, 360); lv_obj_set_pos(tv, 0, 0);
  lv_obj_set_style_bg_color(tv, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(tv, LV_OPA_COVER, 0);
  lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);
  lv_obj_t *t0 = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT);
  lv_obj_t *t1 = lv_tileview_add_tile(tv, 1, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  lv_obj_t *tm = lv_tileview_add_tile(tv, PG_MUSIC, 0, LV_DIR_LEFT | LV_DIR_RIGHT);   // v25
  lv_obj_t *t2 = lv_tileview_add_tile(tv, PG_GAME, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  lv_obj_t *t3 = lv_tileview_add_tile(tv, PG_STATUS, 0, LV_DIR_LEFT);

  // ---------- page 0: recorder + recent recordings ----------
  ru_build(t0);

  // ---------- page 1: clock (home) ----------
  lbl_clock = ui_label(t1, &font_m48, C_TEXT, 260, "--:--");
  lv_obj_align(lbl_clock, LV_ALIGN_TOP_MID, 0, 122);
  lbl_date = ui_label(t1, &lv_font_montserrat_16, C_TEXT, 260, "");
  lv_obj_align(lbl_date, LV_ALIGN_TOP_MID, 0, 186);
  lbl_tsrc = ui_label(t1, &lv_font_montserrat_12, C_GREY, 240, "");
  lv_obj_align(lbl_tsrc, LV_ALIGN_TOP_MID, 0, 212);
  lbl_bat = ui_label(t1, &lv_font_montserrat_14, C_GREY, 160, "");   // v19: battery indicator
  lv_obj_align(lbl_bat, LV_ALIGN_TOP_MID, 0, 246);

  // ---------- page 2: Music (v25) ----------
  mu_build(tm);

  // ---------- page 3: Games hub ----------
  gh_build(t2);

  // ---------- page 4: settings (Android-style list) ----------
  settings_build(t3);
  lv_obj_set_tile_id(tv, PG_CLOCK, 0, LV_ANIM_OFF);   // v24: boot / deep-sleep wake lands on the Clock page (Recorder is one swipe right)

  // ---------- page dots ----------
  for (int i = 0; i < NPAGES; i++) {
    dots[i] = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(dots[i]);
    lv_obj_set_size(dots[i], 6, 6); lv_obj_set_style_radius(dots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dots[i], LV_OPA_COVER, 0);
    lv_obj_clear_flag(dots[i], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(dots[i], LV_ALIGN_TOP_MID, (2 * i - (NPAGES - 1)) * 7, 342);
  }
}

// v37: plain-LVGL boot message (no styles needed), drawn immediately
static void boot_splash(const char *l1, const char *l2) {
  lv_obj_t *sc = lv_scr_act(); lv_obj_clean(sc);
  lv_obj_set_style_bg_color(sc, lv_color_hex(0x000000), 0); lv_obj_set_style_bg_opa(sc, LV_OPA_COVER, 0);
  lv_obj_t *a = lv_label_create(sc); lv_obj_set_style_text_font(a, &lv_font_montserrat_20, 0); lv_obj_set_style_text_color(a, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(a, l1); lv_obj_align(a, LV_ALIGN_CENTER, 0, -16);
  lv_obj_t *b = lv_label_create(sc); lv_obj_set_style_text_font(b, &lv_font_montserrat_14, 0); lv_obj_set_style_text_color(b, lv_color_hex(0xAAAAAA), 0);
  lv_obj_set_width(b, 260); lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0); lv_label_set_text(b, l2); lv_obj_align(b, LV_ALIGN_CENTER, 0, 34);
  lv_refr_now(NULL);
}
void setup() {
  pw_boot();   // v19: release the pins the last deep sleep held (backlight etc.)
  rr_boot();   // v63: reset reason + uptime before it (RTC memory), toast + Settings > About "Last restart"
  Serial.begin(115200);
  rec_reserve_buffers();   // v32: recorder SD write block, before Wi-Fi / LVGL / audio fragment internal RAM (never freed)
  rec_sd_early_mount();    // v41: back to the v36 position (first thing, before Wi-Fi / display / LVGL): v37 moved it after them and the card then failed its write test
  wn_radio_init();   // v27: bring the Wi-Fi radio up first, before the UI/audio take internal RAM (net task then reuses it)
  I2C_Init(); Backlight_Init(); LCD_Init(); Lvgl_Init();
  boot_splash("Starting...", "");   // v37: something on screen before any slow storage work
  // v37: a freshly flashed puck (merged.bin) has an unformatted internal FAT partition; formatting 3.9 MB takes about a minute and used to
  // happen inside build_ui() (games hub save read) with nothing but a dark screen. Do it here, with a message.
  if (!FFat.begin(false)) { boot_splash("Preparing storage", "First start after flashing.\nThis takes about a minute."); FFat.begin(true); }
  pinMode(9, OUTPUT); digitalWrite(9, LOW);           // speaker amp off
  build_ui();
  music_init();      // v25: music volume / shuffle / repeat / last track from NVS
  ps_load();         // v30: screen timeout
  settings_load();   // volume, mic gain, brightness from NVS (before rec_init so the gain applies)
  nu_load();         // v40: Notion key/sync flags from NVS now; was only read once Wi-Fi had connected, so the key looked "not set" until then
  ensure_tz();
  rtc_init_ctrl();
  time_t e; if (rtc_read_epoch(&e)) { struct timeval tvv = { e, 0 }; settimeofday(&tvv, NULL); time_src = "clock chip"; }   // every boot incl. deep-sleep wake
  rec_init();
  sb_init();
  pw_load();
  bat_gauge_init(); bat_poll(); delay(30); bat_poll();   // v19: set the gauge to 500 mAh once if needed, first readings
  el_boot();   // v58: energy log (adds the deep sleep that just ended)
  { bool bo = esp_reset_reason() == ESP_RST_BROWNOUT;   // v61: flat battery at boot -> straight back to deep sleep (no Wi-Fi start, no brownout loop)
    if (lowbat_boot(g_bat.ok, g_bat.present, g_bat.charging, g_bat.usb, g_bat.mv_oc, PW_LOW_MV, bo)) pw_sleep_now(bo ? "brownout, battery low" : "battery low at boot", true, "Battery low - charge me"); }
  if (g_rst_show) ui_toast(g_rst_toast, g_rst_is_bad ? 0xD0453B : 0x444444);   // v63
  xTaskCreate(net_task, "net", 16384, NULL, 1, NULL);
}

void loop() {
  static char shown_net[96];
  static int last_page = -1;
  static uint32_t last_ui = 0, last_slow = 0, last_tk = 0;
  if (plab_on && digitalRead(0) == LOW) { plab_abort(); sb_armed = false; }   // v58: BOOT stops the power lab (the press is swallowed)
  plab_tick();
  rr_tick();   // v63
  sb_poll();   // v18 screen button
  uint32_t now = millis();
  int sx = lv_obj_get_scroll_x(tv);
  bool settled = sx % 360 == 0;
  ps_tick();   // v30
  ps_lv_periods();   // v60: calm LVGL periods, restored on the first touch
  pw_tick(sb_off, sb_off_t, settled, sub_kind == SET_BATTERY);   // v19: battery poll, sleep request, auto sleep, low battery
  ui_settled = settled;
  static bool want_slow = false;
  if (now - last_tk >= 33) {   // ~30 Hz: recorder state machine, settings sub-screens
    last_tk = now;
    ru_tick(now);
    sub_tick();
  }
  mu_tick(settled && !sb_off && (sx / 360 == PG_MUSIC), now);   // v25
  gh_tick(settled ? sx / 360 == PG_GAME : (sx / 360 == PG_GAME || (sx + 359) / 360 == PG_GAME));
  if (now - last_ui >= 100) {
    last_ui = now;
    if (!ota_lbl) shown_net[0] = 0;
    else if (ota_crash_pending) { ota_crash_pending = false; strcpy(shown_net, status_txt); lv_label_set_text(ota_lbl, g_cd_full); }   // v64: last crash details until the status changes
    else if (strcmp(shown_net, status_txt)) { strcpy(shown_net, status_txt); lv_label_set_text(ota_lbl, shown_net); }
    int page = (sx + 180) / 360; if (page < 0) page = 0; if (page > NPAGES - 1) page = NPAGES - 1;
    static int dots_page = -1;   // v15: restyle dots only when the page changes (was 5 invalidations every 100 ms)
    if (page != dots_page) { dots_page = page; for (int i = 0; i < NPAGES; i++) lv_obj_set_style_bg_color(dots[i], lv_color_hex(i == page ? C_TEXT : C_LINE), 0); }
    if (page != last_page) {
      last_page = page; want_slow = true;   // v16: page work runs once the swipe settles, not mid-swipe
      if (page == 0 && millis() - list_t > 300000) list_dirty = true;   // only re-read the SD folder if the list is stale
      if (page != 0 && rd) rd_close();
    }
  }
  if (now - last_slow >= 1000 || (want_slow && settled)) {   // 1 Hz: clock, status page
    last_slow = now;
    time_tick();
    if (settled) { want_slow = false; if (last_page == PG_STATUS) settings_summaries(); }
    sub_refresh();
  }
  if (!sb_off) Lvgl_Loop();   // v18: screen off -> no LVGL redraw and no touch reads
  {  // v13: log LVGL flush rate while a game is open (flushes/s, px/flush, avg flush ms)
    static uint32_t fps_t = 0, fc0 = 0, fp0 = 0, fu0 = 0;
    if (gh_cur >= 0 && now - fps_t >= 2000) {
      uint32_t c = lv_flush_cnt - fc0, p = lv_flush_px - fp0, u = lv_flush_us - fu0;
      Serial.printf("[perf] %.1f flush/s, %u px/s, flush %.2f ms avg, loop %lu ms\n", c * 1000.0f / (now - fps_t), (unsigned)(p * 1000.0f / (now - fps_t)), c ? u / 1000.0f / c : 0.0f, (unsigned long)(millis() - now));
      fc0 = lv_flush_cnt; fp0 = lv_flush_px; fu0 = lv_flush_us; fps_t = now;
    } else if (gh_cur < 0) fps_t = now;
  }
  if (!ps_light_sleep())   // v59: light sleep when the screen is off and everything is idle
  vTaskDelay(pdMS_TO_TICKS(sb_off ? 20 : (gh_cur >= 0 && !gh_light() ? 1 : (ps_quiet_now ? (psx(PSX_CALM) && !lv_anim_count_running() ? 20 : 10) : 5))));   // v60: 20 ms on a calm static face   // v55: screen off 20 ms (BOOT debounce is 30), untouched + idle 10 ms   // v51: the pet is a calm game
}
