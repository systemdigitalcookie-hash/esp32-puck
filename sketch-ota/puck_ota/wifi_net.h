// ================= Wi-Fi networks: saved list (NVS, max 5), background scan, connect with fallback =================
// Runs on the net task. The UI only posts requests (wn_req_*) and reads results when the state says "done".
// WiFiManager's portal is only the fallback when no saved network can be reached at boot (non-blocking since v27).
#pragma once
#include <WiFi.h>
#include <Preferences.h>
#include "esp_wifi.h"

#define WN_MAX 5
#define WN_SCAN_MAX 20
struct WnNet { char ssid[33]; char pass[65]; };
struct WnScan { char ssid[33]; int8_t rssi; bool secure; };
static WnNet wn_saved[WN_MAX];
static int wn_nsaved = 0;
static WnScan wn_scan[WN_SCAN_MAX];
static int wn_nscan = 0;
static SemaphoreHandle_t wn_mx = NULL;
enum { WN_IDLE = 0, WN_BUSY, WN_DONE, WN_FAIL };
static volatile int wn_scan_state = WN_IDLE, wn_conn_state = WN_IDLE;
static volatile uint32_t wn_scan_gen = 0;          // bumps every finished scan
static volatile bool wn_req_scan = false, wn_req_conn = false, wn_req_auto = false;
static char wn_req_ssid[33], wn_req_pass[65];
static char wn_req_forget[33];
static volatile bool wn_req_forget_on = false;
static char wn_conn_msg[64] = "";
static volatile int wn_disc_reason = 0;
static bool wn_time_cfg = false;
// v27 diagnostics (shown in Settings > Wi-Fi when there is no list): radio start result, last scan return code, free internal RAM
static volatile bool wn_radio_ok = false, wn_ap_ok = false;
static volatile int wn_radio_err = 0, wn_scan_rc = 0;
static uint32_t wn_ram0_k = 0;
static char wn_boot_info[40] = "";   // v29: how the last auto-connect went, e.g. "Auto: 2 saved, tried 1, err 15" (shown in Settings > Wi-Fi when offline)
static volatile bool wn_hold = false;  // v30: screen off and idle -> skip the offline reconnect retries (set by power_save.h)
static volatile uint16_t wn_listen = 0; // v60: STA listen interval (beacons) for the next connect, set by power_save.h (0 = driver default 3)
static volatile bool wn_kick = false; // v29: retry the saved networks right now (portal just closed)
static void wn_diag(char *o, size_t n) {   // short enough for one 240 px line, e.g. "Radio ok | scan 0 | AP | RAM 52/30K"
  char r[12]; if (wn_radio_ok) snprintf(r, sizeof r, "ok"); else snprintf(r, sizeof r, "ERR %d", wn_radio_err);
  snprintf(o, n, "Radio %s | scan %d%s | RAM %u/%uK", r, wn_scan_rc, wn_ap_ok ? " | AP" : "",
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
}
static void wn_on_event(WiFiEvent_t ev, WiFiEventInfo_t info);
static WiFiManager *wn_wm = NULL;   // non-blocking setup portal (v27), NULL when closed
static bool wn_wm_on() { return wn_wm != NULL; }
// v30: a phone is (or was in the last 60 s) on the Puck-Setup hotspot -> do not auto-sleep under it
static bool wn_portal_client() {
  static uint32_t seen = 0;
  if (!wn_wm) { seen = 0; return false; }
  if ((WiFi.getMode() & WIFI_MODE_AP) && WiFi.softAPgetStationNum() > 0) seen = millis() ? millis() : 1;
  return seen && millis() - seen < 60000;
}
// v27: start the radio once, early in setup() (before the UI takes internal RAM), and record why if it fails
static bool wn_radio_init() {
  static bool ev = false; if (!ev) { ev = true; WiFi.onEvent(wn_on_event); }
  if (!wn_ram0_k) wn_ram0_k = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
  bool ok = WiFi.mode(WIFI_STA);
  wifi_mode_t m = WIFI_MODE_NULL; esp_err_t e = esp_wifi_get_mode(&m);
  wn_radio_err = e != ESP_OK ? (int)e : ok ? 0 : -1;
  wn_radio_ok = ok && e == ESP_OK && m != WIFI_MODE_NULL;
  Serial.printf("[wifi] radio %s (err %d, mode %d), internal RAM %uK free (at first init %uK)\n", wn_radio_ok ? "up" : "FAILED", wn_radio_err, (int)m,
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)wn_ram0_k);
  return wn_radio_ok;
}

