// Edge-tap rule for the round 360x360 puck (v45). REQUIRED pre-release check for every new screen / game (see AGENTS.md).
//
// The CST816 is unreliable near the rim of the round panel, so every tappable control must have
//   1. its whole hit area (object box + ext_click_area, clipped to what is visible) inside a circle of UI_SAFE_R px around (180,180)
//   2. a hit area of at least UI_MIN_HIT x UI_MIN_HIT px (use lv_obj_set_ext_click_area() when the art has to stay small).
// "Tappable" = visible + CLICKABLE + (has an event callback or is an input widget). Exempt: hit areas that cover the safe circle
// (full-screen backgrounds / scrims / swipe surfaces) and objects flagged UI_EDGE_GESTURE (deliberate edge swipe strips).
//
// Use: ui_safe_tap_check(lv_scr_act(), cb, ud) returns the number of failures (cb is called for each one).
//      ui_safe_tap_overlay(lv_scr_act(), true) draws the safe circle + every hit box on lv_layer_top (green ok / red fail);
//      ui_safe_tap_overlay(NULL, false) removes it. The host simulator (tests/sim) runs the check on every screen it renders.
#pragma once
#include "lvgl.h"
#define UI_SAFE_R 150
#define UI_MIN_HIT 44
#define UI_SAFE_CX 180
#define UI_SAFE_CY 180
#define UI_EDGE_GESTURE LV_OBJ_FLAG_USER_1
enum { UI_ST_OUTSIDE = 1, UI_ST_SMALL = 2 };
typedef void (*ui_safe_tap_cb_t)(lv_obj_t *o, const lv_area_t *hit, int why, void *ud);

static bool ui_st_visible(lv_obj_t *o) { for (; o; o = lv_obj_get_parent(o)) if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false; return true; }
static bool ui_st_tappable(lv_obj_t *o) {
  if (!lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) || lv_obj_has_flag(o, UI_EDGE_GESTURE) || lv_obj_has_state(o, LV_STATE_DISABLED)) return false;
  if (o->spec_attr && o->spec_attr->event_dsc_cnt > 0) return true;
  static const lv_obj_class_t *const inputs[] = {&lv_btn_class, &lv_slider_class, &lv_textarea_class, &lv_btnmatrix_class,
#if LV_USE_SWITCH
    &lv_switch_class,
#endif
#if LV_USE_CHECKBOX
    &lv_checkbox_class,
#endif
#if LV_USE_DROPDOWN
    &lv_dropdown_class,
#endif
#if LV_USE_ROLLER
    &lv_roller_class,
#endif
  };   // v46: widgets switched off in lv_conf.h can't exist, so they're left out
  for (unsigned i = 0; i < sizeof inputs / sizeof inputs[0]; i++) if (lv_obj_check_type(o, inputs[i])) return true;
  return false;
}
// visible part of the hit area: clipped by every ancestor that clips its children, and by the screen
static bool ui_st_visible_hit(lv_obj_t *o, const lv_area_t *hit, lv_area_t *out) {
  lv_area_t a = *hit; lv_area_t scr = {0, 0, 359, 359}; if (!_lv_area_intersect(&a, &a, &scr)) return false;
  for (lv_obj_t *p = lv_obj_get_parent(o); p; p = lv_obj_get_parent(p)) {
    if (lv_obj_has_flag(p, LV_OBJ_FLAG_OVERFLOW_VISIBLE)) continue;
    if (!_lv_area_intersect(&a, &a, &p->coords)) return false;
  }
  *out = a; return true;
}
static bool ui_st_inside(const lv_area_t *a) {
  const int32_t r2 = (int32_t)UI_SAFE_R * UI_SAFE_R;
  int32_t xs[2] = {a->x1 - UI_SAFE_CX, a->x2 + 1 - UI_SAFE_CX}, ys[2] = {a->y1 - UI_SAFE_CY, a->y2 + 1 - UI_SAFE_CY};
  for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) if (xs[i] * xs[i] + ys[j] * ys[j] > r2) return false;
  return true;
}
// returns the number of failing objects below `root` (root included); cb(o, hit, why, ud) for each (why = UI_ST_OUTSIDE | UI_ST_SMALL)
static int ui_safe_tap_walk(lv_obj_t *o, ui_safe_tap_cb_t cb, void *ud, int *checked) {
  int bad = 0;
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return 0;
  if (ui_st_tappable(o)) {
    lv_area_t hit, vis; lv_obj_get_click_area(o, &hit);
    int w = lv_area_get_width(&hit), h = lv_area_get_height(&hit);
    bool cover = w >= 2 * UI_SAFE_R - 20 && h >= 2 * UI_SAFE_R - 20;
    if (!cover && ui_st_visible_hit(o, &hit, &vis)) {
      int why = 0;
      if (!ui_st_inside(&vis)) why |= UI_ST_OUTSIDE;
      if (w < UI_MIN_HIT || h < UI_MIN_HIT) why |= UI_ST_SMALL;
      if (checked) (*checked)++;
      if (cb) cb(o, &hit, why, ud);
      if (why) bad++;
    }
  }
  uint32_t n = lv_obj_get_child_cnt(o);
  for (uint32_t i = 0; i < n; i++) bad += ui_safe_tap_walk(lv_obj_get_child(o, i), cb, ud, checked);
  return bad;
}
static int ui_safe_tap_check(lv_obj_t *root, ui_safe_tap_cb_t cb, void *ud) { lv_obj_update_layout(root); return ui_safe_tap_walk(root, cb, ud, NULL); }

// ---- debug overlay: safe circle + hit boxes on the top layer ----
static lv_obj_t *ui_st_ovl;
static void ui_st_ovl_cb(lv_obj_t *o, const lv_area_t *hit, int why, void *ud) {
  (void)o; (void)ud; lv_obj_t *b = lv_obj_create(ui_st_ovl); lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, hit->x1, hit->y1); lv_obj_set_size(b, lv_area_get_width(hit), lv_area_get_height(hit));
  lv_obj_set_style_border_width(b, 2, 0); lv_obj_set_style_border_color(b, lv_color_hex(why ? 0xFF2020 : 0x20C040), 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(why ? 0xFF2020 : 0x20C040), 0); lv_obj_set_style_bg_opa(b, why ? LV_OPA_30 : LV_OPA_10, 0);
  lv_obj_clear_flag(b, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
}
static int ui_safe_tap_overlay(lv_obj_t *root, bool on) {
  if (ui_st_ovl) { lv_obj_del(ui_st_ovl); ui_st_ovl = NULL; }
  if (!on || !root) return 0;
  lv_obj_update_layout(root);
  ui_st_ovl = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(ui_st_ovl); lv_obj_set_size(ui_st_ovl, 360, 360);
  lv_obj_clear_flag(ui_st_ovl, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_t *c = lv_obj_create(ui_st_ovl); lv_obj_remove_style_all(c); lv_obj_set_size(c, 2 * UI_SAFE_R, 2 * UI_SAFE_R); lv_obj_set_pos(c, UI_SAFE_CX - UI_SAFE_R, UI_SAFE_CY - UI_SAFE_R);
  lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_border_width(c, 1, 0); lv_obj_set_style_border_color(c, lv_color_hex(0x2080FF), 0);
  lv_obj_clear_flag(c, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return ui_safe_tap_walk(root, ui_st_ovl_cb, NULL, NULL);
}
