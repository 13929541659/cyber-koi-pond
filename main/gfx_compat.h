// Arduino_GFX 兼容层：把 Glowtank 用到的 8 个总线调用映射到 ESP-IDF 的 esp_lcd
#pragma once
#include <stdint.h>
#include <string.h>
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "board_config.h"

namespace lcd {

static const char *TAG = "LCD";
static esp_lcd_panel_io_handle_t s_io = nullptr;
static int s_w = LCD_W, s_h = LCD_H;

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t data[15];
} init_cmd_t;

// ILI9341V 厂家初始化序列（与 ES3C28P 小智固件验证过的一致）
static const init_cmd_t INIT_CMDS[] = {
    {0xCF, 3, {0x00, 0xC1, 0x30}},
    {0xED, 4, {0x64, 0x03, 0x12, 0x81}},
    {0xE8, 3, {0x85, 0x00, 0x78}},
    {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}},
    {0xF7, 1, {0x20}},
    {0xEA, 2, {0x00, 0x00}},
    {0xC0, 1, {0x13}},
    {0xC1, 1, {0x13}},
    {0xC5, 2, {0x22, 0x35}},
    {0xC7, 1, {0xBD}},
    {0x36, 1, {0x00}},
    {0xB6, 2, {0x0A, 0xA2}},
    {0x3A, 1, {0x55}},
    {0xF6, 2, {0x01, 0x30}},
    {0xB1, 2, {0x00, 0x1B}},
    {0xF2, 1, {0x00}},
    {0x26, 1, {0x01}},
    {0xE0, 15, {0x0F, 0x35, 0x31, 0x0B, 0x0E, 0x06, 0x49, 0xA7, 0x33, 0x07, 0x0F, 0x03, 0x0C, 0x0A, 0x00}},
    {0xE1, 15, {0x00, 0x0A, 0x0F, 0x04, 0x11, 0x08, 0x36, 0x58, 0x4D, 0x07, 0x10, 0x0C, 0x32, 0x34, 0x0F}},
};

static inline void cmd(uint8_t c, const uint8_t *d = nullptr, size_t n = 0) {
    esp_lcd_panel_io_tx_param(s_io, c, n ? d : nullptr, n);
}

static bool begin(uint32_t hz) {
    spi_bus_config_t buscfg = {};
    buscfg.sclk_io_num = (gpio_num_t)LCD_SCK;
    buscfg.mosi_io_num = (gpio_num_t)LCD_MOSI;
    buscfg.miso_io_num = GPIO_NUM_NC;
    buscfg.quadwp_io_num = -1;
    buscfg.quadhd_io_num = -1;
    buscfg.max_transfer_sz = LCD_W * LCD_H * 2 + 64;
    if (spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO) != ESP_OK) {
        ESP_LOGE(TAG, "spi bus init failed");
        return false;
    }

    esp_lcd_panel_io_spi_config_t io = {};
    io.cs_gpio_num = (gpio_num_t)LCD_CS;
    io.dc_gpio_num = (gpio_num_t)LCD_DC;
    io.spi_mode = 0;
    io.pclk_hz = hz;
    io.trans_queue_depth = 10;
    io.lcd_cmd_bits = 8;
    io.lcd_param_bits = 8;
    io.flags.psram_dma_direct = 1;   // 帧缓冲在 PSRAM，整屏一次 DMA
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &s_io) != ESP_OK) {
        ESP_LOGE(TAG, "panel io init failed");
        return false;
    }

    cmd(0x01);                       // 软复位（RST 与 EN 共用不能拉）
    vTaskDelay(pdMS_TO_TICKS(120));
    for (size_t i = 0; i < sizeof(INIT_CMDS) / sizeof(INIT_CMDS[0]); i++)
        cmd(INIT_CMDS[i].cmd, INIT_CMDS[i].data, INIT_CMDS[i].len);
    cmd(0x11);                       // Sleep Out
    vTaskDelay(pdMS_TO_TICKS(120));
    cmd(0x21);                       // 反色（本屏必须）
    cmd(0x29);                       // Display ON
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "ILI9341V %dx%d ready (%u MHz, invert on)", s_w, s_h, (unsigned)(hz / 1000000));
    return true;
}

