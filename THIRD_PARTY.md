# Third-party code

- `sketch-ota/puck_ota/minimp3.h` — [minimp3](https://github.com/lieff/minimp3) by Lieff, single-header MP3 decoder. License: CC0 1.0 (public domain dedication,
  https://creativecommons.org/publicdomain/zero/1.0/). Vendored unmodified; compiled with `MINIMP3_ONLY_MP3` and `MINIMP3_NO_SIMD`
  (defined in `music_player.cpp`). Flash cost of the whole music player (decoder + engine + UI): about 37 KB.
