// SD card music player engine. See music_player.h. MP3 decoding: minimp3 (CC0, vendored as minimp3.h, MP3 layer III only).
#include "music_player.h"
#include "recorder.h"
#include "playlist.h"
#include "es8311.h"
#include "FS.h"
#include "SD_MMC.h"
#include "Preferences.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include <strings.h>
#include <stdlib.h>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"

#define M_MCK GPIO_NUM_2
#define M_BCK GPIO_NUM_48
#define M_WS  GPIO_NUM_38
#define M_DOUT GPIO_NUM_47
#define M_PA  9
#define OUT_HZ 44100
#define MBUF_SZ 8192            // SD read buffer (internal RAM, DMA-capable)
#define OB_FRAMES 512           // I2S write chunk (mono frames)
#define FADE_FRAMES 441         // 10 ms fade-in after start / seek (no clicks)
#define SAVE_EVERY_MS 60000

MusicInfo mus = {};
extern "C" bool rec_sd_ready();

static Playlist pl;
static SemaphoreHandle_t pl_mx = NULL;
static MusicTrack *trk = NULL;                       // PSRAM, PL_MAX entries
static volatile bool running = false, quit_req = false, scan_busy = false;
static volatile int cmd = 0, jump_idx = -1;          // 1 next, 2 prev, 3 jump to jump_idx
static volatile int32_t seek_ms = -1, first_ms = 0;
static char want_name[88] = "";                      // last track + position (from NVS / last pause): restored after a scan
static uint32_t want_pos = 0;
static i2s_chan_handle_t tx = NULL;
static es8311_handle_t dac_h = NULL;

#define PL_LOCK() xSemaphoreTake(pl_mx, portMAX_DELAY)
#define PL_UNLOCK() xSemaphoreGive(pl_mx)

static void set_msg(const char *m) { strncpy(mus.msg, m, sizeof mus.msg - 1); mus.msg[sizeof mus.msg - 1] = 0; mus.seq++; }
// v55: the last reason music could not start, kept for Settings > Storage (mus.msg is cleared on the next try)
static char last_fail[72] = "";
static TaskHandle_t aud_h = NULL;   // the audio worker: created once, kept (see audio_task_ensure)
#define AUD_STACK 24576
static void set_fail(const char *m) { set_msg(m); strncpy(last_fail, m, sizeof last_fail - 1); last_fail[sizeof last_fail - 1] = 0; Serial.printf("[music] FAIL: %s\n", m); }
static unsigned kb(size_t b) { return (unsigned)((b + 1023) / 1024); }
static size_t int_largest() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

static bool audio_task_ensure();
// ---------------- NVS ----------------
void music_save_state() {
  Preferences p;
  if (!p.begin("music", false)) return;
  if (mus.cur >= 0 && trk && mus.cur < mus.count) { strncpy(want_name, trk[mus.cur].name, sizeof want_name - 1); want_pos = mus.pos_ms; }
  if (want_name[0]) { p.putString("trk", want_name); p.putUInt("pos", want_pos); }
  p.putInt("vol", mus.vol); p.putBool("shf", mus.shuffle); p.putInt("rep", mus.repeat);
  p.end();
}
void music_init() {
  if (!pl_mx) pl_mx = xSemaphoreCreateMutex();
  Preferences p;
  mus.vol = 60; mus.cur = -1;
  if (p.begin("music", true)) {
    mus.vol = constrain(p.getInt("vol", 60), 0, 100);
    mus.shuffle = p.getBool("shf", false); mus.repeat = constrain(p.getInt("rep", 0), 0, 2);
    String s = p.getString("trk", ""); strncpy(want_name, s.c_str(), sizeof want_name - 1); want_pos = p.getUInt("pos", 0);
    p.end();
  }
  pl.shuffle = mus.shuffle; pl.repeat = mus.repeat; pl.rng = (uint32_t)esp_random() | 1;
  audio_task_ensure();   // v55: while internal RAM is still in one piece (a failure here is retried at the first Play)
}

const MusicTrack *music_track(int i) { return (trk && i >= 0 && i < mus.count) ? &trk[i] : NULL; }

