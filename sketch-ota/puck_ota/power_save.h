// v30 power saving, all in one place (power.h is shared with Li Li's repo; v44 touched it only for the battery %/coulomb count).
//  - screen: dims at half of the timeout, turns off at the timeout (never while recording, an update running, or on USB/charger power);
//    once off, power.h's auto deep sleep (30 s by default) takes over; a tap wakes a screen that is off but not yet asleep (v44, screen_btn.h)
//  - v44 Power saver (Settings > Battery, on by default): the CPU runs at 160 MHz instead of 240 unless something heavy is going on
//    (game, music, recording, playback, update, upload, file sharing), and drops to 80 MHz with Wi-Fi max modem sleep when the screen is dimmed or off
//    and nothing is busy. Automatic light sleep / DFS (esp_pm_configure) is NOT available: the Arduino core 3.2.0 libs are built without CONFIG_PM_ENABLE.
//  - v44: the audio codecs (ES8311 DAC, ES7210 mic ADC) are put into power-down 3 s after the last sound/recording (they were left configured, with mic bias on)
//  - v44: one serial line every 30 s with voltage, current, gauge %, our own mAh count, CPU, backlight and Wi-Fi state (for measuring)
//  - audio (recorder, playback, music), updates, uploads, file sharing and a phone on the setup hotspot count as busy (pw_idle_ok)
// Needs: screen_btn.h (sb_off, sb_screen), power.h (g_bat, pw_idle_ok), settings_ui.h globals (g_bright, gh_cur), wifi_net.h.
#pragma once
#include "esp_sleep.h"
#include "esp_wifi.h"
#include "driver/gpio.h"
#include "power_logic.h"
static uint32_t g_scr_ms = 60000;   // screen auto-off; 0 = never
static uint32_t g_off_ms = 3600000;   // v57: idle power-off (deep sleep, BOOT wakes) after this long without a real interaction; 0 = never; never on USB / charger
static bool g_saver = true;         // v44 Power saver
static int g_psx = PSX_ALL;          // v60: Power saver details (power_logic.h PSX_*), NVS "psx"
static bool psx(int bit) { return g_saver && (g_psx & bit); }
bool ps_saver_on() { return psx(PSX_DEEP); }   // v60: deep-sleep pin parking + VDD_SPI off (power.h pw_deep_extras)
static bool ps_dimmed = false, ps_low = false;
static uint32_t ps_real_t = 0;       // v57: millis() of the last REAL interaction (a tap that only woke the screen does not count)
static bool ps_wifi_parked = false;  // v57: Wi-Fi radio switched off after the screen was off for a few minutes (no deep sleep yet)
static bool ps_quiet_now = false;   // v55: screen on but untouched and nothing busy -> 80 MHz, max Wi-Fi sleep, slower loop
static WsGuard ps_ws = {};            // v60 wake-storm guard (power_logic.h)
static int ps_wps = -1;             // Wi-Fi power-save mode we set: 1 normal modem sleep, 2 max
// v61: CST816 power mode (power_logic.h TP_*). TP_NORMAL = what Touch_Init() set (auto sleep off).
static int ps_tp = TP_NORMAL;
static uint32_t ps_wk_boot = 0, ps_wk_tap = 0, ps_wk_tmr = 0;   // v62: light-sleep wakes by BOOT / tap / timer (in the [pwr] log)
static void ps_touch_set(int m) {
  if (m == ps_tp) return;
  if (m == TP_NORMAL) {
    CST816_AutoSleep(true);   // reset (wakes it from auto/deep sleep) + DisAutoSleep, exactly like Touch_Init
    // v62: make sure the chip really took "auto sleep off" (else it naps and LVGL's polled reads fail -> taps lost): read back, retry once slower
    uint8_t v = 0; bool ok = false;
    Wire.beginTransmission(CST816_ADDR); Wire.write(CST816_REG_DisAutoSleep);
    if (Wire.endTransmission(true) == 0 && Wire.requestFrom((uint8_t)CST816_ADDR, (uint8_t)1) == 1) { v = Wire.read(); ok = v != 0; }
    if (!ok) { vTaskDelay(pdMS_TO_TICKS(100)); CST816_AutoSleep(true); Serial.printf("[power] touch chip did not confirm normal mode (0x%02x), retried\n", v); }
  }
  else {
    if (ps_tp != TP_NORMAL) CST816_Touch_Reset();   // an auto-sleeping chip may not answer I2C: reset first
    uint8_t v = m == TP_AUTO ? 0 : 3;
    Wire.beginTransmission(CST816_ADDR); Wire.write(m == TP_AUTO ? CST816_REG_DisAutoSleep : 0xA5); Wire.write(v); Wire.endTransmission(true);
  }
  Serial.printf("[power] touch chip %s\n", m == TP_NORMAL ? "normal" : m == TP_AUTO ? "auto sleep (tap wakes)" : "deep sleep");
  ps_tp = m;
}
static void ps_touch_on() { ps_touch_set(TP_NORMAL); }   // screen_btn.h sb_screen(true), before LVGL reads touch again; pw_before_sleep
static void ps_clock_resync();
static void ps_load() { Preferences p; if (p.begin("puck", true)) { g_scr_ms = (uint32_t)p.getInt("scr", 60000); g_saver = p.getInt("saver", 1) != 0; g_off_ms = (uint32_t)p.getInt("poff", 3600000); g_psx = p.getInt("psx", PSX_ALL) & PSX_ALL; p.end(); } wn_listen = psx(PSX_RADIO) ? 6 : 0; }
static void ps_cycle_screen() {     // 30 s -> 1 min -> 2 min -> 5 min -> never
  g_scr_ms = g_scr_ms == 30000 ? 60000 : g_scr_ms == 60000 ? 120000 : g_scr_ms == 120000 ? 300000 : g_scr_ms == 300000 ? 0 : 30000;
  Preferences p; if (p.begin("puck", false)) { p.putInt("scr", (int)g_scr_ms); p.end(); }
}
static void ps_cycle_poff() {      // 1 h -> 2 h -> never -> 15 min -> 30 min -> 1 h
  g_off_ms = g_off_ms == 3600000 ? 7200000 : g_off_ms == 7200000 ? 0 : g_off_ms == 0 ? 900000 : g_off_ms == 900000 ? 1800000 : 3600000;
  Preferences p; if (p.begin("puck", false)) { p.putInt("poff", (int)g_off_ms); p.end(); }
}
static const char *ps_poff_text() { return g_off_ms == 900000 ? "Off 15 m" : g_off_ms == 1800000 ? "Off 30 m" : g_off_ms == 3600000 ? "Off 1 h" : g_off_ms == 7200000 ? "Off 2 h" : "Never off"; }
static void ps_toggle_saver() { g_saver = !g_saver; Preferences p; if (p.begin("puck", false)) { p.putInt("saver", g_saver ? 1 : 0); p.end(); } }
static void ps_toggle_psx(int bit) { g_psx ^= bit; Preferences p; if (p.begin("puck", false)) { p.putInt("psx", g_psx); p.end(); } }
static int ps_psx_get() { return g_psx; }
static bool ps_master_on() { return g_saver; }
static bool ps_storm_on() { return ps_ws.tripped; }
static const char *ps_saver_text() { return g_saver ? "Saver: on" : "Saver: off"; }
static const char *ps_screen_text() { return g_scr_ms == 30000 ? "Off in 30 s" : g_scr_ms == 60000 ? "Off in 1 min" : g_scr_ms == 120000 ? "Off in 2 min" : g_scr_ms == 300000 ? "Off in 5 min" : "Never off"; }
static bool ps_screen_hold_usb() { return g_bat.ok && (!g_bat.present || g_bat.charging || g_bat.full || g_bat.usb); }
static bool ps_screen_hold() {      // keep the screen on
  if (rec.state != REC_IDLE || ota_active) return true;
  if (g_bat.ok && (!g_bat.present || g_bat.charging || g_bat.full || g_bat.usb)) return true;   // USB / charger: no need to save the battery
  return false;
}
static int ps_dim_pos() { return max(1, g_bright / 3); }   // v55: the dim step (half the timeout) is a third of the brightness (was a half)
static bool ps_heavy() {            // work that needs the full 240 MHz
  return (gh_cur >= 0 && !gh_light()) || music_active() || rec.state != REC_IDLE || rec_playing || talk_playing || ota_active || nu_active || fs_hot() || wn_wm_on();
}
static int ps_cpu_for(bool idle_all, bool quiet) {   // quiet: screen dimmed/off and nothing busy
  if (!g_saver) return idle_all ? 80 : 240;           // saver off: the v30 behaviour
  if (quiet) return 80;
  return ps_heavy() ? 240 : 160;
}
// v57: what stops the puck from going back to deep sleep (pw_idle_ok / pw_busy), "" when nothing does. Shown in Settings > Battery and in the [pwr] log.
static const char *ps_block_reason() {
  if (rec.state != REC_IDLE) return "recording";
  if (music_active()) return "music";
  if (rec_playing || talk_playing) return "playback";
  if (ota_active) return "update";
  if (nu_active) return "Notion upload";
  if (wn_portal_client()) return "Wi-Fi setup phone";
  if (fs_active()) return "file sharing";
  if (!strncmp(status_txt, "Updating", 8) || !strncmp(status_txt, "Checking", 8)) return "update check";
  if (music_scanning()) return "music scan";
  return "";
}
// v57: last-hour statistics: twelve 5-minute bins (RAM: they restart after a deep sleep, which is a reboot)
struct PsBin { uint32_t id; uint32_t t0; float mah0; uint32_t scr, mus, rec, fast; };
static PsBin ps_bins[12]; static uint32_t ps_stat_t = 0;
static void ps_stats_tick(uint32_t now) {
  uint32_t id = now / 300000 + 1, dt = ps_dt(ps_stat_t, now); ps_stat_t = now;
  PsBin *b = &ps_bins[id % 12];
  if (b->id != id) { memset(b, 0, sizeof *b); b->id = id; b->t0 = now; b->mah0 = g_bat_used_mah; }
  if (!sb_off) b->scr += dt;
  if (music_active()) b->mus += dt;
  if (rec.state != REC_IDLE) b->rec += dt;
  if (getCpuFrequencyMhz() >= 240) b->fast += dt;
}
static void ps_hour_text(char *o, size_t n) {   // 2 lines
  uint32_t now = millis(), id = now / 300000 + 1; const PsBin *old = NULL; uint32_t scr = 0, mus = 0, rc = 0;
  for (int i = 0; i < 12; i++) { const PsBin &b = ps_bins[i]; if (!b.id || b.id + 11 < id || b.id > id) continue; scr += b.scr; mus += b.mus; rc += b.rec; if (!old || b.id < old->id) old = &b; }
  uint32_t el = old ? now - old->t0 : 0;
  if (!g_bat.ok || !g_bat.present || el < 300000) { snprintf(o, n, "Last hour: collecting...\nscr %um music %um rec %um", (unsigned)(scr / 60000), (unsigned)(mus / 60000), (unsigned)(rc / 60000)); return; }
  float ma = (g_bat_used_mah - old->mah0) * 3600000.0f / el; if (ma < 0) ma = 0;
  snprintf(o, n, "%um: %.0f mA avg (%.1f%%/h)\nscr %um music %um rec %um", (unsigned)(el / 60000), ma, ma / 5.0f, (unsigned)(scr / 60000), (unsigned)(mus / 60000), (unsigned)(rc / 60000));
}
// v55: one line for Settings > Battery: what is running right now (CPU, Wi-Fi sleep mode, screen, audio/recording)
static void ps_now_text(char *o, size_t n) {
  const char *w = WiFi.status() != WL_CONNECTED ? "Wi-Fi off-line" : (int)WiFi.getSleep() == 0 ? "Wi-Fi awake" : (int)WiFi.getSleep() == 1 ? "Wi-Fi sleep min" : "Wi-Fi sleep max";
  snprintf(o, n, "Now: %u MHz, %s, screen %s%s%s", (unsigned)getCpuFrequencyMhz(), w, sb_off ? "off" : (ps_dimmed ? "dim" : "on"),
           music_active() ? ", music" : "", rec.state != REC_IDLE ? ", rec" : "");
}
static void ps_log() {
  static uint32_t t = 0; uint32_t now = millis();
  if (now - t < 30000) return; t = now;
  if (!g_bat.ok) { Serial.println("[pwr] gauge not responding"); return; }
  Serial.printf("[pwr] t=%lus %.3fV (oc %.3fV) %+dmA avg %+dmA | gauge %d%% shown %d%% volt %d%% rem %d/%d mAh | used %.1f mAh in %lu min (%.0f mA avg) | cpu %u bl %d%s scr %s wifi %s ps%d | %s | blocks sleep: %s | idle %lus | ls wakes boot/tap/timer %lu/%lu/%lu\n",
    (unsigned long)(now / 1000), g_bat.mv / 1000.f, g_bat.mv_oc / 1000.f, g_bat.ma, g_bat.avg_ma, g_bat.gauge_pct, g_bat.pct, g_bat.volt_pct, g_bat.rem_mah, g_bat.full_mah,
    g_bat_used_mah, (unsigned long)(g_bat_dis_ms / 60000), g_bat_dis_ms > 5000 ? g_bat_used_mah * 3600000.0f / g_bat_dis_ms : 0.0f,
    (unsigned)getCpuFrequencyMhz(), sb_off ? 0 : (ps_dimmed ? ps_dim_pos() : g_bright), ps_dimmed ? " (dim)" : "", sb_off ? "off" : "on",
    WiFi.status() == WL_CONNECTED ? "up" : "down", (int)WiFi.getSleep(), g_bat.charging ? "charging" : (g_bat.usb ? "usb" : "battery"), ps_block_reason()[0] ? ps_block_reason() : "nothing", (unsigned long)((millis() - ps_real_t) / 1000), (unsigned long)ps_wk_boot, (unsigned long)ps_wk_tap, (unsigned long)ps_wk_tmr);
}
static void ps_codecs_idle_tick(bool audio_busy) {   // power the codecs down 3 s after the last audio
  static uint32_t idle_since = 0; static bool up = false;
  uint32_t now = millis();
  if (audio_busy) { up = true; idle_since = now; return; }
  if (up && now - idle_since > 3000) { up = false; pw_codecs_down(); Serial.println("[power] audio codecs down"); }
}
static void ps_tick() {
  static uint32_t last = 0; uint32_t now = millis();
  if (now - last < 250) return; last = now;
  bool dim_quiet = false;
  { uint32_t act = now - lv_disp_get_inactive_time(NULL);   // v57: last touch / button press; a tap-wake itself is not a real interaction (ghost touches on a desk must not keep the puck awake)
    if (!(sb_tw_t && (int32_t)(act - sb_tw_t) < 700) && (int32_t)(act - ps_real_t) > 0) { ps_real_t = act; if (sb_tw_t) sb_ghost = 0; if (ps_ws.tripped) { ws_reset(ps_ws); Serial.println("[power] real use: tap-wake guard reset"); } }
    ps_stats_tick(now); el_tick(now); }
  if (plab_on) return;   // v58: the power lab sets screen / CPU / Wi-Fi itself
  if (!sb_off) ps_clock_resync();   // v61
  if (!sb_off && sb_tw_t && (int32_t)(ps_real_t - sb_tw_t) < 0 && now - sb_tw_t > 15000 && !ps_screen_hold()) {   // woken by a tap, nobody touched it again: back to sleep after 15 s, not the full timeout
    sb_ghost++; sb_tw_t = 0; ps_dimmed = false; Serial.printf("[power] tap-wake with no follow-up (%d), screen off\n", (int)sb_ghost);
    sb_screen(false); sb_tapwake = sb_ghost < 3 && !ps_ws.tripped;   // three in a row: stop tap-wake until BOOT is pressed, so deep sleep can proceed
  }
  if (!sb_off) {
    uint32_t lim = g_scr_ms ? (gh_cur >= 0 && !gh_light() ? g_scr_ms * 3 : g_scr_ms) : 0;   // a game gets 3x (long thinking in chess); v51: not the pet (gh_light)
    uint32_t idle = lv_disp_get_inactive_time(NULL);
    if (!lim || ps_screen_hold() || idle < lim / 2) {
      if (ps_dimmed) { ps_dimmed = false; Set_Backlight_Pos(g_bright); }
    } else if (idle < lim) {
      if (!ps_dimmed) { ps_dimmed = true; Set_Backlight_Pos(ps_dim_pos()); }
      dim_quiet = pw_idle_ok();
    } else { ps_dimmed = false; Serial.println("[power] screen auto-off"); sb_screen(false); sb_tapwake = sb_ghost < 3 && !ps_ws.tripped; sb_tw_t = 0; }
  } else ps_dimmed = false;
  bool idle_all = sb_off && pw_idle_ok();
  // v55: screen on, nobody touching it for 10 s, nothing running -> already "quiet" (was only after half the screen timeout, i.e. 30 s+)
  bool calm = !sb_off && g_saver && !ps_screen_hold_usb() && pw_idle_ok() && !ps_heavy() && lv_disp_get_inactive_time(NULL) >= 10000;
  bool quiet = idle_all || dim_quiet || calm;
  ps_quiet_now = quiet;
  // v57: idle power-off. Deep sleep (BOOT wakes it: a reboot to the home face) after g_off_ms with no real interaction, whatever is keeping the puck awake
  // (music left playing, a stuck state, "Auto: off") - but not on USB / charger, while recording, updating or uploading.
  static bool off_req = false;
  if (poff_due(g_off_ms, now, ps_real_t, g_bat.ok && g_bat.present, ps_screen_hold_usb(), rec.state != REC_IDLE, ota_active, nu_active, fs_active(), off_req)) {
    off_req = true; Serial.printf("[power] idle %lu min with nothing touched: power off (deep sleep, BOOT wakes), blocked sleep by: %s\n", (unsigned long)(g_off_ms / 60000), ps_block_reason()[0] ? ps_block_reason() : "nothing");
    pw_request_sleep("idle power-off");   // pw_tick() shows "Sleeping" when the screen is on, stops music, saves state, powers everything down
  }
  // v57: screen off for 3 min and nothing running (deep sleep is later / off): switch the Wi-Fi radio off; it comes back (and reconnects) when the screen turns on
  if (!ps_wifi_parked && idle_all && sb_off && now - sb_off_t > (psx(PSX_LSLEEP) ? 15000u : 180000u) && WiFi.getMode() != WIFI_OFF) {   // v59: 15 s grace with Power saver (light sleep needs the radio off)
    WiFi.disconnect(false); WiFi.mode(WIFI_OFF); ps_wifi_parked = true; ps_wps = -1; Serial.println("[power] screen off + idle: Wi-Fi radio off");
  } else if (ps_wifi_parked && !sb_off) {
    ps_wifi_parked = false; WiFi.mode(WIFI_STA); wn_kick = true; Serial.println("[power] screen on: Wi-Fi radio back");
  }
  wn_hold = idle_all;
  ps_touch_set(touch_mode_for(sb_off, psx(PSX_LSLEEP), plab_on, sb_tapwake));   // v61: touch chip low power while the screen is off
  ps_codecs_idle_tick(rec.state != REC_IDLE || rec_playing || talk_playing || music_active());
  int cpu = ps_cpu_for(idle_all, quiet);
  if (rec_cpu_pin == 0 && (int)getCpuFrequencyMhz() != cpu) {   // v47: not while the SD card is mounting
    bool was_low = getCpuFrequencyMhz() <= 80 && ps_low;   // v55: only after the screen-off idle state (a touch after the 10 s calm state must not trigger a Wi-Fi scan)
    setCpuFrequencyMhz(cpu);
    Serial.printf("[power] cpu %u MHz\n", (unsigned)getCpuFrequencyMhz());
    if (was_low && !idle_all && WiFi.status() != WL_CONNECTED) wn_kick = true;   // woke up offline: try the saved networks now
  }
  ps_low = idle_all;
  if (WiFi.status() != WL_CONNECTED) ps_wps = -1;
  else if (!pw_busy()) {
    int want = (quiet && g_saver) || idle_all || (g_saver && !nu_fast()) ? 2 : 1;   // v55: max modem sleep whenever nothing is transferring (was only when quiet); the Notion key page (phone browsing) keeps the faster mode
    if (want != ps_wps) { WiFi.setSleep(want == 2 ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM); ps_wps = want; }
  } else ps_wps = -1;
  // v59: radio: TX power capped at 15 dBm with Power saver (19.5 dBm without). v60: the listen interval (6 beacons, max modem sleep) is applied by
  // wifi_net.h wn_try() right before each connect (v59 set it here, but WiFi.begin() rebuilds the config with listen_interval 0, so it never applied)
  { static int txs = -1; bool r = psx(PSX_RADIO); wn_listen = r ? 6 : 0;
    if (WiFi.status() == WL_CONNECTED) { int want = r ? 1 : 0; if (want != txs) { WiFi.setTxPower(r ? WIFI_POWER_15dBm : WIFI_POWER_19_5dBm); txs = want; Serial.printf("[power] Wi-Fi TX %s\n", r ? "15 dBm" : "19.5 dBm"); } }
    else txs = -1; }
  ps_log();
}
// v59/v60: lighter LVGL work when calm (screen on, untouched 10 s, nothing busy): touch read every 50 ms (30 otherwise); redraw every 33 ms while an
// animation runs, else every 250 ms (a static face: the clock's once-a-second change still shows within 250 ms). Called every loop(): the first touch
// restores the normal 16 ms at once (and forces a redraw), not at the next 250 ms ps_tick.
static void ps_lv_periods() {
  static uint32_t cur_r = 0, cur_i = 0;
  bool calm = ps_quiet_now && psx(PSX_CALM) && !sb_off && !plab_on && lv_disp_get_inactive_time(NULL) >= 10000;
  uint32_t r = calm_refr_ms(calm, true, lv_anim_count_running() > 0), in = calm ? 50 : LV_INDEV_DEF_READ_PERIOD;
  if (r == 16) r = LV_DISP_DEF_REFR_PERIOD;
  if (r == cur_r && in == cur_i) return;
  bool faster = r < cur_r; cur_r = r; cur_i = in;
  lv_disp_t *d = lv_disp_get_default(); if (d && d->refr_timer) { lv_timer_set_period(d->refr_timer, r); if (faster) lv_timer_ready(d->refr_timer); }
  for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) if (i->driver && i->driver->read_timer) lv_timer_set_period(i->driver->read_timer, in);
}
// v59: manual light sleep while the screen is off and nothing runs (before the idle power-off / deep sleep). Wake: BOOT (GPIO0 low), a tap (touch INT
// GPIO4 low, only while tap-wake is allowed) or a 2 s timer; loop() then runs normally (button debounce, deep-sleep timer, pending work) and sleeps again.
// Conditions: Power saver on, battery (not USB/charger), screen off, everything idle (pw_idle_ok: no music/recording/playback/update/upload/sharing/portal),
// Wi-Fi radio already off (15 s grace), no BOOT press in progress. millis() and the clock keep counting through light sleep (esp_timer is corrected).
static uint32_t ps_ls_hold = 0, ps_ls_n = 0, ps_ls_ms = 0, ps_ws_trip_t = 0;
static bool ps_light_sleep() {
  uint32_t now = millis();
  LsIn in = { g_saver, (g_psx & PSX_LSLEEP) != 0, sb_off, plab_on, ps_low, ps_screen_hold_usb(), g_bat.ok && g_bat.present, WiFi.getMode() == WIFI_OFF, wn_wm_on(),
              pw_idle_ok(), rec_cpu_pin != 0, music_scanning(), sb_raw || sb_level || sb_pend || sb_reoff_at || digitalRead(0) == LOW,
              (int32_t)(now - ps_ls_hold) < 0, ws_backoff(ps_ws, now) };
  if (ls_why_not(in) != LS_OK) return false;
  bool tap = sb_tapwake && digitalRead(CST816_INT_PIN) == HIGH;   // a stuck-low INT is not armed (it would wake at once, forever)
  gpio_num_t ti = (gpio_num_t)CST816_INT_PIN;
  esp_sleep_enable_timer_wakeup((uint64_t)ls_slice_ms(now, sb_off_t, g_slp_ms) * 1000ULL);   // v61: up to 8 s (was 2 s)
  gpio_wakeup_enable(GPIO_NUM_0, GPIO_INTR_LOW_LEVEL);
  // v60 fix: the touch driver's FALLING ISR stays enabled; gpio_wakeup_enable switches the pin to a LOW-LEVEL interrupt, so a finger still down after
  // the wake re-fired the ISR non-stop until the type was restored (CPU stuck in the ISR -> interrupt watchdog reset). Mask it while armed for wake.
  if (tap) { gpio_intr_disable(ti); gpio_wakeup_enable(ti, GPIO_INTR_LOW_LEVEL); }
  esp_sleep_enable_gpio_wakeup();
  gpio_hold_en((gpio_num_t)LCD_Backlight_PIN); gpio_hold_en(GPIO_NUM_9);   // backlight and amp stay off
  Serial.flush();
  uint32_t t0 = millis();
  esp_light_sleep_start();
  uint32_t t1 = millis(); ps_ls_n++; ps_ls_ms += t1 - t0;
  gpio_hold_dis((gpio_num_t)LCD_Backlight_PIN); gpio_hold_dis(GPIO_NUM_9);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER); esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
  gpio_wakeup_disable(GPIO_NUM_0);
  // v63 ROOT CAUSE of "BOOT press restarts the puck" (v62): gpio_wakeup_enable() leaves GPIO0's interrupt type at LOW_LEVEL and gpio_wakeup_disable()
  // does not reset it; v62 then called pinMode(0), and Arduino's pinMode re-applies the pin's current interrupt type through gpio_config(), which
  // ENABLES the interrupt for any type != DISABLE. With no handler on GPIO0, pressing BOOT (pin low) re-fired the level interrupt forever ->
  // interrupt watchdog reset. Fix: type back to DISABLE and the interrupt masked after every wake; never pinMode(0) with a level type left.
  gpio_set_intr_type(GPIO_NUM_0, GPIO_INTR_DISABLE); gpio_intr_disable(GPIO_NUM_0);
  esp_sleep_wakeup_cause_t wc = esp_sleep_get_wakeup_cause();
  LsWake wk = ls_wake_kind(wc == ESP_SLEEP_WAKEUP_GPIO, false, tap, digitalRead(0) == LOW);
  bool gpio = wk.any, boot = wk.boot, by_tap = wk.tap;
  if (boot) ps_wk_boot++; else if (by_tap) ps_wk_tap++; else ps_wk_tmr++;
  if (wk.press && !sb_raw && !sb_level) { sb_armed = true; sb_pend = true; sb_rel_t = millis(); Serial.println("[button] BOOT press seen by the wake (already released)"); }
  if (tap) { gpio_wakeup_disable(ti); gpio_set_intr_type(ti, GPIO_INTR_NEGEDGE); gpio_intr_enable(ti); }   // back to the touch driver's FALLING interrupt
  if (gpio) {
    ps_ls_hold = t1 + 600;   // stay awake: button debounce / double-press window / tap handling
    if (by_tap) Touch_interrupts = 1;   // v60: the wake itself is the tap (the INT pulse may be over by now; v59 lost such taps)
  }
  if (boot) ws_reset(ps_ws);
  if (ws_after_sleep(ps_ws, t1, t1 - t0, gpio, by_tap)) {
    sb_tapwake = false; ps_ws_trip_t = t1 ? t1 : 1;
    Serial.printf("[power] wake storm: >%d tap wakes in a minute, tap-wake off until BOOT\n", WS_MAX);
  }
  return true;
}
// v61: system clock drift after light sleep (RC slow clock) -> re-read the PCF85063 (accurate crystal) once the screen is on again
static uint32_t ps_ls_sync = 0;
static void ps_clock_resync() {
  if (!clock_resync_due(ps_ls_ms, ps_ls_sync)) return;
  ps_ls_sync = ps_ls_ms;
  time_t e; if (!rtc_read_epoch(&e)) return;
  time_t s = time(nullptr);
  if (!clock_resync_apply((long long)e, (long long)s)) return;
  struct timeval tvv = { e, 0 }; settimeofday(&tvv, NULL);
  Serial.printf("[power] clock corrected by %+lld s from the clock chip after light sleep\n", (long long)(e - s));
}
