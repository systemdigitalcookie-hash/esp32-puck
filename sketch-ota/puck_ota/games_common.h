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
  lv_obj_t *r = lv_obj_create(list); lv_obj_remove_style_all(r); lv_obj_set_size(r, 200, 46);   // v47: 200 wide so 4 rows fit the 150 px safe circle
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(r, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_PRESS), LV_STATE_PRESSED);
  lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0); lv_obj_set_style_border_width(r, 1, 0); lv_obj_set_style_border_color(r, lv_color_hex(C_DIV), 0);
  lv_obj_add_event_cb(r, cb, LV_EVENT_CLICKED, (void *)(intptr_t)id);
  lv_obj_t *n = ui_label(r, &lv_font_montserrat_16, C_TEXT, 0, name); lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_LEFT, 0); lv_obj_align(n, LV_ALIGN_LEFT_MID, 10, 0);
  if (sub) { *sub = ui_label(r, &lv_font_montserrat_12, C_GREY, 0, ""); lv_obj_align(*sub, LV_ALIGN_RIGHT_MID, -10, 0); }
  return r;
}

// ---------- v24: swipe-down game menu ----------
// A thin grabber bar sits at the top edge during play. Swipe down from the top edge (or tap the bar area) -> a small pill
// with buttons slides in; it hides again after 3 s, or on a tap anywhere else (that tap is swallowed so it never hits a card/piece).
// The edge strip only covers y 0..40 in the middle, where no game puts a tappable control. Games call gm_pull_tick() from their timer.
typedef struct { lv_obj_t *strip, *grab, *scrim, *sheet; lv_coord_t y0; bool armed, shown; uint32_t t; lv_coord_t y_on; } GmPull;   // y_on: where the pill lands (0 = 30)
static void gm_pull_show(GmPull *p, bool on) {
  if (!p->sheet || on == p->shown) { if (on) p->t = millis(); return; }
  p->shown = on; p->t = millis();
  if (on) {
    lv_obj_clear_flag(p->scrim, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(p->scrim);
    lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a, p->sheet); lv_anim_set_values(&a, -52, p->y_on ? p->y_on : 30); lv_anim_set_time(&a, 160);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y); lv_anim_set_path_cb(&a, lv_anim_path_ease_out); lv_anim_start(&a);
  } else { lv_anim_del(p->sheet, NULL); lv_obj_add_flag(p->scrim, LV_OBJ_FLAG_HIDDEN); }
}
static void gm_pull_strip_cb(lv_event_t *e) {
  GmPull *p = (GmPull *)lv_event_get_user_data(e); lv_event_code_t c = lv_event_get_code(e);
  lv_indev_t *in = lv_indev_get_act(); if (!in) return; lv_point_t pt; lv_indev_get_point(in, &pt);
  if (c == LV_EVENT_PRESSED) { p->y0 = pt.y; p->armed = true; }
  else if (c == LV_EVENT_PRESSING) { if (p->armed && pt.y - p->y0 > 22) { p->armed = false; gm_pull_show(p, true); } }
  else if (c == LV_EVENT_CLICKED) gm_pull_show(p, true);
}
static void gm_pull_scrim_cb(lv_event_t *e) { gm_pull_show((GmPull *)lv_event_get_user_data(e), false); }
static void gm_pull_build(GmPull *p, lv_obj_t *panel) {   // call last, so the strip/sheet sit above the game widgets
  memset(p, 0, sizeof *p);
  p->strip = lv_obj_create(panel); lv_obj_remove_style_all(p->strip); lv_obj_set_size(p->strip, 200, 40); lv_obj_set_pos(p->strip, 80, 0);
  lv_obj_add_flag(p->strip, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(p->strip, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE));
  lv_obj_add_event_cb(p->strip, gm_pull_strip_cb, LV_EVENT_ALL, p);
  lv_obj_add_flag(p->strip, LV_OBJ_FLAG_USER_1);   // = UI_EDGE_GESTURE (ui_safe_tap.h): a deliberate edge swipe strip, not a tap target
  p->grab = gm_box(p->strip, 82, 5, 36, 4, C_LINE, 2, 0, 0);
  p->scrim = lv_obj_create(panel); lv_obj_remove_style_all(p->scrim); lv_obj_set_size(p->scrim, 360, 360); lv_obj_set_pos(p->scrim, 0, 0);
  lv_obj_set_style_bg_color(p->scrim, lv_color_hex(0x000000), 0); lv_obj_set_style_bg_opa(p->scrim, LV_OPA_10, 0);
  lv_obj_add_flag(p->scrim, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(p->scrim, LV_OBJ_FLAG_SCROLLABLE); lv_obj_add_flag(p->scrim, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(p->scrim, gm_pull_scrim_cb, LV_EVENT_CLICKED, p);
  p->sheet = lv_obj_create(p->scrim); lv_obj_remove_style_all(p->sheet); lv_obj_set_size(p->sheet, 204, 52); lv_obj_set_pos(p->sheet, 78, 80); p->y_on = 80;   // v47: pill lands at y 80 with 44 px buttons (inside the safe circle)
  lv_obj_set_style_bg_color(p->sheet, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(p->sheet, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(p->sheet, 26, 0); lv_obj_set_style_border_width(p->sheet, 1, 0); lv_obj_set_style_border_color(p->sheet, lv_color_hex(C_LINE), 0);
  lv_obj_add_flag(p->sheet, LV_OBJ_FLAG_CLICKABLE);   // taps on the pill's gaps do not fall through to the scrim
  lv_obj_clear_flag(p->sheet, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(p->sheet, LV_FLEX_FLOW_ROW); lv_obj_set_flex_align(p->sheet, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(p->sheet, 6, 0);
}
static lv_obj_t *gm_pull_btn(GmPull *p, int w, const char *t, lv_event_cb_t cb) {
  lv_obj_t *b = ui_btn(p->sheet, w, 44, t, NULL); lv_obj_set_style_radius(b, 22, 0); lv_obj_set_style_text_font(b, &lv_font_montserrat_12, 0);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL); return b;
}
static void gm_pull_tick(GmPull *p) { if (p->shown && millis() - p->t > 3000) gm_pull_show(p, false); }
static void gm_pull_reset(GmPull *p) { if (p->sheet) { p->shown = true; gm_pull_show(p, false); } }

// ---------- v24: game start screen = big Play + Settings ----------
typedef struct { lv_obj_t *info, *play_l, *hint; } GmStart;
static void gm_start_build(GmStart *g, lv_obj_t *panel, const char *title, const char *hint, lv_event_cb_t play, lv_event_cb_t settings, lv_event_cb_t back) {
  ui_title(panel, title); ui_divider(panel, 220, 62);
  g->info = ui_label(panel, &lv_font_montserrat_12, C_GREY, 270, ""); lv_obj_align(g->info, LV_ALIGN_TOP_MID, 0, 76);
  lv_obj_t *pb = ui_btn(panel, 170, 60, "Play", &g->play_l);
  lv_obj_set_style_radius(pb, 30, 0); lv_obj_set_style_bg_color(pb, lv_color_hex(C_TEXT), 0); lv_obj_set_style_border_width(pb, 0, 0);
  lv_obj_set_style_bg_color(pb, lv_color_hex(0x55534C), LV_STATE_PRESSED);
  lv_obj_set_style_text_color(pb, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_text_font(pb, &lv_font_montserrat_20, 0);
  lv_obj_align(pb, LV_ALIGN_TOP_MID, 0, 108); lv_obj_add_event_cb(pb, play, LV_EVENT_CLICKED, NULL);
  lv_obj_t *sb = ui_btn(panel, 170, 40, LV_SYMBOL_SETTINGS "  Settings", NULL); lv_obj_set_style_radius(sb, 20, 0);
  lv_obj_align(sb, LV_ALIGN_TOP_MID, 0, 182); lv_obj_add_event_cb(sb, settings, LV_EVENT_CLICKED, NULL);
  g->hint = ui_label(panel, &lv_font_montserrat_12, C_GREY, 250, hint); lv_obj_align(g->hint, LV_ALIGN_TOP_MID, 0, 232);
  lv_obj_t *bk = ui_btn(panel, 94, 32, "Back", NULL); lv_obj_align(bk, LV_ALIGN_TOP_MID, 0, 282); lv_obj_add_event_cb(bk, back, LV_EVENT_CLICKED, NULL);   // v47: 94x32 + 6 ext = 106x44 hit, above the rim
}
// settings panel of a game: title, list area (caller adds gm_row rows), Done button
static lv_obj_t *gm_settings_build(lv_obj_t *panel, const char *title, lv_event_cb_t done) {
  ui_title(panel, title); ui_divider(panel, 220, 62);
  lv_obj_t *list = lv_obj_create(panel); lv_obj_remove_style_all(list); lv_obj_set_size(list, 200, 190); lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 70);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *bk = ui_btn(panel, 94, 32, "Done", NULL); lv_obj_align(bk, LV_ALIGN_TOP_MID, 0, 282); lv_obj_add_event_cb(bk, done, LV_EVENT_CLICKED, NULL);
  return list;
}
