// Meeting recorder: ES7210 dual mic (I2S, 16 kHz) -> mono 16-bit WAV on microSD or internal FAT.
#include "recorder.h"
#include "music_player.h"   // v25: music_stop_for_rec() before anything takes the shared I2S port + codec
#include "ESP_I2S.h"
#include "es7210.h"
#include "es8311.h"
#include <algorithm>
#include "FS.h"
#include "SD_MMC.h"
#include "sd_test_util.h"
#include "esp_random.h"
#include <unistd.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_err.h"
#include "ff.h"
#include "FFat.h"
#include "Wire.h"
#include "esp_heap_caps.h"
#include <errno.h>
#include <stdarg.h>

#define PIN_MCK GPIO_NUM_2
#define PIN_BCK GPIO_NUM_48
#define PIN_WS  GPIO_NUM_38
#define PIN_DIN GPIO_NUM_39
#define PIN_DOUT GPIO_NUM_47
#define SR 16000
#define BYTES_PER_SEC (SR * 2)
#define RING_SZ (256 * 1024)
#define CHUNK_FRAMES 512

extern int es7210_last_wire_err, es7210_last_reg;
RecInfo rec;
volatile int g_spk_volume = 85;   // 0..100 -> ES8311 DAC -30..+12 dB (Settings > Sound)
volatile int g_mic_gain = 42;     // total mic gain dB 0..60 = PGA (<=33 dB) + ES7210 digital volume (Settings > Microphone)
static uint8_t es_addr = 0x40;
static I2SClass i2s;
static es7210_dev_handle_t es_h = NULL;
static fs::FS *store = nullptr;
static bool sd_ok = false, ffat_ok = false, codec_ok = false;
static uint8_t *ring = nullptr;
static volatile uint32_t head = 0, tail = 0;     // monotonically increasing byte counters
static volatile bool stop_req = false, cap_done = true;
static File wf;
static uint32_t data_bytes = 0;
static uint32_t start_free_bytes = 0;

// soft limiter: linear up to 24000, then smoothly compresses towards 32767 (no hard clipping)
static inline int soft_limit(int x) {
  const int K = 24000;
  int a = x < 0 ? -x : x;
  if (a <= K) return x;
  int over = a - K;                                  // 0..~41000 for a 2x sum
  int y = K + (int)(8767.0f * over / (over + 8767.0f));
  return x < 0 ? -y : y;
}

static void put_msg(const char *m) { strncpy(rec.msg, m, sizeof rec.msg - 1); rec.msg[sizeof rec.msg - 1] = 0; }

static void wav_header(uint8_t *h, uint32_t data_len) {
  uint32_t riff = 36 + data_len, sr = SR, br = BYTES_PER_SEC, fmtlen = 16;
  uint16_t fmt = 1, ch = 1, ba = 2, bps = 16;
  memcpy(h, "RIFF", 4); memcpy(h + 4, &riff, 4); memcpy(h + 8, "WAVEfmt ", 8);
  memcpy(h + 16, &fmtlen, 4); memcpy(h + 20, &fmt, 2); memcpy(h + 22, &ch, 2);
  memcpy(h + 24, &sr, 4); memcpy(h + 28, &br, 4); memcpy(h + 32, &ba, 2); memcpy(h + 34, &bps, 2);
  memcpy(h + 36, "data", 4); memcpy(h + 40, &data_len, 4);
}

