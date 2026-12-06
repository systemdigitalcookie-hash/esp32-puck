// ================= Notion upload (v25): recordings -> Meetings database via the Digital Cookie upload server =================
// Server: https://dc-recorder-auth-production.up.railway.app  POST /ios/upload?format=text  (repo systemdigitalcookie-hash/dc-recorder-auth).
// The per-device key (dck_..., from <server>/ios "Connect Notion") lives ONLY in NVS (namespace "notion", key "dk"). It is never compiled in,
// never logged, and is entered through a short-lived LAN page (see "key entry" below). Included from puck_ota.ino after power.h.
// State per recording: sidecar /recsync/rec_XXXX.done (same storage as the WAV) holds the Notion page URL -> uploaded. Pending = no sidecar.
// Failures are kept in RAM with backoff (30 s, 2 min, 10 min, 30 min); after a reboot everything pending is simply retried.
#pragma once
#include <Preferences.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include "esp_random.h"

#define NU_HOST "dc-recorder-auth-production.up.railway.app"
#define NU_DIR  "/recsync"
#define NU_QMAX 8
#define NU_MIN_BYTES 32044u    // shorter than ~1 s: nothing to transcribe, never uploaded

static bool nu_enabled = true, nu_del_after = false, nu_key_ok = false, nu_bad_key = false;
static volatile bool nu_active = false;               // an upload is running: blocks auto deep sleep (pw_busy)
static volatile bool nu_req_now = false;              // "Upload now": ignore backoff and the quiet period once
static volatile int nu_pending = 0, nu_done_n = 0;
volatile uint32_t nu_gen = 0;                         // bumps when any recording's sync state changes (list redraw)
static char nu_cur[24] = "";
static volatile uint32_t nu_sent = 0, nu_total = 0;
static char nu_msg[72] = "";                          // last error / info, shown in Settings > Notion
static char nu_q[NU_QMAX][24];                        // oldest pending first
static int nu_qn = 0;
static bool nu_dirty = true;
static uint32_t nu_scan_t = 0, nu_next_global = 0, nu_scan_count = -1;
struct NuFail { char name[24]; uint8_t n; uint32_t next; };
static NuFail nu_fail[8];
static uint32_t nu_forget_armed = 0;           // UI: "Forget key" needs a second tap within 3 s

fs::FS *rec_fs();   // recorder.cpp: storage the recordings live on

// ---------- NVS: settings and key ----------
static bool nu_loaded = false;   // v40: loaded in setup() so Settings > Notion is right before Wi-Fi connects
static void nu_load() {
  Preferences p; nu_loaded = true;
  if (p.begin("notion", true)) {
    nu_enabled = p.getBool("en", true); nu_del_after = p.getBool("del", false); nu_key_ok = p.isKey("dk");
    p.end();
  }
}
static void nu_save_bool(const char *k, bool v) { Preferences p; if (p.begin("notion", false)) { p.putBool(k, v); p.end(); } }
static bool nu_key_get(char *o, size_t n) {
  Preferences p; o[0] = 0;
  if (!p.begin("notion", true)) return false;
  size_t l = p.getString("dk", o, n); p.end();
  return l > 0;
}
static void nu_key_forget() {
  Preferences p; if (p.begin("notion", false)) { p.remove("dk"); p.end(); }
  nu_key_ok = false; nu_bad_key = false; nu_gen++;
}
static bool nu_key_valid(const char *k) {
  size_t l = strlen(k);
  if (l < 20 || l > 90 || strncmp(k, "dck_", 4)) return false;
  for (size_t i = 0; i < l; i++) if (!isalnum((unsigned char)k[i]) && k[i] != '_' && k[i] != '-') return false;
  return true;
}