static void wn_lock() { if (!wn_mx) wn_mx = xSemaphoreCreateMutex(); xSemaphoreTake(wn_mx, portMAX_DELAY); }
static void wn_unlock() { xSemaphoreGive(wn_mx); }

static void wn_load() {
  wn_lock(); Preferences p; wn_nsaved = 0;
  if (p.begin("wifi", true)) {
    int n = min((int)p.getInt("n", 0), (int)WN_MAX);
    for (int i = 0; i < n; i++) {
      char k[4]; snprintf(k, 4, "s%d", i); String s = p.getString(k, "");
      snprintf(k, 4, "p%d", i); String pw = p.getString(k, "");
      if (!s.length()) continue;
      snprintf(wn_saved[wn_nsaved].ssid, 33, "%s", s.c_str()); snprintf(wn_saved[wn_nsaved].pass, 65, "%s", pw.c_str()); wn_nsaved++;
    }
    p.end();
  }
  wn_unlock();
}
static void wn_save_locked() {
  Preferences p; if (!p.begin("wifi", false)) return;
  p.putInt("n", wn_nsaved);
  for (int i = 0; i < WN_MAX; i++) {
    char k[4]; snprintf(k, 4, "s%d", i);
    if (i < wn_nsaved) { p.putString(k, wn_saved[i].ssid); snprintf(k, 4, "p%d", i); p.putString(k, wn_saved[i].pass); }
    else { p.remove(k); snprintf(k, 4, "p%d", i); p.remove(k); }
  }
  p.end();
}
// most recently used first; the 6th network pushes out the oldest
static void wn_remember(const char *ssid, const char *pass) {
  if (!ssid || !ssid[0]) return;
  wn_lock();
  WnNet n; snprintf(n.ssid, 33, "%s", ssid); snprintf(n.pass, 65, "%s", pass ? pass : "");
  int at = -1; for (int i = 0; i < wn_nsaved; i++) if (!strcmp(wn_saved[i].ssid, ssid)) at = i;
  if (at < 0) at = wn_nsaved < WN_MAX ? wn_nsaved++ : WN_MAX - 1;
  for (int i = at; i > 0; i--) wn_saved[i] = wn_saved[i - 1];
  wn_saved[0] = n; wn_save_locked();
  bool ok = false;   // v29: read it back; NVS write errors used to be silent (then the puck forgot the network at the next boot)
  for (int t = 0; t < 2 && !ok; t++) {
    Preferences q; if (q.begin("wifi", true)) { ok = q.getInt("n", -1) == wn_nsaved && q.getString("s0", "") == String(ssid); q.end(); }
    if (!ok && t == 0) wn_save_locked();
  }
  wn_unlock();
  Serial.printf("[wifi] saved \"%s\" (%d known) %s\n", ssid, wn_nsaved, ok ? "verified" : "SAVE FAILED");
}
static bool wn_known(const char *ssid, char *pass_out) {
  bool f = false; wn_lock();
  for (int i = 0; i < wn_nsaved; i++) if (!strcmp(wn_saved[i].ssid, ssid)) { f = true; if (pass_out) strcpy(pass_out, wn_saved[i].pass); }
  wn_unlock(); return f;
}
static void wn_forget_now(const char *ssid) {
  wn_lock();
  int w = 0; for (int i = 0; i < wn_nsaved; i++) if (strcmp(wn_saved[i].ssid, ssid)) wn_saved[w++] = wn_saved[i];
  wn_nsaved = w; wn_save_locked(); wn_unlock();
  Serial.printf("[wifi] forgot \"%s\"\n", ssid);
  if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == ssid) {   // drop it, also from the Wi-Fi driver's own memory
    WiFi.disconnect(false, true); delay(200);
    wn_req_auto = wn_nsaved > 0;
  }
}

