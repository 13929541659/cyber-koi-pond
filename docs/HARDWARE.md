# 硬件：LCDWIKI ES3C28P

| 部件 | 型号 |
| --- | --- |
| MCU | ESP32-S3，双核 240 MHz，16 MB Flash，8 MB OPI PSRAM |
| 显示 | 2.8" IPS 240×320，ILI9341V，SPI |
| 触摸 | FT6336G，I²C @ 0x38，中断 INT |
| 音频（未启用） | ES8311 @ 0x18，与触摸共用 I²C0 |

## 引脚（`main/board_config.h`）

| 信号 | GPIO | 说明 |
| --- | --- | --- |
| LCD_DC | 46 | |
| LCD_CS | 10 | |
| LCD_SCK | 12 | SPI2 |
| LCD_MOSI | 11 | |
| LCD_MISO | -1 | 不用 |
| LCD_RST | -1 | 与芯片 EN 共用，仅软复位 |
| LCD_BL | 45 | 背光，高电平点亮，LEDC 20 kHz / 8 bit |
| TOUCH_SCL | 15 | I²C0 |
| TOUCH_SDA | 16 | I²C0 |
| TOUCH_INT | 17 | |
| TOUCH_RST | 18 | |
| BOOT | 0 | 上拉，按下为低 |

## 方向与坐标

- 物理面板 240×320；本工程固定横屏 `LCD_ROTATION = 1` + `GT_LANDSCAPE = 1`，逻辑画面 **320×240**。
- MADCTL 统一再 `+0x08` 修 BGR，否则红蓝互换。
- 触摸上报的是面板原生坐标，横屏下换轴：`touchX = ry`，`touchY = (LCD_W - 1) - rx`。
- 充电线从右侧出，横屏时建议机身旋转 180° 摆放（纯外观，不影响固件）。

## 升级/替换板子

换屏只需要改三处：

1. `board_config.h` 的引脚与 `LCD_W/LCD_H`；
2. `gfx_compat.h` 里 `makePanel()` 的面板类与初始化序列（当前是 ILI9341V）；
3. `tank_layout.h` 里横屏布局常量（水面高度等按像素写死）。

换触摸控制器则改 `touch_ft6336.cpp` 的读点与坐标映射。
