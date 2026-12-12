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
static uint32_t g_off_ms = 3600000;   // v57: idle power-off (deep sleep, BOOT wakes) after this long without a real interaction; 0 = never; never on USB / charger
static bool g_saver = true;         // v44 Power saver
static bool ps_dimmed = false, ps_low = false;
static uint32_t ps_real_t = 0;       // v57: millis() of the last REAL interaction (a tap that only woke the screen does not count)
static bool ps_wifi_parked = false;  // v57: Wi-Fi radio switched off after the screen was off for a few minutes (no deep sleep yet)
static bool ps_quiet_now = false;   // v55: screen on but untouched and nothing busy -> 80 MHz, max Wi-Fi sleep, slower loop
static int ps_wps = -1;             // Wi-Fi power-save mode we set: 1 normal modem sleep, 2 max
static void ps_load() { Preferences p; if (p.begin("puck", true)) { g_scr_ms = (uint32_t)p.getInt("scr", 60000); g_saver = p.getInt("saver", 1) != 0; g_off_ms = (uint32_t)p.getInt("poff", 3600000); p.end(); } }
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
  return "";
}
// v57: last-hour statistics: twelve 5-minute bins (RAM: they restart after a deep sleep, which is a reboot)
struct PsBin { uint32_t id; uint32_t t0; float mah0; uint32_t scr, mus, rec, fast; };
static PsBin ps_bins[12]; static uint32_t ps_stat_t = 0;
static void ps_stats_tick(uint32_t now) {
  uint32_t id = now / 300000 + 1, dt = ps_stat_t ? now - ps_stat_t : 0; ps_stat_t = now;
  PsBin *b = &ps_bins[id % 12];
  if (b->id != id) { memset(b, 0, sizeof *b); b->id = id; b->t0 = now; b->mah0 = g_bat_used_mah; }
  if (dt > 2000) dt = 0;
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
  Serial.printf("[pwr] t=%lus %.3fV (oc %.3fV) %+dmA avg %+dmA | gauge %d%% shown %d%% volt %d%% rem %d/%d mAh | used %.1f mAh in %lu min (%.0f mA avg) | cpu %u bl %d%s scr %s wifi %s ps%d | %s | blocks sleep: %s | idle %lus\n",
    (unsigned long)(now / 1000), g_bat.mv / 1000.f, g_bat.mv_oc / 1000.f, g_bat.ma, g_bat.avg_ma, g_bat.gauge_pct, g_bat.pct, g_bat.volt_pct, g_bat.rem_mah, g_bat.full_mah,
    g_bat_used_mah, (unsigned long)(g_bat_dis_ms / 60000), g_bat_dis_ms > 5000 ? g_bat_used_mah * 3600000.0f / g_bat_dis_ms : 0.0f,
    (unsigned)getCpuFrequencyMhz(), sb_off ? 0 : (ps_dimmed ? ps_dim_pos() : g_bright), ps_dimmed ? " (dim)" : "", sb_off ? "off" : "on",
    WiFi.status() == WL_CONNECTED ? "up" : "down", (int)WiFi.getSleep(), g_bat.charging ? "charging" : (g_bat.usb ? "usb" : "battery"), ps_block_reason()[0] ? ps_block_reason() : "nothing", (unsigned long)((millis() - ps_real_t) / 1000));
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
    if (!(sb_tw_t && (int32_t)(act - sb_tw_t) < 700) && (int32_t)(act - ps_real_t) > 0) { ps_real_t = act; if (sb_tw_t) sb_ghost = 0; }
    ps_stats_tick(now); el_tick(now); }
  if (plab_on) return;   // v58: the power lab sets screen / CPU / Wi-Fi itself
  if (!sb_off && sb_tw_t && (int32_t)(ps_real_t - sb_tw_t) < 0 && now - sb_tw_t > 15000 && !ps_screen_hold()) {   // woken by a tap, nobody touched it again: back to sleep after 15 s, not the full timeout
    sb_ghost++; sb_tw_t = 0; ps_dimmed = false; Serial.printf("[power] tap-wake with no follow-up (%d), screen off\n", (int)sb_ghost);
    sb_screen(false); sb_tapwake = sb_ghost < 3;   // three in a row: stop tap-wake until BOOT is pressed, so deep sleep can proceed
  }
  if (!sb_off) {
    uint32_t lim = g_scr_ms ? (gh_cur >= 0 && !gh_light() ? g_scr_ms * 3 : g_scr_ms) : 0;   // a game gets 3x (long thinking in chess); v51: not the pet (gh_light)
    uint32_t idle = lv_disp_get_inactive_time(NULL);
    if (!lim || ps_screen_hold() || idle < lim / 2) {
      if (ps_dimmed) { ps_dimmed = false; Set_Backlight_Pos(g_bright); }
    } else if (idle < lim) {
      if (!ps_dimmed) { ps_dimmed = true; Set_Backlight_Pos(ps_dim_pos()); }
      dim_quiet = pw_idle_ok();
    } else { ps_dimmed = false; Serial.println("[power] screen auto-off"); sb_screen(false); sb_tapwake = sb_ghost < 3; sb_tw_t = 0; }
  } else ps_dimmed = false;
  bool idle_all = sb_off && pw_idle_ok();
  // v55: screen on, nobody touching it for 10 s, nothing running -> already "quiet" (was only after half the screen timeout, i.e. 30 s+)
  bool calm = !sb_off && g_saver && !ps_screen_hold_usb() && pw_idle_ok() && !ps_heavy() && lv_disp_get_inactive_time(NULL) >= 10000;
  bool quiet = idle_all || dim_quiet || calm;
  ps_quiet_now = quiet;
  // v57: idle power-off. Deep sleep (BOOT wakes it: a reboot to the home face) after g_off_ms with no real interaction, whatever is keeping the puck awake
  // (music left playing, a stuck state, "Auto: off") - but not on USB / charger, while recording, updating or uploading.
  static bool off_req = false;
  if (g_off_ms && g_bat.ok && g_bat.present && !ps_screen_hold_usb() && rec.state == REC_IDLE && !ota_active && !nu_active && !fs_active() && !off_req && (uint32_t)(now - ps_real_t) >= g_off_ms) {
    off_req = true; Serial.printf("[power] idle %lu min with nothing touched: power off (deep sleep, BOOT wakes), blocked sleep by: %s\n", (unsigned long)(g_off_ms / 60000), ps_block_reason()[0] ? ps_block_reason() : "nothing");
    pw_request_sleep("idle power-off");   // pw_tick() shows "Sleeping" when the screen is on, stops music, saves state, powers everything down
  }
  // v57: screen off for 3 min and nothing running (deep sleep is later / off): switch the Wi-Fi radio off; it comes back (and reconnects) when the screen turns on
  if (!ps_wifi_parked && idle_all && sb_off && now - sb_off_t > 180000 && WiFi.getMode() != WIFI_OFF) {
    WiFi.disconnect(false); WiFi.mode(WIFI_OFF); ps_wifi_parked = true; ps_wps = -1; Serial.println("[power] screen off 3 min: Wi-Fi radio off");
  } else if (ps_wifi_parked && !sb_off) {
    ps_wifi_parked = false; WiFi.mode(WIFI_STA); wn_kick = true; Serial.println("[power] screen on: Wi-Fi radio back");
  }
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
