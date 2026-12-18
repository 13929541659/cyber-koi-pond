#include "touch_ft6336.h"

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define TOUCH_SCL   15
#define TOUCH_SDA   16
#define TOUCH_INT   17
#define TOUCH_RST   18
#define TOUCH_ADDR  0x38

static const char *TAG = "FT6336";
static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_dev = NULL;

void touch_init(void) {
    gpio_config_t rst = {};
    rst.mode = GPIO_MODE_OUTPUT;
    rst.pin_bit_mask = 1ULL << TOUCH_RST;
    gpio_config(&rst);
    gpio_set_level((gpio_num_t)TOUCH_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level((gpio_num_t)TOUCH_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = (gpio_num_t)TOUCH_SDA;
    bus_cfg.scl_io_num = (gpio_num_t)TOUCH_SCL;
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;

    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2c bus init failed: %s", esp_err_to_name(err));
        return;
    }

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = TOUCH_ADDR;
    dev_cfg.scl_speed_hz = 400000;
    err = i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "add device failed: %s", esp_err_to_name(err));
        s_dev = NULL;
        return;
    }

    // 探测一下
    err = i2c_master_probe(s_bus, TOUCH_ADDR, 100);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "FT6336G found at 0x%02X", TOUCH_ADDR);
    } else {
        ESP_LOGW(TAG, "FT6336G not responding (%s)，仍继续运行", esp_err_to_name(err));
    }
}

bool touch_touched(int *x, int *y) {
    if (!s_dev) return false;

    uint8_t reg = 0x02;
    uint8_t status = 0;
    if (i2c_master_transmit_receive(s_dev, &reg, 1, &status, 1, 50) != ESP_OK) return false;

    int points = status & 0x0F;
    if (points == 0) return false;

    reg = 0x03;
    uint8_t buf[4] = {0};
    if (i2c_master_transmit_receive(s_dev, &reg, 1, buf, 4, 50) != ESP_OK) return false;

    if (x) *x = ((buf[0] & 0x0F) << 8) | buf[1];
    if (y) *y = ((buf[2] & 0x0F) << 8) | buf[3];
    return true;
}

i2c_master_bus_handle_t touch_i2c_bus(void) { return s_bus; }

