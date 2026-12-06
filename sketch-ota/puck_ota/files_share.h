// ================= File sharing (v28): browser page on the LAN for /music (upload, download, delete) and recordings (download, delete) =================
// Settings > Files > Start sharing. Same pattern as the v25 Notion key page: core WebServer on port 80, same-subnet clients only, a random
// 6-digit code shown on the puck (sent by the page as X-Code / ?c=), 5 wrong codes -> closed, closes after 10 min idle, when Wi-Fi drops
// or when the Files screen is closed. Uploads are raw request bodies (one file per POST) streamed to the SD card through a 32 KB PSRAM
// buffer, written to /music/.upload.tmp and renamed when complete. The Notion uploader and auto deep sleep pause while sharing is on.
// Included from puck_ota.ino after notion_sync.h (needs WebServer, rec_fs, rec_delete, mus, fs_req / fs_on declared in the sketch).
#pragma once
#include "SD_MMC.h"
#include <errno.h>

static WebServer *fs_ws = NULL;
static char fs_code[8] = "";
static int fs_tries = 0;
static uint32_t fs_last = 0, fs_close_at = 0;
static volatile bool fs_music_changed = false;        // music_ui rescans /music when set
static char fs_cur[48] = "";                           // UI: file being received ("" = idle)
static volatile uint32_t fs_rx = 0, fs_rx_total = 0;
static char fs_msg[48] = "";                           // UI: last result ("Got song.mp3", "Deleted ...")
static wifi_ps_type_t fs_ps_saved = WIFI_PS_MIN_MODEM;
#define FS_IDLE_MS 180000u   // v44: sharing closes itself after 3 min without a request (was 10 min with Wi-Fi power save off = ~100 mA for nothing)
#define FS_BUF 32768   // PSRAM fallback only; v38 prefers a 16/8/4 KB internal DMA-capable buffer (see fs_up_raw)
#define FS_TMP "/music/.upload.tmp"

