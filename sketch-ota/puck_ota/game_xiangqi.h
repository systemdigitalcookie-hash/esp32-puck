// Chinese chess (Xiangqi) for the puck Games list (v22). Header-only, prefix xq_ (UI) / xq_logic.h (rules + AI, PC-tested).
// API: xiangqi_open(parent, on_exit), xiangqi_close(), xiangqi_running(). Save: FAT /games/xq.dat (stats + game in progress).
// You are Red (bottom, moves first). Tap a piece -> legal moves show -> tap a target. AI runs in its own task (never blocks LVGL).
#pragma once
#include "games_common.h"
#define XQ_NOW_MS() ((uint32_t)millis())
#define XQ_YIELD() vTaskDelay(1)
#define XQ_RND() esp_random()
#include "xq_logic.h"

#define XQ_CW 25           // v30: board 8% smaller so the corner points sit ~12 px further from the round rim (corner radius 164 -> 152 px)
#define XQ_CH 24            // v49: grid 200x216 centred on (180,180): every intersection is <= 147 px from the centre (inside the 150 px safe circle)
#define XQ_X0 80
#define XQ_Y0 72
#define XQ_R 10            // piece radius
#define XQ_HMAX 300
#define XQ_MAGIC 0x31515800u
typedef struct __attribute__((packed)) {
  uint32_t magic; uint8_t has_game, diff, stm, pad; uint16_t wins[3], losses[3], draws[3]; uint16_t nh; int8_t board[90]; XqHist hist[XQ_HMAX];
} XqSave;
static XqSave xq_s;
static XqPos xq_pos;
static uint32_t xq_hh[XQ_HMAX];            // position hash after each ply in the history window (repetition draw)
static int xq_diff = 1, xq_over = 0;       // over: 0 playing, 1 you won, 2 AI won, 3 draw
static bool xq_playing = false, xq_stat_done = false;
static int xq_sel = -1, xq_ntg = 0; static uint8_t xq_tg[XQ_MAXM];
static int xq_last_from = -1, xq_last_to = -1;
static void (*xq_exit_cb)(void) = NULL;
static lv_obj_t *xiangqi_root = NULL, *xq_p_start, *xq_p_set, *xq_p_play, *xq_board, *xq_status, *xq_set_l[3];
static GmStart xq_st; static GmPull xq_pull;   // v24: Play + Settings start screen, swipe-down menu
static lv_obj_t *xq_pc[32], *xq_mk[18], *xq_ring[2], *xq_undo_btn;
static int8_t xq_pc_sq[32], xq_pc_v[32], xq_pc_hl[32];
static lv_timer_t *xq_tm = NULL;
static volatile bool xq_ai_busy = false, xq_ai_done = false, xq_ai_cancel = false;
static uint16_t xq_ai_res = 0xFFFF; static XqPos xq_ai_pos; static int xq_ai_diff = 1;
static uint32_t xq_think_t = 0;
static const char *XQ_NAME[3] = {"Easy", "Normal", "Hard"};
// traditional set: Red 帥仕相傌俥炮兵  Black 將士象馬車砲卒
static const char *XQ_RED[8] = {"", "帥", "仕", "相", "傌", "俥", "炮", "兵"};
static const char *XQ_BLK[8] = {"", "將", "士", "象", "馬", "車", "砲", "卒"};

static void xq_save() {
  xq_s.magic = XQ_MAGIC; xq_s.diff = (uint8_t)xq_diff; xq_s.stm = (uint8_t)(xq_pos.stm > 0 ? 1 : 0);
  memcpy(xq_s.board, xq_pos.b, 90); gm_save("/games/xq.dat", &xq_s, sizeof xq_s);
}
static void xq_load_file() {
  static XqSave t;
  if (gm_load("/games/xq.dat", &t, sizeof t) && t.magic == XQ_MAGIC) { xq_s = t; if (xq_s.nh > XQ_HMAX) xq_s.nh = XQ_HMAX; }
  else { memset(&xq_s, 0, sizeof xq_s); xq_s.magic = XQ_MAGIC; xq_s.diff = 1; }
  if (xq_s.diff > 2) xq_s.diff = 1;
}
static inline int xq_px(int c) { return XQ_X0 + XQ_CW * c; }
static inline int xq_py(int r) { return XQ_Y0 + XQ_CH * r; }
static void xq_set_status(const char *t) { if (xq_status) ui_set_text(xq_status, t); }

