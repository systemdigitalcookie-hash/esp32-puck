// v58 Power lab + energy log (Settings > Battery > Power lab).
//  Power lab: steps through power states by itself and averages the BQ27220's measured Current() (0x0C, 1 s updates, 10 mOhm shunt) for each.
//   Needs battery power (USB would feed the board instead). ~2.5 min. BOOT aborts. The screen goes dark for the screen-off steps.
//   Caveat: below the gauge's Sleep Current (10 mA) it may switch to SLEEP mode and update only every 20 s, and its offset is ~1 mA,
//   so values under ~2 mA are shown as "<2".
//  Energy log: since the last unplug, time and mAh per state (screen on / screen off awake / deep sleep), kept in NVS so deep sleep
//   (a reboot) does not lose it. Deep sleep mAh = gauge RemainingCapacity before sleep - after wake (1 mAh resolution).
// Layout = storage_ui.h geometry (scroll area 236x202 at 62,64 + 108x40 button with 4 px ext. click at y 273), checked by tests/sim.
#pragma once
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "power_logic.h"

// ---------------- energy log ----------------
struct ELog { uint32_t magic, t0; uint16_t rem0, sl_rem; uint32_t sec[3]; float mah[3]; uint32_t sl_epoch; uint8_t sl, pend; };
static ELog el; static bool el_loaded = false; static uint32_t el_ms[3] = {0, 0, 0}, el_last = 0, el_saved = 0;
static const char *EL_NAME[3] = {"screen on", "off, awake", "deep sleep"};
static void el_save() { Preferences p; if (p.begin("elog", false)) { p.putBytes("e", &el, sizeof el); p.end(); } el_saved = millis(); }
static void el_reset() { uint16_t r = g_bat.rem_mah; memset(&el, 0, sizeof el); el.magic = 0xE10C0058; el.t0 = (uint32_t)time(nullptr); el.rem0 = r; Serial.println("[elog] reset (unplugged)"); el_save(); }
static bool el_on_batt() { return g_bat.ok && g_bat.present && !g_bat.charging && !g_bat.usb; }
static void el_boot() {   // setup(), after bat_poll()
  Preferences p; if (p.begin("elog", true)) { if (p.getBytes("e", &el, sizeof el) != sizeof el || el.magic != 0xE10C0058) memset(&el, 0, sizeof el); p.end(); }
  el_loaded = true;
  if (el.magic != 0xE10C0058) { el.magic = 0xE10C0058; el.pend = 1; }
  uint32_t now = (uint32_t)time(nullptr);
  if (el.sl) {
    el.sl = 0;
    if (now > EPOCH_2026 && el.sl_epoch > EPOCH_2026 && now > el.sl_epoch && now - el.sl_epoch < 40UL * 86400 && g_bat.ok) {
      uint32_t dt = now - el.sl_epoch; int d = (int)el.sl_rem - (int)g_bat.rem_mah; if (d < 0) d = 0;
      el.sec[2] += dt; el.mah[2] += d;
      Serial.printf("[elog] deep sleep %lu s, %d mAh (%.2f mA avg)\n", (unsigned long)dt, d, dt ? d * 3600.0f / dt : 0.0f);
    }
    el_save();
  }
}
static void el_sleep() {  // just before deep sleep
  if (!el_loaded) return;
  el.sl = el_on_batt() ? 1 : 0; el.sl_epoch = (uint32_t)time(nullptr); el.sl_rem = g_bat.rem_mah; el_save();
}
static void el_tick(uint32_t now) {   // ~4 Hz from ps_tick
  if (!el_loaded) return;
  uint32_t dt = ps_dt(el_last, now); el_last = now;   // v60: 10 s cap (light sleep slices are > 2 s)
  if (!g_bat.ok || !g_bat.present) return;
  if (!el_on_batt()) { el.pend = 1; return; }
  if (el.pend) el_reset();
  int s = sb_off ? 1 : 0;
  el_ms[s] += dt; if (el_ms[s] >= 1000) { el.sec[s] += el_ms[s] / 1000; el_ms[s] %= 1000; }
  if (g_bat.ma < 0) el.mah[s] += (float)(-g_bat.ma) * dt / 3600000.0f;
  if (now - el_saved > 600000) el_save();
}
static float el_total_h() { return (el.sec[0] + el.sec[1] + el.sec[2]) / 3600.0f; }
static float el_total_mah() { return el.mah[0] + el.mah[1] + el.mah[2]; }
static void el_line(char *o, size_t n) {   // one line for the Battery page
  float h = el_total_h(), m = el_total_mah();
  if (!el_loaded || h < 0.05f) { snprintf(o, n, "Since unplug: collecting..."); return; }
  if (h >= 0.5f && m > 0.5f && g_bat.rem_mah) snprintf(o, n, "Unplug %.1fh: %.0f mAh, ~%.0fh left", h, m, g_bat.rem_mah / (m / h));
  else snprintf(o, n, "Since unplug %.1f h: %.0f mAh", h, m);
}
static void el_text(char *o, size_t n) {
  float h = el_total_h(), m = el_total_mah(); int k = snprintf(o, n, "Since unplug %.1f h: %.0f mAh (%.1f mA avg)\n", h, m, h > 0.01f ? m / h : 0.0f);
  for (int i = 0; i < 3 && k < (int)n; i++) { float hh = el.sec[i] / 3600.0f; k += snprintf(o + k, n - k, " %s %.1f h, %.0f mAh%s", EL_NAME[i], hh, el.mah[i], i < 2 ? "\n" : ""); if (i == 2 && hh > 0.2f && k < (int)n) k += snprintf(o + k, n - k, " (%.2f mA)", el.mah[2] / hh); }
  if (k < (int)n && h >= 0.5f && m > 0.5f && g_bat.rem_mah) snprintf(o + k, n - k, "\n%u mAh left: ~%.0f h at this rate", g_bat.rem_mah, g_bat.rem_mah / (m / h));
}