static void wn_on_event(WiFiEvent_t ev, WiFiEventInfo_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) wn_disc_reason = info.wifi_sta_disconnected.reason;
}
static const char *wn_reason_txt(int r) {
  switch (r) {
    case 15: case 202: case 204: case 2: return "Wrong password";
    case 201: return "Network not found";
    default: return "Couldn't connect";
  }
}
// blocking (net task only): connect to one network, true on success
static bool wn_try(const char *ssid, const char *pass, uint32_t ms) {
  WiFi.mode(WIFI_STA);
  if (WiFi.status() == WL_CONNECTED) { WiFi.disconnect(false, false); delay(150); }
  wn_disc_reason = 0;
  // v60: begin without connecting, then add the listen interval (WiFi.begin rebuilds the STA config with listen_interval 0), then connect
  WiFi.begin(ssid, pass && pass[0] ? pass : NULL, 0, NULL, false);
  { wifi_config_t c; if (esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK) { c.sta.listen_interval = wn_listen; esp_wifi_set_config(WIFI_IF_STA, &c); } }
  esp_wifi_connect();
  uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    if (WiFi.status() == WL_CONNECTED) { Serial.printf("[wifi] connected \"%s\" %s %d dBm\n", ssid, WiFi.localIP().toString().c_str(), WiFi.RSSI()); return true; }
    int r = wn_disc_reason;
    if ((r == 15 || r == 202 || r == 204 || r == 2) && millis() - t0 > 4000) break;   // auth failed: no point waiting
    if (r == 201 && millis() - t0 > 7000) break;
    delay(100);
  }
  Serial.printf("[wifi] \"%s\" failed, reason %d\n", ssid, (int)wn_disc_reason);
  WiFi.disconnect(false, false);
  return false;
}
static int wn_do_scan() {   // blocking, on the net task; dedupe by SSID (strongest), sort by RSSI
  if (!wn_radio_ok) wn_radio_init();
  if (!(WiFi.getMode() & WIFI_MODE_STA)) WiFi.mode(wn_wm_on() ? WIFI_AP_STA : WIFI_STA);   // scanning needs STA (AP+STA while the setup portal is up)
  int n = WiFi.scanNetworks(false, false);
  if (n == WIFI_SCAN_RUNNING) { for (int i = 0; i < 100 && (n = WiFi.scanComplete()) == WIFI_SCAN_RUNNING; i++) delay(100); }   // a portal scan was still running
  if (n < 0) {   // failed: restart the radio once and retry
    Serial.printf("[wifi] scan rc %d, restarting radio\n", n);
    WiFi.scanDelete(); if (!wn_wm_on()) { WiFi.mode(WIFI_OFF); delay(100); wn_radio_init(); } delay(200);
    n = WiFi.scanNetworks(false, false);
  }
  wn_scan_rc = n;
  int k = 0;
  for (int i = 0; i < n && k < WN_SCAN_MAX; i++) {
    String s = WiFi.SSID(i); if (!s.length()) continue;   // hidden
    int dup = -1; for (int j = 0; j < k; j++) if (s == wn_scan[j].ssid) dup = j;
    int8_t r = WiFi.RSSI(i);
    if (dup >= 0) { if (r > wn_scan[dup].rssi) wn_scan[dup].rssi = r; continue; }
    snprintf(wn_scan[k].ssid, 33, "%s", s.c_str()); wn_scan[k].rssi = r; wn_scan[k].secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN; k++;
  }
  WiFi.scanDelete();
  for (int i = 1; i < k; i++) for (int j = i; j > 0 && wn_scan[j].rssi > wn_scan[j - 1].rssi; j--) { WnScan t = wn_scan[j]; wn_scan[j] = wn_scan[j - 1]; wn_scan[j - 1] = t; }
  wn_nscan = k;
  Serial.printf("[wifi] scan: %d networks (rc %d)\n", k, n);
  return n < 0 ? -1 : k;
}
// v29: connect to a saved network. The scan is only a hint (strongest known network first); if it fails or sees none of ours the saved
// networks are still tried blind, most recently used first, so one bad boot-time scan can no longer leave the puck offline.
static bool wn_auto_connect(int rounds = 1) {
  if (!wn_nsaved) return false;
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  int tried = 0, lastr = 0, srcn = -9;
  for (int rd = 0; rd < rounds; rd++) {
    srcn = wn_do_scan(); if (srcn >= 0) wn_scan_gen++;
    WnNet cand[WN_MAX]; bool seen[WN_MAX]; int nc = 0;
    wn_lock();
    for (int i = 0; srcn > 0 && i < wn_nscan && nc < WN_MAX; i++)   // in range, strongest first
      for (int j = 0; j < wn_nsaved; j++) if (!strcmp(wn_saved[j].ssid, wn_scan[i].ssid)) { cand[nc] = wn_saved[j]; seen[nc++] = true; break; }
    for (int j = 0; j < wn_nsaved && nc < WN_MAX; j++) {            // then the rest (hidden / missed by the scan)
      bool dup = false; for (int k = 0; k < nc; k++) if (!strcmp(cand[k].ssid, wn_saved[j].ssid)) dup = true;
      if (!dup) { cand[nc] = wn_saved[j]; seen[nc++] = false; }
    }
    wn_unlock();
    for (int i = 0; i < nc; i++) {
      tried++;
      if (wn_try(cand[i].ssid, cand[i].pass, seen[i] ? 12000 : 8000)) { wn_remember(cand[i].ssid, cand[i].pass); snprintf(wn_boot_info, sizeof wn_boot_info, "Auto: joined (try %d)", tried); return true; }
      lastr = wn_disc_reason;
    }
    if (rd + 1 < rounds) delay(1500);
  }
  snprintf(wn_boot_info, sizeof wn_boot_info, "Auto: %d saved, scan %d, err %d", wn_nsaved, srcn, lastr);
  Serial.printf("[wifi] auto-connect failed: %s (tried %d)\n", wn_boot_info, tried);
  return false;
}
// import the network the Wi-Fi driver already remembers (e.g. set via the old WiFiManager portal)
static void wn_import_driver_creds() {
  WiFi.mode(WIFI_STA);
  wifi_config_t c; memset(&c, 0, sizeof c);
  if (esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK && c.sta.ssid[0]) {
    char s[33] = {0}, p[65] = {0}; memcpy(s, c.sta.ssid, 32); memcpy(p, c.sta.password, 64);
    if (!wn_known(s, NULL)) wn_remember(s, p);
  }
}
static void wn_time_once() {
  if (wn_time_cfg) return;
  wn_time_cfg = true;
  configTime(0, 0, "pool.ntp.org", "time.google.com");   // cert validation needs correct time
  for (int i = 0; i < 40 && time(nullptr) < 1700000000; i++) delay(250);
}
// boot: saved networks first (strongest), then the WiFiManager portal as a NON-blocking fallback (v27).
// The portal runs inside wn_service() so the on-device scan/join keep working; scans run beside it, an on-device join closes it.
static char *wn_stat = NULL; static size_t wn_stat_n = 0;
static void wn_portal_end(const char *why) {
  if (!wn_wm) return;
  wn_wm->stopConfigPortal(); delete wn_wm; wn_wm = NULL; wn_ap_ok = false;
  WiFi.mode(WIFI_STA);
  Serial.printf("[wifi] portal closed (%s)\n", why);
  if (wn_nsaved && WiFi.status() != WL_CONNECTED && !wn_req_conn) wn_kick = true;   // v29: back to the saved networks at once
  if (wn_stat && WiFi.status() != WL_CONNECTED) snprintf(wn_stat, wn_stat_n, "Not connected - Settings > Wi-Fi");
}
static bool wn_boot(const char *ap, char *status, size_t n) {
  wn_stat = status; wn_stat_n = n;
  if (!wn_radio_ok && !wn_radio_init()) { delay(500); WiFi.mode(WIFI_OFF); delay(200); wn_radio_init(); }
  if (!wn_radio_ok) { char d[64]; wn_diag(d, sizeof d); snprintf(status, n, "Wi-Fi radio failed: %s", d); return false; }
  wn_load(); wn_import_driver_creds();
  snprintf(status, n, "Connecting Wi-Fi...");
  if (wn_auto_connect(2)) return true;   // v29: two rounds before the setup portal opens
  wn_wm = new WiFiManager();
  wn_wm->setConfigPortalBlocking(false); wn_wm->setConfigPortalTimeout(180);
  snprintf(status, n, "WiFi: join AP %s", ap);
  wn_wm->startConfigPortal(ap);   // returns at once; served by wn_service()
  wn_ap_ok = (WiFi.getMode() & WIFI_MODE_AP) != 0;
  Serial.printf("[wifi] setup portal %s %s\n", ap, wn_ap_ok ? "up" : "FAILED to start");
  if (!wn_ap_ok) { delete wn_wm; wn_wm = NULL; WiFi.mode(WIFI_STA); snprintf(status, n, "Hotspot failed - Settings > Wi-Fi"); }
  return false;
}
// net task loop: serve UI requests. Returns true when the connection changed to online.
static bool wn_service() {
  static uint32_t last_retry = 0;
  bool online_now = false;
  if (wn_wm) {   // setup portal (Puck-Setup) still open
    if (wn_req_conn) wn_portal_end("on-device join");   // a scan runs alongside the portal (AP+STA)
    else if (wn_wm->process()) {
      wn_remember(WiFi.SSID().c_str(), WiFi.psk().c_str());
      wn_portal_end("joined from phone"); online_now = true;
    } else if (!wn_wm->getConfigPortalActive()) wn_portal_end("timeout");
  }
  if (wn_req_forget_on) { char s[33]; strcpy(s, wn_req_forget); wn_req_forget_on = false; wn_forget_now(s); }
  if (wn_req_scan) {
    wn_req_scan = false; wn_scan_state = WN_BUSY;
    wn_scan_state = wn_do_scan() >= 0 ? WN_DONE : WN_FAIL; wn_scan_gen++;
  }
  if (wn_req_conn) {
    char s[33], p[65]; strcpy(s, wn_req_ssid); strcpy(p, wn_req_pass); wn_req_conn = false;
    String ps = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String(""), pp = WiFi.status() == WL_CONNECTED ? WiFi.psk() : String("");
    if (wn_try(s, p, 15000)) { wn_remember(s, p); snprintf(wn_conn_msg, sizeof wn_conn_msg, "Connected to %s", s); wn_conn_state = WN_DONE; online_now = true; }
    else {
      const char *why = wn_reason_txt(wn_disc_reason);
      if (ps.length() && wn_try(ps.c_str(), pp.c_str(), 12000)) snprintf(wn_conn_msg, sizeof wn_conn_msg, "%s. Back on %s", why, ps.c_str());
      else snprintf(wn_conn_msg, sizeof wn_conn_msg, "%s", why);
      wn_conn_state = WN_FAIL;
    }
  }
  if (wn_req_auto && !wn_wm) { wn_req_auto = false; online_now = wn_auto_connect(); }
  // offline with saved networks: retry every minute (v29: was 2)
  // v55: back off while nothing is reachable (60 s, 2, 4, then every 5 min): each try is a scan + connect attempts with the radio at full power
  static uint8_t miss = 0;
  if (WiFi.status() == WL_CONNECTED) miss = 0;
  uint32_t gap = miss >= 3 ? 300000UL : 60000UL << miss;
  if (!wn_wm && WiFi.status() != WL_CONNECTED && wn_nsaved && !wn_hold && (wn_kick || millis() - last_retry > gap)) { wn_kick = false; last_retry = millis(); online_now = wn_auto_connect(); if (!online_now && miss < 3) miss++; }
  if (online_now) { wn_boot_info[0] = 0; wn_time_once(); }
  return online_now;
}