// ---------- board drawing (grid, palaces, river gap) ----------
static void xq_draw_cb(lv_event_t *e) {
  lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e); lv_area_t a; lv_obj_get_coords(xq_board, &a);
  lv_draw_line_dsc_t ld; lv_draw_line_dsc_init(&ld); ld.color = lv_color_hex(C_GREY); ld.width = 1; ld.opa = LV_OPA_COVER;
  lv_point_t p1, p2;
  #define XQL(c1, r1, c2, r2) do { p1.x = a.x1 + xq_px(c1); p1.y = a.y1 + xq_py(r1); p2.x = a.x1 + xq_px(c2); p2.y = a.y1 + xq_py(r2); lv_draw_line(dc, &ld, &p1, &p2); } while (0)
  for (int r = 0; r < 10; r++) XQL(0, r, 8, r);
  for (int c = 0; c < 9; c++) { if (c == 0 || c == 8) XQL(c, 0, c, 9); else { XQL(c, 0, c, 4); XQL(c, 5, c, 9); } }
  XQL(3, 0, 5, 2); XQL(5, 0, 3, 2); XQL(3, 7, 5, 9); XQL(5, 7, 3, 9);
  ld.color = lv_color_hex(C_TEXT); ld.width = 2;           // outer frame
  XQL(0, 0, 8, 0); XQL(0, 9, 8, 9); XQL(0, 0, 0, 9); XQL(8, 0, 8, 9);
  #undef XQL
}