// ---------- sidecar / failure bookkeeping ----------
static void nu_done_path(const char *name, char *o, size_t n) { snprintf(o, n, NU_DIR "/%.*s.done", (int)max((int)strlen(name) - 4, 0), name); }
static NuFail *nu_fail_of(const char *name, bool create) {
  for (auto &f : nu_fail) if (f.n && !strcmp(f.name, name)) return &f;
  if (!create) return nullptr;
  NuFail *v = &nu_fail[0];
  for (auto &f : nu_fail) { if (!f.n) { v = &f; break; } if (f.next < v->next) v = &f; }
  snprintf(v->name, sizeof v->name, "%s", name); v->n = 0; v->next = 0; return v;
}
static uint32_t nu_backoff_ms(int n) { return n <= 1 ? 30000u : n == 2 ? 120000u : n == 3 ? 600000u : 1800000u; }
int nu_mark_of(const char *name) {   // 0 pending, 1 uploaded, 2 failed (last try)
  fs::FS *fs = rec_fs(); if (!fs) return 0;
  char p[48]; nu_done_path(name, p, sizeof p);
  if (fs->exists(p)) return 1;
  NuFail *f = nu_fail_of(name, false);
  return f && f->n ? 2 : 0;
}
bool nu_is_uploading(const char *name) { return nu_active && !strcmp(nu_cur, name); }

static void nu_scan() {   // counts pending/uploaded and keeps the NU_QMAX oldest pending names
  fs::FS *fs = rec_fs(); nu_dirty = false; nu_scan_t = millis(); nu_scan_count = rec.count;
  if (!fs || rec.state != REC_IDLE) return;
  File d = fs->open("/rec"); if (!d || !d.isDirectory()) return;
  int pend = 0, done = 0, qn = 0; char q[NU_QMAX][24];
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    int idx; const char *nm = f.name();
    if (f.isDirectory() || sscanf(nm, "rec_%d.wav", &idx) != 1 || f.size() < NU_MIN_BYTES) continue;
    char p[48]; nu_done_path(nm, p, sizeof p);
    if (fs->exists(p)) { done++; continue; }
    pend++;
    int at = qn;
    while (at > 0 && strcmp(q[at - 1], nm) > 0) at--;
    if (at < NU_QMAX) { int last = qn < NU_QMAX ? qn : NU_QMAX - 1; for (int i = last; i > at; i--) strcpy(q[i], q[i - 1]); snprintf(q[at], 24, "%s", nm); if (qn < NU_QMAX) qn++; }
  }
  nu_pending = pend; nu_done_n = done; nu_qn = qn; memcpy(nu_q, q, sizeof nu_q); nu_gen++;
}