// v32: the writer's SD/flash block is reserved ONCE at boot (rec_reserve_buffers, first thing in setup) and never freed.
// Root cause of "Save failed: no DMA buffer" (v30/v31): the 16 KB DMA block used to be allocated lazily when a recording started; by then
// Wi-Fi, LVGL, TLS, audio and game allocations had fragmented internal RAM and no 16 KB DMA-capable piece was left.
// Fallbacks: 16K -> 8K -> 4K internal DMA, then 16K PSRAM (SD_MMC copies non-DMA buffers through its own 512 B DMA bounce buffer per
// sector, and the flash driver copies PSRAM sources through internal RAM), so writes still work, only slower than from DMA RAM.
static uint8_t *wblk = nullptr; static uint32_t wblk_sz = 0; static bool wblk_ps = false;
void rec_reserve_buffers() {
  if (wblk) return;
  static const uint32_t SZ[3] = {16384, 8192, 4096};
  for (uint32_t s : SZ) { wblk = (uint8_t *)heap_caps_aligned_alloc(4, s, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL); if (wblk) { wblk_sz = s; break; } }
  if (!wblk) { wblk = (uint8_t *)heap_caps_aligned_alloc(4, 16384, MALLOC_CAP_SPIRAM); if (wblk) { wblk_sz = 16384; wblk_ps = true; } }
  Serial.printf("[rec] write block %uK %s\n", (unsigned)(wblk_sz / 1024), wblk ? (wblk_ps ? "PSRAM" : "DMA") : "NONE");
}
void rec_mem_text(char *o, size_t n) {
  snprintf(o, n, "wr %uK%s | RAM %uK max %uK DMA %uK", (unsigned)(wblk_sz / 1024), wblk ? (wblk_ps ? " PS" : "") : " none",
           (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
           (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024));
}
volatile bool rec_writer_alive = false;   // writer task still running (save in progress or stuck)
static char cur_path[40];
static fs::FS *wstore = nullptr;          // storage the current file lives on (fixed for the whole recording)
static char fail_step[64];                // first failing save step, with errno / byte counts (shown on screen)
static void fail(const char *fmt, ...) {
  if (fail_step[0]) return;
  va_list ap; va_start(ap, fmt); vsnprintf(fail_step, sizeof fail_step, fmt, ap); va_end(ap);
  { char m[64]; rec_mem_text(m, sizeof m); Serial.printf("[rec] FAIL %s (%s)\n", fail_step, m); }
}
// Header rewrite. v11: seek back to the END (not a remembered position) and report failures: an unchecked failed
// seek-back would have written audio over the start of the file.
static bool rewrite_header(uint32_t n, bool final_ = false) {
  uint8_t h[44]; wav_header(h, n);
  errno = 0;
  if (!wf.seek(0)) { if (final_) fail("header seek, errno %d", errno); return false; }
  if (wf.write(h, 44) != 44) { if (final_) fail("header write, errno %d", errno); return false; }
  if (final_) return true;                 // followed by close(), which flushes
  wf.flush();
  if (!wf.seek(0, SeekEnd)) { fail("seek to end, errno %d", errno); return false; }
  return true;
}

fs::FS *rec_fs() { return store; }
// Notion upload sidecar (/recsync/rec_XXXX.done) must never outlive its recording (file numbers can be reused)
static void sync_forget(const char *name) {
  size_t l = strlen(name); if (!store || l < 5) return;
  char p[48]; snprintf(p, sizeof p, "/recsync/%.*s.done", (int)(l - 4), name);
  if (store->exists(p)) store->remove(p);
}

static void scan_files(int *count, int *maxidx, char *lastname) {
  *count = 0; *maxidx = 0; if (lastname) lastname[0] = 0;
  if (!store) return;
  File d = store->open("/rec");
  if (!d || !d.isDirectory()) {   // v34: on SD this means the card went away (or was swapped) under a live mount: remount next time
    if (store == &SD_MMC && sd_ok) { sd_ok = false; Serial.println("[sd] /rec unreadable - will remount"); }
    return;
  }
  File f = d.openNextFile();
  while (f) {
    const char *nm = f.name();
    int idx;
    if (!f.isDirectory() && sscanf(nm, "rec_%d.wav", &idx) == 1) {
      (*count)++;
      if (idx >= *maxidx) { *maxidx = idx; if (lastname) strncpy(lastname, nm, 23), lastname[23] = 0; }
    }
    f = d.openNextFile();
  }
}

// v16: free/total space is cached here; the UI (Settings) reads the cache instead of hitting the SD card (f_getfree can be slow)
static volatile uint64_t g_free_cache = 0, g_total_cache = 0;
// v35: SD card size/free from the RIGHT FatFs drive. Arduino's SD_MMC.totalBytes()/usedBytes() always ask drive "0:"; when internal
// flash (FFat) got mounted first - e.g. as the fallback while the card was out - FFat owns "0:" and the SD card is "1:", so the
// card "size" was wrong (FFat's 4 MB) or 0. We try each FatFs volume and pick the one whose size matches the card.
// Result: true with sizes, or false with sd_fr = the FatFs error (FRESULT) of the card's volume (-1: no volume found).
static volatile int sd_fr = 0;
static bool sd_space(uint64_t *tot, uint64_t *fr) {
  uint64_t card = SD_MMC.cardSize(); int err = -1;
  for (int v = 0; v < FF_VOLUMES; v++) {
    char drv[3] = {(char)('0' + v), ':', 0}; FATFS *fs = NULL; DWORD fc = 0;
    FRESULT r = f_getfree(drv, &fc, &fs);
    if (r == FR_INVALID_DRIVE || r == FR_NOT_ENABLED) continue;          // no volume there
    if (r != FR_OK || !fs) { err = (int)r; continue; }                   // mounted but unreadable: most likely the card
#if FF_MAX_SS != FF_MIN_SS
    uint64_t ss = fs->ssize;
#else
    uint64_t ss = FF_MAX_SS;
#endif
    uint64_t t = (uint64_t)fs->csize * (fs->n_fatent - 2) * ss;
    if (card && t > card / 2 && t <= card) { *tot = t; *fr = (uint64_t)fc * fs->csize * ss; sd_fr = 0; return true; }
  }
  sd_fr = err; return false;
}
bool rec_sd_space(uint64_t *tot, uint64_t *fr) { return SD_MMC.cardType() != CARD_NONE && sd_space(tot, fr); }
static const char *fr_text(int r) {
  switch (r) { case 1: return "disk error"; case 2: return "internal error"; case 3: return "not ready"; case 13: return "no FAT file system";
    case 9: return "invalid object"; case 17: return "not enough memory"; case -1: return "volume not found"; default: return "error"; }
}
static uint32_t free_bytes() {
  uint64_t f = 0, t = 0;
  if (store == &SD_MMC) { if (!sd_space(&t, &f)) { t = 0; f = 0; } }
  else if (store == &FFat) { t = FFat.totalBytes(); f = FFat.freeBytes(); }
  g_free_cache = f; g_total_cache = t;
  return (uint32_t)min<uint64_t>(f, 0xFFFFFFFFULL);
}

static bool sd_failed = false, sd_fellback = false;
// v35: sd_failed is no longer "until reboot": a failed test/write only blocks new SD mount attempts for 30 s, then the next recording,
// music scan or Remount tries the card again. rec.sd keeps the stage + errno of the last failure for Settings > Storage.
static uint32_t sd_fail_ms = 0;
#define SD_BLOCKED() (sd_failed && millis() - sd_fail_ms < 30000)
static void sd_mark_failed() { sd_failed = true; sd_fail_ms = millis(); }
static const char *sd_stage = ""; static char sd_stage_buf[32];
// 8 KB write + read-back through an internal, 4-byte-aligned DMA buffer (never PSRAM)
static uint32_t sd_prev_seed = 0;
static char sd_caps[16] = "";                 // where the test buffer lives, for the diagnostics
static char sd_cmp_txt[96] = "";              // v50: the exact mismatch of the last failed compare
static SdCmp sd_last_cmp;
static const char *sd_buf_caps(const void *p) { return esp_ptr_internal(p) ? (esp_ptr_dma_capable(p) ? "int+DMA" : "int") : (esp_ptr_external_ram(p) ? "PSRAM!" : "other"); }
// One write + read-back trial. v50: a fresh hash pattern per trial (sd_test_util.h), the first mismatch is kept in sd_last_cmp / sd_cmp_txt,
// and every step names itself in sd_stage with its own errno.
static bool sd_selftest(int *err) {
  // 8 KB internal DMA buffer; else the reserved write block (internal DMA only, never PSRAM); else 2 KB internal DMA.
  uint32_t TN = 8192; bool own = true;
  uint8_t *b = (uint8_t *)heap_caps_aligned_alloc(4, 8192, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!b && wblk && !wblk_ps && !rec_writer_alive) { b = wblk; own = false; TN = wblk_sz < 8192 ? wblk_sz : 8192; }
  if (!b) { b = (uint8_t *)heap_caps_aligned_alloc(4, 2048, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL); if (b) TN = 2048; }
  if (!b) { *err = ENOMEM; sd_stage = "alloc test buffer"; return false; }
  snprintf(sd_caps, sizeof sd_caps, "%s %uK%s", sd_buf_caps(b), (unsigned)(TN / 1024), ((uintptr_t)b & 3) ? " UNALIGNED" : "");
  uint32_t seed = (esp_random() | 1u);
  sd_fill(b, TN, seed);
  bool ok = false; errno = 0; *err = 0; sd_cmp_txt[0] = 0;
  SD_MMC.remove("/_selftest.bin");
  File f = SD_MMC.open("/_selftest.bin", FILE_WRITE);
  if (!f) { *err = errno ? errno : EIO; sd_stage = "create file"; }
  else {
    errno = 0; size_t w = f.write(b, TN); int we = errno; f.flush(); f.close();   // flush + close: the data is on the card before it is read back
    if (w != TN) { *err = we ? we : EIO; snprintf(sd_stage_buf, sizeof sd_stage_buf, "write %uK (%u B done)", (unsigned)(TN / 1024), (unsigned)w); sd_stage = sd_stage_buf; }
    else ok = true;
  }
  if (ok) {   // reopen by path: retried, because a lookup right after a close was seen to miss (ENOENT) on this card
    memset(b, 0, TN); ok = false; File r; int tries = 0;
    for (; tries < 3; tries++) { if (tries) delay(100); errno = 0; r = SD_MMC.open("/_selftest.bin", FILE_READ); if (r) break; *err = errno ? errno : EIO; }
    if (!r) { sd_stage = "reopen file"; if (*err) Serial.printf("[sd] selftest reopen failed 3x, errno %d, exists %d\n", *err, (int)SD_MMC.exists("/_selftest.bin")); }
    else {
      if (tries) Serial.printf("[sd] selftest reopen needed %d retries\n", tries);
      errno = 0; size_t n = r.read(b, TN); int re = errno; uint32_t fsz = r.size(); r.close();
      if (n != TN) { *err = re ? re : EIO; snprintf(sd_stage_buf, sizeof sd_stage_buf, "read back (%u of %u B, file %u)", (unsigned)n, (unsigned)TN, (unsigned)fsz); sd_stage = sd_stage_buf; }
      else if (!sd_compare(b, TN, seed, sd_prev_seed, &sd_last_cmp)) { *err = 0; sd_stage = "data compare"; sd_cmp_text(sd_last_cmp, sd_cmp_txt, sizeof sd_cmp_txt); }
      else { ok = true; sd_stage = "verify"; }
    }
  }
  sd_prev_seed = seed;
  SD_MMC.remove("/_selftest.bin");
  if (own) heap_caps_free(b);
  return ok;
}

// ---------- v52: raw sector probe + POSIX trial, to tell WHERE a failing write test breaks ----------
// "data compare @0 got 00, ALL ZERO" with the right file size means the data never reached the card, or reads come back as zeros. These two checks
// go below FatFs (raw sectors through the same SDMMC driver) and beside it (plain stdio with fsync):
//   raw reads OK + gap write/read OK  -> the bus and the card are fine, the problem is the file system layer (format, exFAT, FAT corruption)
//   raw gap write reads back zeros    -> the card (or the supply/bus) drops writes, or it is a fake-capacity card
//   raw reads all zero / error        -> the data lines or the card are bad
static uint32_t sd_le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static int sd_nz(const uint8_t *b) { int n = 0; for (int i = 0; i < 512; i++) n += b[i] != 0; return n; }
extern const char *rec_power_note();   // puck_ota.ino: "batt 3.91V -120mA" / "usb"
static void sd_raw_probe(const char *tag, char *o, size_t n) {
  uint8_t *b = (uint8_t *)heap_caps_aligned_alloc(4, 512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), *orig = (uint8_t *)heap_caps_aligned_alloc(4, 512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!b || !orig) { snprintf(o, n, "%s raw: no buffer", tag); if (b) heap_caps_free(b); if (orig) heap_caps_free(orig); return; }
  uint32_t N = (uint32_t)SD_MMC.numSectors();
  bool rd0 = SD_MMC.readRAW(b, 0); int nz0 = rd0 ? sd_nz(b) : -1; bool sig = rd0 && b[510] == 0x55 && b[511] == 0xAA;
  uint32_t ps = sig ? sd_le32(b + 454) : 0, pz = sig ? sd_le32(b + 458) : 0;
  char head[72]; snprintf(head, sizeof head, "LBA0 %s nz%d%s part %u+%u of %u", rd0 ? "rd" : "RDERR", nz0, sig ? " 55AA" : " noMBR", (unsigned)ps, (unsigned)pz, (unsigned)N);
  char smp[40] = ""; uint32_t lbas[3] = {sig ? ps : 1, N / 2, N ? N - 1 : 0};
  for (int i = 0; i < 3; i++) { bool r = SD_MMC.readRAW(b, lbas[i]); int z = r ? sd_nz(b) : -1; char t[14]; snprintf(t, sizeof t, "%s%s", i ? " " : "", !r ? "ERR" : z ? "nz" : "ZERO"); strncat(smp, t, sizeof smp - strlen(smp) - 1); }
  char wr[56] = "gapWR skipped";
  if (sig && ps >= 64) {   // sectors between the MBR and the partition are unused (4 MB gap on SDXC): safe for a write test, original restored
    uint32_t lba = ps - 4; uint32_t seed = esp_random() | 1u; SdCmp c;
    bool ro = SD_MMC.readRAW(orig, lba); sd_fill(b, 512, seed);
    bool w = ro && SD_MMC.writeRAW(b, lba); memset(b, 0, 512); bool r = w && SD_MMC.readRAW(b, lba);
    if (!ro) snprintf(wr, sizeof wr, "gapWR read-orig ERR");
    else if (!w) snprintf(wr, sizeof wr, "gapWR write ERR @%u", (unsigned)lba);
    else if (!r) snprintf(wr, sizeof wr, "gapWR read ERR");
    else if (sd_compare(b, 512, seed, 0, &c)) snprintf(wr, sizeof wr, "gapWR ok @%u", (unsigned)lba);
    else snprintf(wr, sizeof wr, "gapWR BAD @%u: exp %02X got %02X %u/512%s", (unsigned)lba, c.exp, c.got, (unsigned)c.bad, c.all_zero ? " ALL ZERO" : "");
    if (ro) { SD_MMC.writeRAW(orig, lba); }   // restore
  }
  snprintf(o, n, "%s raw: %s; sample %s; %s", tag, head, smp, wr);
  heap_caps_free(b); heap_caps_free(orig);
}
// Same test as sd_selftest but through plain stdio with fflush + fsync (no Arduino File layer). Returns true when identical.
static bool sd_selftest_posix(char *why, size_t wn) {
  uint32_t TN = 4096; uint8_t *b = (uint8_t *)heap_caps_aligned_alloc(4, TN, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!b) { snprintf(why, wn, "posix: no buffer"); return false; }
  uint32_t seed = esp_random() | 1u; sd_fill(b, TN, seed); bool ok = false; SdCmp c;
  remove("/sdcard/_st2.bin");
  FILE *f = fopen("/sdcard/_st2.bin", "wb");
  if (!f) snprintf(why, wn, "posix: create errno %d", errno);
  else {
    size_t w = fwrite(b, 1, TN, f); fflush(f); fsync(fileno(f)); fclose(f);
    if (w != TN) snprintf(why, wn, "posix: wrote %u of %u", (unsigned)w, (unsigned)TN);
    else { memset(b, 0, TN); f = fopen("/sdcard/_st2.bin", "rb");
      if (!f) snprintf(why, wn, "posix: reopen errno %d", errno);
      else { size_t r = fread(b, 1, TN, f); fclose(f);
        if (r != TN) snprintf(why, wn, "posix: read %u of %u", (unsigned)r, (unsigned)TN);
        else if (!sd_compare(b, TN, seed, 0, &c)) snprintf(why, wn, "posix: @%u exp %02X got %02X%s", (unsigned)c.first, c.exp, c.got, c.all_zero ? " ALL ZERO" : "");
        else { ok = true; snprintf(why, wn, "posix ok"); } } } }
  remove("/sdcard/_st2.bin"); heap_caps_free(b); return ok;
}
static char sd_mode[16] = "";
const char *rec_sd_mode() { return sd_mode; }   // v38: "4-bit 20 MHz" etc. of the current mount
// v41: the IDF's own SD/FatFs error lines (tag + esp_err code) are what says WHY a mount failed; Arduino's begin() only returns false.
// Keep the last one while a mount attempt runs, so the Storage screen can show it.
static char sd_esp[44] = "";
static vprintf_like_t sd_old_vprintf = nullptr;
static int sd_log_hook(const char *fmt, va_list ap) {
  char l[160]; va_list c; va_copy(c, ap); vsnprintf(l, sizeof l, fmt, c); va_end(c);
  const char *e = strstr(l, "E ("); 
  if (e && e - l < 8 && (strstr(l, "sdmmc") || strstr(l, "vfs_fat") || strstr(l, "sdspi") || strstr(l, "diskio") || strstr(l, "gpio") || strstr(l, "sdhost"))) {
    const char *tag = strchr(e, ')'); tag = tag ? tag + 2 : e;
    char t[24] = {0}; const char *col = strchr(tag, ':'); size_t tl = col ? (size_t)(col - tag) : 0; if (tl > 0 && tl < sizeof t) memcpy(t, tag, tl);
    const char *hx = strstr(l, "0x"); const char *nm = ""; 
    if (hx) { unsigned long code = strtoul(hx, NULL, 16); nm = esp_err_to_name((esp_err_t)code); if (!strncmp(nm, "ESP_ERR_", 8)) nm += 8; else if (!strncmp(nm, "ESP_", 4)) nm += 4; }
    if (hx) snprintf(sd_esp, sizeof sd_esp, "%s %.12s %s", t, hx, nm); else snprintf(sd_esp, sizeof sd_esp, "%s", col ? col + 2 : tag);
    char *nl = strpbrk(sd_esp, "\r\n"); if (nl) *nl = 0;
  }
  return sd_old_vprintf ? sd_old_vprintf(fmt, ap) : vprintf(fmt, ap);
}
static bool sd_mount_try_inner() {   // 4-bit 20 MHz -> 1-bit 20 -> 10 -> 5 -> 1 MHz. v50: a config whose first write test fails gets 2 more tests;
                                     // it is accepted with a warning if any of them passes (flaky), and skipped if all 3 fail. v41: a second pass when the card answered but a test failed
  struct Cfg { bool one; int khz; } cfgs[5] = { {false, 20000}, {true, 20000}, {true, 10000}, {true, 5000}, {true, 1000} };
  bool pins = SD_MMC.setPins(15, 14, 16, 17, 12, 13);
  if (!pins) { snprintf(rec.sd, sizeof rec.sd, "SD error: setPins failed (pins 15,14,16,17,12,13)"); return false; }
  int lasterr = 0; bool card = false; sd_esp[0] = 0;
  char hist[120] = ""; static char raw_txt[2][150]; bool raw_done[2] = {false, false}; raw_txt[0][0] = raw_txt[1][0] = 0;   // one short entry per failed config: "4b20: data compare @12 exp 5A got 00" (the first 2 are kept)
  int hn = 0;
  for (int pass = 0; pass < 2; pass++) {
    if (pass) { if (!card) break; delay(300); }
    for (auto &c : cfgs) {
      SD_MMC.end();
      if (!SD_MMC.begin("/sdcard", c.one, false, c.khz, 10) || SD_MMC.cardType() == CARD_NONE) { Serial.printf("[sd] begin %s %d kHz failed: %s\n", c.one ? "1-bit" : "4-bit", c.khz, sd_esp); SD_MMC.end(); continue; }
      card = true;
      char mode[16]; snprintf(mode, sizeof mode, "%s %d MHz", c.one ? "1-bit" : "4-bit", c.khz / 1000);
      int err = 0, passed = 0, failed = 0; char first_fail[96] = "";
      uint32_t csz_mb = (uint32_t)(SD_MMC.cardSize() / 1048576ULL);
      for (int t = 0; t < 3; t++) {
        if (sd_selftest(&err)) { passed++; if (!failed) break; }   // first test passed: done (normal case, no extra time)
        else {
          failed++; lasterr = err;
          if (!first_fail[0]) snprintf(first_fail, sizeof first_fail, "%s%s%s", sd_stage, sd_cmp_txt[0] ? " " : "", sd_cmp_txt);
          Serial.printf("[sd] %s test %d failed at \"%s\", errno %d (%s) %s | buf %s%s%s\n", mode, t + 1, sd_stage, err, err ? strerror(err) : "-", sd_esp, sd_caps, sd_cmp_txt[0] ? " | " : "", sd_cmp_txt);
          if (failed == 1 && !raw_done[c.one]) {   // v52: first failure on this bus width: look below FatFs and beside it
            raw_done[c.one] = true; char px[80];
            sd_selftest_posix(px, sizeof px); sd_raw_probe(c.one ? "1b" : "4b", raw_txt[c.one], sizeof raw_txt[0]);
            snprintf(raw_txt[c.one] + strlen(raw_txt[c.one]), sizeof raw_txt[0] - strlen(raw_txt[c.one]), "; %s; card %u MB", px, (unsigned)csz_mb);
            Serial.printf("[sd] %s\n", raw_txt[c.one]);
          }
          delay(50);
        }
      }
      if (passed) {
        snprintf(sd_mode, sizeof sd_mode, "%s", mode);
        if (failed) snprintf(rec.sd, sizeof rec.sd, "SD WARN: flaky (%d of %d tests ok, %s) - first failure: %.40s", passed, passed + failed, mode, first_fail);
        else snprintf(rec.sd, sizeof rec.sd, "SD OK (%s)", mode);
        Serial.printf("[sd] %s%s%s\n", rec.sd, pass ? " (2nd pass)" : "", failed ? " - mounted anyway" : "");
        return true;
      }
      if (hn < 2) { int l = strlen(hist); snprintf(hist + l, sizeof hist - l, "%s%s: %.44s", l ? " ; " : "", c.one ? (c.khz >= 20000 ? "1b20" : "1b") : "4b20", first_fail); hn++; }
    }
  }
  SD_MMC.end();
  if (card) {
    sd_mark_failed();
    snprintf(rec.sd, sizeof rec.sd, "SD error: %s failed, errno %d (%s)%s%s | buf %s | %s | %s%s%s | %s | DMA %uK", sd_stage, lasterr, lasterr ? strerror(lasterr) : "none", sd_esp[0] ? " | " : "", sd_esp, sd_caps, hist,
             raw_txt[0], raw_txt[0][0] && raw_txt[1][0] ? " | " : "", raw_txt[1], rec_power_note(), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024));
    Serial.printf("[sd] %s\n", rec.sd);
  } else snprintf(rec.sd, sizeof rec.sd, "No SD card%s%s | DMA %uK", sd_esp[0] ? " | mount: " : "", sd_esp, (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024));
  return false;
}
volatile int rec_cpu_pin = 0;
static bool sd_mount_try_locked();
static void sd_reset_pins() {   // v47: forget any earlier host/pad state (pads left in an odd mode after a failed mount, a wake from deep sleep or a remount)
  static const int pins[] = {15, 14, 16, 17, 12, 13};
  for (int g : pins) { gpio_reset_pin((gpio_num_t)g); pinMode(g, INPUT_PULLUP); }
  delay(50);
}
static SemaphoreHandle_t sd_mtx() { static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex(); return m; }
static bool sd_mount_try() {
  // v50: ONE mount attempt at a time. The music scan (rec_sd_ready), the recorder (mount_storage) and Remount can each call this from different
  // tasks; two at once shared /_selftest.bin (one task's remove/write landed between the other's write and read-back = "data compare failed")
  // and called SD_MMC.end()/begin() under each other.
  xSemaphoreTakeRecursive(sd_mtx(), portMAX_DELAY);
  if (sd_ok) { xSemaphoreGiveRecursive(sd_mtx()); return true; }   // another task mounted it while we waited
  bool r = sd_mount_try_locked();
  xSemaphoreGiveRecursive(sd_mtx());
  return r;
}
static bool sd_mount_try_locked() {
  // v47: the SD host must not see a CPU clock change while it initialises the card: pin 240 MHz (power_save.h backs off while rec_cpu_pin > 0)
  rec_cpu_pin++; unsigned f0 = getCpuFrequencyMhz(); if (f0 < 240) { setCpuFrequencyMhz(240); delay(20); }
  Serial.printf("[sd] mount start: cpu was %u MHz, internal free %uK, largest DMA block %uK\n", f0, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024));
  sd_old_vprintf = esp_log_set_vprintf(sd_log_hook);
  bool ok = sd_mount_try_inner();
  if (!ok) { SD_MMC.end(); sd_reset_pins(); ok = sd_mount_try_inner(); if (ok) Serial.println("[sd] mounted after resetting the pads"); }   // v47: one more full pass from clean pads
  esp_log_set_vprintf(sd_old_vprintf ? sd_old_vprintf : vprintf); sd_old_vprintf = nullptr;
  rec_cpu_pin--;
  return ok;
}

