// Settings > Files sub-screen (v28). Included from settings_ui.h after kv_small()/ui_btn(); logic lives in files_share.h.
#pragma once
static lv_obj_t *fu_lb_btn, *fu_lb_url, *fu_lb_code, *fu_lb_act;
static uint32_t fu_note_t = 0;
static void fu_btn_cb(lv_event_t *e) {
  if (fs_on || fs_req == 1) { fs_req = 2; return; }
  if (WiFi.status() != WL_CONNECTED) { ui_set_text(fu_lb_act, "Connect to Wi-Fi first"); fu_note_t = millis(); return; }
  fs_req = 1;
}
static void fu_ui_build() {
  kv_small(0, "Music"); kv_small(1, "Recordings");
  lv_obj_t *b = ui_btn(sub, 160, 36, "", &fu_lb_btn); lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 128); lv_obj_add_event_cb(b, fu_btn_cb, LV_EVENT_CLICKED, NULL);
  fu_lb_url = ui_label(sub, &lv_font_montserrat_14, C_TEXT, 250, ""); lv_obj_align(fu_lb_url, LV_ALIGN_TOP_MID, 0, 174);
  fu_lb_code = ui_label(sub, &lv_font_montserrat_20, C_TEXT, 0, ""); lv_obj_align(fu_lb_code, LV_ALIGN_TOP_MID, 0, 218);
  fu_lb_act = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, ""); lv_obj_align(fu_lb_act, LV_ALIGN_TOP_MID, 0, 250);
}
static void fu_ui_refresh() {   // 1 Hz
  char b[96];
  if (mus.lib == MLIB_OK || mus.lib == MLIB_EMPTY) snprintf(b, sizeof b, "%d songs", (int)mus.count); else snprintf(b, sizeof b, mus.lib == MLIB_NOCARD ? "no SD card" : "-");
  ui_set_text(sub_val[0], b);
  snprintf(b, sizeof b, "%d", rec.count); ui_set_text(sub_val[1], b);
  bool on = fs_on;
  ui_set_text(fu_lb_btn, on ? "Stop sharing" : fs_req == 1 ? "Starting..." : "Start file sharing");
  if (on) { snprintf(b, sizeof b, "On your phone/PC (same Wi-Fi) open\nhttp://%s", WiFi.localIP().toString().c_str()); ui_set_text(fu_lb_url, b);
            snprintf(b, sizeof b, "Code %s", fs_code); ui_set_text(fu_lb_code, b); }
  else { ui_set_text(fu_lb_url, "Upload music, download or delete\nfiles from a browser on your Wi-Fi"); ui_set_text(fu_lb_code, ""); }
  if (fu_note_t && millis() - fu_note_t < 3000) return;
  if (on && fs_cur[0]) {
    if (fs_rx_total && strncmp(fs_cur, "Sending ", 8)) snprintf(b, sizeof b, "Receiving %s %d%%", fs_cur, (int)((uint64_t)fs_rx * 100 / fs_rx_total));
    else snprintf(b, sizeof b, "%s", fs_cur);
  }
  else if (on && fs_msg[0]) snprintf(b, sizeof b, "%s", fs_msg);
  else if (on) snprintf(b, sizeof b, "Closes after 10 min idle");
  else b[0] = 0;
  ui_set_text(fu_lb_act, b);
}
