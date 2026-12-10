// v52: Settings > Storage layout (shared by the firmware and tests/sim/sim_storage.cpp, so the simulator renders the real thing).
// The 9 value rows and the SD card message live in ONE vertical scroll area; the Remount SD button is fixed below it, so a long error
// (the exact mismatch, raw sector probe, power note ... up to ~500 chars) can never be hidden behind the button - scroll to read it.
// Edge-tap rule: button object 108x40 + 4 px ext. click area = 116x48 hit, centred at x=180, y 269..317: its corners are 149 px from the centre.
#pragma once
#include "ui_style.h"
#define ST_AREA_X 62
#define ST_AREA_Y 64
#define ST_AREA_W 236
#define ST_AREA_H 202
#define ST_ROW 22
#define ST_NROWS 9
#define ST_BTN_Y 273
static lv_obj_t *st_sc = NULL;   // the scroll area
static int st_text_y = ST_NROWS * ST_ROW + 8;
static lv_obj_t *storage_build(lv_obj_t *parent, lv_obj_t **vals, lv_event_cb_t remount_cb, lv_obj_t **btn_lbl) {
  static const char *keys[ST_NROWS] = {"Recordings", "Rec. space", "Rec. time", "Internal FAT", "Free RAM", "RAM since boot", "PSRAM", "App slot", "Music"};
  lv_obj_t *sc = lv_obj_create(parent); lv_obj_remove_style_all(sc); st_sc = sc;
  lv_obj_set_size(sc, ST_AREA_W, ST_AREA_H); lv_obj_set_pos(sc, ST_AREA_X, ST_AREA_Y);
  lv_obj_set_scroll_dir(sc, LV_DIR_VER); lv_obj_set_scrollbar_mode(sc, LV_SCROLLBAR_MODE_AUTO);
  lv_obj_set_style_pad_bottom(sc, 24, 0);   // the last line can scroll clear of the bottom edge
  for (int i = 0; i < ST_NROWS; i++) {
    int y = i * ST_ROW + 4;
    lv_obj_t *k = ui_label(sc, &lv_font_montserrat_12, C_GREY, 0, keys[i]); lv_obj_set_style_text_align(k, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(k, 0, y + 3);
    vals[i] = ui_label(sc, &lv_font_montserrat_12, C_TEXT, 146, ""); lv_label_set_long_mode(vals[i], LV_LABEL_LONG_DOT); lv_obj_set_height(vals[i], 16);
    lv_obj_set_style_text_align(vals[i], LV_TEXT_ALIGN_RIGHT, 0); lv_obj_set_pos(vals[i], 84, y + 3);
    ui_divider(sc, ST_AREA_W - 8, y + 19);
  }
  vals[ST_NROWS] = ui_label(sc, &lv_font_montserrat_12, C_TEXT, ST_AREA_W - 16, ""); lv_label_set_long_mode(vals[ST_NROWS], LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(vals[ST_NROWS], LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(vals[ST_NROWS], 4, st_text_y);
  lv_obj_t *t = ui_btn(parent, 108, 40, "Remount SD", btn_lbl); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, ST_BTN_Y); lv_obj_set_ext_click_area(t, 4);
  lv_obj_add_event_cb(t, remount_cb, LV_EVENT_CLICKED, *btn_lbl);
  return sc;
}
static void storage_scroll_to_text() { if (st_sc) lv_obj_scroll_to_y(st_sc, st_text_y - 6, LV_ANIM_OFF); }   // an error is the first thing to read