// v25: read-only users of the SD card (music player): mount it if it is not mounted yet
static bool sd_alive(); static void sd_drop(const char *why); static bool mount_storage();
extern bool music_active();
extern "C" bool rec_sd_ready() {   // v34: also notices a card that was pulled/reinserted while mounted (music scan / play)
  if (sd_ok && rec.state == REC_IDLE && !rec_writer_alive && !rec_playing && !music_active() && !sd_alive()) sd_drop("card not answering (music)");
  if (!sd_ok && !SD_BLOCKED()) sd_ok = sd_mount_try();
  return sd_ok;
}
// v33: Settings > Storage "Remount SD" (card swapped or re-inserted). Forgets a previous SD failure, unmounts and runs the mount + write test
// again; then re-points the recorder at SD or internal flash. Never formats. Refused while recording, saving or playing music from the card.
bool rec_sd_remount(char *o, size_t n) {
  if (rec.state != REC_IDLE || rec_writer_alive || rec_playing || music_active()) { snprintf(o, n, "Busy - stop recording/music first"); return false; }
  xSemaphoreTakeRecursive(sd_mtx(), portMAX_DELAY);   // v50: no other task may mount/unmount meanwhile
  SD_MMC.end(); sd_ok = false; sd_failed = false; sd_fellback = false; rec.sd[0] = 0;
  sd_ok = sd_mount_try();   // true only if the card mounted AND passed the 8 KB write/read-back test (else rec.sd says why)
  mount_storage();          // re-points the recorder (SD or flash) and refreshes the free/total cache
  if (!sd_ok && !rec.sd[0]) snprintf(rec.sd, sizeof rec.sd, "No SD card");
  snprintf(o, n, "%s", rec.sd);
  Serial.printf("[sd] remount: %s\n", o);
  xSemaphoreGiveRecursive(sd_mtx());
  return sd_ok;
}

