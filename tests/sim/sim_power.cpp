// v60 power logic + Saver details page: ./run.sh power [shots]
// Unit-tests power_logic.h (light-sleep decision, wake-storm guard, accounting dt cap, idle power-off, calm refresh) and runs the edge-tap check
// on the real psx_ui.h page, then taps every switch.
#include "sim.h"
#include "psx_ui.h"
static int fails = 0, oks = 0;
#define EXPECT(c, msg) do { if (!(c)) { printf("  TEST FAIL: %s\n", msg); fails++; } else oks++; } while (0)
static int mask = PSX_ALL; static void cb(lv_event_t *e) { mask ^= 1 << (int)(intptr_t)lv_event_get_user_data(e); psx_update(mask); }
static LsIn base() { LsIn i; memset(&i, 0, sizeof i); i.saver = i.lsleep_on = i.scr_off = i.low = i.bat_ok = i.wifi_off = i.idle = true; return i; }
int main(int argc, char **argv) {
  sim_out = getenv("SIM_OUT") ? getenv("SIM_OUT") : "out"; bool shots = argc > 1 && !strcmp(argv[1], "shots");
  // 1. light-sleep decision: every single blocker blocks
  { LsIn i = base(); EXPECT(ls_why_not(i) == LS_OK, "idle + screen off + battery + radio off -> sleep");
    struct { bool LsIn::*f; bool v; int why; const char *n; } t[] = {
      {&LsIn::saver, false, LS_SAVER, "saver off"}, {&LsIn::lsleep_on, false, LS_SWITCH, "light-sleep switch off"}, {&LsIn::scr_off, false, LS_SCREEN, "screen on"},
      {&LsIn::plab, true, LS_LAB, "power lab"}, {&LsIn::low, false, LS_NOTLOW, "not in the idle state yet"}, {&LsIn::usb, true, LS_USB, "USB"},
      {&LsIn::bat_ok, false, LS_BAT, "no gauge"}, {&LsIn::wifi_off, false, LS_WIFI, "Wi-Fi on"}, {&LsIn::portal, true, LS_PORTAL, "setup portal"},
      {&LsIn::idle, false, LS_BUSY, "music/rec/upload/update/sharing"}, {&LsIn::cpu_pin, true, LS_SD, "SD mounting"}, {&LsIn::scan, true, LS_SD, "music scan"},
      {&LsIn::boot_busy, true, LS_BOOT, "BOOT press in progress"}, {&LsIn::held, true, LS_HOLD, "600 ms after a wake"}, {&LsIn::storm_backoff, true, LS_BACKOFF, "stuck wake back-off"} };
    for (auto &c : t) { LsIn j = base(); j.*c.f = c.v; char m[80]; snprintf(m, sizeof m, "blocked by %s", c.n); EXPECT(ls_why_not(j) == c.why, m); } }
  // 2. wake-storm guard
  { WsGuard g = {}; uint32_t now = 100000; int trips = 0;
    for (int k = 0; k < WS_MAX; k++) { now += 3000; trips += ws_after_sleep(g, now, 1500, true, true); }
    EXPECT(trips == 0 && !g.tripped, "12 tap wakes in a minute: no trip");
    now += 1000; trips += ws_after_sleep(g, now, 900, true, true); EXPECT(trips == 1 && g.tripped, "13th tap wake inside a minute trips the guard");
    now += 1000; EXPECT(!ws_after_sleep(g, now, 900, true, true), "trips once, not every wake");
    ws_reset(g); EXPECT(!g.tripped, "BOOT / real use resets it");
    WsGuard h = {}; now = 5000; for (int k = 0; k < 40; k++) { now += 6000; trips = ws_after_sleep(h, now, 2000, true, true); } EXPECT(!h.tripped, "one tap wake every 6 s (10/min) never trips");
    WsGuard s = {}; now = 1000; for (int k = 0; k < WS_SHORT_N - 1; k++) { now += 20; ws_after_sleep(s, now, 5, false, false); } EXPECT(!ws_backoff(s, now), "7 short sleeps: no back-off yet");
    now += 20; ws_after_sleep(s, now, 5, false, false); EXPECT(ws_backoff(s, now), "8 short sleeps in a row (stuck wake source) -> back-off");
    EXPECT(ws_backoff(s, now + WS_BACKOFF_MS - 1) && !ws_backoff(s, now + WS_BACKOFF_MS), "back-off lasts 30 s");
    WsGuard b = {}; now = 1000; for (int k = 0; k < 20; k++) { now += 20; ws_after_sleep(b, now, 5, true, false); } EXPECT(!ws_backoff(b, now), "short sleeps ended by BOOT presses never back off");
    WsGuard w = {}; now = 0xFFFFF000u; for (int k = 0; k < 8; k++) { now += 20; ws_after_sleep(w, now, 5, false, false); } EXPECT(ws_backoff(w, now), "back-off works across the millis() wrap"); }
  // 3. accounting dt: a 2 s light-sleep slice is counted (v59 dropped anything over 2 s), a reboot/stall gap is not
  EXPECT(ps_dt(0, 5000) == 0, "first tick counts nothing"); EXPECT(ps_dt(1000, 3250) == 2250, "2.25 s light-sleep slice is counted");
  EXPECT(ps_dt(1000, 12000) == 0, "11 s gap dropped"); EXPECT(ps_dt(0xFFFFFF00u, 0x100u) == 0x200u, "dt across the millis() wrap");
  { float mah = 0; uint32_t last = 0, t = 1000; for (int k = 0; k < 1800; k++) { t += 2010; uint32_t d = ps_dt(last, t); last = t; mah += 2.0f * d / 3600000.0f; }
    EXPECT(mah > 1.95f && mah < 2.05f, "1 h of 2 s slices at 2 mA adds up to ~2 mAh"); }
  // 4. idle power-off timing
  { uint32_t H = 3600000; EXPECT(!poff_due(H, H - 1, 0, true, false, false, false, false, false, false), "59:59 idle: not yet");
    EXPECT(poff_due(H, H, 0, true, false, false, false, false, false, false), "1 h idle: power off");
    EXPECT(!poff_due(0, 10 * H, 0, true, false, false, false, false, false, false), "Never off");
    EXPECT(!poff_due(H, 2 * H, 0, true, true, false, false, false, false, false), "not on USB");
    EXPECT(!poff_due(H, 2 * H, 0, true, false, true, false, false, false, false), "not while recording");
    EXPECT(!poff_due(H, 2 * H, 0, true, false, false, true, false, false, false), "not while updating");
    EXPECT(!poff_due(H, 2 * H, 0, true, false, false, false, true, false, false), "not while uploading");
    EXPECT(!poff_due(H, 2 * H, 0, true, false, false, false, false, true, false), "not while sharing files");
    EXPECT(!poff_due(H, 2 * H, 0, false, false, false, false, false, false, false), "not without a battery reading");
    EXPECT(!poff_due(H, 2 * H, 0, true, false, false, false, false, false, true), "only once");
    EXPECT(poff_due(H, 0x10000000u, 0x10000000u - H, true, false, false, false, false, false, false), "works at any millis()"); }
  // 5. calm refresh
  EXPECT(calm_refr_ms(false, true, false) == 16, "not calm: 16 ms"); EXPECT(calm_refr_ms(true, false, false) == 16, "switch off: 16 ms");
  EXPECT(calm_refr_ms(true, true, true) == 33, "calm + animation: 33 ms"); EXPECT(calm_refr_ms(true, true, false) == 250, "calm static face: 250 ms");
  // 6. Saver details page: edge-tap + every switch toggles
  sim_init();
  lv_obj_t *scr = lv_scr_act(); lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_t *sub = lv_obj_create(scr); lv_obj_remove_style_all(sub); lv_obj_set_size(sub, 360, 360); lv_obj_clear_flag(sub, LV_OBJ_FLAG_SCROLLABLE);
  // (the shared settings back arrow at the top left is not drawn here: it is outside the circle on every sub-page since v30, swipe right is the safe way back;
  //  same as sim_storage)
  lv_obj_t *ti = ui_title(sub, "Saver details"); lv_obj_align(ti, LV_ALIGN_TOP_MID, 0, 28); ui_divider(sub, 220, 62);
  psx_build(sub, mask, true, cb); lv_obj_update_layout(scr); run(200);
  check("saver_details", shots); if (shots) shot("saver_details");
  for (int i = 0; i < 4; i++) { lv_area_t a; lv_obj_t *b = lv_obj_get_parent(psx_lbl[i]); lv_obj_get_click_area(b, &a);
    int before = mask; tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2); char m[64]; snprintf(m, sizeof m, "tap toggles switch %d", i); EXPECT((mask ^ before) == (1 << i), m);
    EXPECT(!strcmp(lv_label_get_text(psx_lbl[i]) + strlen(lv_label_get_text(psx_lbl[i])) - 3, "off"), "label says off after the tap"); }
  EXPECT(mask == 0, "all four off");
  psx_closed();
  printf("unit tests: %d passed, %d failed\n", oks, fails);
  return sim_summary() | (fails ? 1 : 0);
}
