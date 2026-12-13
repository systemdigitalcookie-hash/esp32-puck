# Agent notes (esp32-puck)
- Build/publish: `./release.sh N` (arduino-cli, esp32 core 3.2.0, LVGL 8.4). Take `/workspace/esp32-puck/.release.lock` while releasing.
- Flash layout (v24+): `sketch-ota/puck_ota/partitions.csv` = nvs 0x9000, otadata 0xe000, app0 6 MB @0x10000, app1 6 MB @0x610000,
  ffat 3.9 MB @0xC10000 (label ffat), coredump @0xFF0000. Partition tables only change by USB (merged.bin @0x0). Since v46 the size guard is the real
  6 MB app slot (release.sh: upload.maximum_size=6291456 + assert); old-layout pucks refuse bigger images ("Too big") and need a USB flash.
- Size (v46): Nosey frames are packed (tools_gif2lvgl.py -> gitignored headset_img.h, unpacked by headset_anim.h into PSRAM while the
  Recorder page is open). Montserrat 48/28 are subsets (font_m48.c / font_m28.c, tools_fonts.sh): add glyphs there before using new
  characters on those fonts. Unused LVGL widgets are off in lv_conf.h (marked v46); turn one on if a screen needs it.
- Never print or commit secrets.h; headset_img.h / melody_img.h are personal gitignored assets that must exist on the build box (HAVE_HEADSET).
- Tests: `gcc -O2 tests/xq_test.c && ./a.out`, same for tests/pk_test.c. Icons: `python3 tools_icons.py` -> games_icons.h.
- Lemonade Stand art (v54, pixel-art rebuild): `python3 tools_lemon_v3/export_art.py` (needs numpy + Pillow) redraws everything and writes `sketch-ota/puck_ota/lemon_art3.h` (indexed
  sprites, 4-bit with a local palette <=15 colours or 8-bit global index, ~87 KB flash). `lemon_px.h` decodes and blits them; `game_lemon.h` paints each screen into ONE 360x360 RGB565
  PSRAM canvas (immediate mode: cards, plates, sprites on a 2x2 px grid) with Montserrat labels and invisible hit objects on top, and composes the day scene on a 180x180 index grid.
  Never use lv_img zoom on indexed images (garbled). Rules + balance: `gcc -O2 -w tests/lemon_test.c -lm && ./a.out`,
  `gcc -O2 -w tests/lemon_balance.c -lm && ./a.out` (six places, ten personas; save magic LMN4; LMN3/LMN2/LMN1 files migrate with .bak copies /games/lemon_v3.bak, _v2, _v1).
  Lemon sims: `tests/sim/run.sh lemon check|shots|soak|fuzz <seed>|migrate1|migrate2|migrate3`; renders: `python3 tests/sim/sheet.py tests/sim/work/out <sheet.png> [--hit]`.
  Every screen must keep hit areas inside the 150 px circle (the sim checks the REAL corners; the mock replica was not enough).
- REQUIRED before every release that adds or changes a screen, game or feature: the edge-tap check. The round CST816 panel is unreliable near the rim,
  so every tappable control needs its whole hit area (box + ext_click_area) inside a 150 px circle around (180,180) and a hit area >= 44x44 px
  (grow small art with `lv_obj_set_ext_click_area`). Rule + checker: `sketch-ota/puck_ota/ui_safe_tap.h` (`ui_safe_tap_check()`, debug overlay
  `ui_safe_tap_overlay()`; flag deliberate edge-swipe strips with `UI_EDGE_GESTURE`). Run it in the host sim on every new/changed screen
  (`tests/sim/run.sh lemon check` must print PASS; add a sim_<app>.cpp that visits your screens, see sim_lemon.cpp; `tests/sim/run.sh apps` checks the hub, Sudoku, Poker and Chinese chess
  (all pass since v49) and plays them through real taps; `apps fuzz <seed>` is a slow random-tap fuzz; `apps shots` + `sheet.py --hit` render the hit boxes). The sim builds LVGL from repo/ once into tests/sim/work/ (gitignored). Touch: LVGL_Driver.cpp edge_out (v30)
  stretches edge touches; build with -DTOUCH_LOG to log raw -> mapped points on a real puck.
- Board games (v49): Sudoku's 9x9 board is view-only (22 px cells); tap one of 9 boxes (66x66 hit) -> zoom view with 3x3 44 px cells + 5x2 pad + prev/next box + Board
  (save format unchanged). Chinese chess keeps a full-panel touch surface (exempt as a cover surface), a grid whose 90 points are all <= 147 px from the centre, and taps
  snap to your pieces / legal targets within ~20 px; Undo lives in the swipe-down menu. Poker: Fold/Call/Raise and the raise sizes share one 44 px row at y 236.
  Shared: gm_pull pill lands at y 80 with 44 px buttons; start/settings Back/Done is 94x32 + 6 ext at y 282; gm_row is 200 wide.
