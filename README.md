# esp32-puck firmware

Board: **Waveshare ESP32-S3-Touch-LCD-1.85B** (SKU 34554) - https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85B
Waveshare code: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B (pinned commit in `release.sh`)

Firmware: Waveshare LVGL demo + Wi-Fi captive portal (WiFiManager) + HTTPS OTA from GitHub releases. Screen shows version and a "Check update" button. No secrets in code; Wi-Fi credentials are stored on the device.

Toolchain: arduino-cli 1.6.0, `esp32:esp32@3.2.0` (Waveshare needs >= 3.2.0), WiFiManager 2.0.17, Waveshare bundled libs (lvgl 8.3.x etc.).
FQBN: `esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB,CDCOnBoot=cdc,FlashMode=qio,USBMode=hwcdc`
(16 MB flash, OPI PSRAM.) Since v24 the real layout comes from `sketch-ota/puck_ota/partitions.csv` (arduino-cli copies a sketch-folder partitions.csv over the scheme): app0 6 MB @0x10000, app1 6 MB @0x610000, ffat 3.9 MB @0xC10000 (label `ffat`, FFat.begin(true) formats it on first boot), nvs/otadata/coredump unchanged. Since v46 the build's size limit is the real 6 MB slot (`upload.maximum_size=6291456` in release.sh, which also asserts it); before v46 it was held to 3 MB so images still fit an old-layout puck. A partition table cannot change over OTA: going from <=v23 to v24 needs one USB flash of merged.bin at 0x0 (this erases the whole flash: Wi-Fi, settings and internal recordings/saves). An old-layout puck that gets v24+ by OTA still runs and shows "Old layout: USB flash recommended" in Settings > About; an image bigger than the slot is refused by the updater ("Too big for this flash layout").

## 1. First flash (MacBook, USB-C) - once
1. Download `merged.bin` from the latest release: https://github.com/systemdigitalcookie-hash/esp32-puck/releases/latest/download/merged.bin
2. `python3 -m pip install esptool`
3. Boot mode: hold **BOOT**, plug in USB-C (or tap RESET while holding BOOT), release.
4. `ls /dev/cu.usbmodem*` then:
   `python3 -m esptool --chip esp32s3 --port /dev/cu.usbmodem* --baud 460800 write_flash 0x0 merged.bin`
5. Press RESET / replug. Browser alternative (Chrome/Edge, also Chrome on Android): https://espressif.github.io/esptool-js/ - Connect, flash address `0`, choose `merged.bin`, Program.
6. On first boot join Wi-Fi "Puck-Setup" from your phone and pick your network (portal opens automatically; else go to 192.168.4.1).

## 2. Updates over Wi-Fi (OTA)
- Puck fetches `https://github.com/systemdigitalcookie-hash/esp32-puck/releases/latest/download/version.txt`; if the number is higher than the running `FW_VERSION`, it downloads `firmware.bin` (follows GitHub redirects) and reboots into the other app slot.
- Tap **Check update** on the screen. (No automatic check yet.)
- TLS is validated against pinned root CAs in `certs.h` (USERTrust, ISRG, DigiCert, Sectigo, Baltimore). Time is set by NTP first. If GitHub changes CA and checks start failing, update `certs.h` and USB-flash once.

## 3. Publish a new version (on the box / any machine with gh + arduino-cli)
`./release.sh` bumps `version.h`, builds, commits, pushes and creates the release with `version.txt`, `firmware.bin` (OTA) and `merged.bin` (USB). `./release.sh 7` sets an explicit number.

## Recorder hardware notes
Dual mic via ES7210 + ES8311 codec/speaker pads; I2S MCLK=2 BCLK=48 WS=38 DIN=39 DOUT=47; I2C SDA=11 SCL=10; microSD SDMMC 4-bit CLK15 CMD14 D0=16 D1=17 D2=12 D3=13; 8 MB PSRAM. Waveshare ESP-IDF example `06_mic_test` and Arduino `06_esp_sr` are the starting points.

## Tauke voice page (v6-v20, REMOVED in v21)

> v21 removed the Tauke page, its UI code and all server/webhook calls from this firmware (`secrets.h` is no longer used). The server in `tauke-server/` and its Railway deployment are untouched. Pages are now Recorder, Clock (home), Games (Sudoku), Settings.

