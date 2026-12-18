#pragma once
// 官方云接入（第一步）：WiFi 连接 + 向 api.tenclass.net 取激活码。
// 只做“联网 + 激活”，音频/协议后续再接；全程跑在独立任务里，不阻塞渲染。

#include <stdio.h>
#include <string.h>
#include <string>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "nvs_flash.h"
#include "ws_link.h"

static const char *NET_SSID = "206";
static const char *NET_PASS = "12345678";
static const char *NET_OTA_URL = "https://api.tenclass.net/xiaozhi/ota/";

static EventGroupHandle_t s_netEg = nullptr;
static const int NET_GOT_IP = BIT0;
static const int NET_FAILED = BIT1;

static char s_mac[18] = "";
static char s_uuid[37] = "";
static char s_actCode[8] = "";
static char s_wsUrl[192] = "";
static char s_wsToken[96] = "";
static bool s_actDone = false;
static bool s_netUp = false;

// ---- 回调 ----
static void net_wifi_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_netUp = false;
    printf("wifi: disconnected, retry\n");
    esp_wifi_connect();
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto *ev = (ip_event_got_ip_t *)data;
    printf("wifi: got ip " IPSTR "\n", IP2STR(&ev->ip_info.ip));
    s_netUp = true;
    xEventGroupSetBits(s_netEg, NET_GOT_IP);
  }
}

static esp_err_t net_http_event(esp_http_client_event_t *ev) {
  if (ev->event_id == HTTP_EVENT_ON_DATA && ev->user_data) {
    auto *acc = (std::string *)ev->user_data;
    acc->append((const char *)ev->data, ev->data_len);
  }
  return ESP_OK;
}

static void net_make_ids() {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(s_mac, sizeof(s_mac), "%02x:%02x:%02x:%02x:%02x:%02x",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  snprintf(s_uuid, sizeof(s_uuid),
           "%02x%02x%02x%02x-%02x%02x-4%03x-a%03x-%02x%02x%02x%02x%02x%02x",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], (int)(mac[0] & 0xFF),
           (int)(mac[1] & 0xFF), mac[2], mac[3], mac[4], mac[5], mac[0], mac[1]);
}

// 从 JSON 里抓 "key":"value"
static bool net_json_str(const std::string &js, const char *key, char *out, size_t n) {
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\":\"", key);
  size_t p = js.find(pat);
  if (p == std::string::npos) return false;
  p += strlen(pat);
  size_t e = js.find('"', p);
  if (e == std::string::npos || e <= p) return false;
  size_t len = e - p;
  if (len >= n) len = n - 1;
  memcpy(out, js.c_str() + p, len);
  out[len] = 0;
  return true;
}

static bool net_wifi_connect() {
  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  if (esp_wifi_init(&cfg) != ESP_OK) return false;
  esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &net_wifi_event, nullptr, nullptr);
  esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &net_wifi_event, nullptr, nullptr);

  wifi_config_t wc = {};
  strncpy((char *)wc.sta.ssid, NET_SSID, sizeof(wc.sta.ssid) - 1);
  strncpy((char *)wc.sta.password, NET_PASS, sizeof(wc.sta.password) - 1);
  wc.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
  wc.sta.pmf_cfg.capable = true;

  esp_wifi_set_mode(WIFI_MODE_STA);
  esp_wifi_set_config(WIFI_IF_STA, &wc);
  esp_wifi_start();
  // 省电：不唤醒时让射频休眠，减少对渲染的影响
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

  EventBits_t bits = xEventGroupWaitBits(s_netEg, NET_GOT_IP | NET_FAILED, pdFALSE, pdFALSE,
                                         pdMS_TO_TICKS(20000));
  return (bits & NET_GOT_IP) != 0;
}

static bool net_ota_activate() {
  auto app = esp_app_get_description();
  esp_chip_info_t ci;
  esp_chip_info(&ci);

  char body[768];
  snprintf(body, sizeof(body),
           "{\"version\":2,\"language\":\"zh-CN\",\"mac_address\":\"%s\",\"uuid\":\"%s\","
           "\"chip_model_name\":\"esp32s3\",\"chip_info\":{\"model\":%d,\"cores\":%d,\"revision\":%d},"
           "\"application\":{\"name\":\"%s\",\"version\":\"%s\",\"idf_version\":\"%s\"},"
           "\"board\":{\"type\":\"es3c28p-glowtank\"},\"flash_size\":16777216}",
           s_mac, s_uuid, (int)ci.model, (int)ci.cores, (int)ci.revision,
           app->project_name, app->version, app->idf_ver);

  std::string resp;
  esp_http_client_config_t cfg = {};
  cfg.url = NET_OTA_URL;
  cfg.method = HTTP_METHOD_POST;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  cfg.timeout_ms = 15000;
  cfg.event_handler = net_http_event;
  cfg.user_data = &resp;
  cfg.buffer_size = 2048;

  esp_http_client_handle_t cli = esp_http_client_init(&cfg);
  if (!cli) return false;
  esp_http_client_set_header(cli, "Activation-Version", "1");
  esp_http_client_set_header(cli, "Device-Id", s_mac);
  esp_http_client_set_header(cli, "Client-Id", s_uuid);
  esp_http_client_set_header(cli, "User-Agent", "glowtank-es3c28p/1.0.0");
  esp_http_client_set_header(cli, "Accept-Language", "zh-CN");
  esp_http_client_set_header(cli, "Content-Type", "application/json");
  esp_http_client_set_post_field(cli, body, (int)strlen(body));

  esp_err_t err = esp_http_client_perform(cli);
  int status = esp_http_client_get_status_code(cli);
  esp_http_client_cleanup(cli);

  printf("ota: err=%d status=%d len=%d\n", (int)err, status, (int)resp.size());
  if (err != ESP_OK || status != 200) {
    printf("ota: body: %.400s\n", resp.c_str());
    return false;
  }
  printf("ota: resp %.600s\n", resp.c_str());

  if (net_json_str(resp, "code", s_actCode, sizeof(s_actCode))) {
    printf("ota: activation code = %s\n", s_actCode);
  }
  // websocket 节点（激活后才有）
  size_t w = resp.find("\"websocket\"");
  if (w != std::string::npos) {
    std::string seg = resp.substr(w);
    net_json_str(seg, "url", s_wsUrl, sizeof(s_wsUrl));
    net_json_str(seg, "token", s_wsToken, sizeof(s_wsToken));
  }
  return true;
}

static void net_task(void *) {
  net_make_ids();
  printf("net: mac=%s uuid=%s\n", s_mac, s_uuid);
  gt::vuSay("正在连接网络");
  if (!net_wifi_connect()) {
    printf("net: wifi failed\n");
    gt::vuSay("网络连接失败");
    vTaskDelete(nullptr);
    return;
  }
  if (!net_ota_activate()) {
    gt::vuSay("激活失败重试中");
    vTaskDelay(pdMS_TO_TICKS(5000));
    net_ota_activate();
  }
  if (s_actCode[0]) {
    static char msg[64];
    snprintf(msg, sizeof(msg), "激活码 %s", s_actCode);
    gt::vuSay(msg);
    s_actDone = true;
  } else if (s_wsUrl[0]) {
    gt::vuSay("云连接成功");
    s_actDone = true;
  }
  if (s_wsUrl[0]) wsStart(s_wsUrl, s_wsToken, s_mac, s_uuid);   // 进 WebSocket 通道
  vTaskDelete(nullptr);
}

static void net_begin() {
  s_netEg = xEventGroupCreate();
  xTaskCreatePinnedToCore(net_task, "net", 8192, nullptr, 3, nullptr, 0);
}