// v55: for the music player only: forget a sticky "SD failed" flag, unmount and mount again (no format, no write-test side effects on the recorder).
// Called when Play finds no card / can't open a file although music worked before; true when the card is mounted afterwards.
extern "C" bool rec_sd_recover() {
  if (rec.state != REC_IDLE || rec_writer_alive || rec_playing) return sd_ok;
  xSemaphoreTakeRecursive(sd_mtx(), portMAX_DELAY);
  Serial.println("[sd] music: recovering the card (unmount + mount)");
  SD_MMC.end(); sd_ok = false; sd_failed = false; sd_fellback = false; rec.sd[0] = 0;
  sd_ok = sd_mount_try();
  if (!sd_ok && !rec.sd[0]) snprintf(rec.sd, sizeof rec.sd, "No SD card");
  xSemaphoreGiveRecursive(sd_mtx());
  return sd_ok;
}

// v34: is the mounted card really still there? One raw sector read (a real bus command, not FatFs's cache). A card pulled out and
// put back is re-powered and no longer in transfer state, so this fails and the next mount starts from scratch.
// v35: /rec must be a FOLDER. A plain file called "rec"/"REC" at the card root (e.g. copied from a PC) made exists() true, so mkdir was
// skipped and every create of /rec/rec_NNNN.wav failed ("Can't create rec_0001.wav"). Such a file is renamed to /rec.bak (rec1.bak ...).
static bool ensure_rec_dir(fs::FS *fs) {
  { File d = fs->open("/rec"); if (d && d.isDirectory()) return true;
    bool isfile = (bool)d; d.close();
    if (isfile) {
      char bak[16] = "/rec.bak"; for (int i = 1; fs->exists(bak) && i < 50; i++) snprintf(bak, sizeof bak, "/rec%d.bak", i);
      bool r = fs->rename("/rec", bak); Serial.printf("[rec] /rec was a file -> %s %s\n", bak, r ? "renamed" : "RENAME FAILED");
      if (!r) { snprintf(rec.sd, sizeof rec.sd, "\"rec\" is a file on the card - rename it"); return false; }
    } }
  errno = 0; bool ok = fs->mkdir("/rec");
  if (!ok) { File d = fs->open("/rec"); ok = d && d.isDirectory(); }
  if (!ok) Serial.printf("[rec] mkdir /rec failed, errno %d\n", errno);
  return ok;
}
static bool sd_alive() {
  if (!sd_ok) return false;
  bool own = !wblk || rec_writer_alive;
  uint8_t *b = own ? (uint8_t *)heap_caps_malloc(512, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) : wblk;
  if (!b && own) b = (uint8_t *)heap_caps_malloc(512, MALLOC_CAP_8BIT);
  if (!b) return true;   // cannot check: assume fine
  bool ok = SD_MMC.readRAW(b, 0);
  if (own) heap_caps_free(b);
  return ok;
}
static void sd_drop(const char *why) { Serial.printf("[sd] %s - unmounting, will remount\n", why); SD_MMC.end(); sd_ok = false; sd_failed = false; rec.sd[0] = 0; }
static bool mount_storage() {
  if (sd_ok && !rec_writer_alive && !sd_alive()) sd_drop("card not answering (removed/reinserted?)");
  if (!sd_ok && !SD_BLOCKED()) sd_ok = sd_mount_try();
  if (sd_ok) { store = &SD_MMC; strcpy(rec.storage, "SD"); }
  else {
    if (!ffat_ok) ffat_ok = FFat.begin(true);
    if (ffat_ok) { store = &FFat; strcpy(rec.storage, "Flash"); } else store = nullptr;
  }
  if (!store) { put_msg("no storage"); return false; }
  if (!ensure_rec_dir(store)) Serial.println("[rec] /rec folder unusable");
  int c, m; scan_files(&c, &m, rec.last);
  rec.count = c;
  rec.free_secs = free_bytes() / BYTES_PER_SEC;
  return true;
}

