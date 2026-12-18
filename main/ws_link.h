#pragma once
// 官方云语音通道：WebSocket + Opus 双向。
// 点底部字幕条 = 开始说话（上行 60ms/24k opus 帧），再点一下 = 结束并让云端回答。
// 云端 tts 的 opus 帧实时解码推喇叭，文字同步滚到字幕条。

#include <stdio.h>
#include <string.h>
#include <string>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_transport.h"
#include "esp_transport_ssl.h"
#include "esp_transport_ws.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"

#include "esp_opus_enc.h"
#include "esp_opus_dec.h"

static esp_transport_handle_t wsT = nullptr;
static char wsHost[96] = "";
static char wsPath[128] = "/xiaozhi/v1/";
static int wsPort = 443;
static bool wsUp = false;

static void *s_enc = nullptr;
static void *s_dec = nullptr;
static int s_encIn = 0, s_encOut = 0;
static bool s_speaking = false;       // 正在上行录音
static int s_sendFrames = 0;
static bool s_autoTest = false;   // 开机自检：自动录 3 秒

// ---- 连接参数解析 ----
static bool wsParseUrl(const char *url) {
  if (!url || !*url) return false;
  const char *p = url;
  if (strncmp(p, "wss://", 6) == 0) { p += 6; wsPort = 443; }
  else if (strncmp(p, "ws://", 5) == 0) { p += 5; wsPort = 80; }
  const char *slash = strchr(p, '/');
  const char *colon = strchr(p, ':');
  size_t hostLen = slash ? (size_t)(slash - p) : strlen(p);
  if (colon && (!slash || colon < slash)) { hostLen = (size_t)(colon - p); wsPort = atoi(colon + 1); }
  if (hostLen >= sizeof(wsHost)) return false;
  memcpy(wsHost, p, hostLen); wsHost[hostLen] = 0;
  if (slash) { strncpy(wsPath, slash, sizeof(wsPath) - 1); wsPath[sizeof(wsPath) - 1] = 0; }
  printf("ws: host=%s port=%d path=%s\n", wsHost, wsPort, wsPath);
  return true;
}

static int wsSendRaw(ws_transport_opcodes_t op, const char *data, int n) {
  if (!wsT) return -1;
  return esp_transport_ws_send_raw(wsT, op, data, n, 5000);
}

static int wsSendText(const char *s) {
  int n = (int)strlen(s);
  if (n > 900) n = 900;
  char tx[1024];                       // ws 会对 payload 原地掩码，必须 RAM 缓冲
  memcpy(tx, s, n);
  int r = wsSendRaw((ws_transport_opcodes_t)(WS_TRANSPORT_OPCODES_TEXT | WS_TRANSPORT_OPCODES_FIN), tx, n);
  printf("ws: >> %d/%d %s\n", r, n, s);
  return r;
}

static bool wsJsonStr(const char *js, const char *key, char *out, size_t n) {
  char pat[48];
  snprintf(pat, sizeof(pat), "\"%s\":\"", key);
  const char *p = strstr(js, pat);
  if (!p) return false;
  p += strlen(pat);
  size_t k = 0;
  while (*p && *p != '"' && k + 1 < n) {
    if (*p == '\\' && p[1]) { p++; if (*p == 'n') { out[k++] = ' '; p++; continue; } }
    out[k++] = *p++;
  }
  out[k] = 0;
  return k > 0;
}

// ---- 字幕滚动 ----
static char wsRoll[220];
static int wsRollN = 0;
static void wsRollReset() { wsRollN = 0; wsRoll[0] = 0; }
static void wsRollAppend(const char *s) {
  int need = (int)strlen(s);
  if (need <= 0) return;
  if (wsRollN > 0 && wsRollN < (int)sizeof(wsRoll) - 2) wsRoll[wsRollN++] = ' ';
  if (wsRollN + need > (int)sizeof(wsRoll) - 2) {
    int drop = wsRollN + need - ((int)sizeof(wsRoll) - 2);
    if (drop > wsRollN) drop = wsRollN;
    while (drop < wsRollN && ((unsigned char)wsRoll[drop] & 0xC0) == 0x80) drop++;
    memmove(wsRoll, wsRoll + drop, wsRollN - drop);
    wsRollN -= drop;
  }
  if (wsRollN + need > (int)sizeof(wsRoll) - 2) need = (int)sizeof(wsRoll) - 2 - wsRollN;
  memcpy(wsRoll + wsRollN, s, need);
  wsRollN += need;
  wsRoll[wsRollN] = 0;
}

