// LCDWIKI ES3C28P: ESP32-S3 + 2.8" IPS 240x320 (ILI9341V) + FT6336G 电容触摸
#pragma once
#define BOARD_NAME "ES3C28P"
#define LCD_DC 46
#define LCD_CS 10
#define LCD_SCK 12
#define LCD_MOSI 11
#define LCD_MISO (-1)
#define LCD_RST (-1)          // 屏 RST 与芯片 EN 共用，只能软复位
#define LCD_BL 45             // 高电平点亮
#define LCD_IPS true
#define LCD_ROTATION 1
#define LCD_SWAP_RB 0
#define PIN_BOOT 0
#define PIN_AUX_HIGH (-1)
#define HAS_RGB_LED 0
#define PIN_RGB_LED (-1)
// 物理尺寸
#define LCD_W 240
#define LCD_H 320
#define LCD_COL_OFF 0
#define LCD_ROW_OFF 0
#ifndef BACKLIGHT_LEVEL
#define BACKLIGHT_LEVEL 255
#endif
#ifndef LCD_SPI_HZ
#define LCD_SPI_HZ 60000000UL
#endif
#ifndef GT_POKEMON_COPIES
#define GT_POKEMON_COPIES 1
#endif

// 触摸（FT6336G，与 ES8311 共用 I2C0）
#define TOUCH_SCL 15
#define TOUCH_SDA 16
#define TOUCH_INT 17
#define TOUCH_RST 18
