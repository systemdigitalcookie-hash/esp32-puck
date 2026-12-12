// v60 Settings > Battery > long-press "Saver": Power saver details, one switch per risky saving (power_logic.h PSX_*, NVS "psx").
// Edge-safe: 4 buttons 190x44 (+2 px ext. click = 194x48 hit) at y 80..274, all corners inside the 150 px circle; checked by tests/sim (run.sh power).
#pragma once
#include "power_logic.h"
static const char *PSX_NAME[4] = {"Light sleep", "Wi-Fi radio", "Calm screen", "Sleep pins"};
static lv_obj_t *psx_lbl[4] = {0, 0, 0, 0};
static void psx_text(int i, int mask, char *b, size_t n) { snprintf(b, n, "%s: %s", PSX_NAME[i], (mask >> i) & 1 ? "on" : "off"); }
static void psx_build(lv_obj_t *parent, int mask, bool master, lv_event_cb_t cb) {
  for (int i = 0; i < 4; i++) {
    char b[32]; psx_text(i, mask, b, sizeof b);
    lv_obj_t *t = ui_btn(parent, 190, 44, b, &psx_lbl[i]); lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 80 + i * 50); lv_obj_set_ext_click_area(t, 2);
    lv_obj_add_event_cb(t, cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  }
  lv_obj_t *h = ui_label(parent, &lv_font_montserrat_12, C_GREY, 170, master ? "Off = the v58 behaviour" : "Saver is off: all of these are off");
  lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 282);
}
static void psx_update(int mask) { char b[32]; for (int i = 0; i < 4; i++) if (psx_lbl[i]) { psx_text(i, mask, b, sizeof b); lv_label_set_text(psx_lbl[i], b); } }
static void psx_closed() { for (int i = 0; i < 4; i++) psx_lbl[i] = NULL; }
