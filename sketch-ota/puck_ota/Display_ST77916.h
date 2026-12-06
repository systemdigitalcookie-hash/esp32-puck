#pragma once
#include "Touch_CST816.h"

#define LCD_Backlight_PIN   5
#define PWM_Channel     1       // PWM Channel   
#define Frequency       20000   // PWM frequencyconst        
#define Resolution      10       // PWM resolution ratio     MAX:13
#define Dutyfactor      500     // PWM Dutyfactor      
#define Backlight_MAX   100

#define EXAMPLE_LCD_WIDTH                   (360)
#define EXAMPLE_LCD_HEIGHT                  (360)
#define EXAMPLE_LCD_COLOR_BITS              (16)

#define ESP_PANEL_HOST_SPI_ID_DEFAULT       (SPI2_HOST)
#define ESP_PANEL_LCD_SPI_MODE              (0)                   // 0/1/2/3, typically set to 0
#define ESP_PANEL_LCD_SPI_CLK_HZ            (80 * 1000 * 1000)    // Should be an integer divisor of 80M, typically set to 40M
#define ESP_PANEL_LCD_SPI_TRANS_QUEUE_SZ    (10)                  // Typically set to 10
#define ESP_PANEL_LCD_SPI_CMD_BITS          (32)                  // Typically set to 32
#define ESP_PANEL_LCD_SPI_PARAM_BITS        (8)                   // Typically set to 8

#define ESP_PANEL_LCD_SPI_IO_TE             (18)
#define ESP_PANEL_LCD_SPI_IO_SCK            (40)
#define ESP_PANEL_LCD_SPI_IO_DATA0          (46)
#define ESP_PANEL_LCD_SPI_IO_DATA1          (45)
#define ESP_PANEL_LCD_SPI_IO_DATA2          (42)
#define ESP_PANEL_LCD_SPI_IO_DATA3          (41)
#define ESP_PANEL_LCD_SPI_IO_CS             (21)
#define EXAMPLE_LCD_PIN_NUM_RST             (3)  

#define EXAMPLE_LCD_BK_LIGHT_ON_LEVEL       (1)
#define EXAMPLE_LCD_BK_LIGHT_OFF_LEVEL !EXAMPLE_LCD_BK_LIGHT_ON_LEVEL

// v16: one DMA transaction per LVGL strip (360x40x2 = 28800 B) instead of 15 x 2 KB chunks, so draw_bitmap() returns
// right away and LVGL renders the next strip into the other buffer while this one is on the wire.
// Must stay <= 32768 B (ESP32-S3 GPSPI max DMA transaction, 2^18 bits). esp_lcd waits for in-flight colour data
// before sending the next command, so a buffer is never rewritten while DMA still reads it (two buffers).
#define ESP_PANEL_HOST_SPI_MAX_TRANSFER_SIZE   (30 * 1024)

extern uint8_t LCD_Backlight;

void ST77916_Init();

void LCD_Init();
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend,uint16_t* color);

// backlight
void Backlight_Init();
void Set_Backlight(uint8_t Light);
// v47: perceptual brightness. pos 1..100 -> PWM duty BL_MIN_DUTY..1023 on an exponential curve (equal steps look about equal); pos 1 is just visible.
#define BL_MIN_DUTY 6
uint32_t Backlight_Duty_For(int pos);
int Backlight_Pos_For_Duty(uint32_t duty);
void Set_Backlight_Pos(int pos);
void LCD_Power(bool on);   // screen button: panel display on/off + sleep  