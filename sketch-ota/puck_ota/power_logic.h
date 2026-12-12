// v60: pure power decisions (no Arduino / IDF calls) so tests/sim/sim_power.cpp can unit-test them on the host.
#pragma once
#include <stdint.h>
// Power saver details (Settings > Battery, long-press "Saver"): each risky v59 saving has its own switch, NVS "psx" (bit set = on).
// All of them only act while the master Power saver is on.
enum { PSX_LSLEEP = 1, PSX_RADIO = 2, PSX_CALM = 4, PSX_DEEP = 8, PSX_ALL = 15 };
// light sleep may start now? Returns 0 = yes, else the first reason (for the log / tests)
struct LsIn { bool saver, lsleep_on, scr_off, plab, low, usb, bat_ok, wifi_off, portal, idle, cpu_pin, scan, boot_busy, held, storm_backoff; };
enum { LS_OK = 0, LS_SAVER, LS_SWITCH, LS_SCREEN, LS_LAB, LS_NOTLOW, LS_USB, LS_BAT, LS_WIFI, LS_PORTAL, LS_BUSY, LS_SD, LS_BOOT, LS_HOLD, LS_BACKOFF };
static inline int ls_why_not(const LsIn &i) {
  if (!i.saver) return LS_SAVER;
  if (!i.lsleep_on) return LS_SWITCH;
  if (!i.scr_off) return LS_SCREEN;
  if (i.plab) return LS_LAB;
  if (!i.low) return LS_NOTLOW;
  if (i.usb) return LS_USB;
  if (!i.bat_ok) return LS_BAT;
  if (!i.wifi_off) return LS_WIFI;
  if (i.portal) return LS_PORTAL;
  if (!i.idle) return LS_BUSY;
  if (i.cpu_pin || i.scan) return LS_SD;
  if (i.boot_busy) return LS_BOOT;
  if (i.held) return LS_HOLD;
  if (i.storm_backoff) return LS_BACKOFF;
  return LS_OK;
}
// wake-storm guard: more than WS_MAX GPIO (tap/INT) wakes inside WS_WIN ms -> tap-wake off until BOOT is pressed / the screen is turned on with BOOT.
// Also: WS_SHORT_N light sleeps in a row that ended early (< WS_SHORT_MS, a wake source stuck active) -> no light sleep for WS_BACKOFF_MS.
#define WS_MAX 12
#define WS_WIN 60000u
#define WS_SHORT_MS 100u
#define WS_SHORT_N 8
#define WS_BACKOFF_MS 30000u
struct WsGuard { uint32_t t0; uint16_t n, short_n; uint32_t backoff_until; bool tripped; uint16_t trips; };
// after each light sleep: gpio = woke by a GPIO (tap/BOOT), tap = it was the touch INT (not BOOT). Returns true when tap-wake must be switched off now.
static inline bool ws_after_sleep(WsGuard &g, uint32_t now, uint32_t slept_ms, bool gpio, bool tap) {
  bool trip = false;
  if (gpio && tap) {
    if (!g.n || now - g.t0 > WS_WIN) { g.t0 = now; g.n = 0; }
    if (++g.n > WS_MAX && !g.tripped) { g.tripped = true; g.trips++; trip = true; }
  }
  if (slept_ms < WS_SHORT_MS && !(gpio && !tap)) {   // a BOOT press is not "stuck"
    if (++g.short_n >= WS_SHORT_N) { g.short_n = 0; g.backoff_until = now + WS_BACKOFF_MS; if (!g.backoff_until) g.backoff_until = 1; }
  } else g.short_n = 0;
  return trip;
}
static inline bool ws_backoff(const WsGuard &g, uint32_t now) { return g.backoff_until && (int32_t)(now - g.backoff_until) < 0; }
static inline void ws_reset(WsGuard &g) { g.n = 0; g.tripped = false; g.short_n = 0; g.backoff_until = 0; }   // BOOT press / real use
// elapsed time between two ~4 Hz accounting ticks. v60: light sleep slices (2 s + wake) made the old 2 s cap drop all screen-off time; cap 10 s
#define PS_DT_CAP 10000u
static inline uint32_t ps_dt(uint32_t last, uint32_t now) { uint32_t d = last ? now - last : 0; return d > PS_DT_CAP ? 0 : d; }
// idle power-off due? (all ms values from millis())
static inline bool poff_due(uint32_t off_ms, uint32_t now, uint32_t real_t, bool bat_ok, bool usb, bool rec, bool ota, bool upl, bool fs, bool already) {
  return off_ms && bat_ok && !usb && !rec && !ota && !upl && !fs && !already && (uint32_t)(now - real_t) >= off_ms;
}
// v60 calm static faces: LVGL refresh period while calm (screen on, untouched 10 s, nothing busy)
static inline uint32_t calm_refr_ms(bool calm, bool calm_on, bool anim_running) { return !calm || !calm_on ? 16 : anim_running ? 33 : 250; }
// v61 (round 3): light-sleep slice length. v59/v60 woke every 2 s just to look at the timers; now sleep up to 8 s, but wake in time for the
// screen-off deep-sleep deadline (g_slp_ms after the screen went off). Must stay below PS_DT_CAP so the accounting keeps the slept time.
#define LS_SLICE_MAX 2000u   // v62: back to 2 s (v61 had 8 s): a fallback poll of BOOT in case a wake source misses a press
#define LS_SLICE_MIN 500u
static inline uint32_t ls_slice_ms(uint32_t now, uint32_t off_t, uint32_t slp_ms) {
  uint32_t s = LS_SLICE_MAX;
  if (slp_ms) { uint32_t el = now - off_t; uint32_t left = el >= slp_ms ? 0 : slp_ms - el; if (left + 100 < s) s = left + 100; }
  return s < LS_SLICE_MIN ? LS_SLICE_MIN : s;
}
// v61: CST816 touch controller power while the screen is off. Touch_Init() writes DisAutoSleep=10, i.e. auto sleep OFF: the chip scanned at full
// rate (~mA) all the time, also with the screen off. Screen off + tap-wake allowed -> auto sleep on (a touch still wakes it and pulses INT);
// screen off + tap-wake off (BOOT turned it off, ghost/storm guard) -> chip deep sleep (only a reset wakes it). Screen on -> reset + the old mode.
enum { TP_NORMAL = 0, TP_AUTO = 1, TP_DEEP = 2 };
static inline int touch_mode_for(bool scr_off, bool lsleep_on, bool plab, bool tapwake) { if (!scr_off || !lsleep_on || plab) return TP_NORMAL; return tapwake ? TP_AUTO : TP_DEEP; }
// v61: the ESP32-S3 RTC slow clock is the internal RC (no 32 kHz crystal): light sleep makes the system clock drift. After >= 60 s of light
// sleep, re-read the PCF85063 clock chip when the screen comes on and correct the system time when they differ by 2 s or more.
static inline bool clock_resync_due(uint32_t ls_ms, uint32_t synced_ms) { return ls_ms - synced_ms >= 60000u; }
static inline bool clock_resync_apply(long long rtc, long long sys) { long long d = rtc - sys; return d >= 2 || d <= -2; }
// v61: boot with a flat battery (BOOT wake, or a brownout reset under the Wi-Fi start-up current): go straight back to deep sleep instead of the
// full start-up (Wi-Fi connect, 15 s of polls) that could brown out again and again.
#define PW_LOW_BOOT_BROWNOUT_MV 3500
static inline bool lowbat_boot(bool ok, bool present, bool charging, bool usb, int mv_oc, int low_mv, bool brownout) {
  return ok && present && !charging && !usb && mv_oc > 2500 && (mv_oc < low_mv || (brownout && mv_oc < PW_LOW_BOOT_BROWNOUT_MV));
}
// v62: how to treat a light-sleep wake. ext0 = BOOT (GPIO0, RTC EXT0 wake, the same RTC path as the proven deep-sleep wake),
// gpio = the GPIO wake (BOOT or touch INT), tap_armed = the touch INT was armed, boot_low = GPIO0 reads low right now (after the pad went back to digital).
// press = a BOOT press that was already released when we looked: hand it to the button state machine as a short press, so a quick tap of BOOT is never lost.
struct LsWake { bool any, boot, tap, press; };
static inline LsWake ls_wake_kind(bool gpio, bool ext0, bool tap_armed, bool boot_low) {
  LsWake w; w.any = gpio || ext0; w.boot = ext0 || (gpio && boot_low); w.tap = gpio && tap_armed && !w.boot; w.press = w.boot && !boot_low; return w;
}