// ---------- the upload: one streaming multipart POST over TLS ----------
enum { NU_OK = 0, NU_RETRY, NU_FILE_BAD, NU_KEY_BAD, NU_NODEST, NU_ABORT };
static bool nu_line(WiFiClientSecure &c, char *o, size_t n, uint32_t until) {
  size_t i = 0;
  while ((int32_t)(until - millis()) > 0) {
    if (c.available()) { int ch = c.read(); if (ch < 0) continue; if (ch == '\n') { o[i] = 0; return true; } if (ch != '\r' && i < n - 1) o[i++] = (char)ch; }
    else if (!c.connected()) break;
    else vTaskDelay(pdMS_TO_TICKS(20));
  }
  o[i] = 0; return i > 0;
}
// returns an NU_* code; url gets the Notion page URL on NU_OK, msg a short reason otherwise
static int nu_post(const char *name, char *url, size_t un) {
  fs::FS *fs = rec_fs(); if (!fs) { snprintf(nu_msg, sizeof nu_msg, "no storage"); return NU_RETRY; }
  char key[96]; if (!nu_key_get(key, sizeof key)) { nu_key_ok = false; return NU_KEY_BAD; }
  char path[40]; snprintf(path, sizeof path, "/rec/%s", name);
  File f = fs->open(path, FILE_READ); if (!f) { snprintf(nu_msg, sizeof nu_msg, "file missing"); return NU_FILE_BAD; }
  uint32_t sz = f.size(); int num = 0; sscanf(name, "rec_%d", &num);
  char title[64]; time_t mt = f.getLastWrite();
  if (mt > (time_t)1767225600) { struct tm t; localtime_r(&mt, &t); char d[24]; strftime(d, sizeof d, "%d %b %H:%M", &t); snprintf(title, sizeof title, "Puck recording %d - %s", num, d); }
  else snprintf(title, sizeof title, "Puck recording %d", num);
  const char B[] = "----puck7e3b91";
  char head[360], tail[48];
  int hl = snprintf(head, sizeof head, "--%s\r\nContent-Disposition: form-data; name=\"title\"\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"%s\"\r\nContent-Type: audio/wav\r\n\r\n", B, title, B, name);
  int tl = snprintf(tail, sizeof tail, "\r\n--%s--\r\n", B);
  char req[420];
  int rl = snprintf(req, sizeof req, "POST /ios/upload?format=text HTTP/1.1\r\nHost: " NU_HOST "\r\nX-Device-Key: %s\r\nContent-Type: multipart/form-data; boundary=%s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", key, B, (unsigned)(hl + sz + tl));
  memset(key, 0, sizeof key);
  uint8_t *buf = (uint8_t *)heap_caps_malloc(8192, MALLOC_CAP_SPIRAM);
  if (!buf) { memset(req, 0, sizeof req); snprintf(nu_msg, sizeof nu_msg, "out of memory"); return NU_RETRY; }
  int rc = NU_RETRY; char body[160] = "";
  {
    WiFiClientSecure c; c.setCACert(GH_ROOT_CAS); c.setTimeout(20);
    if (!c.connect(NU_HOST, 443, 12000)) {
      char eb[48] = ""; int e = c.lastError(eb, sizeof eb); snprintf(nu_msg, sizeof nu_msg, "connect failed (%d)", e);
      memset(req, 0, sizeof req); free(buf); return NU_RETRY;
    }
    bool sent = c.write((const uint8_t *)req, rl) == (size_t)rl;
    memset(req, 0, sizeof req);
    sent = sent && c.write((const uint8_t *)head, hl) == (size_t)hl;
    nu_total = sz; nu_sent = 0; uint32_t spin = 0;
    while (sent && nu_sent < sz) {
      if (!nu_enabled || rec.state != REC_IDLE || WiFi.status() != WL_CONNECTED || fs_req == 1) { c.stop(); free(buf); f.close(); snprintf(nu_msg, sizeof nu_msg, "paused"); return NU_ABORT; }
      size_t want = min((uint32_t)8192, sz - nu_sent), n = f.read(buf, want);
      if (n == 0) { snprintf(nu_msg, sizeof nu_msg, "read error"); sent = false; rc = NU_RETRY; break; }
      if (c.write(buf, n) != n) { sent = false; break; }
      nu_sent += n; if ((++spin & 3) == 0) vTaskDelay(1);
    }
    f.close(); free(buf);
    if (sent && nu_sent == sz) sent = c.write((const uint8_t *)tail, tl) == (size_t)tl;
    if (!sent) snprintf(nu_msg, sizeof nu_msg, "send failed");   // the server may still have answered (e.g. 401): read below
    char ln[200]; uint32_t until = millis() + (sent ? 300000u : 4000u);   // the server answers after Notion has the file: can take a while
    if (nu_line(c, ln, sizeof ln, until) && !strncmp(ln, "HTTP/1.", 7)) {
      int code = atoi(ln + 9); bool chunked = false;
      while (nu_line(c, ln, sizeof ln, millis() + 5000) && ln[0]) if (!strncasecmp(ln, "transfer-encoding:", 18) && strcasestr(ln, "chunked")) chunked = true;
      if (chunked) nu_line(c, ln, sizeof ln, millis() + 3000);   // chunk size line
      size_t bl = 0; uint32_t bu = millis() + 4000;
      while (bl < sizeof body - 1 && (int32_t)(bu - millis()) > 0) { if (c.available()) body[bl++] = (char)c.read(); else if (!c.connected()) break; else vTaskDelay(pdMS_TO_TICKS(20)); }
      body[bl] = 0;
      for (char *p = body; *p; p++) if (*p == '\r' || *p == '\n') { *p = 0; break; }
      if (code == 200) {
        const char *u = strstr(body, "https://");
        if (u) { snprintf(url, un, "%s", u); rc = NU_OK; nu_msg[0] = 0; } else { snprintf(nu_msg, sizeof nu_msg, "bad server reply"); rc = NU_RETRY; }
      } else {
        snprintf(nu_msg, sizeof nu_msg, "%d %s", code, body);
        rc = code == 401 ? NU_KEY_BAD : code == 409 ? NU_NODEST : (code == 400 || code == 413 || code == 415) ? NU_FILE_BAD : NU_RETRY;
      }
    } else if (sent && rc == NU_RETRY) snprintf(nu_msg, sizeof nu_msg, "no reply from server");
    c.stop();
  }
  return rc;
}

