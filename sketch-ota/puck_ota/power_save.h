// v30 power saving, all in one place (power.h is shared with Li Li's repo and stays untouched).
//  - screen: dims at half of the timeout, turns off at the timeout (never while recording, an update running, or on USB/charger power);
//    once off, power.h's auto deep sleep (30 s by default) takes over
//  - screen off + nothing busy: CPU 240 -> 80 MHz and Wi-Fi max modem sleep; the offline reconnect retries pause (wn_hold) and run again at wake
//  - audio (recorder, playback, music), updates, uploads, file sharing and a phone on the setup hotspot count as busy (pw_idle_ok)
// Needs: screen_btn.h (sb_off, sb_screen), power.h (g_bat, pw_idle_ok), settings_ui.h globals (g_bright, gh_cur), wifi_net.h.
#pragma once
static uint32_t g_scr_ms = 60000;   // screen auto-off; 0 = never
static bool ps_dimmed = false, ps_low = false;
static int ps_wps = -1;             // Wi-Fi power-save mode we set: 1 normal modem sleep, 2 max
static void ps_load() { Preferences p; if (p.begin("puck", true)) { g_scr_ms = (uint32_t)p.getInt("scr", 60000); p.end(); } }
static void ps_cycle_screen() {     // 30 s -> 1 min -> 5 min -> never
  g_scr_ms = g_scr_ms == 30000 ? 60000 : g_scr_ms == 60000 ? 300000 : g_scr_ms == 300000 ? 0 : 30000;
  Preferences p; if (p.begin("puck", false)) { p.putInt("scr", (int)g_scr_ms); p.end(); }
}
static const char *ps_screen_text() { return g_scr_ms == 30000 ? "Screen off: 30 s" : g_scr_ms == 60000 ? "Screen off: 1 min" : g_scr_ms == 300000 ? "Screen off: 5 min" : "Screen off: never"; }
static bool ps_screen_hold() {      // keep the screen on
  if (rec.state != REC_IDLE || ota_active) return true;
  if (g_bat.ok && (!g_bat.present || g_bat.charging || g_bat.full || g_bat.usb)) return true;   // USB / charger: no need to save the battery
  return false;
}
static void ps_tick() {
  static uint32_t last = 0; uint32_t now = millis();
  if (now - last < 250) return; last = now;
  if (!sb_off) {
    uint32_t lim = g_scr_ms ? (gh_cur >= 0 ? g_scr_ms * 3 : g_scr_ms) : 0;   // a game gets 3x (long thinking in chess)
    uint32_t idle = lv_disp_get_inactive_time(NULL);
    if (!lim || ps_screen_hold() || idle < lim / 2) {
      if (ps_dimmed) { ps_dimmed = false; Set_Backlight(g_bright); }
    } else if (idle < lim) {
      if (!ps_dimmed) { ps_dimmed = true; Set_Backlight(g_bright > 20 ? g_bright / 5 : 4); }
    } else { ps_dimmed = false; Serial.println("[power] screen auto-off"); sb_screen(false); }
  } else ps_dimmed = false;
  bool idle_all = sb_off && pw_idle_ok();
  wn_hold = idle_all;
  if (idle_all != ps_low) {
    ps_low = idle_all; setCpuFrequencyMhz(idle_all ? 80 : 240);
    Serial.printf("[power] cpu %u MHz\n", (unsigned)getCpuFrequencyMhz());
    if (!idle_all && WiFi.status() != WL_CONNECTED) wn_kick = true;   // woke up offline: try the saved networks now
  }
  if (WiFi.status() != WL_CONNECTED) ps_wps = -1;
  else if (!pw_busy()) {
    int want = idle_all ? 2 : 1;
    if (want != ps_wps) { WiFi.setSleep(want == 2 ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM); ps_wps = want; }
  } else ps_wps = -1;
}