// ---------- pieces ----------
static void xq_style_piece(int k, int v) {
  int t = v > 0 ? v : -v; lv_obj_t *o = xq_pc[k]; lv_obj_t *l = lv_obj_get_child(o, 0);
  uint32_t col = v > 0 ? 0xC0392B : C_TEXT;
  lv_label_set_text(l, v > 0 ? XQ_RED[t] : XQ_BLK[t]);
  lv_obj_set_style_text_color(l, lv_color_hex(col), 0); lv_obj_set_style_border_color(o, lv_color_hex(col), 0);
  lv_obj_center(l);
}
static void xq_sync() {   // make the 32 piece widgets match xq_pos, touching only what changed
  bool has[90]; memset(has, 0, sizeof has);
  for (int k = 0; k < 32; k++) {
    int sq = xq_pc_sq[k];
    if (sq >= 0 && xq_pos.b[sq] == xq_pc_v[k]) has[sq] = true;
    else if (sq >= 0) { lv_obj_add_flag(xq_pc[k], LV_OBJ_FLAG_HIDDEN); xq_pc_sq[k] = -1; }
  }
  int k = 0;
  for (int sq = 0; sq < 90; sq++) {
    if (!xq_pos.b[sq] || has[sq]) continue;
    while (k < 32 && xq_pc_sq[k] >= 0) k++;
    if (k >= 32) break;
    xq_pc_sq[k] = (int8_t)sq; xq_pc_v[k] = xq_pos.b[sq]; xq_pc_hl[k] = -1;
    xq_style_piece(k, xq_pos.b[sq]);
    lv_obj_set_pos(xq_pc[k], xq_px(sq % 9) - XQ_R, xq_py(sq / 9) - XQ_R); lv_obj_clear_flag(xq_pc[k], LV_OBJ_FLAG_HIDDEN);
  }
}
static void xq_marks() {   // selection highlight, legal-move marks, last-move rings
  for (int k = 0; k < 32; k++) {
    if (xq_pc_sq[k] < 0) continue;
    int8_t hl = (xq_pc_sq[k] == xq_sel) ? 1 : 0;
    if (hl != xq_pc_hl[k]) { xq_pc_hl[k] = hl; lv_obj_set_style_bg_color(xq_pc[k], lv_color_hex(hl ? 0xFFE08A : 0xFBF5E6), 0); }
  }
  for (int i = 0; i < 18; i++) {
    if (i >= xq_ntg) { lv_obj_add_flag(xq_mk[i], LV_OBJ_FLAG_HIDDEN); continue; }
    int sq = xq_tg[i], cap = xq_pos.b[sq] != 0, sz = cap ? 25 : 10;
    lv_obj_set_size(xq_mk[i], sz, sz);
    lv_obj_set_style_bg_opa(xq_mk[i], cap ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(xq_mk[i], cap ? 2 : 0, 0);
    lv_obj_set_pos(xq_mk[i], xq_px(sq % 9) - sz / 2, xq_py(sq / 9) - sz / 2);
    lv_obj_clear_flag(xq_mk[i], LV_OBJ_FLAG_HIDDEN);
  }
  int ls[2] = {xq_last_from, xq_last_to};
  for (int i = 0; i < 2; i++) {
    if (ls[i] < 0) { lv_obj_add_flag(xq_ring[i], LV_OBJ_FLAG_HIDDEN); continue; }
    lv_obj_set_pos(xq_ring[i], xq_px(ls[i] % 9) - 13, xq_py(ls[i] / 9) - 13); lv_obj_clear_flag(xq_ring[i], LV_OBJ_FLAG_HIDDEN);
  }
}
static void xq_pick_sel(int sq) {
  xq_sel = sq; xq_ntg = 0;
  if (sq < 0) return;
  uint16_t mv[XQ_MAXM]; int n = xq_legal(&xq_pos, mv);
  for (int i = 0; i < n && xq_ntg < 18; i++) if ((mv[i] >> 8) == sq) xq_tg[xq_ntg++] = (uint8_t)(mv[i] & 255);
}

// ---------- game flow ----------
static void xq_hist_push(uint16_t m, int8_t cap) {
  if (xq_s.nh >= XQ_HMAX) { memmove(xq_s.hist, xq_s.hist + 1, sizeof(XqHist) * (XQ_HMAX - 1)); memmove(xq_hh, xq_hh + 1, sizeof(uint32_t) * (XQ_HMAX - 1)); xq_s.nh = XQ_HMAX - 1; }
  xq_s.hist[xq_s.nh].from = (uint8_t)(m >> 8); xq_s.hist[xq_s.nh].to = (uint8_t)(m & 255); xq_s.hist[xq_s.nh].cap = cap;
  xq_hh[xq_s.nh] = xq_hash(&xq_pos); xq_s.nh++;
}
static void xq_finish(int result) {   // 1 you won, 2 AI won, 3 draw
  xq_over = result; xq_s.has_game = 0;
  if (!xq_stat_done) { xq_stat_done = true; if (result == 1) xq_s.wins[xq_diff]++; else if (result == 2) xq_s.losses[xq_diff]++; else xq_s.draws[xq_diff]++; }
  xq_sel = -1; xq_ntg = 0;
  xq_save();
}
static const char *xq_result_text(int es, bool aiToMove) {   // es: 1 mate, 2 stalemate for the side to move
  if (es == 1) return aiToMove ? "Checkmate - you win!" : "Checkmate - AI wins";
  return aiToMove ? "Stalemate - you win!" : "Stalemate - AI wins";
}
static void xq_ai_task(void *) {
  int d = 0; uint32_t n = 0; uint32_t t0 = millis();
  xq_ai_res = xq_ai_move(&xq_ai_pos, xq_ai_diff, &xq_ai_cancel, &d, &n);
  Serial.printf("[xiangqi] AI diff %d: depth %d, %u nodes, %u ms\n", xq_ai_diff, d, (unsigned)n, (unsigned)(millis() - t0));
  __sync_synchronize(); xq_ai_done = true; vTaskDelete(NULL);
}
static void xq_after_move() {   // after any ply: end detection + status text + starting the AI
  xq_marks();
  int es = xq_end_state(&xq_pos);
  if (es) { xq_finish(xq_pos.stm < 0 ? 1 : 2); xq_set_status(xq_result_text(es, xq_pos.stm < 0)); return; }
  uint32_t h = xq_hash(&xq_pos); int rep = 0; for (int i = 0; i + 1 < xq_s.nh; i++) if (xq_hh[i] == h) rep++;
  int quiet = 0; for (int i = (int)xq_s.nh - 1; i >= 0 && !xq_s.hist[i].cap; i--) quiet++;
  if (rep >= 2 || quiet >= 120) { xq_finish(3); xq_set_status(rep >= 2 ? "Draw - repeated position" : "Draw - no capture in 60 moves"); return; }
  xq_s.has_game = 1; xq_save();
  if (xq_pos.stm > 0) { xq_set_status(xq_in_check(&xq_pos, 1) ? "Check! Your move" : "Your move"); return; }
  // AI to move: background task
  xq_ai_pos = xq_pos; xq_ai_diff = xq_diff; xq_ai_cancel = false; xq_ai_done = false; xq_ai_busy = true; xq_think_t = millis();
  xq_set_status("Thinking");
  lv_obj_add_state(xq_undo_btn, LV_STATE_DISABLED);
  if (xTaskCreatePinnedToCore(xq_ai_task, "xqai", 8192, NULL, 1, NULL, 0) != pdPASS) { xq_ai_busy = false; lv_obj_clear_state(xq_undo_btn, LV_STATE_DISABLED); xq_set_status("AI could not start"); }
}
static void xq_ai_wait_stop() {   // stop a running search (close / new game); the task checks the cancel flag every few ms
  if (!xq_ai_busy) return;
  xq_ai_cancel = true;
  for (int i = 0; i < 100 && !xq_ai_done; i++) delay(5);
  xq_ai_busy = false; xq_ai_done = false; xq_ai_cancel = false;
}
static void xq_timer_cb(lv_timer_t *) {
  gm_pull_tick(&xq_pull);
  if (!xq_playing || !xq_ai_busy) return;
  if (!xq_ai_done) {   // small "thinking" indicator
    static uint8_t last = 255; uint8_t ph = (millis() - xq_think_t) / 350 % 4;
    if (ph != last) { last = ph; static const char *T[4] = {"Thinking", "Thinking.", "Thinking..", "Thinking..."}; xq_set_status(T[ph]); }
    return;
  }
  xq_ai_busy = false; xq_ai_done = false;
  lv_obj_clear_state(xq_undo_btn, LV_STATE_DISABLED);
  uint16_t m = xq_ai_res;
  if (xq_over || xq_pos.stm > 0 || m == 0xFFFF || !xq_is_legal(&xq_pos, m >> 8, m & 255)) { xq_after_move(); return; }
  int8_t cap = xq_make(&xq_pos, m); xq_hist_push(m, cap);
  xq_last_from = m >> 8; xq_last_to = m & 255;
  xq_sync(); xq_after_move();
}
static void xq_new_game(int diff) {
  xq_ai_wait_stop();
  xq_diff = diff; xq_init(&xq_pos); xq_s.nh = 0; xq_s.has_game = 1; xq_over = 0; xq_stat_done = false; xq_sel = -1; xq_ntg = 0; xq_last_from = xq_last_to = -1;
  xq_save();
}
static void xq_show(lv_obj_t *p) { lv_obj_add_flag(xq_p_start, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(xq_p_set, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(xq_p_play, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(p, LV_OBJ_FLAG_HIDDEN); gm_pull_reset(&xq_pull); }
static void xq_enter_play() {
  xq_playing = true; xq_sync(); xq_marks(); lv_obj_clear_state(xq_undo_btn, LV_STATE_DISABLED); xq_show(xq_p_play);
  if (xq_pos.stm > 0) xq_set_status(xq_in_check(&xq_pos, 1) ? "Check! Your move" : "Your move"); else xq_after_move();   // AI to move (saved mid-think) -> restart its search
}
static void xq_start_refresh() {
  char b[64]; int d = xq_diff;
  if (xq_s.has_game) snprintf(b, sizeof b, "%s - saved game, move %u\nW %u  L %u  D %u", XQ_NAME[d], (unsigned)(xq_s.nh / 2 + 1), xq_s.wins[d], xq_s.losses[d], xq_s.draws[d]);
  else snprintf(b, sizeof b, "%s - you play Red\nW %u  L %u  D %u", XQ_NAME[d], xq_s.wins[d], xq_s.losses[d], xq_s.draws[d]);
  lv_label_set_text(xq_st.info, b); lv_label_set_text(xq_st.play_l, xq_s.has_game ? "Continue" : "New game");
  lv_label_set_text(xq_set_l[0], XQ_NAME[d]);
  snprintf(b, sizeof b, "W %u  L %u", xq_s.wins[d], xq_s.losses[d]); lv_label_set_text(xq_set_l[1], b);
  lv_label_set_text(xq_set_l[2], xq_s.has_game ? "discard saved" : "");
}
static void xq_continue() {
  xq_ai_wait_stop();
  memcpy(xq_pos.b, xq_s.board, 90); xq_pos.stm = xq_s.stm ? 1 : -1; xq_find_kings(&xq_pos);
  xq_over = 0; xq_stat_done = false; xq_sel = -1; xq_ntg = 0; memset(xq_hh, 0, sizeof xq_hh);
  if (xq_s.nh) { xq_last_from = xq_s.hist[xq_s.nh - 1].from; xq_last_to = xq_s.hist[xq_s.nh - 1].to; } else xq_last_from = xq_last_to = -1;
}
static void xq_play_cb(lv_event_t *e) { if (xq_s.has_game) xq_continue(); else xq_new_game(xq_diff); xq_enter_play(); }
static void xq_set_cb(lv_event_t *e) {   // Settings rows
  int id = (int)(intptr_t)lv_event_get_user_data(e);
  if (id == 0) { xq_diff = (xq_diff + 1) % 3; xq_s.diff = (uint8_t)xq_diff; xq_s.magic = XQ_MAGIC; gm_save("/games/xq.dat", &xq_s, sizeof xq_s); }   // applies to the saved game too
  else if (id == 2) { xq_new_game(xq_diff); xq_enter_play(); return; }
  xq_start_refresh();
}
static void xq_settings_cb(lv_event_t *e) { xq_start_refresh(); xq_show(xq_p_set); }
static void xq_set_done_cb(lv_event_t *e) { xq_start_refresh(); xq_show(xq_p_start); }
static void xq_pull_new_cb(lv_event_t *e) { xq_new_game(xq_diff); xq_enter_play(); }
static void xq_exit_btn_cb(lv_event_t *e) { void (*cb)(void) = xq_exit_cb; if (cb) cb(); }   // hub closes us from an async call
static void xq_menu_cb(lv_event_t *e) {
  xq_ai_wait_stop();
  if (xq_s.has_game && !xq_over) xq_save();
  xq_playing = false; xq_start_refresh(); xq_show(xq_p_start);
}
static void xq_undo_cb(lv_event_t *e) {
  if (xq_ai_busy || xq_s.nh == 0) return;
  int pops = 0;
  do {
    XqHist h = xq_s.hist[xq_s.nh - 1]; xq_unmake(&xq_pos, XQ_MV(h.from, h.to), h.cap); xq_s.nh--; pops++;
  } while (xq_pos.stm < 0 && xq_s.nh > 0);       // back to your turn (undoes the AI reply and your move)
  xq_over = 0; xq_s.has_game = 1; xq_sel = -1; xq_ntg = 0;
  if (xq_s.nh) { xq_last_from = xq_s.hist[xq_s.nh - 1].from; xq_last_to = xq_s.hist[xq_s.nh - 1].to; } else xq_last_from = xq_last_to = -1;
  xq_save(); xq_sync(); xq_marks();
  xq_set_status(xq_in_check(&xq_pos, 1) ? "Check! Your move" : "Your move");
  gm_pull_show(&xq_pull, false);
}
static void xq_board_cb(lv_event_t *e) {
  if (!xq_playing || xq_ai_busy || xq_over || xq_pos.stm < 0) return;
  lv_point_t pt; lv_indev_t *in = lv_indev_get_act(); if (!in) return; lv_indev_get_point(in, &pt);
  // v30: snap to the nearest intersection; a touch up to ~1.5 cells outside the grid (edge touches read short) snaps to the border point
  // v49: points are only 25x24 px apart, so a tap prefers the squares that matter: your own pieces and, once a piece is selected, its legal targets,
  // within ~20 px of the touch (nearest wins). Anything else falls back to the nearest intersection (which then just clears the selection).
  int dx = pt.x - xq_px(0) + XQ_CW / 2, dy = pt.y - xq_py(0) + XQ_CH / 2;
  if (dx < -XQ_CW || dy < -XQ_CH || dx >= XQ_CW * 10 || dy >= XQ_CH * 11) return;
  int c = dx < 0 ? 0 : dx / XQ_CW, r = dy < 0 ? 0 : dy / XQ_CH; if (c > 8) c = 8; if (r > 9) r = 9;
  { int best = -1, bd = 21 * 21 + 1;
    for (int q = 0; q < 90; q++) {
      bool cand = xq_pos.b[q] > 0; for (int i = 0; i < xq_ntg && !cand; i++) if (xq_tg[i] == q) cand = true;
      if (!cand) continue;
      int ex = pt.x - xq_px(q % 9), ey = pt.y - xq_py(q / 9), d2 = ex * ex + ey * ey; if (d2 < bd) { bd = d2; best = q; }
    }
    if (best >= 0) { c = best % 9; r = best / 9; } }
  int sq = r * 9 + c; int8_t v = xq_pos.b[sq];
  if (v > 0) { xq_pick_sel(sq == xq_sel ? -1 : sq); xq_marks(); return; }          // own piece: select / unselect
  bool ok = false; for (int i = 0; i < xq_ntg; i++) if (xq_tg[i] == sq) ok = true;
  if (xq_sel < 0 || !ok) { if (xq_sel >= 0) { xq_pick_sel(-1); xq_marks(); } return; }
  uint16_t m = XQ_MV(xq_sel, sq); int8_t cap = xq_make(&xq_pos, m); xq_hist_push(m, cap);
  xq_last_from = xq_sel; xq_last_to = sq; xq_sel = -1; xq_ntg = 0;
  xq_sync(); xq_after_move();
}

bool xiangqi_running(void) { return xiangqi_root && xq_playing && !xq_over; }
void xiangqi_close(void) {
  xq_ai_wait_stop();
  if (xq_playing && xq_s.has_game && !xq_over) xq_save();
  xq_playing = false;
  if (xq_tm) { lv_timer_del(xq_tm); xq_tm = NULL; }
  if (xiangqi_root) { lv_obj_t *r = xiangqi_root; xiangqi_root = NULL; lv_obj_del(r); }   // never called from inside one of our own event handlers
  xq_status = NULL; xq_exit_cb = NULL;
}
void xiangqi_open(lv_obj_t *parent, void (*on_exit)(void)) {
  xiangqi_close();
  xq_exit_cb = on_exit; xq_playing = false; xq_over = 0; xq_ai_busy = xq_ai_done = xq_ai_cancel = false;
  xq_load_file(); xq_init(&xq_pos); xq_diff = 1; xq_sel = -1; xq_ntg = 0; xq_last_from = xq_last_to = -1;
  for (int k = 0; k < 32; k++) { xq_pc_sq[k] = -1; xq_pc_v[k] = 0; xq_pc_hl[k] = -1; }
  xiangqi_root = lv_obj_create(parent); lv_obj_remove_style_all(xiangqi_root);
  lv_obj_set_size(xiangqi_root, 360, 360); lv_obj_set_pos(xiangqi_root, 0, 0); lv_obj_clear_flag(xiangqi_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(xiangqi_root, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(xiangqi_root, LV_OPA_COVER, 0);

  // ---- start: big Play + Settings (v24) ----
  xq_diff = xq_s.diff % 3;
  xq_p_start = gm_panel(xiangqi_root);
  gm_start_build(&xq_st, xq_p_start, "Chinese chess", "Tap a piece, then a dot. Swipe down in a game for the menu.", xq_play_cb, xq_settings_cb, xq_exit_btn_cb);
  lv_obj_align(xq_st.info, LV_ALIGN_TOP_MID, 0, 68); lv_obj_align(xq_st.hint, LV_ALIGN_TOP_MID, 0, 232);
  { lv_obj_t *pb = lv_obj_get_parent(xq_st.play_l); lv_obj_align(pb, LV_ALIGN_TOP_MID, 0, 112); }
  xq_p_set = gm_panel(xiangqi_root);
  { lv_obj_t *list = gm_settings_build(xq_p_set, "Chess settings", xq_set_done_cb);
    gm_row(list, "Difficulty", 0, xq_set_cb, &xq_set_l[0]); gm_row(list, "Record", 1, xq_set_cb, &xq_set_l[1]); gm_row(list, "New game", 2, xq_set_cb, &xq_set_l[2]); }

  // ---- play ----
  xq_p_play = gm_panel(xiangqi_root);
  xq_board = lv_obj_create(xq_p_play); lv_obj_remove_style_all(xq_board); lv_obj_set_pos(xq_board, 0, 0); lv_obj_set_size(xq_board, 360, 360);
  lv_obj_add_flag(xq_board, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(xq_board, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(xq_board, xq_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
  lv_obj_add_event_cb(xq_board, xq_board_cb, LV_EVENT_CLICKED, NULL);
  for (int i = 0; i < 2; i++) { xq_ring[i] = gm_box(xq_p_play, 0, 0, 26, 26, 0xFFFFFFFFu, LV_RADIUS_CIRCLE, 2, 0x8FB1E8); lv_obj_add_flag(xq_ring[i], LV_OBJ_FLAG_HIDDEN); }
  { lv_obj_t *l1 = ui_label(xq_p_play, &font_xq14, C_GREY, 0, "楚河"); lv_obj_set_pos(l1, xq_px(2) - 14, xq_py(4) + 5); lv_obj_clear_flag(l1, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l2 = ui_label(xq_p_play, &font_xq14, C_GREY, 0, "漢界"); lv_obj_set_pos(l2, xq_px(6) - 14, xq_py(4) + 5); lv_obj_clear_flag(l2, LV_OBJ_FLAG_CLICKABLE); }
  for (int k = 0; k < 32; k++) {
    xq_pc[k] = gm_box(xq_p_play, 0, 0, XQ_R * 2 + 1, XQ_R * 2 + 1, 0xFBF5E6, LV_RADIUS_CIRCLE, 2, C_TEXT);
    lv_obj_t *l = ui_label(xq_pc[k], &font_xq19, C_TEXT, 0, ""); lv_obj_clear_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(xq_pc[k], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 18; i++) { xq_mk[i] = gm_box(xq_p_play, 0, 0, 10, 10, 0x4A7BD0, LV_RADIUS_CIRCLE, 0, C_RED); lv_obj_set_style_border_color(xq_mk[i], lv_color_hex(C_RED), 0); lv_obj_add_flag(xq_mk[i], LV_OBJ_FLAG_HIDDEN); }
  xq_status = ui_label(xq_p_play, &lv_font_montserrat_14, C_TEXT, 150, ""); lv_obj_align(xq_status, LV_ALIGN_TOP_MID, 0, 17);
  lv_label_set_long_mode(xq_status, LV_LABEL_LONG_DOT);
  gm_pull_build(&xq_pull, xq_p_play);   // v24: swipe down from the top edge. v49: Undo moved up here (the bottom rim is outside the safe circle): Menu / Undo / New / Exit
  lv_obj_set_size(xq_pull.sheet, 216, 52); lv_obj_set_x(xq_pull.sheet, 72); lv_obj_set_style_pad_column(xq_pull.sheet, 4, 0);
  gm_pull_btn(&xq_pull, 48, "Menu", xq_menu_cb); xq_undo_btn = gm_pull_btn(&xq_pull, 48, "Undo", xq_undo_cb); gm_pull_btn(&xq_pull, 48, "New", xq_pull_new_cb); gm_pull_btn(&xq_pull, 48, "Exit", xq_exit_btn_cb);
  for (uint32_t k = 0; k < lv_obj_get_child_cnt(xq_pull.sheet); k++) lv_obj_set_ext_click_area(lv_obj_get_child(xq_pull.sheet, k), 2);   // 52x48 hit each
  lv_obj_set_style_opa(xq_undo_btn, LV_OPA_40, LV_STATE_DISABLED);

  xq_tm = lv_timer_create(xq_timer_cb, 100, NULL);
  xq_start_refresh(); xq_show(xq_p_start);
}