static void nu_upload_one(const char *name) {
  fs::FS *fs = rec_fs(); char url[200] = "";
  snprintf(nu_cur, sizeof nu_cur, "%s", name); nu_active = true; nu_sent = 0; nu_total = 0;
  wifi_ps_type_t ps = WiFi.getSleep(); WiFi.setSleep(false);
  int rc = nu_post(name, url, sizeof url);
  WiFi.setSleep(ps);
  uint32_t now = millis();
  if (rc == NU_OK && fs) {
    if (!fs->exists(NU_DIR)) fs->mkdir(NU_DIR);
    char p[48]; nu_done_path(name, p, sizeof p);
    File d = fs->open(p, FILE_WRITE); if (d) { d.print(url); d.close(); }
    if (NuFail *nf = nu_fail_of(name, false)) nf->n = 0;
    nu_next_global = 0; nu_dirty = true;
  } else if (rc == NU_KEY_BAD) { nu_bad_key = true; nu_gen++; }
  else if (rc == NU_ABORT) { nu_next_global = now + 15000; }
  else {
    NuFail *nf = nu_fail_of(name, true); if (nf->n < 250) nf->n++;
    uint32_t b = rc == NU_FILE_BAD ? 6 * 3600000u : rc == NU_NODEST ? 1800000u : nu_backoff_ms(nf->n);
    nf->next = now + b; if (rc != NU_FILE_BAD) nu_next_global = now + min(b, (uint32_t)600000);
    nu_gen++;
  }
  nu_cur[0] = 0; nu_active = false;
  Serial.printf("[notion] %s -> %s\n", name, rc == NU_OK ? "uploaded" : nu_msg);   // never prints the key
  if (rc == NU_OK && nu_del_after) { rec_delete(name); nu_dirty = true; }
}

// ---------- key entry: short-lived LAN page behind a one-time 6-digit code shown on the puck ----------
static WebServer *nu_ws = NULL;
static char nu_code[8] = "";
static volatile int nu_enter_req = 0;       // UI -> net task: 1 open, 2 close
static uint32_t nu_ws_t0 = 0, nu_ws_close_at = 0; static int nu_tries = 0;
static const char NU_PAGE[] PROGMEM = "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><title>Puck</title>"
  "<body style='font:16px sans-serif;max-width:420px;margin:24px auto;padding:0 12px'><h3>Puck: Notion device key</h3>"
  "<form method=post action=/save>Code shown on the puck<br><input name=c inputmode=numeric maxlength=6 autocomplete=off style='width:100%;font-size:22px'><br><br>"
  "Device key (starts with dck_)<br><textarea name=k rows=3 style='width:100%' autocomplete=off></textarea><br><br><button style='font-size:18px'>Save</button></form>";
static bool nu_lan_only() {
  IPAddress r = nu_ws->client().remoteIP(), me = WiFi.localIP(), m = WiFi.subnetMask();
  return ((uint32_t)r & (uint32_t)m) == ((uint32_t)me & (uint32_t)m);
}
static void nu_ws_stop() { if (nu_ws) { nu_ws->stop(); delete nu_ws; nu_ws = NULL; } nu_code[0] = 0; }
static void nu_ws_reply(int c, const char *t) { nu_ws->send(c, "text/html", String("<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><body style='font:18px sans-serif;margin:24px'>") + t); }
static void nu_ws_start() {
  if (nu_ws || WiFi.status() != WL_CONNECTED) return;
  snprintf(nu_code, sizeof nu_code, "%06u", (unsigned)(esp_random() % 1000000)); nu_tries = 0; nu_ws_t0 = millis(); nu_ws_close_at = 0;
  nu_ws = new WebServer(80);
  nu_ws->on("/", HTTP_GET, []() { if (!nu_lan_only()) return nu_ws->send(403, "text/plain", "LAN only"); nu_ws->send_P(200, "text/html", NU_PAGE); });
  nu_ws->on("/save", HTTP_POST, []() {
    if (!nu_lan_only()) return nu_ws->send(403, "text/plain", "LAN only");
    if (nu_ws_close_at) return nu_ws_reply(410, "Already saved.");
    if (++nu_tries > 5) { nu_ws_close_at = millis() + 500; return nu_ws_reply(429, "Too many wrong codes. Open Enter key on the puck again."); }
    if (nu_ws->arg("c") != nu_code) return nu_ws_reply(403, "Wrong code. Go back and try again.");
    String k = nu_ws->arg("k"); k.trim();
    if (!nu_key_valid(k.c_str())) return nu_ws_reply(400, "That does not look like a device key (dck_...). Go back and paste it again.");
    { Preferences p; if (!p.begin("notion", false) || !p.putString("dk", k.c_str())) return nu_ws_reply(500, "Could not save on the puck."); p.end(); }
    nu_key_ok = true; nu_bad_key = false; nu_msg[0] = 0; for (auto &f : nu_fail) f.n = 0; nu_next_global = 0; nu_dirty = true; nu_gen++;
    nu_ws_close_at = millis() + 1500; nu_ws_reply(200, "Saved. You can close this page; uploads start by themselves.");
  });
  nu_ws->onNotFound([]() { nu_ws->send(404, "text/plain", "not found"); });
  nu_ws->begin();
}
static bool nu_fast() { return nu_ws != NULL; }
static bool nu_entering() { return nu_ws != NULL && nu_ws_close_at == 0; }

