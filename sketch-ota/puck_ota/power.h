// Battery + power (v19 Thomas / v11 Li Li). Shared file: keep the two repos' copies identical.
//
// BATTERY. The board has NO battery ADC pin. The battery voltage goes to a TI BQ27220 fuel gauge on the shared I2C bus
// (address 0x55, SDA 11, SCL 10) that measures voltage, current and charge and reports state of charge. Source:
// docs.waveshare.com/ESP32-S3-Touch-LCD-1.85B (Peripheral quick reference) and Waveshare's own battery code in
// ESP32-S3-Touch-LCD-1.85B/examples/esp-idf/05_bq27220 (bsp_board.cpp).
//   * The gauge ships with a 3000 mAh default. A 500 mAh pack then reads a wrong %. Waveshare's own firmware writes a
//     500 mAh profile into the gauge; bat_gauge_init() does the same (ported from bsp_board.cpp), only when the gauge
//     does not already say 500 mAh, so a normal boot costs one I2C read.
//   * If the gauge is not usable (no profile, not initialised, or its % is far from what the voltage says) the % is
//     estimated from the voltage with the gauge's own 500 mAh open-circuit table and shown with a "~".
//   * Charging is the measured current (> +5 mA). USB presence is seen from USB SOF packets (a charger adds none).
//
// POWER. The PWR key and the power latch are not wired to any GPIO, so software cannot cut power. The lowest state
// software can reach is ESP32-S3 deep sleep (CPU, RAM, Wi-Fi off; RTC clock IC and gauge stay powered). BOOT (GPIO0)
// wakes it (EXT1, any-low); wake is a normal boot. pw_sleep_now() puts every peripheral down first. Holding the PWR
// key 2 s is the only true power-off (hardware); with USB plugged in it stays on.
//
// Sketch must provide (defined after this file): pw_before_sleep() and pw_busy(). Needs recorder.h, ui_style.h,
// Display_ST77916.h, LVGL_Driver.h, status_txt, FW_VERSION-independent.
#pragma once
#include <Wire.h>
#include <Preferences.h>
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include "soc/usb_serial_jtag_reg.h"
#include "SD_MMC.h"
#include "esp_system.h"
#include "esp_core_dump.h"

