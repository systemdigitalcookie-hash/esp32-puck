// Texas Hold'em vs 2-3 on-device bots for the puck Games list (v22). Header-only, prefix pk_ (UI) / poker_logic.h (engine + bots, PC-tested).
// API: poker_open(parent, on_exit), poker_close(), poker_running(). Knockout (v30): no rebuys. A bot at 0 chips is out for the rest of the game; the game (stacks) persists in FAT /games/poker.dat.
// Turn based, no timers on you. Bots "think" for ~0.6-0.9 s between actions (their Monte-Carlo equity takes a few ms, capped at 60 ms).
#pragma once
#include "games_common.h"
#define PK_NOW_MS() ((uint32_t)millis())
#define PK_RND() esp_random()
#include "poker_logic.h"

#define PK_MAGIC 0x504B5232u      // v30 (v22-v29 files: 0x504B5231, 20 bytes, with a rebuys counter; migrated on load)
#define PK_MAGIC_OLD 0x504B5231u
typedef struct __attribute__((packed)) { uint32_t magic, chips, hands, best; uint16_t won, played; uint8_t diff, nbots, active; uint16_t bots[3]; } PkSave;   // chips/bots = stacks of the game in progress
typedef struct __attribute__((packed)) { uint32_t magic, chips, hands, best; uint16_t rebuys; uint8_t diff, nbots; } PkSaveOld;
static PkSave pk_s;
static PkGame pk_g;
enum { PKS_MENU = 0, PKS_BOT, PKS_PLAYER, PKS_RUNOUT, PKS_OVER };
static int pk_state = PKS_MENU; static uint32_t pk_wait = 0;
static bool pk_in_hand = false, pk_raise_open = false;
static int pk_gover = 0, pk_place = 0;                    // 0 playing, 1 you are out (finished pk_place), 2 you won
static bool pk_botout[PK_MAXP]; static int pk_hstart[PK_MAXP];   // bot knocked out / stack at the start of the hand
static void (*pk_exit_cb)(void) = NULL;
static lv_obj_t *poker_root = NULL, *pk_p_start, *pk_p_set, *pk_p_play, *pk_set_l[3];
static GmStart pk_st; static GmPull pk_pull;   // v24: Play + Settings start screen, swipe-down menu
static void pk_new_game();
static lv_obj_t *pk_ov, *pk_ov_a, *pk_ov_b;
static lv_obj_t *pk_pot_l, *pk_stat_l, *pk_me_l, *pk_me_d, *pk_b_fold, *pk_b_call, *pk_b_call_l, *pk_b_raise, *pk_b_next, *pk_b_next_l, *pk_rz[5], *pk_rzrow;
static lv_timer_t *pk_tm = NULL;
typedef struct { lv_obj_t *o, *r, *s; int last; } PkCardW;
typedef struct { lv_obj_t *cont, *name, *chips, *act, *dealer; PkCardW c[2]; int last_state; } PkSeatW;
static PkCardW pk_pc[2], pk_bc[5]; static PkSeatW pk_seat[3]; static int pk_slot[PK_MAXP];
static const char *PK_DIFF[3] = {"Easy", "Normal", "Hard"};
static const char *PK_SUIT[4] = {"\xE2\x99\xA0", "\xE2\x99\xA5", "\xE2\x99\xA6", "\xE2\x99\xA3"};   // spade heart diamond club

