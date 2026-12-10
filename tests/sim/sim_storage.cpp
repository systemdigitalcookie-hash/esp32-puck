// Settings > Storage layout with a long SD error (v52): ./run.sh storage [shots]
// Renders the real storage_ui.h, fills the rows and a ~500 char SD message, runs the edge-tap check, and verifies the whole message can be
// read by scrolling and that nothing covers the Remount SD button (or vice versa).
#include "sim.h"
#include "storage_ui.h"
static int fails = 0;
#define EXPECT(c, msg) do { if (!(c)) { printf("  TEST FAIL: %s\n", msg); fails++; } } while (0)
static int taps = 0; static void remount_cb(lv_event_t *e) { taps++; }
int main(int argc, char **argv) {
  sim_out = getenv("SIM_OUT") ? getenv("SIM_OUT") : "out"; bool shots = argc > 1 && !strcmp(argv[1], "shots");
  sim_init();
  lv_obj_t *scr = lv_scr_act(); lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_t *sub = lv_obj_create(scr); lv_obj_remove_style_all(sub); lv_obj_set_size(sub, 360, 360); lv_obj_clear_flag(sub, LV_OBJ_FLAG_SCROLLABLE);
  ui_title(sub, "Storage"); lv_obj_t *l = NULL; lv_obj_t *vals[10] = {0};
  storage_build(sub, vals, remount_cb, &l);
  static const char *v[9] = {"SD error - internal, 1 files", "Flash, 3.9 MB free", "1 h 12 min", "0.5 MB used, 3.5 MB free", "212 KB, max 49 KB", "low 98K, wr 8K, DMA 47K", "7.5 of 8.0 MB free", "1.93 of 6.00 MB (32%)", "FAILED (see text)"};
  for (int i = 0; i < 9; i++) lv_label_set_text(vals[i], v[i]);
  static const char *err = "[try 1] SD error: data compare failed, errno 0 (none) | buf int+DMA 8K | 4b20: data compare @0 exp B2 got 00, 8192 of 8192 bad, ALL ZERO | read 00 00 00 00 ; 1b20: data compare @0 exp 31 got 00, 8192 of 8192 bad, ALL ZERO | 4b raw: LBA0 rd nz512 55AA part 32768+249561088 of 249610240; sample nz nz nz; gapWR BAD @32764: exp 5A got 00 512/512 ALL ZERO; posix: @0 exp 11 got 00 ALL ZERO; card 121879 MB | power: 3.92V -118mA batt | DMA 47K";
  lv_label_set_text(vals[ST_NROWS], err); lv_obj_set_style_text_color(vals[ST_NROWS], lv_color_hex(C_RED), 0);
  printf("message length %d chars\n", (int)strlen(err));
  lv_obj_update_layout(scr); run(200);
  check("storage_top", shots); if (shots) shot("storage_top");
  // 1. long error: the area scrolls, and the message's last line can be brought fully into view
  EXPECT(lv_obj_get_scroll_bottom(st_sc) > 0, "area scrolls with a long error");
  storage_scroll_to_text(); run(100); check("storage_error", shots); if (shots) shot("storage_error");
  lv_area_t a, t; lv_obj_get_coords(st_sc, &a); lv_obj_get_coords(vals[ST_NROWS], &t);
  EXPECT(t.y1 >= a.y1 && t.y1 < a.y2 - 20, "error text starts inside the visible area after scroll_to_text");
  lv_obj_scroll_to_y(st_sc, LV_COORD_MAX, LV_ANIM_OFF); run(100); lv_obj_get_coords(vals[ST_NROWS], &t);
  EXPECT(t.y2 <= a.y2, "the last line of the error is fully visible when scrolled to the end"); if (shots) shot("storage_end");
  // 2. nothing covers the button: the scroll area ends above the button's hit area, and a real tap on the button fires it
  lv_area_t b; lv_obj_t *btn = lv_obj_get_parent(l); lv_obj_get_click_area(btn, &b);
  EXPECT(a.y2 < b.y1, "scroll area ends above the Remount SD hit area");
  tap((b.x1 + b.x2) / 2, (b.y1 + b.y2) / 2); EXPECT(taps == 1, "tap on the button fires Remount");
  tap(b.x1 + 2, b.y2 - 2); EXPECT(taps == 2, "tap near the button's hit-area corner works");
  // 3. a short message (card OK) still lays out
  lv_label_set_text(vals[ST_NROWS], "OK 4-bit 20 MHz, 118.9 GB free of 119.1 GB"); lv_obj_set_style_text_color(vals[ST_NROWS], lv_color_hex(C_TEXT), 0); lv_obj_scroll_to_y(st_sc, 0, LV_ANIM_OFF); run(100);
  check("storage_ok", shots); if (shots) shot("storage_ok");
  return sim_summary() | (fails ? 1 : 0);
}