- Pikachu Tamagotchi (v51): `game_tama.h` (UI) + `tama_logic.h` (plain-C rules, host test `gcc -O2 tests/tama_test.c -o /tmp/t -lm && /tmp/t`). Art: `python3 tools_tama_art.py`
  (art/pikachu/*_strip.png + icons -> tama_art.h, 4-bit, ~35 KB frames + 18 KB icons; frames are blitted nearest-neighbour into one PSRAM ARGB buffer). Save /games/tama.dat
  (magic TAM2 + CRC). Rules step every 5 min of wall clock (MYT, RTC/NTP); closed time is caught up on open (max 48 h, stats floor 15, no sickness offline). Never dies;
  auto-sleeps 23:00-07:00. Hub entry is `light` (gh_light(): normal screen timeout, no 240 MHz boost, 5 ms loop); 125 ms anim timer only while open, Berry Catch 50 ms only while playing.
  Sim: `tests/sim/run.sh tama check|shots` (TM_SIM + tm_sim_now fake clock). Leaving the app: Care menu > Exit (or the BOOT long-press home).
- Games hub (v51): vertical scrolling list (230x192 box at y 84, all corners inside the safe circle, 4 rows of 48 px visible, always-on thin scrollbar); title/subtitle
  are single-line LONG_DOT labels with fixed widths; keep hub subtitles <= 22 chars (`apps check` asserts no label overlap, single line, <= 22 chars, last row reachable).
  Building LVGL for the sim from scratch currently fails (stub Arduino.h is C++); copy an existing tests/sim/work/lv.a into a fresh clone.
- v59 (all behind Settings > Battery "Saver"): light sleep while screen off + idle (power_save.h ps_light_sleep, Wi-Fi off after 15 s), Wi-Fi TX 15 dBm + listen interval 6, calm LVGL periods 33/50 ms, deep-sleep pin parking + VDD_SPI off (power.h, pw_deep_extras).
- v58: power_lab.h = Power lab (Settings > Battery > Power lab, gauge Current() per state, BOOT aborts) + NVS energy log since unplug (deep-sleep mAh from RemainingCapacity at wake); layout = storage_ui geometry.
- v57: idle power-off (power_save.h g_off_ms, Settings > Battery "Off 1 h" button), ghost tap-wake guard, Wi-Fi radio parked after 3 min screen-off, last-hour drain + "Blocks sleep:" line; music track without audio = error.
- v55: idle power (power_save.h: calm state after 10 s untouched = 80 MHz + max Wi-Fi sleep, Settings > Battery "Now:" line, Wi-Fi retry backoff in wifi_net.h).
- Settings > Storage layout lives in `storage_ui.h`; `tests/sim/run.sh storage shots` renders it with a 440-char SD error (edge-tap check + scroll/overlap asserts). SD diagnostics: `sd_test_util.h` (host test `tests/sd_cmp_test.c`).

- Music vs games (v55): the audio worker task (24 KB internal-RAM stack) is created ONCE at boot (`music_init` -> `audio_task_ensure`) and kept; do not go back to creating it per Play: after games ran, internal RAM was fragmented and that one 24 KB block no longer existed ("Out of memory", music dead until reboot). Music errors must say the real reason and sizes (`set_fail`, shown on the Music page and in Settings > Storage "Music" row). New games must free everything in their teardown; `tests/sim/run.sh leak` opens/closes every `gh_games[]` entry 16x and fails on any growth.

## v60 power review (second pass)
- power_logic.h: pure decisions (light-sleep blockers, wake-storm guard, 10 s accounting dt cap, idle power-off, calm refresh) unit-tested by `tests/sim/run.sh power`.
- Power saver details (long-press "Saver" in Settings > Battery, psx_ui.h, NVS "psx" bits: 1 light sleep, 2 Wi-Fi radio TX/listen, 4 calm screen, 8 deep-sleep pins/VDD_SPI). All need the master Saver on.
- Light sleep: the touch INT ISR is masked while GPIO4 is armed as a LOW-level wake source (else level-ISR storm -> IWDT); a GPIO wake with BOOT high counts as a tap.
- Listen interval is applied in wifi_net.h wn_try() (begin(..., connect=false) + set_config + esp_wifi_connect) because WiFi.begin() resets it.
- Music library scan blocks light sleep. Wake storm (>12 tap wakes/min) turns tap-wake off until real use; 8 early wakes in a row -> 30 s no light sleep.
- Port note (Li Li's puck-home): power.h unchanged in v60.

## v61 power review (third pass)
- Touch chip power (behind the "Light sleep" Saver switch): Touch_Init writes DisAutoSleep=10 (auto sleep OFF, chip scans at full rate). Screen off + tap-wake ->
  CST816 auto sleep (DisAutoSleep 0); screen off without tap-wake -> CST816 deep sleep (0xA5=3). sb_screen(true) and pw_before_sleep call ps_touch_on() (reset +
  DisAutoSleep 10) before anything reads touch again. Touch reads that fail/short-read are "no touch" (zeroed buffer).
- Light-sleep slices up to 8 s (ls_slice_ms, wakes in time for the g_slp_ms deep-sleep deadline; keep LS_SLICE_MAX + wake < PS_DT_CAP).
- RTC slow clock is the internal RC: after >= 60 s of light sleep the system time is re-read from the PCF85063 when the screen is on (ps_clock_resync).
- Flat battery at boot (or a brownout reset below 3.5 V) on battery -> "Battery low - charge me" and deep sleep right after el_boot (lowbat_boot), no Wi-Fi start.
- Checked and fine: sntp_get_sync_status resets COMPLETED after one read (RTC written once per sync); HWCDC flush returns at once with no host; no ISR on GPIO0;
  ps_wps/txs reset on disconnect re-apply sleep/TX after reconnect. Known: light sleep turns the USB-JTAG pad off (IDF sleep_console), so a PC plugged in while the
  battery is full and the screen is off may not enumerate until the screen is turned on.
- Port note (Li Li's puck-home): the CST816 DisAutoSleep=10 drain and the zeroed touch buffer apply there too if it uses the same Touch_CST816.cpp.

## v62 BOOT button hardening (after "Button stop working" on v61; root cause not confirmed on hardware)
- Light sleep arms BOOT twice: gpio_wakeup (RTC-IO level) + EXT0 (RTC domain). After every wake: rtc_gpio_deinit(0) + pinMode(0, INPUT_PULLUP) BEFORE reading GPIO0.
- ls_wake_kind(): an EXT0/BOOT wake whose press is already over becomes a synthesized short press (sb_pend), so a quick BOOT tap always toggles the screen.
- Light-sleep slices back to 2 s (v61 8 s) as a fallback poll. pw_busy() includes a BOOT press in progress (no screen-off-timer deep sleep mid-press).
- ps_touch_set(TP_NORMAL) reads DisAutoSleep back and retries once (an auto-sleeping CST816 would lose polled taps). [pwr] log: ls wakes boot/tap/timer.

## v63 BOOT restart fix + no screen-off deep sleep + reset-reason readout
- ROOT CAUSE (v62 "BOOT press restarts"): gpio_wakeup_enable(GPIO0, LOW_LEVEL) leaves the pin's interrupt type at LOW_LEVEL (gpio_wakeup_disable does not reset it);
  Arduino pinMode() passes the current type to gpio_config(), which ENABLES the interrupt for any type != DISABLE. v62 called pinMode(0) after every light-sleep
  wake -> pressing BOOT re-fired an unhandled level interrupt forever -> interrupt watchdog reset. Same trap in pw_sleep_now (BOOT held 3 s) since v59.
  Rule: reset GPIO0 to GPIO_INTR_DISABLE + gpio_intr_disable before any pinMode(0); "python3 tests/lint_boot_pin.py" enforces it (it flags v62).
- EXT0 on BOOT removed. Light sleep keeps the IDF-documented BOOT GPIO wake (examples/system/light_sleep gpio_wakeup.c uses BOOT_BUTTON_NUM = GPIO0).
- No deep sleep 30 s after screen-off (pw_load: g_slp_ms = 0): deep sleep only via idle power-off (1 h default), BOOT 3 s, or Settings > Battery "Sleep" (replaces "Auto").
- power.h rr_boot(): reset reason + wake cause + uptime before (RTC_NOINIT) -> boot toast and Settings > About "Last restart"; last crash/watchdog/brownout in NVS "rst".

- v64 sleep path: pw_sleep_now() in power.h is the ONLY deep-sleep routine (Sleep button, BOOT 3 s, idle power-off, low battery all set pw_req / run from loop or setup, never from an LVGL callback). It writes RTC breadcrumbs (pw_stage 1-13: a crash mid-shutdown shows "Crash @sleep N"), parks net_task (pw_down/pw_net_parked) before Wi-Fi off, never unmounts SD under the music scan, and parks pins with IDF gpio calls (pw_out), not pinMode(). Boot reads the core dump summary (coredump partition) into NVS rst/cd and Settings > About ("Last crash" row + status line), then erases it. Release ELFs are kept in /workspace/esp32-puck-size-notes/elf/ for addr2line. "python3 tests/lint_sleep_path.py" enforces this.