// ---------------- power lab ----------------
enum { PL_IDLE = 0, PL_RUN, PL_DONE };
struct PlStep { const char *name; int bright; int cpu; int scr; int wifi; int lsleep; };   // bright -1 = user's; scr 0 off; wifi 1 on, 0 off
static const PlStep PL_STEPS[] = {
  {"Screen 100%", 100, 160, 1, 1, 0}, {"Screen 50%", 50, 160, 1, 1, 0}, {"Screen 10%", 10, 160, 1, 1, 0}, {"Screen min", 1, 160, 1, 1, 0},
  {"Calm 80 MHz", -1, 80, 1, 1, 0}, {"Busy 240 MHz", -1, 240, 1, 1, 0},
  {"Off, Wi-Fi on", 0, 80, 0, 1, 0}, {"Off, Wi-Fi off", 0, 80, 0, 0, 0}, {"Light sleep", 0, 80, 0, 0, 1},
};
#define PL_N (int)(sizeof PL_STEPS / sizeof PL_STEPS[0])
#define PL_SETTLE_MS 5000
#define PL_MEAS_MS 11000
static int pl_state = PL_IDLE, pl_i = 0, pl_n = 0; static float pl_sum = 0, pl_res[16]; static int pl_cnt[16];
static uint32_t pl_t0 = 0, pl_rd_t = 0; static bool pl_wifi_was = false; static char pl_msg[48] = "";
static lv_obj_t *pl_sc = NULL, *pl_lbl = NULL, *pl_btn_l = NULL;
static void plab_apply(int i) {
  const PlStep &s = PL_STEPS[i];
  if (s.scr) { if (sb_off) sb_screen(true); Set_Backlight_Pos(s.bright < 0 ? g_bright : s.bright); }
  else if (!sb_off) sb_screen(false);
  setCpuFrequencyMhz(s.cpu);
  if (!s.wifi && WiFi.getMode() != WIFI_OFF) { WiFi.disconnect(false); WiFi.mode(WIFI_OFF); }
  else if (s.wifi && WiFi.status() == WL_CONNECTED) WiFi.setSleep(WIFI_PS_MAX_MODEM);
  pl_t0 = millis(); pl_sum = 0; pl_n = 0; pl_rd_t = 0;
  Serial.printf("[lab] step %d/%d %s\n", i + 1, PL_N, s.name);
}
static void plab_finish(bool aborted) {
  plab_on = false; pl_state = PL_DONE;
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL); gpio_wakeup_disable(GPIO_NUM_0); gpio_set_intr_type(GPIO_NUM_0, GPIO_INTR_DISABLE); gpio_intr_disable(GPIO_NUM_0);   // v63
  if (sb_off) sb_screen(true);
  Set_Backlight_Pos(g_bright);
  if (WiFi.getMode() == WIFI_OFF && pl_wifi_was) { WiFi.mode(WIFI_STA); wn_kick = true; }
  snprintf(pl_msg, sizeof pl_msg, aborted ? "Stopped (BOOT pressed)" : "Done - screenshot this");
  Serial.printf("[lab] %s\n", pl_msg);
  for (int i = 0; i < PL_N; i++) if (pl_cnt[i]) Serial.printf("[lab] %-15s %6.1f mA\n", PL_STEPS[i].name, pl_res[i]);
}
static void plab_start() {
  if (plab_on) return;
  if (!g_bat.ok || !g_bat.present) { snprintf(pl_msg, sizeof pl_msg, "No battery reading"); return; }
  if (g_bat.charging || g_bat.usb) { snprintf(pl_msg, sizeof pl_msg, "Unplug USB first"); return; }
  if (!pw_idle_ok()) { snprintf(pl_msg, sizeof pl_msg, "Stop music/recording first"); return; }
  memset(pl_cnt, 0, sizeof pl_cnt); pl_wifi_was = WiFi.status() == WL_CONNECTED;
  plab_on = true; pl_state = PL_RUN; pl_i = 0; pl_msg[0] = 0; plab_apply(0);
}
static void plab_abort() { if (plab_on) plab_finish(true); }
static int16_t pl_read_ma() { uint16_t v; return bq_rd16(0x0C, &v) ? (int16_t)v : 0; }
static void plab_tick() {   // every loop() while running
  if (!plab_on) return;
  uint32_t now = millis();
  const PlStep &s = PL_STEPS[pl_i];
  if (s.lsleep && now - pl_t0 >= 1500) {   // manual light sleep in 1 s slices (timer), BOOT (GPIO0 low) wakes at once
    esp_sleep_enable_timer_wakeup(1000000); gpio_wakeup_enable(GPIO_NUM_0, GPIO_INTR_LOW_LEVEL); esp_sleep_enable_gpio_wakeup();
    Serial.flush(); esp_light_sleep_start();
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO || digitalRead(0) == LOW) { plab_abort(); return; }
    now = millis();
  }
  if (now - pl_t0 >= PL_SETTLE_MS && now - pl_rd_t >= 1000) { pl_rd_t = now; int16_t m = pl_read_ma(); if (m < 0) { pl_sum += -m; pl_n++; } else if (m == 0) pl_n++; }
  if (now - pl_t0 >= PL_SETTLE_MS + PL_MEAS_MS) {
    pl_res[pl_i] = pl_n ? pl_sum / pl_n : 0; pl_cnt[pl_i] = pl_n;
    if (++pl_i >= PL_N) { plab_finish(false); return; }
    plab_apply(pl_i);
  }
}
static void plab_text(char *o, size_t n) {
  int k = 0;
  if (pl_state == PL_RUN) k += snprintf(o + k, n - k, "Running %d/%d: %s\nBOOT stops. Screen goes dark for steps 7-9.\n", pl_i + 1, PL_N, PL_STEPS[pl_i].name);
  else if (pl_msg[0]) k += snprintf(o + k, n - k, "%s\n", pl_msg);
  else k += snprintf(o + k, n - k, "Unplug USB, press Run (~2.5 min).\n");
  for (int i = 0; i < PL_N && k < (int)n; i++) {
    if (!pl_cnt[i]) { if (pl_state != PL_IDLE) k += snprintf(o + k, n - k, "%-14s  -\n", PL_STEPS[i].name); continue; }
    if (pl_res[i] < 2.0f) k += snprintf(o + k, n - k, "%s: <2 mA\n", PL_STEPS[i].name);
    else k += snprintf(o + k, n - k, "%s: %.0f mA (%.1f h)\n", PL_STEPS[i].name, pl_res[i], g_bat.full_mah ? g_bat.full_mah / pl_res[i] : 500.0f / pl_res[i]);
  }
  if (k < (int)n) { char t[260]; el_text(t, sizeof t); k += snprintf(o + k, n - k, "\n%s\n", t); }
  uint16_t des = 0, full = 0, soh = 0, cyc = 0; bq_rd16(0x3C, &des); bq_rd16(0x12, &full); bq_rd16(0x2E, &soh); bq_rd16(0x2A, &cyc);
  if (k < (int)n) snprintf(o + k, n - k, "\nGauge: design %u mAh, full %u mAh, health %u%%, cycles %u. Charger ETA6098 set to ~2 A (82k), the pack limits it.", des, full, soh & 0xFF, cyc);
}
static void plab_btn_cb(lv_event_t *e) { if (plab_on) plab_abort(); else plab_start(); }
static void plab_build(lv_obj_t *parent) {
  lv_obj_t *sc = lv_obj_create(parent); lv_obj_remove_style_all(sc); pl_sc = sc;
  lv_obj_set_size(sc, 236, 202); lv_obj_set_pos(sc, 62, 64);
  lv_obj_set_scroll_dir(sc, LV_DIR_VER); lv_obj_set_scrollbar_mode(sc, LV_SCROLLBAR_MODE_AUTO); lv_obj_set_style_pad_bottom(sc, 24, 0);
  pl_lbl = ui_label(sc, &lv_font_montserrat_12, C_TEXT, 220, ""); lv_label_set_long_mode(pl_lbl, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(pl_lbl, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(pl_lbl, 4, 4);
  lv_obj_t *t = ui_btn(parent, 108, 40, plab_on ? "Stop" : "Run lab", &pl_btn_l); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 273); lv_obj_set_ext_click_area(t, 4);
  lv_obj_add_event_cb(t, plab_btn_cb, LV_EVENT_CLICKED, NULL);
}
static void plab_refresh() {
  if (!pl_lbl) return;
  static char b[1100]; plab_text(b, sizeof b); ui_set_text(pl_lbl, b);
  if (pl_btn_l) ui_set_text(pl_btn_l, plab_on ? "Stop" : "Run lab");
}
static void plab_closed() { pl_sc = pl_lbl = pl_btn_l = NULL; }