// ---- 云端 tts 音频 ----
static void wsPlayOpus(const uint8_t *data, int len) {
  if (!s_dec || len <= 0) return;
  static int16_t pcm[4096];
  esp_audio_dec_in_raw_t raw = {};
  raw.buffer = (uint8_t *)data;
  raw.len = (uint32_t)len;
  esp_audio_dec_out_frame_t out = {};
  out.buffer = (uint8_t *)pcm;
  out.len = sizeof(pcm);
  while (raw.len > 0) {
    esp_audio_err_t e = esp_opus_dec_decode(s_dec, &raw, &out, nullptr);
    if (e != ESP_AUDIO_ERR_OK || out.decoded_size == 0) break;
    audio_write(pcm, (int)(out.decoded_size / 2));
    if (raw.consumed == 0) break;
  }
}

static void wsHandleJson(const char *js) {
  printf("ws: << %s\n", js);
  char text[200];
  if (strstr(js, "\"type\":\"stt\"")) {
    if (wsJsonStr(js, "text", text, sizeof(text)) && text[0]) {
      static char m[224];
      snprintf(m, sizeof(m), "听到 %s", text);
      gt::vuSay(m);
    }
  } else if (strstr(js, "\"type\":\"tts\"")) {
    if (strstr(js, "\"state\":\"start\"")) {
      wsRollReset();
      s_speaking = false;                 // 云端开口，停止上行
    } else if (strstr(js, "\"state\":\"sentence_start\"") && wsJsonStr(js, "text", text, sizeof(text))) {
      wsRollAppend(text);
      gt::vuSay(wsRoll);
    } else if (strstr(js, "\"state\":\"stop\"")) {
      printf("ws: tts done\n");
    }
  }
}

// ---- 麦克风上行 ----
static void wsStartTalk() {
  if (s_speaking || !s_enc) return;
  s_speaking = true;
  s_sendFrames = 0;
  gt::vuListen();
  wsSendText("{\"session_id\":\"\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"manual\"}");
}
static void wsStopTalk() {
  if (!s_speaking) return;
  s_speaking = false;
  wsSendText("{\"session_id\":\"\",\"type\":\"listen\",\"state\":\"stop\"}");
}
static void wsToggleTalk() {
  if (s_speaking) wsStopTalk(); else wsStartTalk();
}

static void wsPumpMic() {
  static int16_t pcm[2048];
  if (audio_read(pcm, s_encIn / 2) != 0) return;
  static uint8_t enc[2048];
  esp_audio_enc_in_frame_t in = {};
  in.buffer = (uint8_t *)pcm;
  in.len = (uint32_t)s_encIn;
  esp_audio_enc_out_frame_t out = {};
  out.buffer = enc;
  out.len = sizeof(enc);
  esp_audio_err_t ee = esp_opus_enc_process(s_enc, &in, &out);
  if (ee != ESP_AUDIO_ERR_OK || out.encoded_bytes == 0) return;
  wsSendRaw((ws_transport_opcodes_t)(WS_TRANSPORT_OPCODES_BINARY | WS_TRANSPORT_OPCODES_FIN), (const char *)enc, (int)out.encoded_bytes);
  if (++s_sendFrames >= 200) wsStopTalk();     // 12 秒上限，防止忘了停
}

