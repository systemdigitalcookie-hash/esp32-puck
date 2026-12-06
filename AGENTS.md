# Agent notes (esp32-puck)
- Build/publish: `./release.sh N` (arduino-cli, esp32 core 3.2.0, LVGL 8.4). Take `/workspace/esp32-puck/.release.lock` while releasing.
- Flash layout (v24+): `sketch-ota/puck_ota/partitions.csv` = nvs 0x9000, otadata 0xe000, app0 6 MB @0x10000, app1 6 MB @0x610000,
  ffat 3.9 MB @0xC10000 (label ffat), coredump @0xFF0000. Partition tables only change by USB (merged.bin @0x0). Keep firmware.bin <= 3 MB
  (release.sh asserts it) so old-layout pucks can still OTA. The FQBN keeps PartitionScheme=app3M_fat9M_16MB only as that size guard.
- Never print or commit secrets.h; headset_img.h / melody_img.h are personal gitignored assets that must exist on the build box (HAVE_HEADSET).
- Tests: `gcc -O2 tests/xq_test.c && ./a.out`, same for tests/pk_test.c. Icons: `python3 tools_icons.py` -> games_icons.h.
- Lemonade Stand art (v42+): `python3 tools_lemon_sprites.py` redraws `art/lemon/*.png` and writes `sketch-ota/puck_ota/lemon_sprites.h` (4-bit indexed, ~175 KB flash;
  set LEMON_ART_FONT if Montserrat is elsewhere). Rules + balance test: `gcc -O2 tests/lemon_test.c -lm && ./a.out` (save magic LMN3 since v45; LMN2/LMN1 files migrate with backups
  /games/lemon_v2.bak / lemon_v1.bak; `./a.out <seed> <balanced|cheap|premium|overstock|lazy>` prints one run day by day).
  Lemon sims: `tests/sim/run.sh lemon check|shots|soak|fuzz <seed>|migrate1|migrate2`; renders: `python3 tests/sim/sheet.py tests/sim/work/out <sheet.png> [--hit]`.
- REQUIRED before every release that adds or changes a screen, game or feature: the edge-tap check. The round CST816 panel is unreliable near the rim,
  so every tappable control needs its whole hit area (box + ext_click_area) inside a 150 px circle around (180,180) and a hit area >= 44x44 px
  (grow small art with `lv_obj_set_ext_click_area`). Rule + checker: `sketch-ota/puck_ota/ui_safe_tap.h` (`ui_safe_tap_check()`, debug overlay
  `ui_safe_tap_overlay()`; flag deliberate edge-swipe strips with `UI_EDGE_GESTURE`). Run it in the host sim on every new/changed screen
  (`tests/sim/run.sh lemon check` must print PASS; add a sim_<app>.cpp that visits your screens, see sim_lemon.cpp; `tests/sim/run.sh apps` reports the
  older games, which do not pass yet). The sim builds LVGL from repo/ once into tests/sim/work/ (gitignored). Touch: LVGL_Driver.cpp edge_out (v30)
  stretches edge touches; build with -DTOUCH_LOG to log raw -> mapped points on a real puck.
