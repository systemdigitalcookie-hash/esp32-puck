# Agent notes (esp32-puck)
- Build/publish: `./release.sh N` (arduino-cli, esp32 core 3.2.0, LVGL 8.4). Take `/workspace/esp32-puck/.release.lock` while releasing.
- Flash layout (v24+): `sketch-ota/puck_ota/partitions.csv` = nvs 0x9000, otadata 0xe000, app0 6 MB @0x10000, app1 6 MB @0x610000,
  ffat 3.9 MB @0xC10000 (label ffat), coredump @0xFF0000. Partition tables only change by USB (merged.bin @0x0). Keep firmware.bin <= 3 MB
  (release.sh asserts it) so old-layout pucks can still OTA. The FQBN keeps PartitionScheme=app3M_fat9M_16MB only as that size guard.
- Never print or commit secrets.h; headset_img.h / melody_img.h are personal gitignored assets that must exist on the build box (HAVE_HEADSET).
- Tests: `gcc -O2 tests/xq_test.c && ./a.out`, same for tests/pk_test.c. Icons: `python3 tools_icons.py` -> games_icons.h.
- Lemonade Stand art (v42+): `python3 tools_lemon_sprites.py` redraws `art/lemon/*.png` and writes `sketch-ota/puck_ota/lemon_sprites.h` (4-bit indexed, ~175 KB flash;
  set LEMON_ART_FONT if Montserrat is elsewhere). Rules test: `gcc -O2 tests/lemon_test.c -lm && ./a.out` (save magic LMN2; LMN1 files migrate, backup /games/lemon_v1.bak).
