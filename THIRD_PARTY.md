# Third-party code

- `sketch-ota/puck_ota/minimp3.h` — [minimp3](https://github.com/lieff/minimp3) by Lieff, single-header MP3 decoder. License: CC0 1.0 (public domain dedication,
  https://creativecommons.org/publicdomain/zero/1.0/). Vendored unmodified; compiled with `MINIMP3_ONLY_MP3` and `MINIMP3_NO_SIMD`
  (defined in `music_player.cpp`). Flash cost of the whole music player (decoder + engine + UI): about 37 KB.

- `sketch-ota/puck_ota/lemon_logic.h` (Lemonade Stand rules) — a C port of the game rules and formulas of [Gamez0/lemonade-tycoon](https://github.com/Gamez0/lemonade-tycoon)
  (`src/game/simulation/*.ts`, `src/game/content/*.ts`; ingredient and pack prices, recipe taste score, customer demand / willingness / buy probability, eleven customer groups,
  weather periods, traffic, queue and patience ticks, satisfaction / popularity, unlocks, equipment, staff and advertising prices). Only the rules are used;
  no art, text or audio from that repository is included (its artwork is AI-generated and its credits file still lists distribution-rights confirmation as open).
  License: MIT, notice reproduced below and in the header of `lemon_logic.h`.
  The v42 additions (Stadium place, four stand tiers and their prices, the $1,500 goal, hourly sales, best profit, the extra news items and the v1 save migration)
  are ours, not upstream. The v44 additions are ours too: perishable stock (lemon age batches, ants in the sugar), storage capacity, the six
  customer types and their price / recipe preferences, weather-dependent taste and complaints, reputation, the events (heatwave, rival stand, health
  inspector, festival), recipe presets, restock-to-target and repeat-order helpers, the LMN3 save and its migrations. Some quality-of-life ideas
  (forecast-based planning, recipe feedback reasons, restocking only what is needed) were inspired by reviews of Lemonade Tycoon 2; only the ideas
  were used: no code, text, art or audio from that game.

  ```
  MIT License
  
  Copyright (c) 2024 Phaser Studio Inc
  
  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files (the "Software"), to deal
  in the Software without restriction, including without limitation the rights
  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:
  
  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.
  
  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  SOFTWARE.
  ```

# Original artwork (not third party)

- Lemonade Stand v2 sprites (`sketch-ota/puck_ota/lemon_sprites.h`, sources in `art/lemon/*.png`): original pixel art (including the v44 complaint bubbles and event / storage icons) drawn in code by
  `tools_lemon_sprites.py` + `tools_lemon_art/*.py` for this project; nothing is traced or copied from any game. The only outside input is the
  Montserrat font (SIL Open Font License 1.1, the same family LVGL ships), used at build time to letter the shop signs ("LEMONADE", "LEMON").
  `tools_png2lvgl4.py` converts PNGs to LVGL 4-bit indexed C arrays.