// ---------------- ID3 ----------------
static uint32_t synchsafe(const uint8_t *b) { return ((uint32_t)(b[0] & 0x7F) << 21) | ((uint32_t)(b[1] & 0x7F) << 14) | ((uint32_t)(b[2] & 0x7F) << 7) | (b[3] & 0x7F); }
static uint32_t be32(const uint8_t *b) { return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]; }
// text frame body (first byte = encoding) -> printable ASCII only (the screen fonts have no CJK/accents); trimmed
static void id3_text(char *out, size_t n, const uint8_t *d, int len) {
  size_t j = 0; if (len < 2) { out[0] = 0; return; }
  int enc = d[0], i = 1;
  if (enc == 0 || enc == 3) {
    for (; i < len && j < n - 1; i++) { uint8_t c = d[i]; if (!c) break; if (c >= 32 && c < 127) out[j++] = (char)c; }
  } else {
    bool be = enc == 2;
    if (enc == 1 && len >= 3) { if (d[1] == 0xFE && d[2] == 0xFF) { be = true; i = 3; } else if (d[1] == 0xFF && d[2] == 0xFE) i = 3; }
    for (; i + 1 < len && j < n - 1; i += 2) { uint32_t ch = be ? ((d[i] << 8) | d[i + 1]) : ((d[i + 1] << 8) | d[i]); if (!ch) break; if (ch >= 32 && ch < 127) out[j++] = (char)ch; }
  }
  while (j > 0 && out[j - 1] == ' ') j--;
  out[j] = 0;
  const char *s = out; size_t lead = 0; while (s[lead] == ' ') lead++;
  if (lead) memmove(out, out + lead, j - lead + 1);
}
// size of the ID3v2 tag at the start of the file (0 = none); fills title/artist when t != NULL
static uint32_t id3_read(File &f, MusicTrack *t) {
  uint8_t h[10]; f.seek(0);
  if (f.read(h, 10) != 10) return 0;
  if (memcmp(h, "ID3", 3)) return 0;
  int ver = h[3]; uint32_t tag = synchsafe(h + 6), pos = 10, end = 10 + tag;
  if (!t || ver < 2 || ver > 4) return end;
  if ((h[5] & 0x40) && ver >= 3) { uint8_t e[4]; f.seek(10); if (f.read(e, 4) == 4) pos += (ver == 4 ? synchsafe(e) : be32(e) + 4); }
  int hl = ver == 2 ? 6 : 10; bool gt = false, ga = false;
  for (int it = 0; it < 48 && pos + hl <= end && !(gt && ga); it++) {
    uint8_t fh[10]; f.seek(pos);
    if (f.read(fh, hl) != hl || fh[0] == 0) break;
    uint32_t sz = ver == 2 ? (((uint32_t)fh[3] << 16) | (fh[4] << 8) | fh[5]) : ver == 3 ? be32(fh + 4) : synchsafe(fh + 4);
    if (sz == 0 || pos + hl + sz > end) break;
    bool isT = ver == 2 ? !memcmp(fh, "TT2", 3) : !memcmp(fh, "TIT2", 4);
    bool isA = ver == 2 ? !memcmp(fh, "TP1", 3) : !memcmp(fh, "TPE1", 4);
    if (isT || isA) {
      uint8_t tmp[96]; int n = sz > sizeof tmp ? sizeof tmp : sz;
      f.seek(pos + hl);
      if (f.read(tmp, n) == n) { if (isT) { id3_text(t->title, sizeof t->title, tmp, n); gt = true; } else { id3_text(t->artist, sizeof t->artist, tmp, n); ga = true; } }
    }
    pos += hl + sz;
  }
  return end;
}
static void id3v1_read(File &f, MusicTrack *t) {
  if (f.size() < 128) return;
  uint8_t b[128]; f.seek(f.size() - 128);
  if (f.read(b, 128) != 128 || memcmp(b, "TAG", 3)) return;
  auto cp = [](char *o, size_t n, const uint8_t *s, int len) { size_t j = 0; for (int i = 0; i < len && j < n - 1; i++) if (s[i] >= 32 && s[i] < 127) o[j++] = (char)s[i]; while (j && o[j - 1] == ' ') j--; o[j] = 0; };
  if (!t->title[0]) cp(t->title, sizeof t->title, b + 3, 30);
  if (!t->artist[0]) cp(t->artist, sizeof t->artist, b + 33, 30);
}

static bool is_wav_name(const char *n) { size_t l = strlen(n); return l > 4 && !strcasecmp(n + l - 4, ".wav"); }
static bool is_mp3_name(const char *n) { size_t l = strlen(n); return l > 4 && !strcasecmp(n + l - 4, ".mp3"); }

