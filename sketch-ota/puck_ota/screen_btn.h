// Screen button (BOOT key, GPIO0, active low, 10k pull-up on the board).
//   short press  -> screen off / on (backlight off, panel display-off + sleep, LVGL and touch paused). v48: fires once the 300 ms
//                   double-press window has passed with no second press
//   double press -> (v48) start / stop a voice recording, from any screen: btn_double(), defined by the sketch. Screen off: the screen
//                   comes on for ~2.5 s to show the result, then goes off again (the recording keeps running with the screen off)
//   hold 0.8 s   -> (screen on) close whatever is open and go to the home page: btn_home(), defined by the sketch
//                   (screen off) just turns the screen back on
//   hold 3 s     -> deep sleep ("power off", power.h): shows "Sleeping", saves a recording, lets go of everything, wakes on the next BOOT press
//   screen off for a while (30 s by default, Settings > Battery) -> deep sleep as well (power.h pw_tick)
// GPIO0 is only ever read here (never driven), so holding BOOT while plugging in / resetting still enters USB download mode.
// Recording, playback, Wi-Fi and OTA keep running while the screen is off; they run outside LVGL.
// The sketch defines btn_home() and btn_before_off() (e.g. finish a hold-to-talk). Needs g_bright (settings_ui.h) and power.h.
// setup(): sb_init(). loop(): sb_poll() first, and skip Lvgl_Loop() while sb_off.
#pragma once
#define SB_PIN       0
#define SB_DEBOUNCE  30     // ms the level must be stable
#define SB_LONG_MS   800    // hold this long for "home"
#define SB_SLEEP_MS  3000   // hold this long for deep sleep
#define SB_DBL_MS    300    // v48: a second press must start within this long after the first release to count as a double press
static bool sb_off = false;
static uint32_t sb_tw_t = 0; static uint8_t sb_ghost = 0;   // v57: millis() of the last tap-wake (0 = the screen was woken by BOOT / is on normally); consecutive tap-wakes nobody followed up
static bool sb_tapwake = false;             // v44: the screen went off by the auto timeout (not the button): a tap wakes it until deep sleep                 // screen is off: loop() skips Lvgl_Loop()
static bool sb_level = false, sb_raw = false, sb_armed = false;
static int sb_stage = 0;                    // 0 = short so far, 1 = home fired, 2 = sleep requested
static uint32_t sb_off_t = 0;               // millis() when the screen went off (auto deep sleep timer)
static uint32_t sb_raw_t = 0, sb_down_t = 0;
static void btn_home();
static void btn_before_off();
static void btn_double();                   // v48
static void ps_touch_on();                  // v61 power_save.h: wake the touch chip from its screen-off low-power mode
static bool sb_pend = false;                // v48: a short press is waiting for the double-press window
static bool sb_second = false;              // v48: the current press started inside the window (it is the 2nd press)
static uint32_t sb_rel_t = 0;               // v48: millis() of the first release
static uint32_t sb_reoff_at = 0;            // v48: turn the screen off again at this time (double press woke it only to show the result)

static void sb_screen(bool on) {
  if (on == !sb_off) return;
  if (!on) {
    btn_before_off();
    Set_Backlight(0);
    LCD_Power(false);
    sb_off = true; sb_off_t = millis(); Touch_interrupts = 0;
    Serial.println("[button] screen off");
  } else {
    LCD_Power(true);
    ps_touch_on();
    sb_off = false; sb_tapwake = false; sb_tw_t = 0; lv_disp_trig_activity(NULL);
    lv_obj_invalidate(lv_scr_act());        // repaint everything before the light comes back
    lv_refr_now(NULL);
    Set_Backlight_Pos(g_bright);
    Serial.println("[button] screen on");
  }
}
static void sb_init() { gpio_set_intr_type((gpio_num_t)SB_PIN, GPIO_INTR_DISABLE); gpio_intr_disable((gpio_num_t)SB_PIN); pinMode(SB_PIN, INPUT_PULLUP); }   // v63: never re-enable a leftover level interrupt on BOOT
static void sb_poll() {
  uint32_t now = millis();
  if (sb_off && sb_tapwake && Touch_interrupts && now - sb_off_t > 500) {   // v44: tap to wake (touch INT fired while the screen is off)
    Touch_interrupts = 0; g_touch_block_until = now + 450; sb_screen(true); sb_tw_t = now ? now : 1; Serial.println("[button] tap wake"); return;
  }
  bool raw = digitalRead(SB_PIN) == LOW;
  if (raw != sb_raw) { sb_raw = raw; sb_raw_t = now; }
  if (now - sb_raw_t < SB_DEBOUNCE) return;
  if (!sb_armed) { if (!raw) { sb_armed = true; sb_level = false; } return; }   // held at boot: wait for a release first
  if (raw != sb_level) {
    sb_level = raw;
    if (raw) {
      sb_down_t = now; sb_stage = 0; sb_reoff_at = 0; lv_disp_trig_activity(NULL);
      sb_second = sb_pend && now - sb_rel_t <= SB_DBL_MS; sb_pend = false;   // pressed again inside the window: this is the 2nd press
    } else if (sb_stage == 0) {                                                // a short press ended (a long press never gets here: stage >= 1)
      if (sb_second) { sb_second = false; Serial.println("[button] double press"); btn_double(); }
      else { sb_pend = true; sb_rel_t = now; }                                 // single press: wait for the window first
    } else sb_second = false;
  } else if (!raw && sb_pend && now - sb_rel_t > SB_DBL_MS) {
    sb_pend = false; sb_screen(sb_off);                                        // single press: toggle
  } else if (!raw && sb_reoff_at && (int32_t)(now - sb_reoff_at) >= 0) {
    sb_reoff_at = 0; if (!sb_off && lv_disp_get_inactive_time(NULL) >= 2000) sb_screen(false);   // touched meanwhile: leave it on
  } else if (raw && sb_stage < 1 && now - sb_down_t >= SB_LONG_MS) {
    sb_stage = 1; sb_second = false;                                           // long press: never a single or double
    if (sb_off) sb_screen(true); else { Serial.println("[button] home"); btn_home(); }
  } else if (raw && sb_stage < 2 && now - sb_down_t >= SB_SLEEP_MS) {
    sb_stage = 2; pw_request_sleep("BOOT held 3 s");
  }
}