// ---- 主循环 ----
static void wsSession(const char *url, const char *token, const char *mac, const char *uuid) {
  if (!wsParseUrl(url)) return;

  for (int i = 0; i < 150 && !audio_ready(); i++) vTaskDelay(pdMS_TO_TICKS(100));   // 等 codec 起来

  esp_opus_enc_config_t ec = ESP_OPUS_ENC_CONFIG_DEFAULT();
  ec.sample_rate = AUD_RATE;
  ec.channel = 1;
  ec.bits_per_sample = 16;
  ec.bitrate = 48000;
  ec.frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS;
  ec.application_mode = ESP_OPUS_ENC_APPLICATION_VOIP;
  ec.complexity = 0;
  if (esp_opus_enc_open(&ec, sizeof(ec), &s_enc) == ESP_AUDIO_ERR_OK) {
    esp_opus_enc_get_frame_size(s_enc, &s_encIn, &s_encOut);
    printf("ws: opus enc in=%d out=%d\n", s_encIn, s_encOut);
  } else {
    printf("ws: opus enc open failed\n");
    s_enc = nullptr;
  }
  esp_opus_dec_cfg_t dc = ESP_OPUS_DEC_CONFIG_DEFAULT();
  dc.sample_rate = AUD_RATE;
  dc.channel = 1;
  dc.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_60_MS;
  dc.self_delimited = false;
  if (esp_opus_dec_open(&dc, sizeof(dc), &s_dec) != ESP_AUDIO_ERR_OK) {
    printf("ws: opus dec open failed\n");
    s_dec = nullptr;
  }

  esp_transport_handle_t ssl = esp_transport_ssl_init();
  esp_transport_ssl_crt_bundle_attach(ssl, esp_crt_bundle_attach);
  esp_transport_ssl_set_common_name(ssl, wsHost);
  wsT = esp_transport_ws_init(ssl);
  if (!wsT) { printf("ws: init failed\n"); return; }
  esp_transport_ws_set_path(wsT, wsPath);
  char hdr[512];
  snprintf(hdr, sizeof(hdr),
           "Authorization: Bearer %s\r\nProtocol-Version: 1\r\nDevice-Id: %s\r\nClient-Id: %s\r\n",
           token ? token : "", mac ? mac : "", uuid ? uuid : "");
  esp_transport_ws_set_headers(wsT, hdr);
  esp_transport_ws_set_user_agent(wsT, "glowtank-es3c28p/1.0.0");

  int up = esp_transport_connect(wsT, wsHost, wsPort, 15000);
  printf("ws: connect=%d status=%d\n", up, esp_transport_ws_get_upgrade_request_status(wsT));
  if (up < 0) { printf("ws: connect failed\n"); return; }
  wsUp = true;
  gt::vuSay("点底边跟我说话");

  wsSendText("{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\","
             "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":24000,\"channels\":1,\"frame_duration\":60}}");


  static char buf[8192];
  std::string acc;
  while (wsUp) {
    if (s_speaking) wsPumpMic();

    int r = esp_transport_read(wsT, buf, (int)sizeof(buf) - 1, s_speaking ? 5 : 30);
    if (r <= 0) continue;
    ws_transport_opcodes_t op = esp_transport_ws_get_read_opcode(wsT);
    if (op == WS_TRANSPORT_OPCODES_PING) continue;
    if (op == WS_TRANSPORT_OPCODES_BINARY) { wsPlayOpus((const uint8_t *)buf, r); continue; }
    if (op != WS_TRANSPORT_OPCODES_TEXT) continue;
    buf[r] = 0;
    acc.append(buf, r);
    if (acc.find('{') != std::string::npos && acc.find('}') != std::string::npos) {
      wsHandleJson(acc.c_str());
      acc.clear();
    }
    if (acc.size() > 4000) acc.clear();
  }
}

struct WsArgs { char url[192], tok[128], mac[20], uuid[40]; };

static void wsTask(void *arg) {
  WsArgs *a = (WsArgs *)arg;
  wsSession(a->url, a->tok, a->mac, a->uuid);
  vTaskDelete(nullptr);
}

static void wsStart(const char *url, const char *tok, const char *mac, const char *uuid) {
  if (!url || !*url) { printf("ws: no url\n"); return; }
  WsArgs *a = (WsArgs *)malloc(sizeof(WsArgs));
  if (!a) { printf("ws: no mem\n"); return; }
  snprintf(a->url, sizeof(a->url), "%s", url);
  snprintf(a->tok, sizeof(a->tok), "%s", tok ? tok : "");
  snprintf(a->mac, sizeof(a->mac), "%s", mac ? mac : "");
  snprintf(a->uuid, sizeof(a->uuid), "%s", uuid ? uuid : "");
  // opus 编码要吃掉 20KB 以上栈，内部 RAM 给不出，栈放 PSRAM
  static StaticTask_t wsTcb;
  static StackType_t *wsStack = nullptr;
  if (!wsStack) wsStack = (StackType_t *)heap_caps_malloc(40960, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  printf("ws: int_free=%u ps_free=%u\n",
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  TaskHandle_t h = nullptr;
  if (wsStack) h = xTaskCreateStaticPinnedToCore(wsTask, "ws", 40960, a, 4, wsStack, &wsTcb, 0);
  printf("ws: task create=%d\n", h ? 1 : 0);
}










