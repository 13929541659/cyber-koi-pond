#pragma once
// 音频链路（第三/四步的基础）：ES8311 codec + I2S 双工。
// 先验证硬件（喇叭放音 / 麦克风采集），再接 Opus 与云端。
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "esp_log.h"

#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"

#include "touch_ft6336.h"

#define AUD_MCLK  GPIO_NUM_4
#define AUD_BCLK  GPIO_NUM_5
#define AUD_DIN   GPIO_NUM_6      // 麦克风数据（进芯片）
#define AUD_WS    GPIO_NUM_7
#define AUD_DOUT  GPIO_NUM_8      // 喇叭数据（出芯片）
#define AUD_PA    GPIO_NUM_1      // 功放使能，低有效
#define AUD_RATE  24000

static i2s_chan_handle_t s_audTx = nullptr;
static i2s_chan_handle_t s_audRx = nullptr;
static const audio_codec_data_if_t *s_audData = nullptr;
static const audio_codec_ctrl_if_t *s_audCtrl = nullptr;
static const audio_codec_gpio_if_t *s_audGpio = nullptr;
static const audio_codec_if_t *s_audCodec = nullptr;
static esp_codec_dev_handle_t s_audDev = nullptr;
static bool s_audOk = false;
static bool audio_ready() { return s_audOk; }

static bool audio_init(int rate = AUD_RATE) {
  i2s_chan_config_t ch = {};
  ch.id = I2S_NUM_0;
  ch.role = I2S_ROLE_MASTER;
  ch.dma_desc_num = 6;
  ch.dma_frame_num = 240;
  ch.auto_clear_after_cb = true;
  if (i2s_new_channel(&ch, &s_audTx, &s_audRx) != ESP_OK) {
    printf("audio: i2s channel failed\n");
    return false;
  }
  i2s_std_config_t std = {};
  std.clk_cfg.sample_rate_hz = (uint32_t)rate;
  std.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
#if SOC_I2S_HW_VERSION_2
  std.clk_cfg.ext_clk_freq_hz = 0;
#endif
  std.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  std.slot_cfg.data_bit_width = I2S_DATA_BIT_WIDTH_16BIT;
  std.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_AUTO;
  std.slot_cfg.slot_mode = I2S_SLOT_MODE_STEREO;
  std.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
  std.slot_cfg.ws_width = I2S_DATA_BIT_WIDTH_16BIT;
  std.slot_cfg.ws_pol = false;
  std.slot_cfg.bit_shift = true;
#if SOC_I2S_HW_VERSION_2
  std.slot_cfg.left_align = true;
  std.slot_cfg.big_endian = false;
  std.slot_cfg.bit_order_lsb = false;
#endif
  std.gpio_cfg.mclk = AUD_MCLK;
  std.gpio_cfg.bclk = AUD_BCLK;
  std.gpio_cfg.ws = AUD_WS;
  std.gpio_cfg.dout = AUD_DOUT;
  std.gpio_cfg.din = AUD_DIN;
  if (i2s_channel_init_std_mode(s_audTx, &std) != ESP_OK ||
      i2s_channel_init_std_mode(s_audRx, &std) != ESP_OK) {
    printf("audio: i2s std init failed\n");
    return false;
  }
  i2s_channel_enable(s_audTx);
  i2s_channel_enable(s_audRx);

  audio_codec_i2s_cfg_t i2sCfg = {};
  i2sCfg.port = I2S_NUM_0;
  i2sCfg.rx_handle = s_audRx;
  i2sCfg.tx_handle = s_audTx;
  s_audData = audio_codec_new_i2s_data(&i2sCfg);

  audio_codec_i2c_cfg_t i2cCfg = {};
  i2cCfg.port = I2C_NUM_0;
  i2cCfg.addr = ES8311_CODEC_DEFAULT_ADDR;
  i2cCfg.bus_handle = touch_i2c_bus();
  s_audCtrl = audio_codec_new_i2c_ctrl(&i2cCfg);
  if (!s_audCtrl) { printf("audio: i2c ctrl failed\n"); return false; }

  s_audGpio = audio_codec_new_gpio();
  es8311_codec_cfg_t cf = {};
  cf.ctrl_if = s_audCtrl;
  cf.gpio_if = s_audGpio;
  cf.codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH;
  cf.pa_pin = AUD_PA;
  cf.use_mclk = true;
  cf.hw_gain.pa_voltage = 5.0;
  cf.hw_gain.codec_dac_voltage = 3.3;
  cf.pa_reverted = true;                 // PA 低有效
  s_audCodec = es8311_codec_new(&cf);
  if (!s_audCodec) { printf("audio: es8311 init failed\n"); return false; }

  esp_codec_dev_cfg_t devCfg = {};
  devCfg.dev_type = ESP_CODEC_DEV_TYPE_IN_OUT;
  devCfg.codec_if = s_audCodec;
  devCfg.data_if = s_audData;
  s_audDev = esp_codec_dev_new(&devCfg);
  if (!s_audDev) { printf("audio: dev new failed\n"); return false; }

  esp_codec_dev_sample_info_t fs = {};
  fs.bits_per_sample = 16;
  fs.channel = 1;
  fs.channel_mask = 0;
  fs.sample_rate = (uint32_t)rate;
  fs.mclk_multiple = 0;
  esp_err_t e = esp_codec_dev_open(s_audDev, &fs);
  printf("audio: open=%s\n", esp_err_to_name(e));
  if (e != ESP_OK) return false;
  esp_codec_dev_set_in_gain(s_audDev, 42.0f);
  esp_codec_dev_set_out_vol(s_audDev, 100);
  s_audOk = true;
  printf("audio: es8311 ready @%d Hz\n", rate);
  return true;
}

static int audio_read(int16_t *buf, int samples) {
  if (!s_audOk) return 0;
  return esp_codec_dev_read(s_audDev, buf, samples * (int)sizeof(int16_t));
}

static int audio_write(const int16_t *buf, int samples) {
  if (!s_audOk) return 0;
  return esp_codec_dev_write(s_audDev, (void *)buf, samples * (int)sizeof(int16_t));
}

// 上电自检音：初始化完成后响一声，确认喇叭通路
static void audio_test_task(void *) {
  vTaskDelay(pdMS_TO_TICKS(2500));
  if (!audio_init()) { printf("audio: INIT FAILED\n"); vTaskDelete(nullptr); return; }
  static int16_t tone[2400];
  for (int i = 0; i < 2400; i++)
    tone[i] = (int16_t)(5000.0 * sinf(2.f * 3.14159f * 660.f * i / (float)AUD_RATE));
  audio_write(tone, 2400);
  printf("audio: ready\n");
  vTaskDelete(nullptr);
}
static void audio_begin() {
  xTaskCreatePinnedToCore(audio_test_task, "audtest", 8192, nullptr, 3, nullptr, 0);
}