// ---------------- library scan (background) ----------------
static int cmp_name(const void *a, const void *b) { return strcasecmp(((const MusicTrack *)a)->name, ((const MusicTrack *)b)->name); }
static void scan_task(void *) {
  set_msg(""); mus.meta_done = 0;
  if (!trk) trk = (MusicTrack *)heap_caps_calloc(PL_MAX, sizeof(MusicTrack), MALLOC_CAP_SPIRAM);
  if (!trk) { mus.lib = MLIB_EMPTY; set_msg("out of memory"); scan_busy = false; vTaskDelete(NULL); }
  if (!rec_sd_ready()) { mus.count = 0; mus.cur = -1; mus.lib = MLIB_NOCARD; set_msg("No SD card"); scan_busy = false; vTaskDelete(NULL); }   // the UI shows the card text; Storage shows why
  if (!SD_MMC.exists("/music")) SD_MMC.mkdir("/music");   // so the folder is there to copy files into
  int n = 0;
  File d = SD_MMC.open("/music");
  if (d && d.isDirectory()) {
    File f = d.openNextFile();
    while (f && n < PL_MAX) {
      const char *nm = f.name();
      if (!f.isDirectory() && nm[0] != '.' && strlen(nm) < sizeof trk[0].name && (is_mp3_name(nm) || is_wav_name(nm))) {
        memset(&trk[n], 0, sizeof trk[n]); strcpy(trk[n].name, nm); n++;
      }
      f.close(); f = d.openNextFile();
    }
    if (f) f.close();
  }
  if (d) d.close();
  qsort(trk, n, sizeof trk[0], cmp_name);
  if (n == 0) { mus.count = 0; mus.cur = -1; mus.lib = MLIB_EMPTY; set_msg("No music found"); scan_busy = false; vTaskDelete(NULL); }
  int start = 0;
  for (int i = 0; i < n; i++) if (want_name[0] && !strcmp(trk[i].name, want_name)) { start = i; break; }
  PL_LOCK(); pl.shuffle = mus.shuffle; pl.repeat = mus.repeat; pl_reset(&pl, n, start, 0); int c = pl_cur(&pl); PL_UNLOCK();
  mus.pos_ms = (!strcmp(trk[start].name, want_name)) ? want_pos : 0; mus.dur_ms = 0;
  mus.count = n; mus.cur = c; mus.lib = MLIB_OK; set_msg("");
  Serial.printf("[music] %d tracks\n", n);
  for (int i = 0; i < n; i++) {   // ID3 titles in the background; the UI refreshes while meta_done grows
    if (is_mp3_name(trk[i].name)) {
      char p[96]; snprintf(p, sizeof p, "/music/%s", trk[i].name);
      File f = SD_MMC.open(p, FILE_READ);
      if (f) { id3_read(f, &trk[i]); if (!trk[i].title[0]) id3v1_read(f, &trk[i]); f.close(); }
    }
    mus.meta_done = i + 1;
    vTaskDelay(running ? 20 : 2);
  }
  mus.seq++;
  scan_busy = false;
  vTaskDelete(NULL);
}
void music_scan_async() {
  if (scan_busy || running) return;
  if (!pl_mx) pl_mx = xSemaphoreCreateMutex();
  scan_busy = true; mus.lib = MLIB_SCANNING; mus.seq++;
  if (xTaskCreatePinnedToCore(scan_task, "mscan", 6144, NULL, 1, NULL, 0) != pdPASS) { scan_busy = false; mus.lib = MLIB_NONE; char m[72]; snprintf(m, sizeof m, "No memory: scan task needs 6K, largest block %uK", kb(int_largest())); set_fail(m); }
}

// ---------------- audio output ----------------
static int vol_reg() { int v = constrain((int)mus.vol, 0, 100); return v == 0 ? 0 : 0xBF + (int)lroundf(2.0f * (-45.0f + 45.0f * v / 100.0f)); }   // 0xBF = 0 dB, 0.5 dB/step: -45..0 dB
static void vol_apply() { if (dac_h) es8311_write_reg_pub(dac_h, 0x32, (uint8_t)constrain(vol_reg(), 0, 255)); }
void music_set_volume(int v, bool save) {
  mus.vol = constrain(v, 0, 100);
  if (running) vol_apply();
  if (save) { Preferences p; if (p.begin("music", false)) { p.putInt("vol", mus.vol); p.end(); } }
}

static int16_t *ob = NULL;      // I2S write chunk
static int ob_n = 0, fade = 0;
static bool i2s_flush() {
  if (ob_n <= 0) return true;
  size_t w = 0; esp_err_t e = i2s_channel_write(tx, ob, ob_n * 2, &w, 1000);
  ob_n = 0; return e == ESP_OK;
}
static inline void emit(int s) {
  if (fade < FADE_FRAMES) { s = s * fade / FADE_FRAMES; fade++; }
  ob[ob_n++] = (int16_t)s;
  if (ob_n >= OB_FRAMES) i2s_flush();
}
// linear-interpolation resampler to 44.1 kHz (pass-through when the track is 44.1 kHz)
static uint32_t rs_step = 65536, rs_phase = 0; static int rs_prev = 0;
static inline void push_in(int m) {
  if (rs_step == 65536) { emit(m); return; }
  while (rs_phase < 65536) { emit(rs_prev + (int)(((int64_t)(m - rs_prev) * (int32_t)rs_phase) >> 16)); rs_phase += rs_step; }
  rs_phase -= 65536; rs_prev = m;
}

