/*****************************************************************************
  | File        :   LVGL_Driver.c
  
  | help        : 
    The provided LVGL library file must be installed first
******************************************************************************/
#include "LVGL_Driver.h"

static lv_disp_draw_buf_t draw_buf;
volatile uint32_t lv_flush_cnt = 0, lv_flush_px = 0, lv_flush_us = 0;
// v16: word-aligned internal RAM so the SPI driver DMAs straight from them (no bounce copy); one strip = one transaction
static lv_color_t buf1[ LVGL_BUF_LEN ] __attribute__((aligned(4)));
static lv_color_t buf2[ LVGL_BUF_LEN] __attribute__((aligned(4)));
static_assert(LVGL_BUF_LEN * sizeof(lv_color_t) <= ESP_PANEL_HOST_SPI_MAX_TRANSFER_SIZE, "strip must fit one SPI transaction");
// static lv_color_t* buf1 = (lv_color_t*) heap_caps_malloc(LVGL_BUF_LEN , MALLOC_CAP_SPIRAM);
// static lv_color_t* buf2 = (lv_color_t*) heap_caps_malloc(LVGL_BUF_LEN , MALLOC_CAP_SPIRAM);
    
/*  Display flushing 
    Displays LVGL content on the LCD
    This function implements associating LVGL data to the LCD screen
*/
void Lvgl_Display_LCD( lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p )
{
  uint32_t t0 = micros();
  LCD_addWindow(area->x1, area->y1, area->x2, area->y2, ( uint16_t *)&color_p->full);
  lv_flush_us += micros() - t0; lv_flush_cnt++; lv_flush_px += (area->x2 - area->x1 + 1) * (area->y2 - area->y1 + 1);
  lv_disp_flush_ready( disp_drv );
}
// v30: the CST816 reads edge touches too far inward (and loses the outermost ~10 px of the round panel). Past EDGE_K px from the centre on an axis the
// coordinate is stretched outward by 1.25x, clamped to the panel; inside that zone nothing moves, so small buttons in the middle stay exact.
// v44 review: monotonic and continuous, so it cannot make a control unreachable; but rim taps stay unreliable, so controls must also pass the
// 150 px safe-circle rule (ui_safe_tap.h). A raw touch at 140 px out on an axis lands at 150 px.
#define EDGE_K 100
static inline int edge_out(int v) {
  int d = v - 180, a = d < 0 ? -d : d;
  if (a > EDGE_K) a = EDGE_K + ((a - EDGE_K) * 5) / 4;
  if (a > 179) a = 179;
  return 180 + (d < 0 ? -a : a);
}
volatile uint32_t g_touch_block_until = 0;
/*Read the touchpad*/
void Lvgl_Touchpad_Read( lv_indev_drv_t * indev_drv, lv_indev_data_t * data )
{
  if ((int32_t)(g_touch_block_until - millis()) > 0) {   // v44: the tap that woke the screen must not also press a button
    data->state = LV_INDEV_STATE_REL; touch_data.points = 0; touch_data.gesture = NONE; return;
  }
  Touch_Read_Data();
  if (touch_data.points != 0x00) {
    data->point.x = edge_out(touch_data.x);
    data->point.y = edge_out(touch_data.y);
    data->state = LV_INDEV_STATE_PR;
#ifdef TOUCH_LOG   // v44: build with -DTOUCH_LOG to log raw CST816 -> mapped points (to re-check edge_out on a real puck)
    { static uint32_t t; if (millis() - t > 120) { t = millis(); Serial.printf("[touch] raw %d,%d -> %d,%d\n", touch_data.x, touch_data.y, data->point.x, data->point.y); } }
#endif
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
  if (touch_data.gesture != NONE ) {    
  }
  touch_data.x = 0;
  touch_data.y = 0;
  touch_data.points = 0;
  touch_data.gesture = NONE;
}
void example_increase_lvgl_tick(void *arg)
{
    /* v15: LV_TICK_CUSTOM=1 (millis) -> no periodic tick timer needed */
}
void example_increase_lvgl_Loop_tick(void *arg)
{
  lv_timer_handler(); /* let the GUI do its work */
}
void Lvgl_Init(void)
{
  lv_init();
  lv_disp_draw_buf_init( &draw_buf, buf1, buf2, LVGL_BUF_LEN);

  /*Initialize the display*/
  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init( &disp_drv );
  /*Change the following line to your display resolution*/
  disp_drv.hor_res = LCD_WIDTH;
  disp_drv.ver_res = LCD_HEIGHT;
  disp_drv.flush_cb = Lvgl_Display_LCD;
  disp_drv.full_refresh = 0;                    /**< 1: Always make the whole screen redrawn*/
  disp_drv.draw_buf = &draw_buf;
  lv_disp_drv_register( &disp_drv );

  /*Initialize the (dummy) input device driver*/
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init( &indev_drv );
  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = Lvgl_Touchpad_Read;
  lv_indev_drv_register( &indev_drv );

  /* Create simple label */
  lv_obj_t *label = lv_label_create( lv_scr_act() );
  lv_label_set_text( label, "Hello Ardino and LVGL!");
  lv_obj_align( label, LV_ALIGN_CENTER, 0, 0 );

  // v15: tick comes from millis() via LV_TICK_CUSTOM; the 10 ms esp_timer was removed

}
void Lvgl_Loop(void)
{
  lv_timer_handler(); /* let the GUI do its work */
}
