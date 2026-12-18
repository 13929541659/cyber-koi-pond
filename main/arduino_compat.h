// 最小 Arduino 兼容层：只实现 Glowtank 用到的那些接口
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "esp_timer.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define HIGH 1
#define LOW  0
#define INPUT         GPIO_MODE_INPUT
#define OUTPUT        GPIO_MODE_OUTPUT
#define INPUT_PULLUP  GPIO_MODE_INPUT

static inline uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000ULL); }
static inline uint32_t micros() { return (uint32_t)esp_timer_get_time(); }
static inline void delay(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms ? ms : 1)); }
static inline void yield() { taskYIELD(); }

// ---------------- GPIO ----------------
static inline void pinMode(int pin, int mode) {
    if (pin < 0) return;
    gpio_config_t c = {};
    c.pin_bit_mask = 1ULL << pin;
    c.mode = (gpio_mode_t)mode;
    if (mode == GPIO_MODE_INPUT) c.pull_up_en = GPIO_PULLUP_ENABLE;   // Arduino 的 INPUT_PULLUP 语义
    gpio_config(&c);
}
static inline void digitalWrite(int pin, int v) {
    if (pin >= 0) gpio_set_level((gpio_num_t)pin, v);
}
static inline int digitalRead(int pin) {
    return pin < 0 ? HIGH : gpio_get_level((gpio_num_t)pin);
}

// ---------------- LEDC（背光） ----------------
static inline void ledcAttach(int pin, uint32_t freq, uint8_t res) {
    if (pin < 0) return;
    ledc_timer_config_t t = {};
    t.speed_mode = LEDC_LOW_SPEED_MODE;
    t.duty_resolution = (ledc_timer_bit_t)res;
    t.timer_num = LEDC_TIMER_0;
    t.freq_hz = freq;
    t.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&t);
    ledc_channel_config_t ch = {};
    ch.gpio_num = pin;
    ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ch.channel = LEDC_CHANNEL_0;
    ch.timer_sel = LEDC_TIMER_0;
    ch.duty = 0;
    ch.hpoint = 0;
    ledc_channel_config(&ch);
}
static inline void ledcWrite(int pin, uint32_t duty) {
    if (pin < 0) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}
static inline void rgbLedWrite(int, uint8_t, uint8_t, uint8_t) {}

// ---------------- Preferences（NVS） ----------------
class Preferences {
public:
    bool begin(const char *ns, bool readOnly = false) {
        if (h_) nvs_close(h_);
        return nvs_open(ns, readOnly ? NVS_READONLY : NVS_READWRITE, &h_) == ESP_OK;
    }
    bool getBool(const char *k, bool d = false) {
        uint8_t v = d;
        if (!h_ || nvs_get_u8(h_, k, &v) != ESP_OK) return d;
        return v != 0;
    }
    uint8_t getUChar(const char *k, uint8_t d = 0) {
        uint8_t v = d;
        if (!h_ || nvs_get_u8(h_, k, &v) != ESP_OK) return d;
        return v;
    }
    void putBool(const char *k, bool v) { if (h_) nvs_set_u8(h_, k, v ? 1 : 0); }
    void putUChar(const char *k, uint8_t v) { if (h_) nvs_set_u8(h_, k, v); }

private:
    nvs_handle_t h_ = 0;
};

// ---------------- Serial ----------------
struct SerialClass {
    void begin(uint32_t) {}
    operator bool() const { return true; }
    void flush() {}
    void println() { printf("\n"); }
    void println(const char *s) { printf("%s\n", s); }
    void print(const char *s) { printf("%s", s); }
    int printf(const char *fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        int n = vprintf(fmt, ap);
        va_end(ap);
        return n;
    }
};
static SerialClass Serial;

// ---------------- ESP ----------------
struct EspClass {
    uint32_t getFreeHeap() { return (uint32_t)heap_caps_get_free_size(MALLOC_CAP_8BIT); }
};
static EspClass ESP;