// ---------- v63: why did the puck (re)start? ----------
// esp_reset_reason() + wake cause + the uptime before the reset (RTC memory survives crashes, watchdog and deep sleep). Shown as a toast after boot and in
// Settings > About "Last restart"; the last problem reset (crash/watchdog/brownout) is kept in NVS.
RTC_NOINIT_ATTR static uint32_t rr_magic, rr_up_s;
static char g_rst_short[40] = "", g_rst_toast[80] = "", g_rst_bad[48] = "";
static bool g_rst_is_bad = false, g_rst_show = false;
// v64: deep-sleep breadcrumbs. pw_sleep_now() writes the step it is on to RTC memory; a crash/watchdog during the shutdown is then reported as
// "Crash in sleep step N (name)" at the next boot. A clean deep sleep reaches step 13 and wakes with reason DEEPSLEEP.
RTC_NOINIT_ATTR static uint32_t pw_stage_rtc;
static const char *const PW_STAGE_NAME[] = {"", "stop apps", "stop rec", "message", "BOOT release", "screen off", "chips off", "SD card", "I2C off", "Wi-Fi off", "pins", "pin parking", "wake setup", "sleep start"};
static const int PW_STAGES = sizeof PW_STAGE_NAME / sizeof PW_STAGE_NAME[0];
static inline void pw_stage(int n) { pw_stage_rtc = 0x51A90000u | (uint32_t)n; }
static int pw_stage_last() { return (pw_stage_rtc >> 16) == 0x51A9 && (int)(pw_stage_rtc & 0xFF) < PW_STAGES ? (int)(pw_stage_rtc & 0xFF) : 0; }
// v64: crash summary from the core dump the panic handler writes to the "coredump" partition (CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH, ELF).
// Read once, kept in NVS ("rst"/"cd"), then the flash copy is erased so the next crash is recorded fresh. g_cd_row: Settings > About; g_cd_full: About status line + serial.
static char g_cd_row[24] = "", g_cd_full[200] = "";
static void cd_boot() {
  if (esp_core_dump_image_check() == ESP_OK) {
    esp_core_dump_summary_t *s = (esp_core_dump_summary_t *)malloc(sizeof(esp_core_dump_summary_t));
    if (s && esp_core_dump_get_summary(s) == ESP_OK) {
      char sha[9]; memcpy(sha, s->app_elf_sha256, 8); sha[8] = 0;
      int n = snprintf(g_cd_full, sizeof g_cd_full, "Crash: %.15s pc %08lx cause %lu addr %08lx fw %s bt", s->exc_task, (unsigned long)s->exc_pc,
                       (unsigned long)s->ex_info.exc_cause, (unsigned long)s->ex_info.exc_vaddr, sha);
      for (uint32_t i = 0; i < s->exc_bt_info.depth && i < 4 && n > 0 && n < (int)sizeof g_cd_full - 10; i++) n += snprintf(g_cd_full + n, sizeof g_cd_full - n, " %08lx", (unsigned long)s->exc_bt_info.bt[i]);
      snprintf(g_cd_row, sizeof g_cd_row, "%08lX %.6s", (unsigned long)s->exc_pc, s->exc_task);
      Preferences p; if (p.begin("rst", false)) { p.putString("cd", g_cd_full); p.putString("cdr", g_cd_row); p.end(); }
    }
    free(s);
    esp_core_dump_image_erase();
  } else {
    Preferences p; if (p.begin("rst", true)) { String a = p.getString("cd", ""), b = p.getString("cdr", ""); snprintf(g_cd_full, sizeof g_cd_full, "%s", a.c_str()); snprintf(g_cd_row, sizeof g_cd_row, "%s", b.c_str()); p.end(); }
  }
  if (g_cd_full[0]) Serial.printf("[boot] last core dump: %s\n", g_cd_full);
}
static void rr_boot() {
  esp_reset_reason_t r = esp_reset_reason(); esp_sleep_wakeup_cause_t w = esp_sleep_get_wakeup_cause();
  uint32_t up = rr_magic == 0x5EB0071Fu ? rr_up_s : 0; rr_magic = 0x5EB0071Fu; rr_up_s = 0;
  const char *t; bool bad = false, show = true;
  switch (r) {
    case ESP_RST_POWERON: t = "Power on"; show = false; break;
    case ESP_RST_SW: t = "Restart (update)"; break;
    case ESP_RST_PANIC: t = "Crash"; bad = true; break;
    case ESP_RST_INT_WDT: t = "Watchdog (int)"; bad = true; break;
    case ESP_RST_TASK_WDT: case ESP_RST_WDT: t = "Watchdog (task)"; bad = true; break;
    case ESP_RST_BROWNOUT: t = "Brownout"; bad = true; break;
    case ESP_RST_DEEPSLEEP: t = (w == ESP_SLEEP_WAKEUP_EXT1 || w == ESP_SLEEP_WAKEUP_EXT0) ? "BOOT wake" : "Deep-sleep wake"; break;
    case ESP_RST_USB: t = "USB reset"; break;
    case ESP_RST_EXT: t = "Reset pin"; break;
    default: t = "Restart (other)"; break;
  }
  int st = pw_stage_last(); pw_stage_rtc = 0;   // v64
  if (bad && st) snprintf(g_rst_short, sizeof g_rst_short, "%s @sleep %d", t, st);
  else if (up) snprintf(g_rst_short, sizeof g_rst_short, "%s, %luh%02lum up", t, (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60));
  else snprintf(g_rst_short, sizeof g_rst_short, "%s", t);
  if (r == ESP_RST_DEEPSLEEP) snprintf(g_rst_toast, sizeof g_rst_toast, "Woke: BOOT (deep sleep)");
  else if (bad && st) snprintf(g_rst_toast, sizeof g_rst_toast, "Restarted: %s in sleep step %d (%s)", t, st, PW_STAGE_NAME[st]);
  else if (bad) snprintf(g_rst_toast, sizeof g_rst_toast, "Restarted: %s", t);
  else snprintf(g_rst_toast, sizeof g_rst_toast, "%s", t);
  g_rst_is_bad = bad; g_rst_show = show;
  Preferences p;
  if (p.begin("rst", false)) {
    if (bad) { p.putString("bad", g_rst_short); p.putInt("n", p.getInt("n", 0) + 1); }
    String b = p.getString("bad", ""); snprintf(g_rst_bad, sizeof g_rst_bad, "%s", b.c_str()); p.end();
  }
  Serial.printf("[boot] reset reason %d, wake cause %d, up %lus before: %s | last problem: %s\n", (int)r, (int)w, (unsigned long)up, g_rst_short, g_rst_bad[0] ? g_rst_bad : "none");
  cd_boot();   // v64
}
static void rr_tick() { static uint32_t t = 0; uint32_t now = millis(); if (now - t >= 5000) { t = now; rr_up_s = now / 1000; } }

#define BQ_ADDR          0x55
#define BAT_DESIGN_MAH   500
#define PW_PIN_BOOT      0
#define PW_LOW_MV        3350     // below this (load-compensated, 3 polls in a row, not charging) the puck sleeps to protect the cell
#define BAT_IR_MOHM      250      // v44: cell + protection + wiring resistance (500 mAh 62535 LiPo is ~150-300 mOhm). Terminal voltage sags by I*R under load;
                                  // the open-circuit table below needs the unloaded voltage, so the estimate adds I*R back (else 150 mA reads ~15% too low)

