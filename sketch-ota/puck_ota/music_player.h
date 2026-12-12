// SD card music player engine (v25): MP3 (minimp3, CC0) and 16-bit PCM WAV from /music on the microSD card -> ES8311 + speaker amp.
// Everything runs on its own task; the UI only calls the functions below from the UI task (loopTask).
//   - fixed 44.1 kHz mono output (other sample rates are resampled), so tracks play back to back without re-initialising the codec
//   - the I2S port, codec and amp are shared with the recorder: music_stop_for_rec() is called by every recorder / test audio entry point
//   - "playing" = audio running. Pause = the audio session is closed (I2S off, amp off), the position is kept and saved to NVS
#pragma once
#include <Arduino.h>

enum { MLIB_NONE = 0, MLIB_SCANNING, MLIB_NOCARD, MLIB_EMPTY, MLIB_OK };
struct MusicTrack { char name[88]; char title[40]; char artist[28]; };   // name = file name inside /music

struct MusicInfo {
  volatile int lib;             // MLIB_*
  volatile int count;           // tracks found
  volatile int cur;             // current track (library index), -1 = none
  volatile bool playing;        // audio is running
  volatile uint32_t pos_ms, dur_ms;
  volatile int vol;             // 0..100 (own volume, not the recorder speaker volume)
  volatile bool shuffle;
  volatile int repeat;          // PL_REP_*
  volatile uint32_t seq;        // bumps whenever the track / library / error text changes (UI refresh trigger)
  volatile int meta_done;       // tracks whose ID3 title/artist has been read (UI refreshes rows while this grows)
  char msg[72];                 // short status / error text (v55: up to two lines on the Music page)
};
extern MusicInfo mus;

void music_init();                          // once, after settings_load(): loads volume / shuffle / repeat / last track from NVS
void music_scan_async();                    // (re)read /music in the background; no-op while playing or already scanning
const MusicTrack *music_track(int i);       // NULL when out of range
bool music_play(int idx, int32_t start_ms = -1);   // start (or jump to) a track; -1 = continue from the saved position when idx is the saved track
void music_toggle();                        // play / pause
void music_pause();                         // close the audio session, keep the position (saved)
void music_next();
void music_prev();
void music_seek_permille(int pm);           // 0..1000 of the current track
void music_set_volume(int v, bool save);
void music_toggle_shuffle();
void music_cycle_repeat();
void music_stop_for_rec();                  // blocking; the recorder / mic test / voice playback are about to take the I2S port + codec
bool music_scanning();                     // v60: library scan running (SD reads)
bool music_active();                        // audio running right now (blocks auto deep sleep)
void music_save_state();
void music_diag(char *o, size_t n);         // v55: "ready, 24K task kept" / "FAIL: <last reason>" for Settings > Storage                    // NVS: last track, position, volume, shuffle, repeat
