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