static void capture_task(void *) {
  static int16_t st[CHUNK_FRAMES * 2];
  static int16_t mono[CHUNK_FRAMES];
  int skip = 4;  // discard first chunks (codec settling)
  while (!stop_req) {
    size_t got = i2s.readBytes((char *)st, sizeof st);
    if (got < sizeof st) { vTaskDelay(1); continue; }   // never spin: would starve the writer on this core
    if (skip > 0) { skip--; continue; }
    int peak = 0, pl = 0, pr = 0;
    for (int i = 0; i < CHUNK_FRAMES; i++) {
      int l = st[2 * i], r = st[2 * i + 1];
      int al = l < 0 ? -l : l, ar = r < 0 ? -r : r; if (al > pl) pl = al; if (ar > pr) pr = ar;
      int m = soft_limit(l + r);   // v10: SUM both mics (v1-v9 averaged them = -6 dB), soft-limited instead of clipping
      mono[i] = (int16_t)m;
      int a = m < 0 ? -m : m; if (a > peak) peak = a;
    }
    { static uint32_t lt = 0; static int mpl = 0, mpr = 0, mo = 0;
      mpl = max(mpl, pl); mpr = max(mpr, pr); mo = max(mo, peak);
      if (millis() - lt > 2000) { lt = millis(); Serial.printf("[mic] peak L=%d R=%d out=%d gain=%ddB\n", mpl, mpr, mo, (int)g_mic_gain); mpl = mpr = mo = 0; } }
    if (rec.state == REC_PAUSED) { rec.level = 0; continue; }   // keep I2S flowing, but write nothing while paused
    rec.level = (int)(sqrtf(peak / 12000.0f) * 100.0f); if (rec.level > 100) rec.level = 100;
    uint32_t n = sizeof mono;
    if (RING_SZ - (head - tail) < n) { rec.dropped += n; continue; }
    uint32_t off = head % RING_SZ, first = min<uint32_t>(n, RING_SZ - off);
    memcpy(ring + off, mono, first); if (n > first) memcpy(ring, (uint8_t *)mono + first, n - first);
    head += n;
  }
  i2s.end();          // the capture task owns I2S: stop it here, never from another task
  rec.level = 0;
  cap_done = true;
  vTaskDelete(NULL);
}

static void writer_task(void *) {
  uint8_t *blk = wblk; const uint32_t BLK_SZ = wblk_sz;   // v32: reserved at boot (rec_start refuses to start without it)
  if (!blk) { fail("no write buffer"); stop_req = true; }
  uint32_t last_hdr = 0;
  bool werr = false, hdr_live = true;
  rec_writer_alive = true;
  for (;;) {
    uint32_t avail = head - tail;
    bool finishing = cap_done;
    if (avail >= (BLK_SZ < 8192 ? BLK_SZ : 8192) || (finishing && avail > 0)) {
      uint32_t n = blk ? min<uint32_t>(avail, BLK_SZ) : avail;
      if (!blk) { tail += n; continue; }
      uint32_t off = tail % RING_SZ, first = min<uint32_t>(n, RING_SZ - off);
      memcpy(blk, ring + off, first); if (n > first) memcpy(blk + first, ring, n - first);
      errno = 0;
      size_t w = wf.write(blk, n);
      if (w != n && wstore == &SD_MMC && data_bytes == 0 && !sd_fellback) {   // SD refused the very first write: move this recording to internal flash
        int werrno = errno;
        Serial.printf("[rec] SD write failed (%u/%u, errno %d) -> falling back to internal flash\n", (unsigned)w, (unsigned)n, werrno);
        wf.close(); SD_MMC.remove(cur_path);
        if (!ffat_ok) ffat_ok = FFat.begin(true);
        if (ffat_ok) {
          ensure_rec_dir(&FFat);
          wf = FFat.open(cur_path, FILE_WRITE); uint8_t h[44]; wav_header(h, 0);
          if (wf && wf.write(h, 44) == 44) {
            wstore = &FFat; store = &FFat; strcpy(rec.storage, "Flash"); sd_fellback = true; sd_mark_failed(); sd_ok = false;
            snprintf(rec.sd, sizeof rec.sd, "SD error: write, errno %d - saved to flash", werrno);
            start_free_bytes = (uint32_t)FFat.freeBytes();
            errno = 0; w = wf.write(blk, n);
          }
        }
      }
      if (w != n) { fail("write %u/%u B at %lus, errno %d", (unsigned)w, (unsigned)n, (unsigned long)(data_bytes / BYTES_PER_SEC), errno); werr = true; stop_req = true; }
      tail += n; data_bytes += w;               // v11: count what was really written (was: what was asked)
      rec.secs = data_bytes / BYTES_PER_SEC;
      if (data_bytes + 65536 > start_free_bytes && !stop_req) { put_msg("storage full"); stop_req = true; }
      if (hdr_live && !werr && rec.secs >= last_hdr + 15) {   // crash safety: keep the header roughly current
        last_hdr = rec.secs;
        if (!rewrite_header(data_bytes)) { hdr_live = false; Serial.printf("[rec] live header rewrite failed, errno %d\n", errno); if (fail_step[0]) { werr = true; stop_req = true; } }
      }
      uint32_t used_secs = data_bytes / BYTES_PER_SEC, total = start_free_bytes / BYTES_PER_SEC;
      rec.free_secs = total > used_secs ? total - used_secs : 0;
    } else if (finishing) {
      break;
    } else vTaskDelay(pdMS_TO_TICKS(10));
  }
  // finalize (runs here, never on the UI task); each stage is shown on screen so a stall can be located
  put_msg("saving: header");
  bool hdr_ok = rewrite_header(data_bytes, true);
  // v38: size of the file as the still-open WRITE handle sees it (no path lookup): this is the truth if the reopen below cannot find it
  uint32_t hsz = 0;
  wf.flush();                                   // fflush + fsync before closing
  if (wf.seek(0, SeekEnd)) hsz = (uint32_t)wf.position();
  put_msg("saving: close");
  wf.close();
  put_msg("saving: check");
  uint32_t expect = data_bytes + 44, sz = 0; bool riff = false, listed_only = false;
  // v38: the verification reopen is by path (stat + fopen). Seen on the puck: it failed with ENOENT (errno 2) right after a good write
  // + close ("check reopen rec_0002.wav errno 2"). Retry (the first stat after a close can miss on a busy SD bus), and if it still
  // fails look for the file in the /rec directory listing before calling the save failed. The errno is kept in the message.
  int ropen_errno = 0; int ntry = 0;
  File chk;
  for (; ntry < 3; ntry++) {
    if (ntry) vTaskDelay(pdMS_TO_TICKS(150));
    errno = 0;
    chk = wstore->open(cur_path, FILE_READ);
    if (chk) break;
    ropen_errno = errno;
    Serial.printf("[rec] reopen %s try %d failed, errno %d\n", cur_path, ntry + 1, ropen_errno);
  }
  if (!chk) {
    uint32_t lsz = 0; int nfiles = 0; bool listed = false;
    { File d = wstore->open("/rec");
      if (d && d.isDirectory()) {
        File f = d.openNextFile();
        while (f) { nfiles++; if (!f.isDirectory() && !strcasecmp(f.name(), cur_path + 5)) { listed = true; lsz = (uint32_t)f.size(); } f = d.openNextFile(); }
      } }
    { char m[64]; rec_mem_text(m, sizeof m);
      Serial.printf("[rec] reopen diag: path %s fs %s sd_ok %d listed %d listsz %lu handlesz %lu files %d exists %d (%s)\n", cur_path,
                    wstore == &SD_MMC ? "SD" : "FFat", (int)sd_ok, (int)listed, (unsigned long)lsz, (unsigned long)hsz, nfiles, (int)wstore->exists(cur_path), m); }
    if (listed && lsz > 44) { listed_only = true; sz = lsz; riff = hdr_ok; }   // file is there, only the by-path open misses it
    else fail("check: reopen %s, errno %d (%s)", cur_path + 5, ropen_errno, listed ? "empty" : "not in /rec");
  } else {
    sz = chk.size(); uint8_t h[12] = {0};
    riff = chk.read(h, 12) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
    chk.close();
  }
  Serial.printf("[rec] save %s: expected %lu B, file %lu B (handle %lu B), header %s, riff %d, werr %d, reopen tries %d%s\n", cur_path,
                (unsigned long)expect, (unsigned long)sz, (unsigned long)hsz, hdr_ok ? "ok" : "FAILED", riff, werr, ntry + 1, listed_only ? " LISTING ONLY" : "");
  bool kept = (chk || listed_only) && sz > 44;
  // the file is the truth: if it holds audio but the header disagrees (or never got written), repair the header in place
  if (kept && !listed_only && (!hdr_ok || !riff || sz != expect)) {
    uint32_t dl = (sz - 44) & ~1u;
    File fx = wstore->open(cur_path, "r+");
    uint8_t h[44]; wav_header(h, dl);
    bool fixed = fx && fx.seek(0) && fx.write(h, 44) == 44;
    if (fx) fx.close();
    Serial.printf("[rec] header repaired to %lu B data: %s\n", (unsigned long)dl, fixed ? "ok" : "FAILED");
    if (!fixed) fail("header repair (expected %lu B, file %lu B)", (unsigned long)expect, (unsigned long)sz);
    else if (!werr) fail_step[0] = 0;   // size/header mismatch only: file is valid now, not a failure
  }
  if ((chk || listed_only) && sz <= 44 && data_bytes > 0) fail("check: file %lu B, expected %lu B", (unsigned long)sz, (unsigned long)expect);
  int c, m; scan_files(&c, &m, rec.last);
  rec.count = c;
  if (!fail_step[0]) put_msg(sd_fellback ? "Saved to internal (SD error)" : "saved");
  else {
    char b[sizeof rec.msg]; snprintf(b, sizeof b, "Save failed: %s%s", fail_step, kept ? " (partial file kept)" : "");
    put_msg(b);
  }
  rec.free_secs = free_bytes() / BYTES_PER_SEC;
  rec.state = REC_IDLE;
  rec_writer_alive = false;
  vTaskDelete(NULL);
}