Page 2 (swipe left from Recorder). Hold **Hold to talk**, speak, release. The puck POSTs 16 kHz mono PCM over HTTPS to the
Tauke server, which runs xAI speech-to-text -> Grok chat ("Grok Tauke" persona, short per-device history) -> xAI text-to-speech
(16 kHz PCM), and plays the answer through the ES8311 speaker output (amp on GPIO9). Face: white rounded head, two black oval
eyes (idle blink / listening look-up / thinking side-to-side / speaking squish+bob). Errors show in red under the face.

- Server code: `tauke-server/` (Node 20+, no deps), deployed on Railway project `puck-tauke`, service `tauke`:
  `https://tauke-production.up.railway.app` (`GET /health`, `POST /talk`). Env: `XAI_API_KEY`, `DEVICE_TOKEN`,
  optional `CHAT_MODEL`, `STT_MODEL`, `TTS_VOICE`, `ALLOWED_DEVICES` (comma list of MACs), `DEVICE_DAILY_LIMIT`, `GLOBAL_DAILY_LIMIT`.
- Device secret: `sketch-ota/puck_ota/secrets.h` (gitignored) defines `TAUKE_URL` and `TAUKE_TOKEN`. Builds without it show
  "Tauke not configured". The token is XOR-scrambled in the binary (published firmware is public, so the server also
  rate-limits and can allow-list device MACs).
- Test: `tauke-server/test_talk.sh tauke-server/sample.wav` prints transcript + reply and saves `reply.wav`.

### v7: Real Tauke mode + Notion-style UI
- Tauke page has a mode pill at the top: **Quick** (fast Grok chat, `/talk`) or **Real Tauke** (filled pill + eyebrows on the face;
  `/ask` fires the Grok Bot routine webhook, the puck polls `/result/<id>` every 2 s for up to 3 min, tap to cancel). Mode is saved in NVS.
  In Quick mode, saying "ask Tauke ..." (also Towkay / Tao K / Talk ...) is routed to the real Tauke automatically by the server.
- Server env for the real route: `TAUKE_WEBHOOK_URL`, `TAUKE_WEBHOOK_KEY` (missing -> "Real Tauke not set up"). The routine POSTs
  `{request_id, reply}` to `/callback` with `Authorization: Bearer <callback_token>`; the reply is converted to speech, cached, and added to the
  device's chat history.
- UI: white background, #37352F text, thin #E9E9E7 dividers, outline buttons, red only for record/stop. Recorder character = animated headset
  GIF (`headset_src.gif` -> `tools_gif2lvgl.py` -> `headset_img.h`, 60 frames 150 px LVGL indexed 2-bit, gitignored personal asset).
  Mock: `layout_mock_v7.png` (`tools_mock_v7.py`).

### v8: always real Tauke + Settings
- No Quick mode: the Tauke page always asks the real Grok Tauke routine (`/ask`, poll `/result`). Server `/talk` also always takes the real
  route now (`ALWAYS_REAL`, default on; set `ALWAYS_REAL=0` on Railway to bring back the fast Grok chat).
- Status page replaced by **Settings** (Android-style list: icon, title, grey summary). Rows open sub-screens with a back arrow (or swipe right):
  Sound (volume + Test speaker), Microphone (gain 0-37.5 dB + live level + 3 s Mic test with playback), Display (brightness),
  Storage, Wi-Fi (info + Change network = forget & restart into Puck-Setup), Battery, About (version, build date, device id, Check update).
  Volume / gain / brightness are saved in NVS. Mock: `layout_mock_v8.png` (`tools_mock.py`, gitignored output).

### v9: recorder Stop/save fix
- Stop is non-blocking; the writer task finalizes (header, close, size check) off the UI task and shows each stage ("saving: header/close/check Ns").
- Capture task owns and stops I2S itself and never busy-spins; writer moved to core 1 at low priority so it cannot starve capture or vice versa.
- UI save watchdog: swipe unlocks after 10 s, after 30 s the screen returns to idle with "save timed out - restart puck"; a stuck writer blocks new
  recordings with a clear message. Save errors are shown in red ("save failed" / "save error").

## v10
- **Recorder page = recorder + recordings.** Explicit states: Ready (record button, "Tap to record", recent list) ->
  Recording (pulsing red dot, big timer, level bar, Pause / Stop) <-> Paused (timer blinks, Resume / Stop) ->
  Saving (spinner) -> Saved ("Saved 0:42 to SD", 2 s) -> Ready; failures -> Error (Retry / OK). Pause/resume stays in the
  same WAV. Buttons debounced (400 ms). Tap a recording for its detail screen: play/pause, progress, duration, storage,
  size, Delete (confirm). Back arrow or swipe right returns. Each row has an empty "not uploaded" mark for future Notion sync.
  The separate Recordings page is gone. Pages: Recorder, Tauke, Clock, Drive, Settings.
