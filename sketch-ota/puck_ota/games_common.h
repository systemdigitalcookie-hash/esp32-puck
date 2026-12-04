// Shared helpers for the board/card games (v22): internal-flash (FAT) save files, fonts, small LVGL builders.
// Included from games_hub.h after ui_style.h.
#pragma once
#include <FFat.h>
extern "C" {
LV_FONT_DECLARE(font_xq19)     // Chinese chess piece glyphs (traditional set) 19 px
LV_FONT_DECLARE(font_xq14)     // 楚河 漢界 14 px
LV_FONT_DECLARE(font_suit12)   // card suits 12 / 18 / 24 px
LV_FONT_DECLARE(font_suit18)
LV_FONT_DECLARE(font_suit24)
}
// Save files live on the internal FAT partition (not the SD card): /games/<name>. Same FFat mount the recorder uses.
static bool gm_fat() { static bool ok = false; if (!ok) ok = FFat.begin(true); return ok; }
static bool gm_load(const char *path, void *buf, size_t n) {
  if (!gm_fat()) return false;
  File f = FFat.open(path, FILE_READ); if (!f) return false;
  size_t got = f.read((uint8_t *)buf, n); f.close(); return got == n;
}
static bool gm_save(const char *path, const void *buf, size_t n) {
  if (!gm_fat()) return false;
  if (!FFat.exists("/games")) FFat.mkdir("/games");
  File f = FFat.open(path, FILE_WRITE); if (!f) return false;
  size_t w = f.write((const uint8_t *)buf, n); f.close(); return w == n;
}
static lv_obj_t *gm_panel(lv_obj_t *p) {
  lv_obj_t *o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_set_size(o, 360, 360);
  lv_obj_set_style_bg_color(o, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
static lv_obj_t *gm_box(lv_obj_t *p, int x, int y, int w, int h, uint32_t fill, int radius, int bw, uint32_t bcol) {   // plain rect / circle, not clickable
  lv_obj_t *o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_radius(o, radius, 0);
  if (fill != 0xFFFFFFFFu) { lv_obj_set_style_bg_color(o, lv_color_hex(fill), 0); lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0); }
  if (bw) { lv_obj_set_style_border_width(o, bw, 0); lv_obj_set_style_border_color(o, lv_color_hex(bcol), 0); }
  lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return o;
}
// settings-style list row (menu of a game): name left, small grey detail right
static lv_obj_t *gm_row(lv_obj_t *list, const char *name, int id, lv_event_cb_t cb, lv_obj_t **sub) {
  lv_obj_t *r = lv_obj_create(list); lv_obj_remove_style_all(r); lv_obj_set_size(r, 240, 46);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_PRESS), LV_STATE_PRESSED);
  lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0); lv_obj_set_style_border_width(r, 1, 0); lv_obj_set_style_border_color(r, lv_color_hex(C_DIV), 0);
  lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, (void *)(intptr_t)id);
  lv_obj_t *n = ui_label(r, &lv_font_montserrat_16, C_TEXT, 0, name); lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(n, LV_ALIGN_LEFT_MID, 10, 0);
  if (sub) { *sub = ui_label(r, &lv_font_montserrat_12, C_GREY, 0, ""); lv_obj_align(*sub, LV_ALIGN_RIGHT_MID, -10, 0); }
  return r;
}