static void pw_before_sleep();    // sketch: close games / cancel voice, etc. (main task)
static bool pw_deep_extras();     // sketch (v59): true = park pins + VDD_SPI off in deep sleep (the Power saver switch)
static bool pw_busy();            // sketch: extra "do not auto-sleep now" conditions

// ---------- raw gauge access ----------
static bool bq_read(uint8_t reg, uint8_t *b, int n) {
  Wire.beginTransmission(BQ_ADDR); Wire.write(reg);
  if (Wire.endTransmission(false)) return false;
  if (Wire.requestFrom((uint8_t)BQ_ADDR, (uint8_t)n) != n) return false;
  for (int i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}
static bool bq_write(const uint8_t *d, int n) {
  Wire.beginTransmission(BQ_ADDR); for (int i = 0; i < n; i++) Wire.write(d[i]);
  return Wire.endTransmission(true) == 0;
}
static bool bq_rd16(uint8_t reg, uint16_t *v) { uint8_t b[2]; if (!bq_read(reg, b, 2)) return false; *v = b[0] | (b[1] << 8); return true; }
static bool bq_ctl(uint16_t c) { uint8_t d[3] = {0x00, (uint8_t)c, (uint8_t)(c >> 8)}; return bq_write(d, 3); }

struct BqParam { uint16_t addr, val; uint8_t size; };
// Waveshare's factory 500 mAh CEDV profile (bsp_board.cpp). Data memory values are big-endian.
static const BqParam BQ_PROFILE[] = {
  {0x929b, 0x0d11, 2}, {0x929f, BAT_DESIGN_MAH, 2},
  {0x926d, 0, 2}, {0x926b, 200, 2}, {0x9268, 20, 1},
  {0x92b4, 3490, 2}, {0x92b7, 3511, 2}, {0x92ba, 3535, 2},
  {0x92a7, 3670, 2}, {0x92a9, 115, 2}, {0x92ab, 968, 2},
  {0x92ad, 4547, 2}, {0x92af, 4764, 2}, {0x92b1, 11, 1}, {0x92b2, 0, 1},
  {0x92bd, 4147, 2}, {0x92bf, 4002, 2}, {0x92c1, 3969, 2},
  {0x92c3, 3938, 2}, {0x92c5, 3880, 2}, {0x92c7, 3824, 2},
  {0x92c9, 3794, 2}, {0x92cb, 3753, 2}, {0x92cd, 3677, 2},
  {0x92cf, 3574, 2}, {0x92d1, 3490, 2},
};
static const uint16_t BQ_OCV_MV[11] = {4147, 4002, 3969, 3938, 3880, 3824, 3794, 3753, 3677, 3574, 3490};   // 100%,90%..0%

static bool bq_param_read(const BqParam &p, uint16_t *val) {
  uint8_t sel[3] = {0x3E, (uint8_t)p.addr, (uint8_t)(p.addr >> 8)};
  if (!bq_write(sel, 3)) return false;
  delay(10);
  uint8_t raw[4] = {0};
  if (!bq_read(0x3E, raw, 2 + p.size)) return false;
  if (raw[0] != sel[1] || raw[1] != sel[2]) return false;   // stale MAC response
  *val = p.size == 1 ? raw[2] : (uint16_t)((raw[2] << 8) | raw[3]);
  return true;
}
static bool bq_param_write(const BqParam &p) {
  uint8_t raw[5] = {0x3E, (uint8_t)p.addr, (uint8_t)(p.addr >> 8), (uint8_t)(p.size == 1 ? p.val : p.val >> 8), (uint8_t)p.val};
  if (!bq_write(raw, 3 + p.size)) return false;
  delay(10);
  uint8_t sum = 0; for (int i = 1; i < 3 + p.size; i++) sum += raw[i];
  uint8_t commit[3] = {0x60, (uint8_t)(0xFF - sum), (uint8_t)(4 + p.size)};
  if (!bq_write(commit, 3)) return false;
  delay(10);
  uint16_t v = 0;
  return bq_param_read(p, &v) && v == p.val;
}
static bool bq_wait_op(uint16_t mask, uint16_t want) {   // OperationStatus (0x3A), up to 3 s
  for (int i = 0; i < 60; i++) {
    uint16_t s; if (!bq_rd16(0x3A, &s)) return false;
    if ((s & mask) == want) return true;
    delay(50);
  }
  return false;
}

static char g_bat_prof[48] = "gauge: not checked";   // shown in Settings > Battery

// Once at boot, after I2C_Init(). Cheap when the gauge already has 500 mAh.
static void bat_gauge_init() {
  uint16_t design = 0, st = 0;
  if (!bq_rd16(0x3C, &design) || !bq_rd16(0x0A, &st)) { snprintf(g_bat_prof, sizeof g_bat_prof, "gauge not found"); return; }
  if (design == BAT_DESIGN_MAH) { snprintf(g_bat_prof, sizeof g_bat_prof, "gauge: 500 mAh OK"); return; }
  if (!(st & (1u << 3))) { snprintf(g_bat_prof, sizeof g_bat_prof, "no battery (gauge %u mAh)", design); return; }   // retry next boot
  Serial.printf("[bat] gauge design %u mAh, applying 500 mAh profile\n", design);
  bool ok = true;
  uint16_t op = 0;
  if (!bq_rd16(0x3A, &op)) ok = false;
  if (ok && (op & 0x0006) == 0x0006) {                       // sealed: unseal with TI's default keys
    ok = bq_ctl(0x0414); delay(10);
    if (ok) ok = bq_ctl(0x3672);
    if (ok) ok = bq_wait_op(0x0006, 0x0004);
  } else if (ok && (op & 0x0006) == 0) ok = false;
  if (ok && !(op & 0x0400)) ok = bq_ctl(0x0090);             // ENTER_CFG_UPDATE
  if (ok) ok = bq_wait_op(0x0400, 0x0400);
  if (ok) ok = bq_param_write({0x929d, BAT_DESIGN_MAH, 2});   // initial full-charge capacity
  for (size_t i = 0; ok && i < sizeof(BQ_PROFILE) / sizeof(BQ_PROFILE[0]); i++) ok = bq_param_write(BQ_PROFILE[i]);
  // always try to leave config mode and re-seal, even after an error
  if (bq_rd16(0x3A, &op) && (op & 0x0400)) { if (bq_ctl(0x0091)) bq_wait_op(0x0420, 0x0020); }   // EXIT_CFG_UPDATE_REINIT
  bq_ctl(0x0030); bq_wait_op(0x0006, 0x0006);                // SEALED
  uint16_t d2 = 0; bq_rd16(0x3C, &d2);
  ok = ok && d2 == BAT_DESIGN_MAH;
  snprintf(g_bat_prof, sizeof g_bat_prof, ok ? "gauge set to 500 mAh" : "gauge setup failed (%u mAh)", d2);
  Serial.printf("[bat] %s\n", g_bat_prof);
}

// ---------- readings ----------
struct BatInfo {
  bool ok;           // gauge answered on the last poll
  bool present;      // gauge says a battery is connected
  bool est;          // % comes from voltage (gauge not trusted)
  bool charging, full, usb, stale;   // stale: gauge % disagrees with the voltage (battery hot-plugged after USB)
  int pct, mv, ma, avg_ma, rem_mah, full_mah, volt_pct, tte_min;
  int mv_oc;         // v44: terminal voltage + I*R (estimated open-circuit voltage)
  int gauge_pct;     // v44: the gauge's own % before smoothing (for the log)
};
static BatInfo g_bat = {};
// v44: our own coulomb count since the puck went on battery (independent of the gauge), shown in Settings > Battery and logged
static float g_bat_used_mah = 0; static uint32_t g_bat_dis_ms = 0, g_bat_poll_ms = 0; static uint32_t g_bat_chg_ms = 0;
static uint32_t g_bat_t = 0;
static int g_bat_fail = 0, g_bat_low = 0, g_bat_stale = 0;
static bool g_bat_reset_done = false;

static int bat_pct_from_mv(int mv) {   // linear between the gauge's 11 open-circuit points
  if (mv >= BQ_OCV_MV[0]) return 100;
  if (mv <= BQ_OCV_MV[10]) return 0;
  for (int i = 0; i < 10; i++) if (mv <= BQ_OCV_MV[i] && mv >= BQ_OCV_MV[i + 1])
    return 100 - i * 10 - (BQ_OCV_MV[i] - mv) * 10 / (BQ_OCV_MV[i] - BQ_OCV_MV[i + 1]);
  return 0;
}
static bool usb_host_seen() {   // USB SOF frame counter moves only when a computer/hub is talking to the port
  static uint32_t last = 0xFFFFFFFF; static bool seen = false;
  uint32_t f = REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) & USB_SERIAL_JTAG_SOF_FRAME_INDEX_V;
  if (last != 0xFFFFFFFF) seen = f != last;
  last = f; return seen;
}
static void bat_poll() {   // main task only (I2C)
  uint16_t st, op, mv, cur, avg, soc, rem, full, des;
  if (!bq_rd16(0x0A, &st) || !bq_rd16(0x3A, &op) || !bq_rd16(0x08, &mv) || !bq_rd16(0x0C, &cur) || !bq_rd16(0x14, &avg) ||
      !bq_rd16(0x2C, &soc) || !bq_rd16(0x10, &rem) || !bq_rd16(0x12, &full) || !bq_rd16(0x3C, &des)) {
    if (++g_bat_fail >= 3) g_bat.ok = false;   // one bad read never turns into 0%
    return;
  }
  g_bat_fail = 0;
  BatInfo b = {};
  b.ok = true; b.present = (st & (1u << 3)) && mv > 2500; b.mv = mv;
  b.ma = (int16_t)cur; b.avg_ma = (int16_t)avg; b.rem_mah = rem; b.full_mah = full;
  b.usb = usb_host_seen();
  b.charging = b.ma > 5; b.full = (st & (1u << 9)) != 0;
  b.mv_oc = mv + (b.ma < 0 ? (-b.ma * BAT_IR_MOHM) / 1000 : 0);   // v44: undo the sag under load
  b.volt_pct = bat_pct_from_mv(b.mv_oc);
  bool init = (op & (1u << 5)) && !(op & (1u << 10));
  bool use_gauge = b.present && init && des == BAT_DESIGN_MAH && soc <= 100;
  int vref = b.volt_pct - (b.charging ? 15 : 0);                // terminal voltage is raised while charging
  if (use_gauge && abs((int)soc - vref) > 30) { use_gauge = false; b.stale = true; }
  b.est = !use_gauge;
  b.gauge_pct = (int)soc;
  b.pct = use_gauge ? (int)soc : b.volt_pct;
  {  // v44: coulomb count + smoothing of the shown %. A load spike (backlight, Wi-Fi burst, speaker) must not make the % jump around:
     // while discharging it only falls (at most 2 points per poll) and only jumps up for a real gauge correction (+8 or more).
    uint32_t now = millis(), dt = g_bat_poll_ms ? now - g_bat_poll_ms : 0; g_bat_poll_ms = now; if (dt > 60000) dt = 0;
    static int shown = -1;
    if (b.ma > 5) {                                    // charging: new session once it has charged for 30 s
      g_bat_chg_ms += dt; if (g_bat_chg_ms > 30000) { g_bat_used_mah = 0; g_bat_dis_ms = 0; }
      shown = b.pct;
    } else {
      g_bat_chg_ms = 0;
      if (b.ma < -2) { g_bat_used_mah += (float)(-b.ma) * dt / 3600000.0f; g_bat_dis_ms += dt; }
      if (shown < 0 || b.usb) shown = b.pct;
      else if (b.pct < shown) shown = max(b.pct, shown - 2);
      else if (b.pct >= shown + 8) shown = b.pct;
    }
    b.pct = shown;
  }
  b.tte_min = (!b.charging && b.avg_ma < -5 && b.rem_mah > 0 && b.est == false) ? (int)((long)b.rem_mah * 60 / -b.avg_ma) : -1;
  g_bat = b;
}
// Same effect as "unplug USB and battery, plug the battery first, then USB" (Waveshare FAQ): the gauge restarts and re-reads
// the cell voltage. Needs the unseal keys; the gauge re-seals itself on reset. Once per boot, only when the % looks stale.
static void bat_gauge_reset() {
  Serial.println("[bat] gauge % disagrees with voltage -> resetting gauge");
  uint16_t op = 0; bool ok = bq_rd16(0x3A, &op);
  if (ok && (op & 0x0006) == 0x0006) { ok = bq_ctl(0x0414); delay(10); if (ok) ok = bq_ctl(0x3672); if (ok) ok = bq_wait_op(0x0006, 0x0004); }
  if (ok) ok = bq_ctl(0x0041);                               // RESET
  delay(500);
  bool back = false;
  for (int i = 0; i < 60 && !back; i++) { delay(100); back = bq_rd16(0x3A, &op) && (op & (1u << 5)); }   // INITCOMP
  snprintf(g_bat_prof, sizeof g_bat_prof, back ? "gauge restarted (was stale)" : "gauge restart failed");
}
static void bat_state_text(char *o, size_t n) {
  if (!g_bat.ok) snprintf(o, n, "Gauge not responding");
  else if (!g_bat.present) snprintf(o, n, "No battery (USB)");
  else if (g_bat.charging) snprintf(o, n, "Charging");
  else if (g_bat.full) snprintf(o, n, "Full");
  else if (g_bat.ma < -5) {
    if (g_bat.tte_min >= 0) snprintf(o, n, "~%dh%02dm left", g_bat.tte_min / 60, g_bat.tte_min % 60);
    else snprintf(o, n, "On battery");
  } else snprintf(o, n, g_bat.usb ? "USB power" : "Idle");
}
static void bat_level_text(char *o, size_t n) {   // "78%" / "~78%"
  if (!g_bat.ok || !g_bat.present) snprintf(o, n, "--");
  else snprintf(o, n, "%s%d%%", g_bat.est ? "~" : "", g_bat.pct);
}
static void bat_icon_text(char *o, size_t n) {   // small status indicator: symbol + %
  if (!g_bat.ok || !g_bat.present) { snprintf(o, n, "%s", g_bat.ok ? "USB" : ""); return; }
  const char *sym = g_bat.charging ? LV_SYMBOL_CHARGE : g_bat.pct > 85 ? LV_SYMBOL_BATTERY_FULL : g_bat.pct > 60 ? LV_SYMBOL_BATTERY_3 :
                    g_bat.pct > 35 ? LV_SYMBOL_BATTERY_2 : g_bat.pct > 12 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY;
  snprintf(o, n, "%s %s%d%%", sym, g_bat.est ? "~" : "", g_bat.pct);
}