static void i2c_scan() {
  char *p = rec.i2c; size_t left = sizeof rec.i2c;
  int n = snprintf(p, left, "I2C:"); p += n; left -= n;
  for (int a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0 && left > 5) { n = snprintf(p, left, " %02X", a); p += n; left -= n; }
  }
}

static bool addr_present(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

// NOTE: es7210_config_volume() only accepts -95..32 dB; v2/v3 passed 40 (copied from Waveshare's sample) -> ESP_ERR_INVALID_ARG
// with no I2C error, shown as "es7210 cfg err". Now 0 dB (analog gain is set separately to 30 dB).
// Configure ES7210 at es_addr. Call with I2S already running so MCLK is present (as in Waveshare's apps).
static bool codec_configure(char *err, size_t en) {
  if (es_h) { es7210_del_codec(es_h); es_h = NULL; }
  es7210_i2c_config_t cfg = {}; cfg.i2c_addr = es_addr;
  es7210_last_wire_err = 0; es7210_last_reg = -1;
  if (es7210_new_codec(&cfg, &es_h) != ESP_OK) { snprintf(err, en, "es7210 alloc fail"); return false; }
  es7210_codec_config_t cc = {};
  cc.i2s_format = ES7210_I2S_FMT_I2S; cc.mclk_ratio = 256; cc.sample_rate_hz = SR;
  cc.bit_width = ES7210_I2S_BITS_16B; cc.mic_bias = ES7210_MIC_BIAS_2V87; int tg = constrain((int)g_mic_gain, 0, 60), pga = min(tg, 33) / 3;   // PGA index 0..11 = 0..33 dB
  cc.mic_gain = (es7210_mic_gain_t)pga;
  cc.flags.tdm_enable = false;
  if (es7210_config_codec(es_h, &cc) != ESP_OK || es7210_config_volume(es_h, (int8_t)(tg - pga * 3)) != ESP_OK) {
    if (es7210_last_wire_err) snprintf(err, en, "i2c e%d @0x%02X reg 0x%02X", es7210_last_wire_err, es_addr, es7210_last_reg);
    else snprintf(err, en, "es7210 cfg err @0x%02X", es_addr);
    return false;
  }
  return true;
}

static bool i2s_open() {
  i2s.setPins(PIN_BCK, PIN_WS, PIN_DOUT, PIN_DIN, PIN_MCK);
  i2s.setTimeout(1000);
  return i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
}

// Open I2S (MCLK on), configure codec; tries addresses 0x40-0x43 that answer on the bus.
static bool mic_open(char *err, size_t en) {
  if (!i2s_open()) { snprintf(err, en, "i2s begin failed"); return false; }
  delay(30);
  bool found = false;
  for (uint8_t a = 0x40; a <= 0x43; a++) {
    if (!addr_present(a)) continue;
    found = true; es_addr = a;
    if (codec_configure(err, en)) { delay(20); return true; }
  }
  if (!found) snprintf(err, en, "no ES7210 at 0x40-0x43");
  i2s.end();
  return false;
}

// v36: mount the SD card FIRST THING at boot (from setup, before Wi-Fi, the UI and the games hub).
// Regression since v31: building the games hub calls lemon_hub_text() -> gm_load() -> FFat.begin(), which ran BEFORE rec_init(). Internal
// flash then took FatFs drive "0:" and the SD card became drive "1:". Arduino's SD_MMC.totalBytes()/usedBytes() hard-code drive "0:", so
// every SD size / free-space figure was really internal flash's (4 MB) or 0, which broke "Rec. space", the free-space check before a
// recording and the Files page's SD check. v35 reads the card's own drive (sd_space); v36 also restores the v29 mount order.
void rec_sd_early_mount() {
  if (sd_ok) return;
  sd_ok = sd_mount_try();
  Serial.printf("[sd] early mount: %s\n", rec.sd);
}
bool rec_init() {
  char keep_sd[sizeof rec.sd]; memcpy(keep_sd, rec.sd, sizeof keep_sd);   // v36: keep the early-mount result
  memset((void *)&rec, 0, sizeof rec);
  memcpy(rec.sd, keep_sd, sizeof keep_sd);
  strcpy(rec.mic, "mic: not tested");
  i2c_scan();
  ring = (uint8_t *)heap_caps_malloc(RING_SZ, MALLOC_CAP_SPIRAM);
  if (!ring) { put_msg("no PSRAM"); snprintf(rec.mic, sizeof rec.mic, "mic: no PSRAM"); return false; }
  char err[48];
  if (mic_open(err, sizeof err)) {
    // self-test: read ~0.25 s and report level so we know audio really flows
    static int16_t t[CHUNK_FRAMES * 2]; int peak = 0, ok = 0;
    for (int i = 0; i < 12; i++) {
      size_t g = i2s.readBytes((char *)t, sizeof t);
      if (g == sizeof t) { ok++; if (i >= 4) for (int k = 0; k < CHUNK_FRAMES * 2; k++) { int a = abs((int)t[k]); if (a > peak) peak = a; } }
    }
    i2s.end();
    codec_ok = ok >= 8;
    if (codec_ok) snprintf(rec.mic, sizeof rec.mic, "mic: ok @0x%02X peak %d", es_addr, peak);
    else snprintf(rec.mic, sizeof rec.mic, "mic: i2s read timeout @0x%02X (%d/12)", es_addr, ok);
  } else snprintf(rec.mic, sizeof rec.mic, "mic: %s", err);
  if (!sd_ok) sd_failed = false;   // v41: the early mount at boot failed (or never ran): try the card once more here, not blocked for 30 s
  bool ok = mount_storage();
  if (ok && codec_ok) put_msg("ready"); else if (!codec_ok) put_msg("mic problem");
  return ok && codec_ok;
}

void rec_start() {
  if (rec.state != REC_IDLE || !ring) return;
  music_stop_for_rec();
  if (rec_writer_alive) { put_msg("previous save stuck - restart puck"); return; }
  if (rec_playing) { put_msg("stop playback first"); return; }
  if (!wblk) rec_reserve_buffers();   // v32: never start capturing without somewhere to write it
  if (!wblk) { char m[64]; rec_mem_text(m, sizeof m); char b[sizeof rec.msg]; snprintf(b, sizeof b, "No write buffer - restart puck (%s)", m); put_msg(b); Serial.printf("[rec] %s\n", b); return; }
  if (!mount_storage()) return;
  // v34: create the file; on SD a failure (stale mount after the card was pulled/reinserted) remounts and retries once, then falls back
  // to internal flash with a clear message. v33 and earlier reset errno AFTER open, so the message always said "errno 0".
  char path[40]; uint8_t h[44]; wav_header(h, 0); bool sd_note = false;
  for (int attempt = 0; ; attempt++) {
    int c, maxidx; scan_files(&c, &maxidx, nullptr);
    int idx = maxidx + 1;
    do snprintf(path, sizeof path, "/rec/rec_%04d.wav", idx++); while (store->exists(path) && idx < 10000);   // never overwrite
    bool on_sd = store == &SD_MMC; int err = 0; bool ok = false;
    start_free_bytes = free_bytes();
    if (on_sd && g_total_cache == 0) start_free_bytes = 0x7FFFFFFF;   // v35: size unreadable is not fatal on its own: try the create
    else if (start_free_bytes < 200000) { put_msg("storage full"); return; }
    else {
      errno = 0; wf = store->open(path, FILE_WRITE); err = errno;
      if (wf) { errno = 0; if (wf.write(h, 44) == 44) ok = true; else { err = errno; wf.close(); store->remove(path); } }
      if (!err && !ok) err = EIO;
    }
    if (ok) break;
    Serial.printf("[rec] create %s on %s failed, errno %d (try %d)\n", path + 5, on_sd ? "SD" : "flash", err, attempt + 1);
    if (!on_sd || attempt >= 2) { char b[sizeof rec.msg]; snprintf(b, sizeof b, "Can't create %s on %s (errno %d)", path + 5, on_sd ? "SD" : "flash", err); put_msg(b); return; }
    SD_MMC.end(); sd_ok = false;
    if (attempt == 0) { sd_failed = false; rec.sd[0] = 0; }                                         // 1st: remount and retry on SD
    else { sd_mark_failed(); snprintf(rec.sd, sizeof rec.sd, "SD error: create, errno %d - using flash", err); sd_note = true; }   // 2nd: internal flash
    if (!mount_storage()) return;
    if (store != &SD_MMC) sd_note = true;
  }
  sync_forget(path + 5);
  strcpy(cur_path, path); wstore = store; fail_step[0] = 0; sd_fellback = false;
  data_bytes = 0; head = tail = 0; rec.dropped = 0; rec.secs = 0; rec.level = 0;
  char err[48];
  if (!mic_open(err, sizeof err)) {
    snprintf(rec.mic, sizeof rec.mic, "mic: %s", err);
    { char m[64]; rec_mem_text(m, sizeof m); char b[sizeof rec.msg]; snprintf(b, sizeof b, "mic start failed (%s)", m); put_msg(b); Serial.printf("[rec] %s, %s\n", b, err); } wf.close(); store->remove(path); return;
  }
  stop_req = false; cap_done = false;
  put_msg(sd_note ? "SD problem - saving to flash" : "recording");
  rec.state = REC_RECORDING;
  // capture on core 0 (high prio, short bursts); writer on core 1 at low prio so slow flash/SD writes never starve capture
  xTaskCreatePinnedToCore(writer_task, "wr", 8192, NULL, 2, NULL, 0);   // v16: core 0 (was core 1, sharing time with the UI loop)
  xTaskCreatePinnedToCore(capture_task, "cap", 6144, NULL, 5, NULL, 0);
}

void rec_stop() {   // non-blocking: the writer task finalizes and sets REC_IDLE
  if (rec.state != REC_RECORDING && rec.state != REC_PAUSED) return;
  put_msg("saving...");
  rec.state = REC_FINALIZING;
  stop_req = true;
}

void rec_pause() { if (rec.state == REC_RECORDING) { rec.state = REC_PAUSED; put_msg("paused"); } }
void rec_resume() { if (rec.state == REC_PAUSED) { rec.state = REC_RECORDING; put_msg("recording"); } }

void rec_force_idle(const char *why) {   // UI watchdog: give the screen back even if the writer is stuck
  if (rec.state == REC_IDLE) return;
  stop_req = true;
  put_msg(why);
  rec.state = REC_IDLE;
}

// ---------------- recordings list / delete ----------------
int rec_list(RecFile *out, int max) {
  int n = 0;
  if (!store || rec.state != REC_IDLE) return 0;
  File d = store->open("/rec");
  if (!d || !d.isDirectory()) return 0;
  File f = d.openNextFile();
  while (f && n < max) {
    int idx;
    if (!f.isDirectory() && sscanf(f.name(), "rec_%d.wav", &idx) == 1) {
      strncpy(out[n].name, f.name(), 23); out[n].name[23] = 0; out[n].bytes = f.size(); out[n].t = f.getLastWrite(); n++;
    }
    f = d.openNextFile();
  }
  std::sort(out, out + n, [](const RecFile &a, const RecFile &b) { return strcmp(a.name, b.name) > 0; });
  return n;
}

bool rec_delete(const char *name) {
  if (!store || rec.state != REC_IDLE || rec_playing) return false;
  if (nu_is_uploading(name)) { put_msg("uploading to Notion"); return false; }
  char p[40]; snprintf(p, sizeof p, "/rec/%s", name);
  bool ok = store->remove(p);
  if (ok) sync_forget(name);
  int c, m; scan_files(&c, &m, rec.last); rec.count = c;
  rec.free_secs = free_bytes() / BYTES_PER_SEC;
  put_msg(ok ? "deleted" : "delete failed");
  return ok;
}

// ---------------- playback (ES8311 DAC + speaker amp on GPIO9) ----------------
#define PIN_PA 9
volatile bool rec_playing = false;
volatile bool rec_play_paused = false;
volatile uint32_t rec_play_pos = 0, rec_play_total = 0;   // bytes of PCM played / total
static volatile bool play_stop = false;
static File pf;
static es8311_handle_t dac_h = NULL;

static float play_gain = 1.0f;
// Volume 0..100 -> ES8311 DAC register 0x32 (0xBF = 0 dB, 0.5 dB/step). 0 = mute, 1..100 = -30..+12 dB.
// (v1-v9 used es8311_voice_volume_set(70/80) = -6.5 / +6 dB.)
static esp_err_t spk_volume_apply() {
  int v = constrain((int)g_spk_volume, 0, 100);
  int reg = v == 0 ? 0 : 0xBF + (int)lroundf(2.0f * (-30.0f + 42.0f * v / 100.0f));
  return es8311_write_reg_pub(dac_h, 0x32, (uint8_t)constrain(reg, 0, 255));
}
static void play_task(void *) {
  static int16_t buf[2048];
  int pk = 0; uint32_t lt = millis();
  while (!play_stop) {
    if (rec_play_paused) { memset(buf, 0, sizeof buf); i2s.write((uint8_t *)buf, 512); continue; }   // feed silence (DMA would loop old data)
    int n = pf.read((uint8_t *)buf, sizeof buf) / 2;
    if (n <= 0) break;
    for (int i = 0; i < n; i++) {
      int v = (int)(buf[i] * play_gain);
      int a = v < 0 ? -v : v;
      if (a > 30000) { play_gain *= 30000.0f / a; v = (int)(buf[i] * play_gain); }   // limiter: never clip, only back off
      buf[i] = (int16_t)v; if (a > pk) pk = a;
    }
    i2s.write((uint8_t *)buf, n * 2);
    rec_play_pos += n * 2;
    if (millis() - lt > 2000) { lt = millis(); Serial.printf("[play] peak=%d gain=%.2f vol=%d\n", pk, play_gain, (int)g_spk_volume); pk = 0; }
  }
  delay(120);                       // let DMA drain
  digitalWrite(PIN_PA, LOW);
  pf.close();
  i2s.end();
  rec_playing = false;
  vTaskDelete(NULL);
}

void rec_play(const char *name) {
  if (rec.state != REC_IDLE || rec_playing || !store) return;
  music_stop_for_rec();
  char p[40]; snprintf(p, sizeof p, "/rec/%s", name);
  pf = store->open(p, FILE_READ);
  if (!pf) { put_msg("cannot open file"); return; }
  uint8_t h[44];
  if (pf.read(h, 44) != 44 || memcmp(h, "RIFF", 4)) { pf.close(); put_msg("bad wav"); return; }
  // auto playback gain from the first ~2 s (quiet old recordings get up to +18 dB; limiter in play_task prevents clipping)
  {
    int16_t *pre = (int16_t *)heap_caps_malloc(8192, MALLOC_CAP_SPIRAM); int pk = 1;   // v35: was a static 8 KB in internal RAM
    size_t pos = pf.position();
    for (int k = 0; pre && k < 8; k++) { int n = pf.read((uint8_t *)pre, 8192) / 2; if (n <= 0) break; for (int i = 0; i < n; i++) { int a = abs((int)pre[i]); if (a > pk) pk = a; } }
    pf.seek(pos); heap_caps_free(pre);
    play_gain = constrain(22000.0f / pk, 1.0f, 8.0f);
    Serial.printf("[play] %s first-2s peak=%d -> gain %.2f\n", name, pk, play_gain);
  }
  pinMode(PIN_PA, OUTPUT); digitalWrite(PIN_PA, LOW);
  i2s.setPins(PIN_BCK, PIN_WS, PIN_DOUT, PIN_DIN, PIN_MCK);
  i2s.setTimeout(1000);
  if (!i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    pf.close(); put_msg("play: i2s failed"); return;
  }
  // codec setup runs here (UI task) so I2C is never used from two tasks at once
  if (!dac_h) dac_h = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  const es8311_clock_config_t clk = { .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true,
                                      .mclk_frequency = SR * 256, .sample_frequency = SR };
  if (!dac_h || es8311_init(dac_h, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK ||
      spk_volume_apply() != ESP_OK || es8311_microphone_config(dac_h, false) != ESP_OK) {
    pf.close(); i2s.end(); put_msg("play: es8311 failed"); return;
  }
  digitalWrite(PIN_PA, HIGH);
  play_stop = false; rec_play_paused = false; rec_play_pos = 0; rec_play_total = pf.size() > 44 ? pf.size() - 44 : 0;
  rec_playing = true; put_msg("playing");
  xTaskCreatePinnedToCore(play_task, "play", 6144, NULL, 3, NULL, 0);
}

void rec_play_stop() { play_stop = true; rec_play_paused = false; }
void rec_play_toggle_pause() { if (rec_playing) rec_play_paused = !rec_play_paused; }

// ---------------- Audio helpers (Settings speaker/mic test): capture to RAM / playback from RAM ----------------
volatile uint32_t talk_cap_n = 0;
volatile bool talk_playing = false;
volatile uint32_t talk_play_pos = 0;
volatile int talk_level = 0;
static int16_t *tc_buf = nullptr;
static uint32_t tc_max = 0;
static volatile bool tc_stop = false, tc_done = true;

static void talk_cap_task(void *) {
  static int16_t st[CHUNK_FRAMES * 2];
  int skip = 3;
  while (!tc_stop) {
    size_t got = i2s.readBytes((char *)st, sizeof st);
    if (got < sizeof st) continue;
    if (skip > 0) { skip--; continue; }
    int peak = 0;
    for (int i = 0; i < CHUNK_FRAMES && talk_cap_n < tc_max; i++) {
      int m = soft_limit((int)st[2 * i] + (int)st[2 * i + 1]);   // sum both mics, soft-limited
      tc_buf[talk_cap_n++] = (int16_t)m;
      int a = m < 0 ? -m : m; if (a > peak) peak = a;
    }
    talk_level = (int)(sqrtf(peak / 16000.0f) * 100.0f); if (talk_level > 100) talk_level = 100;
    if (talk_cap_n >= tc_max) break;
  }
  i2s.end();
  talk_level = 0;
  tc_done = true;
  vTaskDelete(NULL);
}

bool talk_cap_start(int16_t *buf, uint32_t max_samples) {
  if (rec.state != REC_IDLE || rec_playing || talk_playing || !tc_done || !buf) return false;
  music_stop_for_rec();
  char err[48];
  if (!mic_open(err, sizeof err)) { snprintf(rec.mic, sizeof rec.mic, "mic: %s", err); return false; }
  tc_buf = buf; tc_max = max_samples; talk_cap_n = 0; tc_stop = false; tc_done = false;
  xTaskCreatePinnedToCore(talk_cap_task, "tcap", 6144, NULL, 5, NULL, 0);
  return true;
}

uint32_t talk_cap_stop() {
  tc_stop = true;
  for (int i = 0; i < 150 && !tc_done; i++) delay(10);
  return talk_cap_n;
}

static const int16_t *tp_pcm = nullptr;
static uint32_t tp_n = 0;
static volatile bool tp_stop = false;

static void talk_play_task(void *) {
  const uint32_t CH = 1024;
  uint32_t i = 0;
  while (!tp_stop && i < tp_n) {
    uint32_t n = min<uint32_t>(CH, tp_n - i);
    int peak = 0;
    for (uint32_t k = 0; k < n; k += 8) { int a = abs((int)tp_pcm[i + k]); if (a > peak) peak = a; }
    talk_level = (int)(sqrtf(peak / 20000.0f) * 100.0f); if (talk_level > 100) talk_level = 100;
    i2s.write((const uint8_t *)(tp_pcm + i), n * 2);
    i += n; talk_play_pos = i;
  }
  static const int16_t zeros[512] = {0};
  i2s.write((const uint8_t *)zeros, sizeof zeros);   // flush with silence, avoids a click
  delay(120);
  digitalWrite(PIN_PA, LOW);
  i2s.end();
  talk_level = 0;
  talk_playing = false;
  vTaskDelete(NULL);
}

bool talk_play_start(const int16_t *pcm, uint32_t samples) {
  if (rec.state != REC_IDLE || rec_playing || talk_playing || !tc_done || !pcm || !samples) return false;
  music_stop_for_rec();
  pinMode(PIN_PA, OUTPUT); digitalWrite(PIN_PA, LOW);
  i2s.setPins(PIN_BCK, PIN_WS, PIN_DOUT, PIN_DIN, PIN_MCK);
  i2s.setTimeout(1000);
  if (!i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) { put_msg("play: i2s failed"); return false; }
  if (!dac_h) dac_h = es8311_create(I2C_NUM_0, ES8311_ADDRRES_0);
  const es8311_clock_config_t clk = { .mclk_inverted = false, .sclk_inverted = false, .mclk_from_mclk_pin = true,
                                      .mclk_frequency = SR * 256, .sample_frequency = SR };
  if (!dac_h || es8311_init(dac_h, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK ||
      spk_volume_apply() != ESP_OK || es8311_microphone_config(dac_h, false) != ESP_OK) {
    i2s.end(); put_msg("play: es8311 failed"); return false;
  }
  digitalWrite(PIN_PA, HIGH);
  tp_pcm = pcm; tp_n = samples; tp_stop = false; talk_play_pos = 0; talk_playing = true;
  xTaskCreatePinnedToCore(talk_play_task, "tplay", 4096, NULL, 4, NULL, 0);
  return true;
}

void talk_play_stop() { tp_stop = true; }

uint64_t rec_free_bytes() { return store ? g_free_cache : 0; }    // v16: cached (refreshed on mount, record start, save, delete)
uint64_t rec_total_bytes() { return store ? g_total_cache : 0; }
// v34: Settings > Storage "SD card" row, read from the card itself (not from whatever the recorder uses). Size/free are re-read every 10 s
// (f_getfree can take a while on a big card after an unclean removal); returns false with no card / not mounted (rec.sd says why).
bool rec_sd_info(uint64_t *card, uint64_t *total, uint64_t *freeb) {
  static uint32_t t = 0; static uint64_t tot = 0, fr = 0; static bool was = false;
  if (!sd_ok) { was = false; return false; }
  if (!was || !t || millis() - t > 10000) { t = millis(); if (!sd_space(&tot, &fr)) tot = fr = 0; was = true; }
  *card = SD_MMC.cardSize(); *total = tot; *freeb = fr;
  return true;
}
// v35: when the card is mounted but its free space cannot be read, say why (FatFs error) and what to do
void rec_sd_fs_text(char *o, size_t n) {
  if (sd_fr == 0) { o[0] = 0; return; }
  snprintf(o, n, "FAT %s (%d) - check card on a PC", fr_text(sd_fr), (int)sd_fr);
}