// ---------- status text for Settings ----------
static void nu_status_text(char *o, size_t n) {
  if (!nu_enabled) snprintf(o, n, "Off");
  else if (!nu_key_ok) snprintf(o, n, "No key yet");
  else if (nu_bad_key) snprintf(o, n, "Key rejected");
  else if (nu_active) {
    if (nu_total && nu_sent >= nu_total) snprintf(o, n, "Notion is processing");
    else snprintf(o, n, "Uploading %d%%", nu_total ? (int)((uint64_t)nu_sent * 100 / nu_total) : 0);
  }
  else if (fs_on) snprintf(o, n, "Paused (file sharing)");
  else if (WiFi.status() != WL_CONNECTED) snprintf(o, n, "Waiting for Wi-Fi");
  else if (rec.state != REC_IDLE) snprintf(o, n, "Waiting (recording)");
  else if (nu_pending == 0) snprintf(o, n, "All uploaded");
  else if (nu_next_global && (int32_t)(nu_next_global - millis()) > 0) snprintf(o, n, "Retry in %us", (unsigned)((nu_next_global - millis()) / 1000));
  else snprintf(o, n, "Starting...");
}

// ---------- net task hook (called every loop of net_task, ~5 Hz, or ~100 Hz while the key page is open) ----------
static uint32_t nu_boot_t = 0;
static void nu_service() {
  uint32_t now = millis();
  if (!nu_boot_t) { nu_boot_t = now ? now : 1; if (!nu_loaded) nu_load(); }
  if (nu_enter_req) { int r = nu_enter_req; nu_enter_req = 0; if (r == 1) nu_ws_start(); else nu_ws_stop(); }
  if (nu_ws) {
    nu_ws->handleClient();
    if ((nu_ws_close_at && (int32_t)(now - nu_ws_close_at) > 0) || now - nu_ws_t0 > 300000 || WiFi.status() != WL_CONNECTED) nu_ws_stop();
  }
  if (!nu_enabled || !nu_key_ok || nu_bad_key || WiFi.status() != WL_CONNECTED || rec.state != REC_IDLE || ota_active || fs_on || fs_req) { nu_req_now = false; return; }   // v28: paused while file sharing is on
  if (nu_dirty || rec.count != (int)nu_scan_count || now - nu_scan_t > 300000) { nu_scan(); }
  if (nu_pending == 0 || nu_qn == 0) { nu_req_now = false; return; }
  bool force = nu_req_now;
  if (!force) {
    if (now - nu_boot_t < 8000) return;
    if ((int32_t)(nu_next_global - now) > 0) return;
    if (g_bat.ok && g_bat.present && !g_bat.charging && g_bat.pct < 15) return;   // keep the last charge for recording
  }
  if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 12000) { snprintf(nu_msg, sizeof nu_msg, "low memory, retrying"); nu_next_global = now + 20000; return; }   // v29: TLS buffers live in PSRAM now (tls_mem.cpp); this only guards sockets/stack
  for (int i = 0; i < nu_qn; i++) {
    NuFail *f = nu_fail_of(nu_q[i], false);
    if (!force && f && f->n && (int32_t)(f->next - now) > 0) continue;
    nu_req_now = false; nu_upload_one(nu_q[i]); return;
  }
  nu_req_now = false;
}