// ---------- sleep settings ----------
static uint32_t g_slp_ms = 30000;   // auto deep sleep after the screen has been off this long; 0 = never
// v63: no deep sleep 30 s after the screen goes off any more (every BOOT press was a reboot, felt like "restart"). The screen-off state stays awake / in
// light sleep with instant wake; deep sleep only from the idle power-off (Settings > Battery, 1 h default), BOOT held 3 s or the Sleep button.
static void pw_load() { g_slp_ms = 0; }
static void pw_cycle_auto() {   // 30 s -> 5 min -> never
  g_slp_ms = g_slp_ms == 30000 ? 300000 : (g_slp_ms == 300000 ? 0 : 30000);
  Preferences p; if (p.begin("puck", false)) { p.putInt("slp", (int)g_slp_ms); p.end(); }
}
static const char *pw_auto_text() { return g_slp_ms == 30000 ? "Auto: 30 s" : (g_slp_ms == 300000 ? "Auto: 5 min" : "Auto: off"); }

static volatile bool pw_req = false;          // set by UI callbacks / the BOOT button, handled in pw_tick() on the main loop
static const char *pw_req_why = "";
static void pw_request_sleep(const char *why) { pw_req_why = why; pw_req = true; }

// ---------- boot: undo what the last deep sleep held ----------
static const gpio_num_t PW_HOLD_LOW[]  = {(gpio_num_t)LCD_Backlight_PIN, (gpio_num_t)9};                          // backlight, speaker amp
static const gpio_num_t PW_HOLD_HIGH[] = {(gpio_num_t)EXAMPLE_LCD_PIN_NUM_RST, (gpio_num_t)ESP_PANEL_LCD_SPI_IO_CS};   // LCD reset, LCD CS
// v59: pins parked for deep sleep (rtc_gpio_isolate: input/output/pulls off + hold). Released again in pw_boot().
//  4 touch INT (10k pull-up), 6 RTC INT, 7 free, 8 IMU INT, 12-17 SD (10k pull-ups each: isolated pads float up to 3V3, so no current through the resistors)
static const gpio_num_t PW_ISO[] = {GPIO_NUM_4, GPIO_NUM_6, GPIO_NUM_7, GPIO_NUM_8, GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_14, GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_17};
//  1 touch RST held high (low would reset the touch chip out of its deep sleep), 2 I2S MCLK held low (codec powered down: no floating clock input)
static const gpio_num_t PW_HOLD2_HIGH[] = {GPIO_NUM_1}; static const gpio_num_t PW_HOLD2_LOW[] = {GPIO_NUM_2};
static bool pw_woke = false;
static void pw_boot() {   // FIRST thing in setup(): without this the held backlight pin ignores Backlight_Init()
  pw_woke = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
  gpio_deep_sleep_hold_dis();
  for (gpio_num_t g : PW_HOLD_LOW) gpio_hold_dis(g);
  for (gpio_num_t g : PW_HOLD_HIGH) gpio_hold_dis(g);
  if (pw_woke) rtc_gpio_deinit((gpio_num_t)PW_PIN_BOOT);
  for (gpio_num_t g : PW_ISO) { gpio_hold_dis(g); if (pw_woke) rtc_gpio_deinit(g); }   // v59
  for (gpio_num_t g : PW_HOLD2_HIGH) gpio_hold_dis(g);
  for (gpio_num_t g : PW_HOLD2_LOW) gpio_hold_dis(g);
}

