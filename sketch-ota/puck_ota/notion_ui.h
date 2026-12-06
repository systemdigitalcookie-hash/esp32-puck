// Settings > Notion sub-screen. Included from settings_ui.h after kv_small()/ui_btn(); logic lives in notion_sync.h.
#pragma once
static lv_obj_t *nu_lb_sync, *nu_lb_key, *nu_lb_del;
static uint32_t nu_note_t = 0;   // a one-off hint ("Connect to Wi-Fi first") stays up for 3 s
static void nu_up_cb(lv_event_t *e) { nu_req_now = true; nu_bad_key = false; nu_dirty = true; }
static void nu_sync_cb(lv_event_t *e) { nu_enabled = !nu_enabled; nu_save_bool("en", nu_enabled); }
static void nu_del_cb(lv_event_t *e) { nu_del_after = !nu_del_after; nu_save_bool("del", nu_del_after); }
static void nu_key_cb(lv_event_t *e) {
  if (nu_entering()) { nu_enter_req = 2; return; }                      // second tap on "Cancel"
  if (nu_key_ok) {                                                      // key is set: this button is "Forget key" (two taps)
    if (nu_forget_armed && millis() - nu_forget_armed < 3000) { nu_key_forget(); nu_forget_armed = 0; }
    else nu_forget_armed = millis();
    return;
  }
  if (WiFi.status() != WL_CONNECTED) { if (sub_hint) lv_label_set_text(sub_hint, "Connect to Wi-Fi first"); nu_note_t = millis(); return; }
  nu_enter_req = 1;
}
static void nu_ui_build() {
  kv_small(0, "Status"); kv_small(1, "Pending"); kv_small(2, "Uploaded"); kv_small(3, "Key");
  lv_obj_t *b;
  b = ui_btn(sub, 112, 32, "Upload now", NULL); lv_obj_align(b, LV_ALIGN_TOP_MID, -59, 180); lv_obj_add_event_cb(b, nu_up_cb, LV_EVENT_CLICKED, NULL);
  b = ui_btn(sub, 112, 32, "", &nu_lb_sync); lv_obj_align(b, LV_ALIGN_TOP_MID, 59, 180); lv_obj_add_event_cb(b, nu_sync_cb, LV_EVENT_CLICKED, NULL);
  b = ui_btn(sub, 112, 32, "", &nu_lb_key); lv_obj_align(b, LV_ALIGN_TOP_MID, -59, 218); lv_obj_add_event_cb(b, nu_key_cb, LV_EVENT_CLICKED, NULL);
  b = ui_btn(sub, 112, 32, "", &nu_lb_del); lv_obj_align(b, LV_ALIGN_TOP_MID, 59, 218); lv_obj_add_event_cb(b, nu_del_cb, LV_EVENT_CLICKED, NULL);
  sub_hint = ui_label(sub, &lv_font_montserrat_12, C_GREY, 220, ""); lv_obj_align(sub_hint, LV_ALIGN_TOP_MID, 0, 258);
}
static void nu_ui_refresh() {   // 1 Hz
  char b[96];
  nu_status_text(b, sizeof b); ui_set_text(sub_val[0], b);
  snprintf(b, sizeof b, "%d", (int)nu_pending); ui_set_text(sub_val[1], b);
  snprintf(b, sizeof b, "%d", (int)nu_done_n); ui_set_text(sub_val[2], b);
  ui_set_text(sub_val[3], nu_key_ok ? (nu_bad_key ? "set (rejected)" : "set") : "not set");
  ui_set_text(nu_lb_sync, nu_enabled ? "Sync: On" : "Sync: Off");
  ui_set_text(nu_lb_del, nu_del_after ? "Delete after: On" : "Delete after: Off");
  bool armed = nu_forget_armed && millis() - nu_forget_armed < 3000;
  ui_set_text(nu_lb_key, nu_entering() ? "Cancel" : nu_key_ok ? (armed ? "Sure?" : "Forget key") : "Enter key");
  if (nu_entering()) snprintf(b, sizeof b, "On your phone/PC (same Wi-Fi) open\nhttp://%s\nCode: %s", WiFi.localIP().toString().c_str(), nu_code);
  else if (nu_ws_close_at) snprintf(b, sizeof b, "Key saved");
  else if (nu_msg[0] && nu_pending) snprintf(b, sizeof b, "%s", nu_msg);
  else if (!nu_key_ok) snprintf(b, sizeof b, "Get your key at\n" NU_HOST "/ios");
  else b[0] = 0;
  if (!nu_note_t || millis() - nu_note_t > 3000) ui_set_text(sub_hint, b);
}