struct Src {
  bool wav; uint32_t start, size, len; int hz, ch;     // len = WAV data bytes
  uint32_t dur_ms; bool xing; uint8_t toc[100]; uint32_t xbytes;
};
static Src S;
static File mf;
static uint8_t *mbuf = NULL; static int16_t *pcm = NULL; static mp3dec_t *dec = NULL;
static int m_fill = 0, m_off = 0; static bool m_eof = false;
static uint32_t base_ms = 0; static uint64_t dec_frames = 0;   // position = base_ms + dec_frames / hz
static uint32_t wav_pos = 0;                                    // WAV: bytes of data consumed

static bool open_wav(MusicTrack *) {
  uint8_t h[12]; mf.seek(0);
  if (mf.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  uint32_t pos = 12; bool fmt = false;
  for (int it = 0; it < 32; it++) {
    uint8_t c[8]; mf.seek(pos);
    if (mf.read(c, 8) != 8) return false;
    uint32_t sz = c[4] | (c[5] << 8) | (c[6] << 16) | ((uint32_t)c[7] << 24);
    if (!memcmp(c, "fmt ", 4) && sz >= 16) {
      uint8_t f[16]; if (mf.read(f, 16) != 16) return false;
      int tag = f[0] | (f[1] << 8), bits = f[14] | (f[15] << 8);
      S.ch = f[2] | (f[3] << 8); S.hz = f[4] | (f[5] << 8) | (f[6] << 16) | ((uint32_t)f[7] << 24);
      if ((tag != 1 && tag != 0xFFFE) || bits != 16 || S.ch < 1 || S.ch > 2 || S.hz < 8000 || S.hz > 96000) return false;
      fmt = true;
    } else if (!memcmp(c, "data", 4)) {
      if (!fmt) return false;
      S.start = pos + 8; S.len = sz; if (S.start + S.len > S.size || !S.len) S.len = S.size - S.start;
      S.dur_ms = (uint32_t)((uint64_t)(S.len / (S.ch * 2)) * 1000 / S.hz);
      return true;
    }
    pos += 8 + sz + (sz & 1);
  }
  return false;
}
static bool open_mp3(MusicTrack *t) {
  uint32_t st = id3_read(mf, NULL); if (st >= S.size) st = 0;
  uint8_t *b = mbuf; mf.seek(st);
  int got = mf.read(b, 4096);
  if (got < 4) return false;
  mp3dec_init(dec);
  mp3dec_frame_info_t fi; memset(&fi, 0, sizeof fi);
  mp3dec_decode_frame(dec, b, got, pcm, &fi);
  if (!fi.frame_bytes || fi.hz < 8000 || fi.channels < 1 || fi.channels > 2) return false;
  S.hz = fi.hz; S.ch = fi.channels; S.start = st; S.xing = false; S.xbytes = 0; S.dur_ms = 0;
  const uint8_t *hd = b + fi.frame_offset;
  if (fi.frame_offset + 4 + 40 < got) {
    bool mpeg1 = hd[1] & 0x08, mono = (hd[3] >> 6) == 3;
    int side = mpeg1 ? (mono ? 17 : 32) : (mono ? 9 : 17), crc = (hd[1] & 1) ? 0 : 2;
    int off = fi.frame_offset + 4 + crc + side;
    if (off + 16 <= got && (!memcmp(b + off, "Xing", 4) || !memcmp(b + off, "Info", 4))) {
      uint32_t flags = be32(b + off + 4), frames = 0; int q = off + 8;
      if (flags & 1) { frames = be32(b + q); q += 4; }
      if (flags & 2) { S.xbytes = be32(b + q); q += 4; }
      if ((flags & 4) && q + 100 <= got) { memcpy(S.toc, b + q, 100); S.xing = true; }
      if (frames) S.dur_ms = (uint32_t)((uint64_t)frames * (mpeg1 ? 1152 : 576) * 1000 / S.hz);
    }
  }
  if (!S.dur_ms && fi.bitrate_kbps > 0) S.dur_ms = (uint32_t)((uint64_t)(S.size - st) * 8 / fi.bitrate_kbps);
  return true;
}
static void mp3_seek_to(uint32_t ms) {
  uint32_t dur = S.dur_ms; uint32_t byte;
  if (ms == 0 || !dur) byte = S.start;
  else {
    float f = constrain((float)ms / dur, 0.0f, 0.999f), total = S.xbytes ? (float)S.xbytes : (float)(S.size - S.start);
    if (S.xing) { float x = f * 100.0f; int a = (int)x; if (a > 99) a = 99; float fa = S.toc[a], fb = a < 99 ? S.toc[a + 1] : 256.0f; byte = S.start + (uint32_t)((fa + (fb - fa) * (x - a)) / 256.0f * total); }
    else byte = S.start + (uint32_t)(f * total);
  }
  if (byte > S.size) byte = S.size;
  mf.seek(byte); m_fill = m_off = 0; m_eof = false; mp3dec_init(dec); base_ms = ms; dec_frames = 0;
}
static void wav_seek_to(uint32_t ms) {
  uint32_t fr = (uint32_t)((uint64_t)ms * S.hz / 1000), by = fr * S.ch * 2; if (by > S.len) by = S.len;
  wav_pos = by; mf.seek(S.start + by); base_ms = ms; dec_frames = 0;
}
static void src_seek(uint32_t ms) {
  i2s_flush(); fade = 0; rs_phase = 0; rs_prev = 0;
  if (S.wav) wav_seek_to(ms); else mp3_seek_to(ms);
  mus.pos_ms = ms;
}

enum { T_END = 0, T_NEXT, T_PREV, T_JUMP, T_QUIT, T_ERR };
// plays one track; returns why it stopped
static int play_track(int idx, int32_t start_ms, uint32_t *last_save) {
  MusicTrack *t = &trk[idx];
  char path[96]; snprintf(path, sizeof path, "/music/%s", t->name);
  mf = SD_MMC.open(path, FILE_READ);
  if (!mf && rec_sd_recover()) mf = SD_MMC.open(path, FILE_READ);   // v55: card dropped / unmounted behind our back: remount once and retry
  if (!mf) { char m[72]; snprintf(m, sizeof m, "SD read failed: can't open %.30s", t->name); set_fail(m); return T_ERR; }
  S.size = mf.size(); S.wav = is_wav_name(t->name); S.dur_ms = 0;
  bool ok = S.wav ? open_wav(t) : open_mp3(t);
  if (!ok) { char m[72]; snprintf(m, sizeof m, S.wav ? "Not 16-bit WAV: %.40s" : "Not a playable MP3: %.36s", t->name); set_fail(m); mf.close(); return T_ERR; }
  rs_step = (uint32_t)(((uint64_t)S.hz << 16) / OUT_HZ); if (S.hz == OUT_HZ) rs_step = 65536;
  mus.dur_ms = S.dur_ms; mus.cur = idx; set_msg("");
  src_seek(start_ms > 0 ? (uint32_t)start_ms : 0);
  Serial.printf("[music] %s %d Hz %dch %lu ms\n", t->name, S.hz, S.ch, (unsigned long)S.dur_ms);
  int why = T_END;
  while (true) {
    if (quit_req) { why = T_QUIT; break; }
    if (cmd) {
      int c = cmd; cmd = 0;
      if (c == 1) { why = T_NEXT; break; }
      if (c == 2) { if (mus.pos_ms > 3000) src_seek(0); else { why = T_PREV; break; } }
      if (c == 3) { why = T_JUMP; break; }
    }
    if (seek_ms >= 0) { int32_t s = seek_ms; seek_ms = -1; src_seek((uint32_t)s); }
    if (S.wav) {
      uint32_t want = min<uint32_t>(4096, S.len - wav_pos);
      if (!want) break;
      int got = mf.read(mbuf, want & ~3u ? (want & ~3u) : want);
      if (got <= 0) break;
      int fr = got / (S.ch * 2); const int16_t *s = (const int16_t *)mbuf;
      for (int i = 0; i < fr; i++) push_in(S.ch == 2 ? ((int)s[2 * i] + s[2 * i + 1]) >> 1 : s[i]);
      wav_pos += fr * S.ch * 2; dec_frames += fr; mus.pos_ms = base_ms + (uint32_t)(dec_frames * 1000 / S.hz);
    } else {
      if (m_fill < 4096 && !m_eof) {
        if (m_off) { memmove(mbuf, mbuf + m_off, m_fill); m_off = 0; }
        int got = mf.read(mbuf + m_fill, MBUF_SZ - m_fill);
        if (got <= 0) m_eof = true; else m_fill += got;
      }
      if (m_fill <= 0) break;
      mp3dec_frame_info_t fi;
      int n = mp3dec_decode_frame(dec, mbuf + m_off, m_fill, pcm, &fi);
      if (!fi.frame_bytes) { if (m_eof) break; m_off += 1024 < m_fill ? 1024 : m_fill; m_fill -= 1024 < m_fill ? 1024 : m_fill; continue; }
      m_off += fi.frame_bytes; m_fill -= fi.frame_bytes;
      if (n > 0 && fi.hz == S.hz) {
        for (int i = 0; i < n; i++) push_in(fi.channels == 2 ? ((int)pcm[2 * i] + pcm[2 * i + 1]) >> 1 : pcm[i]);
        dec_frames += n; mus.pos_ms = base_ms + (uint32_t)(dec_frames * 1000 / S.hz);
      }
    }
    if (millis() - *last_save > SAVE_EVERY_MS) { *last_save = millis(); music_save_state(); }
  }
  mf.close();
  return why;
}

static void audio_session() {   // one playback session (was the whole task before v55)
  uint32_t last_save = millis(); int fails = 0;
  int idx = mus.cur; int32_t st = first_ms;
  while (true) {
    int why = play_track(idx, st, &last_save);
    st = 0;
    // v57: a track that "ended" without producing a single audio frame (corrupt file, a card that reads zeros) used to count as a normal end, so with
    // repeat on the worker looped over the list at full speed for ever (CPU 240 MHz, SD reads, no deep sleep). It is an error now: 3 in a row stop the session.
    if (why == T_END && dec_frames == 0) { char m[72]; snprintf(m, sizeof m, "No audio in %.40s", trk[idx].name); set_fail(m); why = T_ERR; }
    if (why == T_QUIT) break;
    if (why == T_ERR) {
      if (++fails >= 3) { if (!mus.msg[0]) set_fail("Can't play these files"); break; }
      PL_LOCK(); int n = pl_next(&pl, true); PL_UNLOCK();
      if (n < 0) break; idx = n; mus.cur = n; continue;
    }
    fails = 0;
    PL_LOCK();
    int n = -1;
    if (why == T_JUMP) { n = jump_idx; if (!pl_select(&pl, n)) n = -1; }
    else if (why == T_PREV) n = pl_prev(&pl);
    else n = pl_next(&pl, why == T_END);          // T_NEXT = button, T_END = ended by itself
    PL_UNLOCK();
    if (n < 0) {   // end of the list: stop on the first track
      PL_LOCK(); pl.pos = 0; mus.cur = pl_cur(&pl); PL_UNLOCK();
      mus.pos_ms = 0; mus.seq++; break;
    }
    idx = n; mus.cur = n; mus.seq++; music_save_state();
  }
  // close the audio session: amp off first (no pop), then I2S
  digitalWrite(M_PA, LOW);
  i2s_flush(); vTaskDelay(pdMS_TO_TICKS(30));
  i2s_channel_disable(tx); i2s_del_channel(tx); tx = NULL;
  free(ob); ob = NULL; heap_caps_free(mbuf); mbuf = NULL; heap_caps_free(pcm); pcm = NULL; heap_caps_free(dec); dec = NULL;
  music_save_state();
  mus.playing = false; running = false; mus.seq++;
}
// v55: ONE worker task for the whole uptime. Before, every Play created a task with a 24 KB internal-RAM stack; after a game had run, internal RAM
// was split into small pieces (long-lived small blocks sitting between freed ones) and that one contiguous 24 KB request failed ("Out of memory").
// The worker is created at boot, while the heap is still in one piece, and just sleeps between sessions (idle cost: nothing).
static void audio_task(void *) {
  for (;;) { ulTaskNotifyTake(pdTRUE, portMAX_DELAY); audio_session(); }
}
static bool audio_task_ensure() {
  if (aud_h) return true;
  if (xTaskCreatePinnedToCore(audio_task, "music", AUD_STACK, NULL, 4, &aud_h, 0) != pdPASS) { aud_h = NULL; return false; }
  Serial.printf("[music] audio worker created, stack %uK; internal largest block now %uK\n", kb(AUD_STACK), kb(int_largest()));
  return true;
}

// ---------------- control (UI task) ----------------
static void free_session_bufs() {
  heap_caps_free(mbuf); heap_caps_free(pcm); heap_caps_free(dec); heap_caps_free(ob); mbuf = NULL; pcm = NULL; dec = NULL; ob = NULL;
}
static void drop_i2s() { if (tx) { i2s_channel_disable(tx); i2s_del_channel(tx); tx = NULL; } digitalWrite(M_PA, LOW); }
// v55: every session buffer: internal RAM first, PSRAM when internal is fragmented; the first one that fits nowhere is named in `why`
static bool alloc_session_bufs(char *why, size_t wn) {
  free_session_bufs();
  mbuf = (uint8_t *)heap_caps_aligned_alloc(4, MBUF_SZ, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!mbuf) mbuf = (uint8_t *)heap_caps_aligned_alloc(4, MBUF_SZ, MALLOC_CAP_SPIRAM);
  if (!mbuf) { snprintf(why, wn, "No memory: need %uK read buffer, largest block %uK", kb(MBUF_SZ), kb(int_largest())); return false; }
  pcm = (int16_t *)heap_caps_malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!pcm) pcm = (int16_t *)heap_caps_malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  if (!pcm) { snprintf(why, wn, "No memory: need %uK decode buffer, largest block %uK", kb(MINIMP3_MAX_SAMPLES_PER_FRAME * 2), kb(int_largest())); return false; }
  dec = (mp3dec_t *)heap_caps_malloc(sizeof(mp3dec_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!dec) dec = (mp3dec_t *)heap_caps_malloc(sizeof(mp3dec_t), MALLOC_CAP_SPIRAM);
  if (!dec) { snprintf(why, wn, "No memory: need %uK decoder, largest block %uK", kb(sizeof(mp3dec_t)), kb(int_largest())); return false; }
  ob = (int16_t *)heap_caps_malloc(OB_FRAMES * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!ob) ob = (int16_t *)heap_caps_malloc(OB_FRAMES * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  if (!ob) { snprintf(why, wn, "No memory: need %uK audio buffer, largest block %uK", kb(OB_FRAMES * 2), kb(int_largest())); return false; }
  return true;
}
// I2S port: three tries with fewer DMA buffers (each buffer is a separate internal-RAM block), then the error code is shown
static esp_err_t open_i2s() {
  static const int descs[3] = {12, 8, 5};
  esp_err_t e = ESP_FAIL;
  for (int k = 0; k < 3; k++) {
    drop_i2s();
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    cc.dma_desc_num = descs[k]; cc.dma_frame_num = 480; cc.auto_clear = true;   // 12 x 480 = ~130 ms of audio buffered: rides out SD read hiccups
    e = i2s_new_channel(&cc, &tx, NULL);
    if (e != ESP_OK) { tx = NULL; delay(60); continue; }
    i2s_std_config_t sc = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(OUT_HZ),
      .slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
      .gpio_cfg = { .mclk = M_MCK, .bclk = M_BCK, .ws = M_WS, .dout = M_DOUT, .din = I2S_GPIO_UNUSED, .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false } },
    };
    sc.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    e = i2s_channel_init_std_mode(tx, &sc);
    if (e == ESP_OK) e = i2s_channel_enable(tx);
    if (e == ESP_OK) { if (k) Serial.printf("[music] I2S opened with %d DMA buffers (internal RAM is fragmented)\n", descs[k]); return ESP_OK; }
    delay(60);
  }
  drop_i2s();
  return e;
}
// codec: init, and on failure forget the handle (stale I2C state after the recorder / a reset), create it again and retry once
static esp_err_t open_codec() {
  const es8311_clock_config_t clk = { .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true, .mclk_frequency = OUT_HZ * 256, .sample_frequency = OUT_HZ };
  esp_err_t e = ESP_FAIL;
  for (int k = 0; k < 2; k++) {
    if (k && dac_h) { es8311_delete(dac_h); dac_h = NULL; delay(30); }
    if (!dac_h) dac_h = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
    if (!dac_h) { e = ESP_ERR_NO_MEM; continue; }
    e = es8311_init(dac_h, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16);
    if (e == ESP_OK) e = es8311_write_reg_pub(dac_h, 0x32, (uint8_t)constrain(vol_reg(), 0, 255));
    if (e == ESP_OK) e = es8311_microphone_config(dac_h, false);
    if (e == ESP_OK) return ESP_OK;
  }
  return e;
}
static bool session_begin(int idx, int32_t start_ms) {
  if (rec.state != REC_IDLE || rec_playing || talk_playing) { set_fail("Recorder is busy - stop it first"); return false; }
  auto fail = [&](const char *m) { set_fail(m); free_session_bufs(); drop_i2s(); return false; };
  if (!rec_sd_ready() && !rec_sd_recover()) {
    char m[72]; snprintf(m, sizeof m, "SD not mounted: %.42s", rec.sd[0] ? rec.sd : "no card answered"); return fail(m);
  }
  char why[72] = "";
  if (!audio_task_ensure()) { snprintf(why, sizeof why, "No memory: need %uK for the audio task, largest block %uK", kb(AUD_STACK), kb(int_largest())); return fail(why); }
  // v55: up to 3 tries (a freed container / a finished task may release a block a moment later) before giving up with the exact size
  bool got = false;
  for (int k = 0; k < 3 && !got; k++) { if (k) delay(120); got = alloc_session_bufs(why, sizeof why); }
  if (!got) return fail(why);
  pinMode(M_PA, OUTPUT); digitalWrite(M_PA, LOW);
  esp_err_t e = open_i2s();
  if (e != ESP_OK) { char m[72]; snprintf(m, sizeof m, "Audio port error: %s (internal largest %uK)", esp_err_to_name(e), kb(int_largest())); return fail(m); }
  e = open_codec();
  if (e != ESP_OK) { char m[72]; snprintf(m, sizeof m, "Speaker chip error: %s", e == ESP_ERR_NO_MEM ? "no memory" : esp_err_to_name(e)); return fail(m); }
  digitalWrite(M_PA, HIGH);
  quit_req = false; cmd = 0; seek_ms = -1; jump_idx = -1; ob_n = 0; fade = 0; first_ms = start_ms; mus.cur = idx;
  running = true; mus.playing = true; set_msg(""); last_fail[0] = 0;
  xTaskNotifyGive(aud_h);   // wake the worker: it runs audio_session()
  Serial.printf("[music] start: free internal %uK, largest %uK, PSRAM %uK\n", kb(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)), kb(int_largest()), kb(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  return true;
}

bool music_play(int idx, int32_t start_ms) {
  if (mus.lib != MLIB_OK || idx < 0 || idx >= mus.count) return false;
  if (running) {   // jump while playing: the task switches track
    if (idx == mus.cur && start_ms < 0) return true;
    jump_idx = idx; cmd = 3; return true;
  }
  if (start_ms < 0) start_ms = (idx == mus.cur) ? (int32_t)mus.pos_ms : 0;
  PL_LOCK(); bool ok = pl_select(&pl, idx); PL_UNLOCK();
  if (!ok) return false;
  mus.cur = idx; mus.pos_ms = start_ms;
  return session_begin(idx, start_ms);
}
void music_pause() {
  if (!running) return;
  quit_req = true;
  for (int i = 0; i < 600 && running; i++) delay(5);
  mus.playing = running;
}
void music_stop_for_rec() { if (running) { music_pause(); } }
void music_toggle() {
  if (running) { music_pause(); return; }
  if (mus.lib == MLIB_OK && mus.cur >= 0) music_play(mus.cur, -1);
  else if (mus.lib != MLIB_SCANNING) music_scan_async();
}
void music_next() {
  if (mus.lib != MLIB_OK) return;
  if (running) { cmd = 1; return; }
  PL_LOCK(); int n = pl_next(&pl, false); PL_UNLOCK();
  if (n >= 0) music_play(n, 0);
}
void music_prev() {
  if (mus.lib != MLIB_OK) return;
  if (running) { cmd = 2; return; }
  if (mus.pos_ms > 3000) { music_play(mus.cur, 0); return; }
  PL_LOCK(); int n = pl_prev(&pl); PL_UNLOCK();
  if (n >= 0) music_play(n, 0);
}
void music_seek_permille(int pm) {
  if (!mus.dur_ms || mus.cur < 0) return;
  uint32_t t = (uint32_t)((uint64_t)mus.dur_ms * constrain(pm, 0, 1000) / 1000);
  if (running) { seek_ms = (int32_t)t; } 
  mus.pos_ms = t;
}
void music_toggle_shuffle() {
  PL_LOCK(); pl_set_shuffle(&pl, !pl.shuffle); mus.shuffle = pl.shuffle; PL_UNLOCK();
  music_save_state();
}
void music_cycle_repeat() {
  PL_LOCK(); mus.repeat = pl_cycle_repeat(&pl); PL_UNLOCK();
  music_save_state();
}
bool music_active() { return running && !quit_req; }
bool music_scanning() { return scan_busy; }   // v60: library scan reading the SD card (blocks light sleep)

// v55: one line for Settings > Storage: is the audio worker held, and why the last Play failed
void music_diag(char *o, size_t n) {
  if (last_fail[0]) snprintf(o, n, "FAIL: %s", last_fail);
  else if (aud_h) snprintf(o, n, "ready, %uK task kept", kb(AUD_STACK));
  else snprintf(o, n, "no audio task yet");
}