// ---------- peripherals down ----------
static bool i2c_ack(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission(true) == 0; }
static void i2c_w(uint8_t a, uint8_t r, uint8_t v) { Wire.beginTransmission(a); Wire.write(r); Wire.write(v); Wire.endTransmission(true); }
static void pw_codecs_down() {
  // ES8311 @0x18: Espressif esp_codec_dev es8311_suspend() sequence
  if (i2c_ack(0x18)) {
    static const uint8_t s[][2] = {{0x32,0x00},{0x17,0x00},{0x0E,0xFF},{0x12,0x02},{0x14,0x00},{0x0D,0xFA},{0x15,0x00},{0x02,0x10},
                                   {0x00,0x00},{0x00,0x1F},{0x01,0x30},{0x01,0x00},{0x45,0x00},{0x0D,0xFC},{0x02,0x00}};
    for (auto &w : s) i2c_w(0x18, w[0], w[1]);
  }
  // ES7210 @0x40: esp_codec_dev es7210_stop() sequence
  if (i2c_ack(0x40)) {
    static const uint8_t s[][2] = {{0x47,0xFF},{0x48,0xFF},{0x49,0xFF},{0x4A,0xFF},{0x4B,0xFF},{0x4C,0xFF},{0x40,0xC0},{0x01,0x7F},{0x06,0x07}};
    for (auto &w : s) i2c_w(0x40, w[0], w[1]);
  }
}
static void pw_overlay(const char *l1, const char *l2) {
  lv_obj_t *o = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(o);
  lv_obj_set_size(o, 360, 360); lv_obj_set_pos(o, 0, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(o, lv_color_hex(C_BG), 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *a = ui_label(o, &lv_font_montserrat_20, C_TEXT, 280, l1); lv_obj_align(a, LV_ALIGN_CENTER, 0, -16);
  lv_obj_t *b = ui_label(o, &lv_font_montserrat_14, C_GREY, 260, l2); lv_obj_align(b, LV_ALIGN_CENTER, 0, 24);
  lv_obj_invalidate(lv_scr_act()); lv_refr_now(NULL);
}

// v64: background tasks are parked before the hardware under them goes away (Wi-Fi torn down under an HTTP/TLS call in net_task, the SD card
// unmounted under the music library scan). net_task checks pw_down at the top of its loop and acknowledges with pw_net_parked.
// (pw_down / pw_net_parked are declared in puck_ota.ino before net_task)
static bool pw_wait_scan(uint32_t ms) { uint32_t t = millis(); while (music_scanning() && millis() - t < ms) delay(10); return !music_scanning(); }
static bool pw_wait(volatile bool *flag, bool want, uint32_t ms) { uint32_t t = millis(); while (*flag != want && millis() - t < ms) delay(10); return *flag == want; }
static void pw_out(gpio_num_t g, int v) {   // v64: plain IDF calls, no Arduino pinMode(): pinMode() asks the peripheral manager to detach whatever bus owned the pin (I2S) from this task
  gpio_set_intr_type(g, GPIO_INTR_DISABLE); gpio_intr_disable(g);
  gpio_reset_pin(g); gpio_set_direction(g, GPIO_MODE_OUTPUT); gpio_set_level(g, v);
}

// Full shutdown of everything the code controls, then deep sleep. Never returns. The ONE deep-sleep routine: the Settings Sleep button, BOOT held 3 s,
// idle power-off and low battery all reach it from loop() (pw_tick) or setup(), never from an LVGL callback (they only set pw_req).
static void pw_sleep_now(const char *why, bool screen_on, const char *msg2 = "Press BOOT to wake\nHold PWR = full power-off") {
  Serial.printf("[power] deep sleep (%s)\n", why);
  pw_down = true;                                      // v64: net_task parks itself (acknowledged before Wi-Fi goes down)
  pw_stage(1);
  pw_before_sleep();                                   // games / voice (sketch)
  // 1. a recording in progress is stopped and finalised first (WAV header + file closed), playback stopped
  pw_stage(2);
  if (rec.state == REC_RECORDING || rec.state == REC_PAUSED) rec_stop();
  for (int i = 0; i < 600 && rec.state != REC_IDLE; i++) delay(10);   // up to 6 s
  if (rec.state != REC_IDLE) rec_force_idle("sleep");
  if (rec_playing) rec_play_stop();
  if (talk_playing) talk_play_stop();
  for (int i = 0; i < 100 && (rec_playing || talk_playing); i++) delay(10);
  // 2. message while the light is still on, at least 1.2 s, and wait for BOOT to be let go (it is the wake pin)
  pw_stage(3);
  if (screen_on) pw_overlay("Sleeping", msg2);
  pw_stage(4);
  uint32_t t0 = millis();
  gpio_set_intr_type((gpio_num_t)PW_PIN_BOOT, GPIO_INTR_DISABLE); gpio_intr_disable((gpio_num_t)PW_PIN_BOOT);   // v63: a LOW_LEVEL type left by a light-sleep wake + pinMode = ISR storm
  gpio_set_intr_type(GPIO_NUM_4, GPIO_INTR_DISABLE); gpio_intr_disable(GPIO_NUM_4);   // v64: touch INT too (its pad is isolated below: input off reads 0)
  pinMode(PW_PIN_BOOT, INPUT_PULLUP);
  uint32_t up = 0;
  for (;;) {
    if (digitalRead(PW_PIN_BOOT) == HIGH) { if (!up) up = millis(); } else up = 0;
    if (millis() - t0 >= (screen_on ? 1200u : 100u) && up && millis() - up >= 150) break;
    delay(10);
  }
  bool net_ok = pw_wait(&pw_net_parked, true, 3000);   // normally parked long ago (during the 1.2 s message)
  // 3. peripherals down
  pw_stage(5);
  Set_Backlight(0); ledcDetach(LCD_Backlight_PIN);
  pinMode(LCD_Backlight_PIN, OUTPUT); digitalWrite(LCD_Backlight_PIN, LOW);
  LCD_Power(false);                                    // panel display-off + sleep-in
  pw_stage(6);
  i2c_w(0x15, 0xA5, 0x03);                             // touch controller (CST816S) deep sleep; reset wakes it at next boot
  pw_codecs_down();                                    // ES8311 + ES7210 power-down
  pinMode(9, OUTPUT); digitalWrite(9, LOW);            // speaker amp off
  if (i2c_ack(0x6B)) i2c_w(0x6B, 0x08, 0x00);          // v57: IMU (QMI8658) sensors off, in case anything left them running
  pw_stage(7);
  bool sd_free = !music_scanning() || pw_wait_scan(3000);
  if (sd_free) SD_MMC.end();                           // release the card (it cannot be powered off); v64: never under a running library scan
  pw_stage(8);
  Wire.end();                                          // v58: release SDA/SCL (2.2k pull-ups to 3V3): the pads go high-Z instead of being driven
  pw_stage(9);
  if (net_ok) { WiFi.disconnect(false); WiFi.mode(WIFI_OFF); }   // v57: radio stopped cleanly; v64: only with net_task parked (deep sleep powers the radio down anyway)
  Serial.printf("[power] net %s, sd %s\n", net_ok ? "parked" : "BUSY (radio left to deep sleep)", sd_free ? "released" : "BUSY (left mounted)");
  pw_stage(10);
  pinMode(EXAMPLE_LCD_PIN_NUM_RST, OUTPUT); digitalWrite(EXAMPLE_LCD_PIN_NUM_RST, HIGH);
  pinMode(ESP_PANEL_LCD_SPI_IO_CS, OUTPUT); digitalWrite(ESP_PANEL_LCD_SPI_IO_CS, HIGH);
  for (gpio_num_t g : PW_HOLD_LOW) gpio_hold_en(g);    // keep backlight / amp off and the panel idle through deep sleep
  for (gpio_num_t g : PW_HOLD_HIGH) gpio_hold_en(g);
  if (pw_deep_extras()) {
    pw_stage(11);
    for (gpio_num_t g : PW_HOLD2_HIGH) { pw_out(g, 1); gpio_hold_en(g); }   // v59
    for (gpio_num_t g : PW_HOLD2_LOW) { pw_out(g, 0); gpio_hold_en(g); }
    { const gpio_num_t lo[] = {GPIO_NUM_38, GPIO_NUM_47, GPIO_NUM_48}; for (gpio_num_t g : lo) pw_out(g, 0); }   // I2S LRCK / DOUT / BCK low (held by the deep-sleep hold below)
    for (gpio_num_t g : PW_ISO) { gpio_set_intr_type(g, GPIO_INTR_DISABLE); gpio_intr_disable(g); rtc_gpio_isolate(g); }
  }
  pw_stage(12);
  gpio_deep_sleep_hold_en();
  // 4. wake on BOOT (GPIO0, pulled up on the board, low when pressed)
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_ext1_wakeup_io(1ULL << PW_PIN_BOOT, ESP_EXT1_WAKEUP_ANY_LOW);
  rtc_gpio_pullup_en((gpio_num_t)PW_PIN_BOOT); rtc_gpio_pulldown_dis((gpio_num_t)PW_PIN_BOOT);   // after the enable call (it resets the pad)
  Serial.flush();
  pw_stage(13);
  esp_deep_sleep_start();
  for (;;) delay(1000);
}

// ---------- main-loop service ----------
static bool pw_idle_ok() {
  return rec.state == REC_IDLE && !rec_playing && !talk_playing && !music_active() && !pw_busy() &&
         strncmp(status_txt, "Updating", 8) && strncmp(status_txt, "Checking", 8);
}
// Call every loop(). screen_off/off_t come from screen_btn.h; batt_open = Settings > Battery is showing (poll faster).
static void pw_tick(bool screen_off, uint32_t off_t, bool settled, bool batt_open) {
  uint32_t now = millis();
  uint32_t period = batt_open ? 1000 : (screen_off ? 15000 : 5000);
  if (now - g_bat_t >= period && (settled || screen_off)) {
    g_bat_t = now; bat_poll();
    if (g_bat.ok && g_bat.present && !g_bat.charging && g_bat.mv_oc < PW_LOW_MV) g_bat_low++; else g_bat_low = 0;
    if (g_bat.ok && g_bat.stale) g_bat_stale++; else g_bat_stale = 0;
    if (g_bat_stale >= 3 && !g_bat_reset_done) { g_bat_reset_done = true; bat_gauge_reset(); bat_poll(); }
  }
  if (pw_req) { pw_req = false; pw_sleep_now(pw_req_why, !screen_off); }
  if (g_bat_low >= 3) { pw_sleep_now("battery low", !screen_off, "Battery low - charge me"); }
  if (screen_off && g_slp_ms && now - off_t >= g_slp_ms && pw_idle_ok()) pw_sleep_now("screen off timeout", false);
}
