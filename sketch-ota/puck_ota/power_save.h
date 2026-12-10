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
static uint32_t g_scr_ms = 60000;   // screen auto-off; 0 = never
static bool g_saver = true;         // v44 Power saver
static bool ps_dimmed = false, ps_low = false;
static bool ps_quiet_now = false;   // v55: screen on but untouched and nothing busy -> 80 MHz, max Wi-Fi sleep, slower loop
static int ps_wps = -1;             // Wi-Fi power-save mode we set: 1 normal modem sleep, 2 max
static void ps_load() { Preferences p; if (p.begin("puck", true)) { g_scr_ms = (uint32_t)p.getInt("scr", 60000); g_saver = p.getInt("saver", 1) != 0; p.end(); } }
static void ps_cycle_screen() {     // 30 s -> 1 min -> 2 min -> 5 min -> never
  g_scr_ms = g_scr_ms == 30000 ? 60000 : g_scr_ms == 60000 ? 120000 : g_scr_ms == 120000 ? 300000 : g_scr_ms == 300000 ? 0 : 30000;
  Preferences p; if (p.begin("puck", false)) { p.putInt("scr", (int)g_scr_ms); p.end(); }
}
static void ps_toggle_saver() { g_saver = !g_saver; Preferences p; if (p.begin("puck", false)) { p.putInt("saver", g_saver ? 1 : 0); p.end(); } }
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
  Serial.printf("[pwr] t=%lus %.3fV (oc %.3fV) %+dmA avg %+dmA | gauge %d%% shown %d%% volt %d%% rem %d/%d mAh | used %.1f mAh in %lu min (%.0f mA avg) | cpu %u bl %d%s scr %s wifi %s ps%d | %s\n",
    (unsigned long)(now / 1000), g_bat.mv / 1000.f, g_bat.mv_oc / 1000.f, g_bat.ma, g_bat.avg_ma, g_bat.gauge_pct, g_bat.pct, g_bat.volt_pct, g_bat.rem_mah, g_bat.full_mah,
    g_bat_used_mah, (unsigned long)(g_bat_dis_ms / 60000), g_bat_dis_ms > 5000 ? g_bat_used_mah * 3600000.0f / g_bat_dis_ms : 0.0f,
    (unsigned)getCpuFrequencyMhz(), sb_off ? 0 : (ps_dimmed ? ps_dim_pos() : g_bright), ps_dimmed ? " (dim)" : "", sb_off ? "off" : "on",
    WiFi.status() == WL_CONNECTED ? "up" : "down", (int)WiFi.getSleep(), g_bat.charging ? "charging" : (g_bat.usb ? "usb" : "battery"));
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
  if (!sb_off) {
    uint32_t lim = g_scr_ms ? (gh_cur >= 0 && !gh_light() ? g_scr_ms * 3 : g_scr_ms) : 0;   // a game gets 3x (long thinking in chess); v51: not the pet (gh_light)
    uint32_t idle = lv_disp_get_inactive_time(NULL);
    if (!lim || ps_screen_hold() || idle < lim / 2) {
      if (ps_dimmed) { ps_dimmed = false; Set_Backlight_Pos(g_bright); }
    } else if (idle < lim) {
      if (!ps_dimmed) { ps_dimmed = true; Set_Backlight_Pos(ps_dim_pos()); }
      dim_quiet = pw_idle_ok();
    } else { ps_dimmed = false; Serial.println("[power] screen auto-off"); sb_screen(false); sb_tapwake = true; }
  } else ps_dimmed = false;
  bool idle_all = sb_off && pw_idle_ok();
  // v55: screen on, nobody touching it for 10 s, nothing running -> already "quiet" (was only after half the screen timeout, i.e. 30 s+)
  bool calm = !sb_off && g_saver && !ps_screen_hold_usb() && pw_idle_ok() && !ps_heavy() && lv_disp_get_inactive_time(NULL) >= 10000;
  bool quiet = idle_all || dim_quiet || calm;
  ps_quiet_now = quiet;
  wn_hold = idle_all;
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
  ps_log();
}