static const char FS_PAGE[] PROGMEM = R"HTML(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>Puck files</title>
<style>body{font:15px -apple-system,Segoe UI,sans-serif;color:#37352f;max-width:640px;margin:24px auto;padding:0 14px}h2{font-size:22px}h3{font-size:16px;margin:22px 0 6px}
.r{display:flex;align-items:center;gap:8px;padding:7px 2px;border-bottom:1px solid #e9e9e7}.n{flex:1;word-break:break-all}.s{color:#787774;font-size:13px;white-space:nowrap}
a,button{color:#37352f;font:inherit}button{background:#fff;border:1px solid #dcdbd8;border-radius:6px;padding:4px 10px;cursor:pointer}button:hover{background:#efefed}
.g{color:#787774;font-size:13px}#drop{border:1px dashed #dcdbd8;border-radius:8px;padding:18px;text-align:center;margin:8px 0}#bar{height:6px;background:#e9e9e7;border-radius:3px;margin:8px 0}#bar i{display:block;height:6px;width:0;background:#37352f;border-radius:3px}
input{font:inherit;font-size:20px;padding:6px;width:9em;letter-spacing:3px}</style>
<h2>Puck files</h2><div id=L>Code shown on the puck<br><input id=c inputmode=numeric maxlength=6 autocomplete=off> <button onclick=go()>Open</button><p id=e class=g></p></div>
<div id=M hidden><p class=g id=fr></p><h3>Music</h3><div id=drop>Drop MP3 / WAV files here or <button onclick="f.click()">Choose files</button><input type=file id=f multiple accept=".mp3,.wav" hidden></div>
<div id=st class=g></div><div id=bar><i id=bi></i></div><div id=mu></div><h3>Recordings</h3><div id=re></div></div>
<script>
let C=sessionStorage.c||'',FREE=0,busy=0,up_p=0;const $=i=>document.getElementById(i);
function sz(b){return b>=1e9?(b/1e9).toFixed(1)+' GB':b>=1e6?(b/1e6).toFixed(1)+' MB':Math.ceil(b/1e3)+' KB'}
function esc(t){return t.replace(/[&<>"]/g,m=>'&#'+m.charCodeAt(0)+';')}
async function go(){if($('c').value)C=$('c').value.trim();let r=await fetch('/ls',{headers:{'X-Code':C}});
 if(r.status!=200){$('e').textContent=await r.text();$('L').hidden=false;$('M').hidden=true;return}
 sessionStorage.c=C;let j=await r.json();FREE=j.free;$('L').hidden=true;$('M').hidden=false;
 $('fr').textContent=j.sd?('SD card: '+sz(j.free)+' free'):'No SD card: music upload is off';
 $('mu').innerHTML=row(j.music,'m')||'<p class=g>No music yet</p>';$('re').innerHTML=row(j.recs,'r')||'<p class=g>No recordings</p>'}
function row(a,d){return a.map(x=>{let u='/dl?d='+d+'&c='+C+'&n='+encodeURIComponent(x[0]);return '<div class=r><span class=n>'+esc(x[0])+'</span><span class=s>'+sz(x[1])+
 '</span><a href="'+u+'" download="'+esc(x[0])+'">Download</a><button onclick="del(\''+d+'\',this)" data-n="'+esc(x[0])+'">Delete</button></div>'}).join('')}
async function del(d,b){let n=b.dataset.n;if(busy||!confirm('Delete '+n+'?'))return;
 let r=await fetch('/rm?d='+d+'&n='+encodeURIComponent(n),{method:'POST',headers:{'X-Code':C}});if(r.status!=200)alert(await r.text());go()}
function up1(fl){return new Promise(ok=>{let x=new XMLHttpRequest();x.open('POST','/up');x.setRequestHeader('X-Code',C);
 x.setRequestHeader('X-Name',encodeURIComponent(fl.name));x.setRequestHeader('X-Size',fl.size);x.setRequestHeader('Content-Type','application/octet-stream');
 let t0=Date.now();x.upload.onprogress=e=>{let p=up_p=e.loaded/fl.size;$('bi').style.width=(p*100)+'%';let s=e.loaded/Math.max(1,Date.now()-t0)/1e3;
 $('st').textContent=fl.name+'  '+Math.round(p*100)+'%  '+s.toFixed(2)+' MB/s'};x.onload=()=>ok(x.status==200?'':('HTTP '+x.status+' '+(x.responseText||x.statusText||'(no text from the puck)')));x.onerror=()=>ok('connection lost before the puck replied (sent '+Math.round(up_p*100)+'%)');x.onabort=()=>ok('aborted');x.ontimeout=()=>ok('timed out');x.send(fl)})}
async function up(fs){if(busy)return;fs=[...fs].filter(x=>/\.(mp3|wav)$/i.test(x.name));if(!fs.length){alert('Only MP3 or WAV files');return}
 let t=fs.reduce((a,x)=>a+x.size,0);if(t+2e6>FREE){alert('Not enough space on the SD card ('+sz(FREE)+' free)');return}
 busy=1;let bad=[];for(let i=0;i<fs.length;i++){$('bi').style.width=0;let e=await up1(fs[i]);if(e)bad.push(fs[i].name+': '+e)}
 busy=0;$('st').textContent=bad.length?bad.join('; '):('Uploaded '+fs.length+' file'+(fs.length>1?'s':''));$('bi').style.width=0;go()}
$('f').onchange=e=>up(e.target.files);let D=$('drop');D.ondragover=e=>{e.preventDefault()};D.ondrop=e=>{e.preventDefault();up(e.dataTransfer.files)};
$('c').onkeydown=e=>{if(e.key=='Enter')go()};if(C)go();
</script>)HTML";

static bool fs_active() { return fs_ws != NULL; }
static bool fs_hot() { return fs_ws != NULL && millis() - fs_last < 15000; }   // v44: a request/transfer in the last 15 s: radio awake + 240 MHz; otherwise modem sleep + normal CPU + slow polling
static bool fs_lan_only() {
  IPAddress r = fs_ws->client().remoteIP(), me = WiFi.localIP(), m = WiFi.subnetMask();
  return ((uint32_t)r & (uint32_t)m) == ((uint32_t)me & (uint32_t)m);
}
// LAN + code check for every API call; a wrong code counts toward the 5-try limit
static int fs_auth() {   // 0 ok, else HTTP status
  fs_last = millis();
  if (!fs_lan_only()) return 403;
  if (fs_tries > 5) return 429;
  String c = fs_ws->hasHeader("X-Code") ? fs_ws->header("X-Code") : fs_ws->arg("c");
  if (c.length() == 6 && c == fs_code) return 0;
  if (++fs_tries > 5) fs_close_at = millis() + 500;
  return 401;
}
static bool fs_reply_auth(int a) {
  if (!a) return false;
  fs_ws->send(a, "text/plain", a == 403 ? "LAN only" : a == 429 ? "Too many wrong codes. Start sharing again on the puck." : "Wrong code");
  return true;
}
// a plain file name inside one folder: no path parts, no hidden files, no quotes/control chars, short enough for the music list
static bool fs_name_ok(const char *n) {
  size_t l = strlen(n);
  if (l < 1 || l > 80 || n[0] == '.' || strstr(n, "..")) return false;
  for (size_t i = 0; i < l; i++) { unsigned char ch = n[i]; if (ch < 0x20 || ch == '/' || ch == '\\' || ch == ':' || ch == '"' || ch == '*' || ch == '?' || ch == '<' || ch == '>' || ch == '|') return false; }
  return true;
}
static bool fs_ext_ok(const char *n) { size_t l = strlen(n); return l > 4 && (!strcasecmp(n + l - 4, ".mp3") || !strcasecmp(n + l - 4, ".wav")); }
static bool fs_rec_name(const char *n) { int i; size_t l = strlen(n); return l < 24 && l > 8 && sscanf(n, "rec_%d", &i) == 1 && !strcmp(n + l - 4, ".wav") && fs_name_ok(n); }
// v35: SD_MMC.totalBytes() always reads FatFs drive "0:" (wrong when internal flash was mounted first); use the card's own drive
static bool fs_sd_ok() { uint64_t t = 0, f = 0; return rec_sd_space(&t, &f) && t > 0; }
static uint64_t fs_sd_free() { uint64_t t = 0, f = 0; return rec_sd_space(&t, &f) ? f : 0; }
static bool fs_is_playing(const char *n) { if (!mus.playing || mus.cur < 0) return false; const MusicTrack *t = music_track(mus.cur); return t && !strcmp(t->name, n); }
// resolve ?d=&n= to a storage + absolute path; only /music (SD) and the recordings folder are reachable
static fs::FS *fs_resolve(char *path, size_t pn, String &nm) {
  String d = fs_ws->arg("d"); nm = fs_ws->arg("n");
  if (!fs_name_ok(nm.c_str())) return NULL;
  if (d == "m") { if (!fs_sd_ok()) return NULL; snprintf(path, pn, "/music/%s", nm.c_str()); return &SD_MMC; }
  if (d == "r") { if (!fs_rec_name(nm.c_str())) return NULL; snprintf(path, pn, "/rec/%s", nm.c_str()); return rec_fs(); }
  return NULL;
}

// ---------- JSON listing (streamed in ~1 KB pieces) ----------
static char *fs_jb; static size_t fs_jl;
static void fs_jflush() { if (fs_jl) { fs_jb[fs_jl] = 0; fs_ws->sendContent(fs_jb, fs_jl); fs_jl = 0; } }
static void fs_jput(const char *s) { while (*s) { if (fs_jl >= 1000) fs_jflush(); fs_jb[fs_jl++] = *s++; } }
static void fs_jstr(const char *s) {
  char e[8]; fs_jput("\"");
  for (; *s; s++) { unsigned char ch = *s; if (ch == '"' || ch == '\\') { e[0] = '\\'; e[1] = ch; e[2] = 0; fs_jput(e); } else if (ch < 0x20) { snprintf(e, sizeof e, "\\u%04x", ch); fs_jput(e); } else { e[0] = ch; e[1] = 0; fs_jput(e); } }
  fs_jput("\"");
}
static void fs_jdir(fs::FS *fsys, const char *dir, bool recs) {
  if (!fsys) return;
  File d = fsys->open(dir); if (!d || !d.isDirectory()) return;
  bool first = true; char nb[24];
  for (File f = d.openNextFile(); f; f = d.openNextFile()) {
    const char *nm = f.name();
    if (f.isDirectory() || nm[0] == '.' || (recs ? !fs_rec_name(nm) : !fs_name_ok(nm))) continue;
    fs_jput(first ? "[" : ",["); first = false; fs_jstr(nm);
    snprintf(nb, sizeof nb, ",%u]", (unsigned)f.size()); fs_jput(nb);
  }
}
static void fs_ls() {
  if (fs_reply_auth(fs_auth())) return;
  char buf[1032]; fs_jb = buf; fs_jl = 0;
  bool sd = fs_sd_ok(); char nb[48];
  fs_ws->setContentLength(CONTENT_LENGTH_UNKNOWN); fs_ws->send(200, "application/json", "");
  snprintf(nb, sizeof nb, "{\"sd\":%d,\"free\":%llu,\"music\":[", sd ? 1 : 0, (unsigned long long)fs_sd_free()); fs_jput(nb);
  if (sd) fs_jdir(&SD_MMC, "/music", false);
  fs_jput("],\"recs\":[");
  if (rec.state == REC_IDLE) fs_jdir(rec_fs(), "/rec", true);
  fs_jput("]}"); fs_jflush(); fs_ws->sendContent("");
}

// ---------- download ----------
static void fs_dl() {
  if (fs_reply_auth(fs_auth())) return;
  char p[100]; String nm; fs::FS *fsys = fs_resolve(p, sizeof p, nm);
  if (!fsys) return fs_ws->send(400, "text/plain", "Bad file");
  File f = fsys->open(p, FILE_READ); if (!f || f.isDirectory()) return fs_ws->send(404, "text/plain", "Not found");
  snprintf(fs_cur, sizeof fs_cur, "Sending %s", nm.c_str());
  // v38: own send loop. The core's streamFile() copies 1360 bytes at a time (one select() + send() each); here 8-16 KB per read/send.
  size_t total = f.size(), cap = 16384;
  uint8_t *b = (uint8_t *)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM); if (!b) { cap = 4096; b = (uint8_t *)malloc(cap); }
  if (!b) { f.close(); fs_cur[0] = 0; return fs_ws->send(500, "text/plain", "Out of memory"); }
  fs_ws->sendHeader("Cache-Control", "no-store");
  fs_ws->setContentLength(total); fs_ws->send(200, "application/octet-stream", "");   // header only (known length), body follows
  NetworkClient &c = fs_ws->client(); uint32_t t0 = millis(), sent = 0;
  while (sent < total && c.connected()) {
    size_t n = f.read(b, min((size_t)cap, (size_t)(total - sent))); if (n == 0) break;
    if (c.write(b, n) != n) break;
    sent += n; fs_last = millis();
  }
  free(b); f.close(); fs_cur[0] = 0; fs_last = millis();
  uint32_t ms = millis() - t0; Serial.printf("[fs] sent %s %u/%u bytes in %u ms = %u KB/s\n", nm.c_str(), (unsigned)sent, (unsigned)total, (unsigned)ms, ms ? (unsigned)((uint64_t)sent * 1000 / 1024 / ms) : 0);
}

// ---------- delete ----------
static void fs_rm() {
  if (fs_reply_auth(fs_auth())) return;
  char p[100]; String nm; fs::FS *fsys = fs_resolve(p, sizeof p, nm);
  if (!fsys) return fs_ws->send(400, "text/plain", "Bad file");
  if (!fsys->exists(p)) return fs_ws->send(404, "text/plain", "Not found");
  bool ok;
  if (fs_ws->arg("d") == "r") {
    if (rec.state != REC_IDLE || rec_playing) return fs_ws->send(409, "text/plain", "The puck is recording or playing. Try again after.");
    ok = rec_delete(nm.c_str());   // same as the on-device delete: also removes /recsync/<name>.done
  } else {
    if (fs_is_playing(nm.c_str())) return fs_ws->send(409, "text/plain", "That song is playing now. Pause it first.");
    ok = SD_MMC.remove(p); if (ok) fs_music_changed = true;
  }
  snprintf(fs_msg, sizeof fs_msg, "%s %s", ok ? "Deleted" : "Could not delete", nm.c_str());
  fs_ws->send(ok ? 200 : 500, "text/plain", ok ? "ok" : "Delete failed");
}

// ---------- upload: raw body -> /music/.upload.tmp -> rename ----------
static File fs_uf; static uint8_t *fs_ub = NULL; static size_t fs_ubn = 0, fs_ubsz = 0; static bool fs_ub_dma = false; static uint32_t fs_t0 = 0, fs_up_bytes = 0;
static int fs_up_err = 0; static char fs_up_name[84]; static uint32_t fs_up_want = 0;
static const char *fs_up_txt = ""; static char fs_up_msg[96];   // fs_up_msg: error text that carries numbers (sizes)
static void fs_up_fail(int code, const char *t) {
  if (!fs_up_err) { fs_up_err = code; fs_up_txt = t; Serial.printf("[fs] upload FAILED http=%d reason=\"%s\" file=%s rx=%u/%u\n", code, t, fs_up_name, (unsigned)fs_up_bytes, (unsigned)fs_up_want); }
  if (fs_uf) { fs_uf.close(); SD_MMC.remove(FS_TMP); }
  if (fs_ub) { heap_caps_free(fs_ub); fs_ub = NULL; }
  fs_cur[0] = 0;
}
static bool fs_up_flush() {
  if (!fs_ubn) return true;
  bool ok = fs_uf.write(fs_ub, fs_ubn) == fs_ubn; fs_ubn = 0; return ok;
}
static void fs_up_raw() {
  HTTPRaw &r = fs_ws->raw();
  if (r.status == RAW_START) {
    fs_up_err = 0; fs_up_txt = ""; fs_ubn = 0; fs_rx = 0; fs_up_bytes = 0; fs_up_name[0] = 0;
    int a = fs_auth(); if (a) return fs_up_fail(a, a == 403 ? "LAN only" : "Wrong code");
    String n = WebServer::urlDecode(fs_ws->header("X-Name"));
    snprintf(fs_up_name, sizeof fs_up_name, "%s", n.c_str());
    fs_up_want = (uint32_t)strtoul(fs_ws->header("X-Size").c_str(), NULL, 10);
    if (n.length() > 80 || !fs_name_ok(fs_up_name) || !fs_ext_ok(fs_up_name)) return fs_up_fail(400, "Only MP3 or WAV files with a plain name (max 80 chars)");
    if (rec.state != REC_IDLE) return fs_up_fail(409, "The puck is recording. Try again after.");
    if (!fs_sd_ok()) return fs_up_fail(507, "No SD card in the puck");
    if (fs_sd_free() < (uint64_t)fs_up_want + 2000000ULL) return fs_up_fail(507, "Not enough space on the SD card");
    if (fs_is_playing(fs_up_name)) return fs_up_fail(409, "That song is playing now. Pause it first.");
    if (!SD_MMC.exists("/music")) SD_MMC.mkdir("/music");
    // v38: root cause of ~0.01 MB/s uploads: the 32 KB buffer was PSRAM. The SD host cannot DMA from PSRAM, so the IDF splits every write into
    // single 512-byte CMD24 blocks through a bounce buffer, and each block waits for the card to finish programming. An internal, 4-byte-aligned
    // DMA buffer lets FatFs issue one multi-block write per flush. Try 16 KB, 8 KB, 4 KB; PSRAM stays only as the last resort.
    fs_ub = NULL; fs_ub_dma = true;
    for (size_t sz = 16384; sz >= 4096 && !fs_ub; sz /= 2) { fs_ub = (uint8_t *)heap_caps_aligned_alloc(4, sz, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL); if (fs_ub) fs_ubsz = sz; }
    if (!fs_ub) { fs_ub_dma = false; fs_ubsz = FS_BUF; fs_ub = (uint8_t *)heap_caps_malloc(FS_BUF, MALLOC_CAP_SPIRAM); }
    if (!fs_ub) return fs_up_fail(500, "Out of memory");
    Serial.printf("[fs] upload buffer %uK %s\n", (unsigned)(fs_ubsz / 1024), fs_ub_dma ? "internal DMA" : "PSRAM (slow SD writes)");
    fs_t0 = millis(); fs_up_bytes = 0;
    SD_MMC.remove(FS_TMP);
    fs_uf = SD_MMC.open(FS_TMP, FILE_WRITE);
    if (!fs_uf) { snprintf(fs_up_msg, sizeof fs_up_msg, "Could not write to the SD card (open failed, errno %d)", errno); return fs_up_fail(500, fs_up_msg); }
    fs_rx_total = fs_up_want; snprintf(fs_cur, sizeof fs_cur, "%s", fs_up_name);
  } else if (r.status == RAW_WRITE) {
    if (fs_up_err || !fs_uf) return;
    fs_last = millis();
    size_t n = r.currentSize, off = 0;
    while (n) {
      size_t k = min(n, fs_ubsz - fs_ubn);
      memcpy(fs_ub + fs_ubn, r.buf + off, k); fs_ubn += k; off += k; n -= k;
      if (fs_ubn == fs_ubsz && !fs_up_flush()) return fs_up_fail(507, "SD card write failed (full?)");
    }
    fs_rx += r.currentSize; fs_up_bytes += r.currentSize;
  } else if (r.status == RAW_END) {
    if (fs_up_err || !fs_uf) return;
    if (!fs_up_flush()) return fs_up_fail(507, "SD card write failed (full?)");
    // v42 root cause: File::size() on a file that is still open calls stat(), and FatFs only updates the directory entry (the size stat reads)
    // on close/sync, so it returned a stale size and every upload was rejected as "Upload incomplete" after the last byte. Count the bytes we
    // wrote ourselves, close, then re-open the finished temp file and read its real size to prove the card holds all of them.
    fs_uf.flush(); fs_uf.close(); heap_caps_free(fs_ub); fs_ub = NULL;
    uint32_t got = 0; { File c = SD_MMC.open(FS_TMP, FILE_READ); if (c) { got = c.size(); c.close(); } }
    { uint32_t ms = millis() - fs_t0; Serial.printf("[fs] got %s rx=%u want=%u on-card=%u bytes in %u ms = %u KB/s\n", fs_up_name, (unsigned)fs_up_bytes, (unsigned)fs_up_want, (unsigned)got, (unsigned)ms, ms ? (unsigned)((uint64_t)fs_up_bytes * 1000 / 1024 / ms) : 0); }
    if (fs_up_want && fs_up_bytes != fs_up_want) { SD_MMC.remove(FS_TMP); snprintf(fs_up_msg, sizeof fs_up_msg, "Upload incomplete: the puck received %u of %u bytes", (unsigned)fs_up_bytes, (unsigned)fs_up_want); return fs_up_fail(400, fs_up_msg); }
    if (got != fs_up_bytes) { SD_MMC.remove(FS_TMP); snprintf(fs_up_msg, sizeof fs_up_msg, "SD card kept %u of %u bytes (card full or faulty?)", (unsigned)got, (unsigned)fs_up_bytes); return fs_up_fail(507, fs_up_msg); }
    char p[100]; snprintf(p, sizeof p, "/music/%s", fs_up_name);
    if (SD_MMC.exists(p)) SD_MMC.remove(p);   // same name: replace
    if (!SD_MMC.rename(FS_TMP, p)) { int er = errno; SD_MMC.remove(FS_TMP); snprintf(fs_up_msg, sizeof fs_up_msg, "Could not save the file (rename failed, errno %d)", er); return fs_up_fail(500, fs_up_msg); }
    fs_music_changed = true; fs_cur[0] = 0; snprintf(fs_msg, sizeof fs_msg, "Got %s", fs_up_name);
  } else {   // RAW_ABORTED
    fs_up_fail(400, "Upload interrupted");
  }
}
static void fs_up_done() {
  if (fs_uf || fs_ub) fs_up_fail(400, "Upload incomplete: the connection ended before the whole file arrived");   // connection ended without RAW_END
  if (fs_up_err) fs_ws->send(fs_up_err, "text/plain", fs_up_txt);
  else fs_ws->send(200, "text/plain", "ok");
}

// ---------- start / stop (net task only) ----------
static void fs_stop() {
  if (!fs_ws) return;
  if (fs_uf || fs_ub) fs_up_fail(400, "stopped");
  fs_ws->stop(); delete fs_ws; fs_ws = NULL; fs_code[0] = 0; fs_cur[0] = 0; fs_on = false;
  WiFi.setSleep(fs_ps_saved);
}
static void fs_start() {
  if (fs_ws || WiFi.status() != WL_CONNECTED) return;
  snprintf(fs_code, sizeof fs_code, "%06u", (unsigned)(esp_random() % 1000000)); fs_tries = 0; fs_last = millis(); fs_close_at = 0; fs_msg[0] = 0;
  fs_ws = new WebServer(80);
  static const char *hk[] = {"X-Code", "X-Name", "X-Size"};
  fs_ws->collectHeaders(hk, 3);
  fs_ws->on("/", HTTP_GET, []() { fs_last = millis(); if (!fs_lan_only()) return fs_ws->send(403, "text/plain", "LAN only"); fs_ws->send_P(200, "text/html", FS_PAGE); });
  fs_ws->on("/ls", HTTP_GET, fs_ls);
  fs_ws->on("/dl", HTTP_GET, fs_dl);
  fs_ws->on("/rm", HTTP_POST, fs_rm);
  fs_ws->on("/up", HTTP_POST, fs_up_done, fs_up_raw);
  fs_ws->onNotFound([]() { fs_ws->send(404, "text/plain", "not found"); });
  fs_ws->begin();
  fs_ps_saved = WiFi.getSleep(); WiFi.setSleep(false); if (getCpuFrequencyMhz() < 240) setCpuFrequencyMhz(240);   // modem sleep would cut throughput to a fraction
  fs_on = true;
}
// net task hook, every loop (10 ms while sharing)
static void fs_service() {
  if (fs_req) {
    int r = fs_req;
    if (r == 1 && (nu_ws || wn_wm_on())) { /* port 80 still taken: retry next loop */ }
    else { fs_req = 0; if (r == 1) fs_start(); else fs_stop(); }
  }
  if (!fs_ws) return;
  { static uint32_t chk = 0; uint32_t t = millis();   // v38: while sharing, keep Wi-Fi power save off and the CPU at full speed whatever else changed them
    if (t - chk > 1000) { chk = t; bool hot = fs_hot(); wifi_ps_type_t want = hot ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM; if (WiFi.getSleep() != want) WiFi.setSleep(want); } }   // v44: CPU speed is ps_tick()'s job (fs_hot -> 240)
  fs_ws->handleClient();
  uint32_t now = millis();
  if ((fs_close_at && (int32_t)(now - fs_close_at) > 0) || now - fs_last > FS_IDLE_MS || WiFi.status() != WL_CONNECTED) fs_stop();
}
