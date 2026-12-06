// Host simulator for puck screens (v45): real LVGL 8.4 from the repo checkout, a 360x360 framebuffer, a fake clock and pointer.
// Every screen a sim visits is run through ui_safe_tap_check() (the edge-tap rule, sketch-ota/puck_ota/ui_safe_tap.h).
#pragma once
#include <unistd.h>
#include "Arduino.h"
#include "lvgl.h"
#include "ui_style.h"
#include "ui_safe_tap.h"
uint32_t g_fake_ms = 1000;
static lv_color_t sim_fb[360 * 360]; static lv_color_t sim_buf1[360 * 40];
static int sim_px = 0, sim_py = 0; static bool sim_pressed = false;
static const char *sim_out = "out";
static int sim_fail = 0, sim_screens = 0;
static void sim_flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) { int w = a->x2 - a->x1 + 1; for (int y = a->y1; y <= a->y2; y++) memcpy(&sim_fb[y * 360 + a->x1], c + (y - a->y1) * w, w * sizeof(lv_color_t)); lv_disp_flush_ready(d); }
static void sim_readp(lv_indev_drv_t *, lv_indev_data_t *d) { d->point.x = sim_px; d->point.y = sim_py; d->state = sim_pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL; }
static void run(int ms) { for (int i = 0; i < ms; i += 10) { g_fake_ms += 10; lv_timer_handler(); } }
static void tap(int x, int y) { sim_px = x; sim_py = y; sim_pressed = true; run(60); sim_pressed = false; run(60); }
static void fire(void (*cb)(lv_event_t *), int ud = 0) { lv_event_t e; memset(&e, 0, sizeof e); e.code = LV_EVENT_CLICKED; e.user_data = (void *)(intptr_t)ud; cb(&e); run(150); }
static void sim_init() {
  lv_init(); static lv_disp_draw_buf_t db; lv_disp_draw_buf_init(&db, sim_buf1, NULL, 360 * 40);
  static lv_disp_drv_t dd; lv_disp_drv_init(&dd); dd.hor_res = 360; dd.ver_res = 360; dd.flush_cb = sim_flush; dd.draw_buf = &db; lv_disp_drv_register(&dd);
  static lv_indev_drv_t id; lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = sim_readp; lv_indev_drv_register(&id);
  ui_styles_init(); srand(5);
}
static void shot(const char *name) {   // writes out/<name>.ppm (the sheet script turns them into PNGs)
  lv_obj_invalidate(lv_scr_act()); lv_obj_invalidate(lv_layer_top()); run(100); char p[256]; snprintf(p, sizeof p, "%s/%s.ppm", sim_out, name); FILE *f = fopen(p, "wb"); if (!f) return;
  fprintf(f, "P6\n360 360\n255\n");
  for (int i = 0; i < 360 * 360; i++) { lv_color32_t c; c.full = lv_color_to32(sim_fb[i]); fputc(c.ch.red, f); fputc(c.ch.green, f); fputc(c.ch.blue, f); } fclose(f);
}
static const char *sim_cur; static int sim_nout, sim_nsmall, sim_nprint;
static void sim_fail_cb(lv_obj_t *o, const lv_area_t *h, int why, void *) {
  if (!why) return; if (why & UI_ST_OUTSIDE) sim_nout++; if (why & UI_ST_SMALL) sim_nsmall++; if (++sim_nprint > 8) return;
  const char *txt = ""; for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++) { lv_obj_t *c = lv_obj_get_child(o, i); if (lv_obj_check_type(c, &lv_label_class)) { txt = lv_label_get_text(c); break; } }
  printf("  EDGE-TAP FAIL [%s] %s%s hit (%d,%d)-(%d,%d) %dx%d \"%.24s\"\n", sim_cur, why & UI_ST_OUTSIDE ? "outside-circle " : "", why & UI_ST_SMALL ? "too-small " : "",
         h->x1, h->y1, h->x2, h->y2, h->x2 - h->x1 + 1, h->y2 - h->y1 + 1, txt);
}
// check the visible screen; with `overlay` also save <name>_hit.ppm with the safe circle + hit boxes drawn
static int check(const char *name, bool overlay = false) {
  run(250); sim_cur = name; int checked = 0; sim_nout = sim_nsmall = sim_nprint = 0; lv_obj_update_layout(lv_scr_act());
  int n = ui_safe_tap_walk(lv_scr_act(), sim_fail_cb, NULL, &checked); n += ui_safe_tap_walk(lv_layer_top(), sim_fail_cb, NULL, &checked);
  if (sim_nprint > 8) printf("  ... %d more\n", sim_nprint - 8);
  if (n) printf("%-28s %2d tappable  FAIL: %d outside the circle, %d under %dpx\n", name, checked, sim_nout, sim_nsmall, UI_MIN_HIT); else printf("%-28s %2d tappable  ok\n", name, checked); sim_fail += n; sim_screens++;
  if (overlay) { char b[96]; ui_safe_tap_overlay(lv_scr_act(), true); snprintf(b, sizeof b, "%s_hit", name); shot(b); ui_safe_tap_overlay(NULL, false); }
  return n;
}
static int sim_summary() { printf("edge-tap: %d screens, %d failing objects -> %s\n", sim_screens, sim_fail, sim_fail ? "FAIL" : "PASS"); return sim_fail ? 1 : 0; }