- **Drive** (`game_ui.h`, sprites from `tools_sprites.py` -> `game_sprites.h`): tap Start holding the puck how you like
  (that pose = straight), tilt to steer, dodge cars and cones. Score = obstacles passed, speed ramps up, best score in NVS.
  Steering axis cycles on the start screen (X, X reversed, Y, Y reversed; saved). QMI8658 @0x6B read raw on the loop
  task; serial logs `[imu] ax= ay= az=` at 5 Hz while playing. No sensor -> tap left/right half to steer.
  Swiping is locked while playing.
- **Louder**: recorder sums both mics (was averaged, -6 dB) with a soft limiter; mic gain is now total dB (default 42 =
  PGA 33 + ES7210 digital 9, slider 0-60); speaker volume maps 1..100 -> -30..+12 dB on ES8311 reg 0x32 (default 90);
  playback auto-gain (up to x8, limiter). Serial logs `[mic] peak` / `[play]`.

## v11
- **Settings > Wi-Fi picker.** Shows the current network, IP and signal (dBm). Scans in the background on the net task
  (screen never freezes) and lists networks strongest first with signal bars and a lock for secured ones. Tap one: a
  password screen with an on-screen keyboard sized for the round display and a show/hide toggle (open and already saved
  networks skip it). "Connecting..." then success, or the reason (wrong password / not found) and it rejoins the previous
  network. Up to 5 saved networks in NVS (newest first, the 6th pushes out the oldest), with Forget. At boot the puck
  joins the strongest saved network in range. The WiFiManager portal (AP `Puck-Setup`) only opens if none can be reached.
  The network you set up with the old portal is imported automatically.
- **Recorder save hardening.** Every save step reports exactly what failed (step + errno or expected vs actual bytes),
  e.g. "Save failed: write 8192/16384 B at 83s, errno 28 (partial file kept)". If only the size/header check disagrees,
  the header is repaired from the real file size and the recording counts as saved. Bytes are counted as written (not as
  requested). The live header rewrite seeks back to end-of-file and is checked. New files never overwrite an existing name.
  Serial: `[rec] save ... expected .. B, file .. B`.
- Storage details live only in Settings > Storage.


## Games (v22)
Games page = Sudoku, Poker, Chinese chess and Lemonade Stand (v31; Flappy/Snake removed in v20). Logic is header-only and PC-tested:
- `xq_logic.h` (Xiangqi rules + alpha-beta AI) -> `tests/xq_test.c` (perft 44 / 1920 / 79666 / 3290240 matches the published values, flying general, self-play).
- `poker_logic.h` (hand evaluator, side pots, bots) -> `tests/pk_test.c` (hand ranks, equity sanity, 16k simulated hands with chip conservation).
- `lemon_logic.h` (Lemonade Stand rules, C port of the MIT-licensed Gamez0/lemonade-tycoon simulation, see THIRD_PARTY.md) -> `tests/lemon_test.c` (determinism, cash accounting, 40-seed balance run; `gcc -O2 tests/lemon_test.c -lm`). Save: `/games/lemon.dat`.
- Run: `gcc -O2 -std=gnu11 tests/xq_test.c -o /tmp/xq_test && /tmp/xq_test` (same for pk_test).
- Fonts: `tools_fonts.sh` (14 piece glyphs + 楚河漢界 + card suits as small LVGL fonts). Save files on internal FAT: `/games/poker.dat` (chips), `/games/xq.dat` (stats + game in progress).

## v23 OTA fix
v22 "update failed" = version check and download shared one TLS client; release-assets keeps the connection alive, so the firmware request (Host: github.com) went to the wrong server (HTTP 500). Each request now uses its own client. Settings > Storage shows FAT/RAM/PSRAM/app slot; About shows Wi-Fi dBm, progress % and real errors.

## v24
USB release: 6 MB / 6 MB / 3.9 MB FAT repartition (see above). Poker money shows $; game Menu is hidden and appears on a swipe down from the top edge
(Menu/Exit, chess also New; Undo stays at the bottom); Poker and Chinese chess open on a big Play + Settings screen (difficulty / opponents saved);
Clock is the boot page; no clock-source text; Nosey (headset character) is the Recorder idle screen (tap him or Record); new Games icons (tools_icons.py).