static void pk_save() { pk_s.magic = PK_MAGIC; gm_save("/games/poker.dat", &pk_s, sizeof pk_s); }
static void pk_load_file() {
  PkSave t; PkSaveOld o; memset(&pk_s, 0, sizeof pk_s);
  if (gm_load("/games/poker.dat", &t, sizeof t) && t.magic == PK_MAGIC) pk_s = t;
  else if (gm_load("/games/poker.dat", &o, sizeof o) && o.magic == PK_MAGIC_OLD) {   // keep hands / best / settings, start a fresh knockout game
    pk_s.magic = PK_MAGIC; pk_s.chips = PK_START; pk_s.hands = o.hands; pk_s.best = o.best; pk_s.diff = o.diff; pk_s.nbots = o.nbots;
  } else { pk_s.magic = PK_MAGIC; pk_s.chips = PK_START; pk_s.diff = 1; pk_s.nbots = 3; }
  if (pk_s.chips > 20000) pk_s.chips = PK_START;
  if (pk_s.nbots < 2 || pk_s.nbots > 3) pk_s.nbots = 3;
  if (pk_s.diff > 2) pk_s.diff = 1;
}
// ---------- card widgets ----------
static PkCardW pk_mkcard(lv_obj_t *p, int x, int y, int w, int h, const lv_font_t *rf, const lv_font_t *sf, int ry, int sy) {
  PkCardW c; c.o = gm_box(p, x, y, w, h, 0xFFFFFF, 4, 1, C_LINE); c.last = -9;
  c.r = ui_label(c.o, rf, C_TEXT, 0, ""); lv_obj_align(c.r, LV_ALIGN_TOP_MID, 0, ry); lv_obj_clear_flag(c.r, LV_OBJ_FLAG_CLICKABLE);
  c.s = ui_label(c.o, sf, C_TEXT, 0, ""); lv_obj_align(c.s, LV_ALIGN_TOP_MID, 0, sy); lv_obj_clear_flag(c.s, LV_OBJ_FLAG_CLICKABLE);
  return c;
}
// card: 0..51 face up, -1 empty slot, -2 face down, -3 hidden
static void pk_setcard(PkCardW *c, int card) {
  if (c->last == card) return; c->last = card;
  if (card == -3) { lv_obj_add_flag(c->o, LV_OBJ_FLAG_HIDDEN); return; }
  lv_obj_clear_flag(c->o, LV_OBJ_FLAG_HIDDEN);
  if (card >= 0) {
    uint32_t col = (card / 13 == 1 || card / 13 == 2) ? 0xC0392B : C_TEXT;
    lv_obj_set_style_bg_color(c->o, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_bg_opa(c->o, LV_OPA_COVER, 0); lv_obj_set_style_border_color(c->o, lv_color_hex(C_GREY), 0);
    lv_label_set_text(c->r, pk_rank_str(card)); lv_label_set_text(c->s, PK_SUIT[card / 13]);
    lv_obj_set_style_text_color(c->r, lv_color_hex(col), 0); lv_obj_set_style_text_color(c->s, lv_color_hex(col), 0);
    lv_obj_clear_flag(c->r, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(c->s, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(c->r, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(c->s, LV_OBJ_FLAG_HIDDEN);
    if (card == -2) { lv_obj_set_style_bg_color(c->o, lv_color_hex(0xC9D6EC), 0); lv_obj_set_style_bg_opa(c->o, LV_OPA_COVER, 0); lv_obj_set_style_border_color(c->o, lv_color_hex(C_GREY), 0); }
    else { lv_obj_set_style_bg_opa(c->o, LV_OPA_TRANSP, 0); lv_obj_set_style_border_color(c->o, lv_color_hex(C_DIV), 0); }
  }
}
// ---------- refresh ----------
// v49: the raise sizes replace the Fold/Call/Raise row (same spot, 44 px tall, inside the safe circle); the 5th button cancels
static void pk_show_raise(bool on) {
  pk_raise_open = on;
  if (on) { lv_obj_clear_flag(pk_rzrow, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_b_fold, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_b_call, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_b_raise, LV_OBJ_FLAG_HIDDEN); }
  else { lv_obj_add_flag(pk_rzrow, LV_OBJ_FLAG_HIDDEN); if (pk_state == PKS_PLAYER) { lv_obj_clear_flag(pk_b_fold, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pk_b_call, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pk_b_raise, LV_OBJ_FLAG_HIDDEN); } }
}
static void pk_refresh() {
  char b[48], m[16];
  PkGame *g = &pk_g;
  pk_money(m, sizeof m, pk_pot(g)); snprintf(b, sizeof b, "Pot %s", m); ui_set_text(pk_pot_l, b);
  for (int i = 0; i < 5; i++) pk_setcard(&pk_bc[i], i < g->nb ? g->board[i] : -1);
  PkPlayer *me = &g->p[0];
  pk_setcard(&pk_pc[0], pk_in_hand ? me->hole[0] : -1); pk_setcard(&pk_pc[1], pk_in_hand ? me->hole[1] : -1);
  pk_money(m, sizeof m, me->chips);
  if (me->won > 0) { char w[16]; pk_money(w, sizeof w, me->won); snprintf(b, sizeof b, "You  %s  (+%s)", m, w); }
  else if (pk_in_hand && me->bet > 0) { char w[16]; pk_money(w, sizeof w, me->bet); snprintf(b, sizeof b, "You  %s  (bet %s)", m, w); }
  else snprintf(b, sizeof b, "You  %s", m);
  ui_set_text(pk_me_l, b);
  lv_obj_set_style_text_color(pk_me_l, lv_color_hex(me->folded && pk_in_hand ? C_GREY : C_TEXT), 0);
  if (pk_in_hand && g->dealer == 0) lv_obj_clear_flag(pk_me_d, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(pk_me_d, LV_OBJ_FLAG_HIDDEN);
  for (int j = 1; j < g->n; j++) {
    PkPlayer *q = &g->p[j]; PkSeatW *s = &pk_seat[pk_slot[j]];
    ui_set_text(s->name, q->name);
    if (pk_botout[j]) snprintf(m, sizeof m, "Out"); else pk_money(m, sizeof m, q->chips);
    ui_set_text(s->chips, m);
    if (pk_botout[j]) snprintf(b, sizeof b, "knocked out");
    else if (q->won > 0) { char w[16]; pk_money(w, sizeof w, q->won); snprintf(b, sizeof b, "+%s", w); } else snprintf(b, sizeof b, "%s", pk_in_hand && !q->folded && pk_state == PKS_BOT && g->cur == j ? "thinking..." : q->last);
    ui_set_text(s->act, b);
    bool folded = (pk_in_hand && q->folded) || pk_botout[j];
    int st = (g->cur == j && pk_state == PKS_BOT) ? 1 : 0;
    if (st != s->last_state) { s->last_state = st; lv_obj_set_style_bg_opa(s->cont, st ? LV_OPA_COVER : LV_OPA_TRANSP, 0); }
    lv_obj_set_style_text_color(s->name, lv_color_hex(folded ? C_LINE : C_TEXT), 0); lv_obj_set_style_text_color(s->chips, lv_color_hex(folded ? C_LINE : C_TEXT), 0);
    int cv = !pk_in_hand || folded ? -3 : (g->showdown && !q->folded ? 0 : -2);
    for (int k = 0; k < 2; k++) pk_setcard(&s->c[k], cv == 0 ? q->hole[k] : cv);
    if (pk_in_hand && g->dealer == j) lv_obj_clear_flag(s->dealer, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(s->dealer, LV_OBJ_FLAG_HIDDEN);
  }
  // buttons
  bool mine = pk_state == PKS_PLAYER;
  if (mine) {
    int c = pk_to_call(g, 0);
    if (c == 0) lv_label_set_text(pk_b_call_l, "Check"); else { char w[16]; pk_money(w, sizeof w, c); snprintf(b, sizeof b, "Call %s", w); lv_label_set_text(pk_b_call_l, b); }
    if (pk_clamp_raise(g, 0, pk_min_raise_to(g)) > 0) lv_obj_clear_state(pk_b_raise, LV_STATE_DISABLED); else lv_obj_add_state(pk_b_raise, LV_STATE_DISABLED);
    if (!pk_raise_open) { lv_obj_clear_flag(pk_b_fold, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pk_b_call, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(pk_b_raise, LV_OBJ_FLAG_HIDDEN); }
  } else { lv_obj_add_flag(pk_b_fold, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_b_call, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_b_raise, LV_OBJ_FLAG_HIDDEN); pk_show_raise(false); }
  if (pk_state == PKS_OVER) {
    lv_label_set_text(pk_b_next_l, pk_gover ? "New game" : "Next hand"); lv_obj_clear_flag(pk_b_next, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(pk_b_next, LV_OBJ_FLAG_HIDDEN);
  if (pk_gover && pk_state == PKS_OVER) {   // v30: knockout result
    char t1[40], t2[48]; static const char *ord[5] = {"", "1st", "2nd", "3rd", "4th"};
    if (pk_gover == 2) { snprintf(t1, sizeof t1, "You win!"); snprintf(t2, sizeof t2, "All %d opponents are out", g->n - 1); }
    else { snprintf(t1, sizeof t1, "You're out"); snprintf(t2, sizeof t2, "Finished %s of %d", ord[pk_place < 1 ? 1 : pk_place > 4 ? 4 : pk_place], g->n); }
    lv_label_set_text(pk_ov_a, t1); lv_label_set_text(pk_ov_b, t2); lv_obj_clear_flag(pk_ov, LV_OBJ_FLAG_HIDDEN);
  } else lv_obj_add_flag(pk_ov, LV_OBJ_FLAG_HIDDEN);
  // status line
  const char *st = "";
  if (pk_state == PKS_OVER) st = pk_gover ? "" : (g->result[0] ? g->result : "");
  else if (pk_state == PKS_PLAYER) st = g->street == 0 ? "Pre-flop - your move" : g->street == 1 ? "Flop - your move" : g->street == 2 ? "Turn - your move" : "River - your move";
  else if (pk_state == PKS_RUNOUT) st = "All in - dealing...";
  else if (pk_in_hand && me->folded) st = "You folded";
  else if (pk_in_hand) st = g->street == 0 ? "Pre-flop" : g->street == 1 ? "Flop" : g->street == 2 ? "Turn" : "River";
  ui_set_text(pk_stat_l, st);
}
// ---------- flow ----------
static void pk_next_turn() {
  PkGame *g = &pk_g;
  if (g->over) {
    pk_state = PKS_OVER; pk_s.chips = (uint32_t)(g->p[0].chips > 0 ? g->p[0].chips : 0); pk_s.hands++;
    if (pk_s.chips > pk_s.best) pk_s.best = pk_s.chips;
    int alive = 0, ties = 0;   // knockout: a bot at 0 chips after the hand is out for the rest of the game
    for (int j = 1; j < g->n; j++) {
      if (g->p[j].chips > 0) alive++;
      else if (!pk_botout[j]) { pk_botout[j] = true; if (pk_hstart[j] > pk_hstart[0]) ties++; }   // knocked out in this very hand: the bigger stack finishes higher
      pk_s.bots[j - 1] = (uint16_t)(g->p[j].chips > 0 ? g->p[j].chips : 0);
    }
    pk_s.active = 1;
    if (pk_s.chips == 0) { pk_gover = 1; pk_place = 1 + alive + ties; pk_s.played++; pk_s.active = 0; }
    else if (alive == 0) { pk_gover = 2; pk_s.won++; pk_s.played++; pk_s.active = 0; }
    pk_save();
  } else if (g->runout) { pk_state = PKS_RUNOUT; pk_wait = millis() + 900; }
  else if (g->cur == 0) { pk_state = PKS_PLAYER; }
  else { pk_state = PKS_BOT; pk_wait = millis() + (g->p[0].folded ? 350 : 650 + esp_random() % 350); }
  pk_refresh();
}
static void pk_start_hand() {
  PkGame *g = &pk_g;
  g->p[0].chips = (int)pk_s.chips; g->p[0].won = 0;   // v30: no rebuys - a bot at 0 chips stays out (the engine seats only players with chips)
  for (int j = 0; j < g->n; j++) pk_hstart[j] = g->p[j].chips;
  g->difficulty = pk_s.diff;
  pk_show_raise(false);
  if (g->p[0].chips <= 0) { pk_in_hand = false; pk_state = PKS_OVER; pk_refresh(); return; }
  if (!pk_new_hand(g)) { pk_in_hand = false; pk_state = PKS_OVER; pk_refresh(); return; }
  pk_in_hand = true; pk_next_turn();
}
static void pk_player_act(int kind, int amount) {
  if (pk_state != PKS_PLAYER) return;
  pk_show_raise(false); pk_act(&pk_g, 0, kind, amount); pk_next_turn();
}
static void pk_fold_cb(lv_event_t *) { pk_player_act(PK_FOLD, 0); }
static void pk_call_cb(lv_event_t *) { pk_player_act(PK_CALL, 0); }
static void pk_raise_cb(lv_event_t *) { if (pk_state == PKS_PLAYER) pk_show_raise(!pk_raise_open); }
static void pk_rz_cb(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e); PkGame *g = &pk_g; int to;
  if (k == 4) { pk_show_raise(false); return; }   // cancel
  if (k == 0) to = pk_clamp_raise(g, 0, pk_min_raise_to(g));
  else if (k == 1) to = pk_size_raise(g, 0, 50);
  else if (k == 2) to = pk_size_raise(g, 0, 100);
  else to = g->p[0].bet + g->p[0].chips;
  if (to <= 0) return;
  pk_player_act(PK_RAISE, to);
}
static void pk_next_cb(lv_event_t *) {
  if (pk_state != PKS_OVER) return;
  if (pk_gover) { pk_gover = 0; pk_s.active = 0; pk_new_game(); pk_start_hand(); return; }   // "New game": everyone back to the start stack
  pk_start_hand();
}
static void pk_timer_cb(lv_timer_t *) {
  gm_pull_tick(&pk_pull);
  if (pk_state == PKS_BOT && millis() >= pk_wait) {
    PkGame *g = &pk_g; int i = g->cur; if (i <= 0 || g->over) { pk_next_turn(); return; }
    int amt = 0; uint32_t t0 = millis(); float eq = 0;
    int k = pk_bot_decide(g, i, pk_s.diff, &amt, &eq);
    Serial.printf("[poker] %s %s eq=%.2f in %u ms\n", g->p[i].name, k == PK_FOLD ? "fold" : k == PK_CALL ? "call" : "raise", eq, (unsigned)(millis() - t0));
    pk_act(g, i, k, amt); pk_next_turn();
  } else if (pk_state == PKS_RUNOUT && millis() >= pk_wait) { pk_end_round(&pk_g); pk_next_turn(); }
}
static void pk_start_refresh() {
  char b[72], m[16];
  pk_money(m, sizeof m, pk_s.chips);
  int left = 0; for (int j = 0; j < pk_s.nbots; j++) if (pk_s.bots[j] > 0) left++;
  if (pk_s.active && pk_s.chips > 0) snprintf(b, sizeof b, "Game on - you %s, %d of %d bots left", m, left, pk_s.nbots);
  else snprintf(b, sizeof b, "Knockout - %s, %d bots - won %d of %d", PK_DIFF[pk_s.diff], pk_s.nbots, pk_s.won, pk_s.played);
  lv_label_set_text(pk_st.info, b); lv_label_set_text(pk_st.play_l, pk_s.active && pk_s.chips > 0 ? "Continue" : "Play");
  lv_label_set_text(pk_set_l[0], PK_DIFF[pk_s.diff]); snprintf(b, sizeof b, "%d bots", pk_s.nbots); lv_label_set_text(pk_set_l[1], b);
  lv_label_set_text(pk_set_l[2], pk_s.active ? "Reset" : "Fresh");
}
static void pk_setup_players();
static void pk_new_game() { pk_s.chips = PK_START; for (int j = 0; j < 3; j++) pk_s.bots[j] = PK_START; pk_s.active = 0; pk_gover = 0; memset(pk_botout, 0, sizeof pk_botout); pk_setup_players(); }
static void pk_setup_players() {
  PkGame *g = &pk_g; int nb = pk_s.nbots;
  memset(g, 0, sizeof *g); g->n = nb + 1; g->dealer = g->n - 1;
  g->p[0].human = true; snprintf(g->p[0].name, sizeof g->p[0].name, "You"); g->p[0].chips = (int)pk_s.chips;
  bool resume = pk_s.active != 0;   // v30: a game in progress comes back with its stacks (0 = already out)
  static const char *nm3[3] = {"Penny", "Sam", "Rex"}; static const int pe3[3] = {PK_CAUTIOUS, PK_BALANCED, PK_BOLD};
  static const char *nm2[2] = {"Sam", "Rex"}; static const int pe2[2] = {PK_BALANCED, PK_BOLD};
  for (int j = 1; j <= nb; j++) {
    snprintf(g->p[j].name, sizeof g->p[j].name, "%s", nb == 3 ? nm3[j - 1] : nm2[j - 1]); g->p[j].pers = nb == 3 ? pe3[j - 1] : pe2[j - 1]; g->p[j].chips = resume ? (int)pk_s.bots[j - 1] : PK_START;
    pk_botout[j] = g->p[j].chips <= 0;
    pk_slot[j] = nb == 3 ? j - 1 : (j == 1 ? 0 : 2);
  }
  for (int sl = 0; sl < 3; sl++) { bool used = false; for (int j = 1; j <= nb; j++) if (pk_slot[j] == sl) used = true; if (used) lv_obj_clear_flag(pk_seat[sl].cont, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(pk_seat[sl].cont, LV_OBJ_FLAG_HIDDEN); }
}
static void pk_show(lv_obj_t *p) { lv_obj_add_flag(pk_p_start, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_p_set, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(pk_p_play, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(p, LV_OBJ_FLAG_HIDDEN); gm_pull_reset(&pk_pull); }
static void pk_set_cb(lv_event_t *e) {   // Settings rows: tap cycles the value, saved right away
  int id = (int)(intptr_t)lv_event_get_user_data(e);
  if (id == 1) pk_s.diff = (pk_s.diff + 1) % 3;
  else if (id == 2) { pk_s.nbots = pk_s.nbots == 3 ? 2 : 3; pk_s.active = 0; pk_s.chips = PK_START; }   // another table size = a new game
  else { if (pk_s.active && pk_s.chips > 0) pk_s.played++; pk_s.active = 0; pk_s.chips = PK_START; }   // New game (abandoning one counts as played)
  pk_save(); pk_start_refresh();
}
static void pk_settings_cb(lv_event_t *) { pk_start_refresh(); pk_show(pk_p_set); }
static void pk_set_done_cb(lv_event_t *) { pk_start_refresh(); pk_show(pk_p_start); }
static void pk_play_cb(lv_event_t *) {
  if (pk_s.active && pk_s.chips == 0) { pk_s.played++; pk_s.active = 0; }   // left while all-in and busted: that game is over
  if (!pk_s.active) { pk_s.chips = PK_START; for (int j = 0; j < 3; j++) pk_s.bots[j] = PK_START; }
  pk_gover = 0; memset(pk_botout, 0, sizeof pk_botout);
  pk_setup_players(); pk_save();
  for (int i = 0; i < 5; i++) pk_bc[i].last = -9;
  pk_in_hand = false; pk_g.nb = 0; pk_show(pk_p_play); pk_start_hand();
}
static void pk_exit_btn_cb(lv_event_t *) { void (*cb)(void) = pk_exit_cb; if (cb) cb(); }   // hub closes us async; poker_close() saves a hand in progress
static void pk_leave_commit() {   // leaving mid-hand: your chips already bet are lost (a fold); the bots go back to their stacks from the start of the hand
  if (!(pk_in_hand && !pk_g.over)) return;
  pk_s.chips = (uint32_t)(pk_g.p[0].chips > 0 ? pk_g.p[0].chips : 0);
  for (int j = 1; j < pk_g.n; j++) pk_s.bots[j - 1] = (uint16_t)(pk_hstart[j] > 0 ? pk_hstart[j] : 0);
  pk_s.active = 1;
}
static void pk_menu_cb(lv_event_t *) {
  pk_leave_commit();
  pk_save(); pk_in_hand = false; pk_state = PKS_MENU; pk_start_refresh(); pk_show(pk_p_start);
}
bool poker_running(void) { return poker_root && pk_state != PKS_MENU; }
void poker_close(void) {
  if (poker_root && pk_in_hand && !pk_g.over) { pk_leave_commit(); pk_save(); }
  pk_state = PKS_MENU; pk_in_hand = false;
  if (pk_tm) { lv_timer_del(pk_tm); pk_tm = NULL; }
  if (poker_root) { lv_obj_t *r = poker_root; poker_root = NULL; lv_obj_del(r); }   // never called from inside one of our own event handlers
  pk_exit_cb = NULL;
}
static lv_obj_t *pk_btn(lv_obj_t *p, int x, int y, int w, int h, const char *t, lv_obj_t **lbl, lv_event_cb_t cb, int arg) {
  lv_obj_t *b = ui_btn(p, w, h, t, lbl); lv_obj_set_pos(b, x, y); lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)(intptr_t)arg);
  lv_obj_set_style_text_font(b, &lv_font_montserrat_14, 0); return b;
}
void poker_open(lv_obj_t *parent, void (*on_exit)(void)) {
  poker_close();
  pk_exit_cb = on_exit; pk_state = PKS_MENU; pk_in_hand = false; pk_raise_open = false;
  pk_load_file(); memset(&pk_g, 0, sizeof pk_g);
  poker_root = lv_obj_create(parent); lv_obj_remove_style_all(poker_root);
  lv_obj_set_size(poker_root, 360, 360); lv_obj_set_pos(poker_root, 0, 0); lv_obj_clear_flag(poker_root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(poker_root, lv_color_hex(C_BG), 0); lv_obj_set_style_bg_opa(poker_root, LV_OPA_COVER, 0);

  // ---- start: big Play + Settings (v24) ----
  pk_p_start = gm_panel(poker_root);
  gm_start_build(&pk_st, pk_p_start, "Poker", "Blinds $10/$20. In a game, swipe down from the top for the menu.", pk_play_cb, pk_settings_cb, pk_exit_btn_cb);
  pk_p_set = gm_panel(poker_root);
  { lv_obj_t *list = gm_settings_build(pk_p_set, "Poker settings", pk_set_done_cb);
    gm_row(list, "Difficulty", 1, pk_set_cb, &pk_set_l[0]); gm_row(list, "Opponents", 2, pk_set_cb, &pk_set_l[1]); gm_row(list, "New game", 3, pk_set_cb, &pk_set_l[2]);
    lv_obj_t *h = ui_label(pk_p_set, &lv_font_montserrat_12, C_GREY, 220, "Tap a row to change it. A new table size starts a new game."); lv_obj_align(h, LV_ALIGN_TOP_MID, 0, 216); }

  // ---- table ----
  pk_p_play = gm_panel(poker_root);
  static const int sx[3] = {10, 134, 260}, sy[3] = {118, 12, 118};
  for (int sl = 0; sl < 3; sl++) {
    PkSeatW *s = &pk_seat[sl]; s->last_state = -1;
    s->cont = gm_box(pk_p_play, sx[sl], sy[sl], 92, 54, C_SURF, 6, 0, 0); lv_obj_set_style_bg_opa(s->cont, LV_OPA_TRANSP, 0);
    s->name = ui_label(s->cont, &lv_font_montserrat_12, C_TEXT, 0, ""); lv_obj_set_style_text_align(s->name, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(s->name, 4, 2);
    s->chips = ui_label(s->cont, &lv_font_montserrat_14, C_TEXT, 0, ""); lv_obj_set_style_text_align(s->chips, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(s->chips, 4, 17);
    s->act = ui_label(s->cont, &lv_font_montserrat_12, C_GREY, 86, ""); lv_label_set_long_mode(s->act, LV_LABEL_LONG_DOT); lv_obj_set_style_text_align(s->act, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_pos(s->act, 4, 36);
    for (int k = 0; k < 2; k++) s->c[k] = pk_mkcard(s->cont, 58 + k * 12, 8, 20, 28, &lv_font_montserrat_12, &font_suit12, 0, 12);
    s->dealer = gm_box(s->cont, 40, 3, 14, 14, C_TEXT, LV_RADIUS_CIRCLE, 0, 0);
    { lv_obj_t *d = ui_label(s->dealer, &lv_font_montserrat_12, 0xFFFFFF, 0, "D"); lv_obj_center(d); lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE); }
    lv_obj_add_flag(s->dealer, LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 5; i++) pk_bc[i] = pk_mkcard(pk_p_play, 104 + i * 31, 74, 28, 40, &lv_font_montserrat_14, &font_suit18, 1, 17);
  pk_pot_l = ui_label(pk_p_play, &lv_font_montserrat_14, C_TEXT, 150, "Pot $0"); lv_obj_align(pk_pot_l, LV_ALIGN_TOP_MID, 0, 118);
  pk_stat_l = ui_label(pk_p_play, &lv_font_montserrat_12, C_GREY, 230, ""); lv_obj_align(pk_stat_l, LV_ALIGN_TOP_MID, 0, 134);
  for (int k = 0; k < 2; k++) pk_pc[k] = pk_mkcard(pk_p_play, 139 + k * 44, 154, 38, 52, &lv_font_montserrat_16, &font_suit24, 2, 23);
  pk_me_l = ui_label(pk_p_play, &lv_font_montserrat_14, C_TEXT, 190, ""); lv_obj_align(pk_me_l, LV_ALIGN_TOP_MID, 0, 211);
  pk_me_d = gm_box(pk_p_play, 266, 211, 14, 14, C_TEXT, LV_RADIUS_CIRCLE, 0, 0);
  { lv_obj_t *d = ui_label(pk_me_d, &lv_font_montserrat_12, 0xFFFFFF, 0, "D"); lv_obj_center(d); lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE); }
  lv_obj_add_flag(pk_me_d, LV_OBJ_FLAG_HIDDEN);
  // knockout result (v30): shown over the table when you are out or have won
  pk_ov = gm_box(pk_p_play, 60, 124, 240, 96, 0xFFFFFF, 10, 1, C_LINE); lv_obj_add_flag(pk_ov, LV_OBJ_FLAG_HIDDEN);
  pk_ov_a = ui_label(pk_ov, &lv_font_montserrat_20, C_TEXT, 220, ""); lv_obj_align(pk_ov_a, LV_ALIGN_TOP_MID, 0, 18); lv_obj_clear_flag(pk_ov_a, LV_OBJ_FLAG_CLICKABLE);
  pk_ov_b = ui_label(pk_ov, &lv_font_montserrat_14, C_GREY, 220, ""); lv_obj_align(pk_ov_b, LV_ALIGN_TOP_MID, 0, 56); lv_obj_clear_flag(pk_ov_b, LV_OBJ_FLAG_CLICKABLE);
  // raise sizes (shown after tapping Raise)
  // v49 action row (Fold / Check-Call / Raise, then the raise sizes in the same spot): y 236..280, 44 px tall, no extra hit padding, inside the 150 px circle
  pk_rzrow = gm_box(pk_p_play, 0, 236, 360, 44, 0xFFFFFFFFu, 0, 0, 0); lv_obj_add_flag(pk_rzrow, LV_OBJ_FLAG_HIDDEN);
  { static const char *rzt[5] = {"Min", "50%", "Pot", "All-in", LV_SYMBOL_CLOSE};
    for (int k = 0; k < 5; k++) { pk_rz[k] = pk_btn(pk_rzrow, 70 + k * 44, 0, 44, 44, rzt[k], NULL, pk_rz_cb, k); lv_obj_set_style_text_font(pk_rz[k], &lv_font_montserrat_12, 0); lv_obj_set_ext_click_area(pk_rz[k], 0); } }
  pk_b_fold = pk_btn(pk_p_play, 70, 236, 64, 44, "Fold", NULL, pk_fold_cb, 0);
  pk_b_call = pk_btn(pk_p_play, 136, 236, 88, 44, "Check", &pk_b_call_l, pk_call_cb, 0);
  pk_b_raise = pk_btn(pk_p_play, 226, 236, 64, 44, "Raise", NULL, pk_raise_cb, 0); lv_obj_set_style_opa(pk_b_raise, LV_OPA_40, LV_STATE_DISABLED);
  pk_b_next = pk_btn(pk_p_play, 105, 236, 150, 44, "Next hand", &pk_b_next_l, pk_next_cb, 0); lv_obj_add_flag(pk_b_next, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_ext_click_area(pk_b_fold, 0); lv_obj_set_ext_click_area(pk_b_call, 0); lv_obj_set_ext_click_area(pk_b_raise, 0); lv_obj_set_ext_click_area(pk_b_next, 0);
  gm_pull_build(&pk_pull, pk_p_play);   // v24: the Menu button only appears on a swipe down from the top edge
  gm_pull_btn(&pk_pull, 92, LV_SYMBOL_LIST "  Menu", pk_menu_cb); gm_pull_btn(&pk_pull, 92, LV_SYMBOL_CLOSE "  Exit", pk_exit_btn_cb);

  pk_tm = lv_timer_create(pk_timer_cb, 100, NULL);
  pk_start_refresh(); pk_show(pk_p_start);
}