static void setRotation(uint8_t r) {
    uint8_t madctl = 0x00;
    switch (r & 3) {
        case 0: madctl = 0x08; s_w = LCD_W; s_h = LCD_H; break;   // +0x08: BGR，用来抵消面板的 R/B 反序
        case 1: madctl = 0x68; s_w = LCD_H; s_h = LCD_W; break;
        case 2: madctl = 0xC8; s_w = LCD_W; s_h = LCD_H; break;
        case 3: madctl = 0xA8; s_w = LCD_H; s_h = LCD_W; break;
    }
    cmd(0x36, &madctl, 1);
}

static void setWindow(int x, int y, int w, int h) {
    uint8_t caset[4] = {(uint8_t)(x >> 8), (uint8_t)(x & 0xFF),
                        (uint8_t)((x + w - 1) >> 8), (uint8_t)((x + w - 1) & 0xFF)};
    uint8_t raset[4] = {(uint8_t)(y >> 8), (uint8_t)(y & 0xFF),
                        (uint8_t)((y + h - 1) >> 8), (uint8_t)((y + h - 1) & 0xFF)};
    cmd(0x2A, caset, 4);   // tx_param 会先把在途的 DMA 收完，所以复用缓冲是安全的
    cmd(0x2B, raset, 4);
}

// 整帧数据：调用方已经做过字节交换，这里直接原样发
static void writeBytes(const uint8_t *p, uint32_t n) {
    esp_lcd_panel_io_tx_color(s_io, 0x2C, p, n);
}

// 等这一帧真的发完（NOP 命令会排空队列）
static void drain() {
    cmd(0x00);
}

static void fillScreen(uint16_t c) {
    enum { ROWS = 16 };
    static uint16_t band[LCD_W * ROWS];
    for (int i = 0; i < LCD_W * ROWS; i++) band[i] = (uint16_t)((c >> 8) | (c << 8));
    for (int y = 0; y < s_h; y += ROWS) {
        int bh = (s_h - y) < ROWS ? (s_h - y) : ROWS;
        setWindow(0, y, s_w, bh);
        esp_lcd_panel_io_tx_color(s_io, 0x2C, band, (size_t)s_w * bh * 2);
    }
    drain();
}

static inline int width() { return s_w; }
static inline int height() { return s_h; }

}  // namespace lcd

// ---- Arduino_GFX 的类名空壳，只为让原始代码编译通过 ----
class Arduino_DataBus {
public:
    virtual ~Arduino_DataBus() {}
    virtual void writeBytes(uint8_t *, uint32_t) {}
    virtual void writePixels(uint16_t *, uint32_t) {}
};

class Arduino_TFT {
public:
    virtual ~Arduino_TFT() {}
    virtual bool begin(uint32_t hz) { return lcd::begin(hz); }
    void setRotation(uint8_t r) { lcd::setRotation(r); }
    void fillScreen(uint16_t c) { lcd::fillScreen(c); }
    void startWrite() {}
    void endWrite() { lcd::drain(); }
    void writeAddrWindow(int x, int y, int w, int h) { lcd::setWindow(x, y, w, h); }
    int width() { return lcd::width(); }
    int height() { return lcd::height(); }
};

class Arduino_HWSPI : public Arduino_DataBus {
public:
    Arduino_HWSPI(int dc, int cs, int sck, int mosi, int miso) {
        (void)dc; (void)cs; (void)sck; (void)mosi; (void)miso;
    }
    void writeBytes(uint8_t *p, uint32_t n) override { lcd::writeBytes(p, n); }
    void writePixels(uint16_t *p, uint32_t n) override { lcd::writeBytes((uint8_t *)p, n * 2); }
};

class Arduino_ST7789 : public Arduino_TFT {
public:
    Arduino_ST7789(Arduino_DataBus *bus, int rst, uint8_t rot, bool ips,
                   int w, int h, int co1, int ro1, int co2, int ro2) {
        (void)bus; (void)rst; (void)ips; (void)w; (void)h;
        (void)co1; (void)ro1; (void)co2; (void)ro2;
        rot_ = rot;
    }
    bool begin(uint32_t hz) override {
        if (!lcd::begin(hz)) return false;
        lcd::setRotation(rot_);
        return true;
    }

private:
    uint8_t rot_ = 0;
};
