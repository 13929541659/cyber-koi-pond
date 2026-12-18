/* Glowtank — 移植到 LCDWIKI ES3C28P (ESP32-S3 / 2.8" ILI9341 240x320 / FT6336G 触摸)
   原项目: Sparkadium/Digital-Aquarium (Waveshare ESP32-C6-LCD-1.47)

   触摸手势：
     点一下 ............ 撒鱼食
     按住 0.55 s ....... 沉底藻片
     按住 2 s 后松开 ... 换场景（Koi Pond/Realistic/Fantasy/Comb Jellies/Abyss/Pokemon）
     BOOT 键 .......... 同触摸（点/长按/超长按）
*/
#include "esp_cache.h"
#include "arduino_compat.h"
#include "gfx_compat.h"
#include "board_config.h"
#include "touch_ft6336.h"

// 画面开关必须在包含 tank.h 之前定义
#define GT_BLOOM 0
#define GT_TRAILS 0
// 帧缓冲放 PSRAM（片内 DRAM 只有 512KB，装不下 150KB 帧缓冲 + 各种静态表）
#define GT_FB_ALLOC(n) heap_caps_aligned_alloc(64, (n), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define FRAME_MIN_MS 0
#define STATS_ON_SCREEN_S 0
#define LCD_FAST_PUSH 1
#define TANK_LIGHT 3            // 0 白天 / 1 黄昏 / 2 夜光 / 3 昼夜循环
#define GT_LANDSCAPE 1          // 1 = 横屏 320x240（充电线从侧面走）
#define GLOW_XZ 0               // 0 = 纯鱼缸（不编 WiFi/语音/字库）；1 = 融合小智

#include "tank.h"
#if GLOW_XZ
#include "audio_link.h"
#include "net_link.h"
#endif
#include "boot_gesture.h"

Arduino_DataBus *bus = nullptr;
Arduino_TFT *gfx = nullptr;
Preferences prefs;

static void doFeed(float x) { gt::feed(x); }
static void doWafer(float x) { gt::dropWafer(x); }

static void nextTank() {
    gt::setTheme(gt::theme + 1);
    gt::setLight(gt::themeLight(gt::theme, TANK_LIGHT));
    gt::step(0);
    gt::showLabel(gt::themeName(gt::theme));
    prefs.putUChar("theme2", (uint8_t)gt::theme);
    printf("tank: %s\n", gt::themeName(gt::theme));
}

static Arduino_TFT *makePanel() {
    return new Arduino_ST7789(bus, LCD_RST, LCD_ROTATION, LCD_IPS, LCD_W, LCD_H,
                              LCD_COL_OFF, LCD_ROW_OFF, LCD_COL_OFF, LCD_ROW_OFF);
}

// ---------------------------------------------------------------- 手势
static BootGesture boot;
static BootGesture touchGest;
static bool touchWasDown = false;
static int touchX = 0, touchY = 0;

static void handleEvent(BootGesture::Event e) {
    switch (e) {
        case BootGesture::FEED: doFeed(-1.f); break;
        case BootGesture::WAFER: doWafer(-1.f); break;
        case BootGesture::MODE_READY: break;
        case BootGesture::NEXT_MODE: nextTank(); break;
        case BootGesture::ROTATE: break;   // 本移植为竖屏专用，不做横竖切换
        default: break;
    }
}

// ------- 背光两档：点两下切换（BOOT 键或触摸都行）
static uint8_t blLevel = 0;                       // 0=亮 1=暗
static const uint8_t BL_LEVELS[2] = { 255, 45 };
static void blSet(uint8_t lv) {
    blLevel = lv & 1;
    ledcWrite(LCD_BL, BL_LEVELS[blLevel]);
}
// 单击延迟 380ms 才喂食；这期间来了第二下，就改成切亮度，不喂。
static bool tapPending = false;
static uint32_t tapAt = 0;
static int tapX = 0;
static void tapFlush(uint32_t now) {
    if (tapPending && (uint32_t)(now - tapAt) > 380) { tapPending = false; doFeed((float)tapX); }
}
static void tapHit(uint32_t now, int x) {
    if (tapPending && (uint32_t)(now - tapAt) <= 380) {
        tapPending = false;
        blSet(blLevel ^ 1);
        printf("brightness -> %d\n", (int)BL_LEVELS[blLevel]);
        return;
    }
    tapPending = true; tapAt = now; tapX = x;
}

static void serviceInput(uint32_t now) {
    // BOOT 键
    BootGesture::Event be = boot.update(digitalRead(PIN_BOOT) == LOW, now);
    if (be == BootGesture::FEED) tapHit(now, gt::W / 2);   // BOOT 键也走双击判定
    else handleEvent(be);

    // 触摸：FT6336 报的是面板原生坐标（240 宽 x 320 高），
    // 横屏 MADCTL=0x60（MV|MX）下要换轴并把 y 翻过来
    int rx = 0, ry = 0;
    bool down = touch_touched(&rx, &ry);
    if (down) {
        touchX = ry;                        // 0..319 -> 屏 x
        touchY = (LCD_W - 1) - rx;          // 0..239 -> 屏 y
    }
    BootGesture::Event e = touchGest.update(down, now);
    if (e == BootGesture::FEED) {
#if GLOW_XZ
        if (touchY > gt::H - 46) { wsToggleTalk(); }   // 点底边＝叫小智
        else tapHit(now, touchX);
#else
        tapHit(now, touchX);
#endif
    } else if (e == BootGesture::WAFER) {
        doWafer((float)touchX);
    } else if (e != BootGesture::NONE && e != BootGesture::MODE_READY) {
        handleEvent(e);
    }
    touchWasDown = down;
    tapFlush(now);
}

// ------------------------------------------------- 双缓冲 + 副核推屏
// 渲染写 A 时，副核把 B 通过 SPI DMA 推给屏，两者重叠。
static uint16_t *fbBuf[2] = {nullptr, nullptr};
static int curBuf = 0;
static volatile uint16_t *pushBuf = nullptr;
static volatile int pushIdx = 0;
static SemaphoreHandle_t semPushReq = nullptr;
static SemaphoreHandle_t semPushDone[2] = {nullptr, nullptr};

static void swapBuf(uint16_t *p) {
    for (int i = 0; i < LCD_W * LCD_H / 2; i++) {
        uint32_t v; memcpy(&v, p + 2 * i, sizeof(v));
        v = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);   // 面板要大端
        memcpy(p + 2 * i, &v, sizeof(v));
    }
}

static void pushTask(void *) {
    for (;;) {
        if (xSemaphoreTake(semPushReq, portMAX_DELAY) != pdTRUE) continue;
        uint16_t *b = (uint16_t *)pushBuf;
        int idx = pushIdx;
        swapBuf(b);
        // 关键：DMA 直接读 PSRAM，必须先把 cache 里的脏行写回，否则读到新旧混杂的数据（横条闪烁）
        esp_err_t rc = esp_cache_msync((void *)b, (size_t)LCD_W * LCD_H * 2,
                        ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_INVALIDATE);
        if (rc != ESP_OK) printf("msync failed: %d\n", (int)rc);
        gfx->startWrite();
        gfx->writeAddrWindow(0, 0, gt::W, gt::H);
        bus->writeBytes((uint8_t *)b, (uint32_t)LCD_W * LCD_H * 2);
        gfx->endWrite();
        xSemaphoreGive(semPushDone[idx]);
    }
}

// ---------------------------------------------------------------- setup / loop
static void setup() {
    Serial.println("\nGlowtank (ES3C28P) starting");

    pinMode(PIN_BOOT, INPUT_PULLUP);
    boot.begin(digitalRead(PIN_BOOT) == LOW, millis());
    touchGest.begin(false, millis());

    // 背光先关，初始化完成再点
    pinMode(LCD_BL, OUTPUT);
    digitalWrite(LCD_BL, LOW);

    bus = new Arduino_HWSPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI, LCD_MISO);
    gfx = makePanel();
    if (!gfx->begin(LCD_SPI_HZ)) { printf("Display init failed\n"); while (true) delay(100); }
    gfx->setRotation(LCD_ROTATION);
    gfx->fillScreen(0);

    ledcAttach(LCD_BL, 20000, 8);
    ledcWrite(LCD_BL, BACKLIGHT_LEVEL);

    touch_init();

    { esp_err_t e = nvs_flash_init(); if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); } }
    prefs.begin("glowtank", false);
    uint32_t t0 = millis();
    gt::init(esp_random(), GT_LANDSCAPE);
    gfx->setRotation(GT_LANDSCAPE ? 1 : LCD_ROTATION);
    gt::dayLight = gt::lightMode == 0 ? 1.f : gt::lightMode == 1 ? 0.55f : gt::lightMode == 2 ? 0.2f : 0.8f;
    gt::theme = prefs.getUChar("theme2", (uint8_t)gt::POND) % gt::THEME_COUNT;
    gt::setLight(gt::themeLight(gt::theme, TANK_LIGHT));
    gt::restart();
    printf("\nGlowtank on %s - init %lu ms, free heap %lu bytes, %d fish, %d plant segments, backdrop %s\n",
           BOARD_NAME, (unsigned long)(millis() - t0), (unsigned long)ESP.getFreeHeap(), gt::population(),
           (int)gt::segTotal, gt::bgS ? "cached" : "drawn per frame");
    printf("tank: %s | panel %dx%d | touch %s\n", gt::themeName(gt::theme), gt::W, gt::H,
           touchWasDown ? "?" : "ready");

    // 带宽基准：连续整屏推送 20 次
    {
        uint32_t bt = micros();
        const int N = 20;
        for (int i = 0; i < N; i++) {
            gfx->startWrite();
            gfx->writeAddrWindow(0, 0, gt::W, gt::H);
            bus->writeBytes((uint8_t *)gt::fb, (uint32_t)LCD_W * LCD_H * 2);
            gfx->endWrite();
        }
        float perMs = (micros() - bt) / 1000.f / N;
        printf("push bench: %.2f ms/frame, %.1f MB/s @ %u MHz\n", (double)perMs,
               (double)((LCD_W * LCD_H * 2) / (perMs * 1000.f)), (unsigned)(LCD_SPI_HZ / 1000000));
    }

    // 第二块帧缓冲（双缓冲，推屏与渲染并行）
    const size_t fbBytes = (size_t)LCD_W * LCD_H * 2;
    fbBuf[0] = gt::fb;
    fbBuf[1] = (uint16_t *)heap_caps_aligned_alloc(64, fbBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!fbBuf[1]) {
        printf("WARN: no second framebuffer, single-buffer mode\n");
    } else {
        memset(fbBuf[1], 0, fbBytes);
        semPushReq = xSemaphoreCreateBinary();
        for (int k = 0; k < 2; k++) {
            semPushDone[k] = xSemaphoreCreateBinary();
            xSemaphoreGive(semPushDone[k]);
        }
        xTaskCreatePinnedToCore(pushTask, "push", 4096, nullptr, 6, nullptr, 1);
        printf("double-buffer on, push task on core 1 (free heap %lu)\n", (unsigned long)ESP.getFreeHeap());
    }
#if GLOW_XZ
    gt::vuSay(gt::VU_WELCOME);
    audio_begin();   // 开机欢迎：XIAO XIE XIAO XIE
    net_begin();   // 官方云：连 WiFi 取激活码（后台任务）
#endif
}

static uint32_t lastMs = 0, statAt = 0;
static uint32_t stageUs[8]; static uint32_t inputUs;
static uint32_t frames = 0;
static uint32_t worstFrameUs = 0, overBudgetFrames = 0;

static void loop() {
    uint32_t now = millis();
    if (!statAt) statAt = now;
#if FRAME_MIN_MS
    if (now - lastMs < FRAME_MIN_MS) { delay(1); return; }
#endif
    uint32_t dt = lastMs ? now - lastMs : 33;
    lastMs = now;

    const uint32_t frameStartUs = micros();
    uint32_t ia = micros();
    serviceInput(now);
    uint32_t iUs = micros() - ia;

    // 等当前这块缓冲区上一次的推送完成，才能覆盖写
    if (semPushDone[curBuf]) xSemaphoreTake(semPushDone[curBuf], portMAX_DELAY);
    gt::fbSet(fbBuf[curBuf]);

    uint32_t a = micros();
    gt::step(dt);
    gt::prepBase(); gt::basePrepared = true;
    gt::prepCaustics();
    uint32_t b = micros();
    gt::renderBase();   uint32_t c = micros();
    gt::renderMid();    uint32_t d = micros();
    gt::renderGlow();   uint32_t e = micros();
    gt::renderBloom();  uint32_t f = micros();
    gt::renderFront();  uint32_t g = micros();

    // 交棒给副核推送，主核立即开始渲染下一帧
    uint32_t h = micros();
    pushBuf = fbBuf[curBuf];
    pushIdx = curBuf;
    xSemaphoreGive(semPushReq);
    curBuf ^= 1;
    uint32_t i = micros();

    stageUs[0] += b - a; stageUs[1] += c - b; stageUs[2] += d - c; stageUs[3] += e - d;
    inputUs += iUs; stageUs[4] += f - e; stageUs[5] += g - f; stageUs[6] += h - g; stageUs[7] += i - h;
    const uint32_t frameUs = micros() - frameStartUs;
    if (frameUs > worstFrameUs) worstFrameUs = frameUs;
    if (frameUs > 33333) overBudgetFrames++;
    frames++;

    uint32_t statsNow = millis();
    if (statsNow - statAt >= 2000) {
        float n = frames ? (float)frames : 1.f;
        float fps = frames * 1000.f / (statsNow - statAt);
        float ms[8];
        for (int k = 0; k < 8; k++) ms[k] = stageUs[k] / n / 1000.f;
        printf("fps %.1f | ms: sim %.1f  base %.1f  mid %.1f  glow %.1f  blm %.1f  front %.1f  post %.1f  in %.1f\n",
               (double)fps, (double)ms[0], (double)ms[1], (double)ms[2], (double)ms[3], (double)ms[4],
               (double)ms[5], (double)ms[6], (double)(inputUs / n / 1000.f));
        printf("%s | %s %dx%d | %d creatures | worst %.1f ms | >33.3ms %lu/%lu | heap %lu\n",
               gt::themeName(gt::theme), gt::landscape ? "landscape" : "portrait", gt::W, gt::H,
               gt::population(), (double)(worstFrameUs * .001f), (unsigned long)overBudgetFrames,
               (unsigned long)frames, (unsigned long)ESP.getFreeHeap());
        memset(stageUs, 0, sizeof(stageUs)); frames = 0; statAt = statsNow;
        worstFrameUs = 0; overBudgetFrames = 0;
    }
}

extern "C" void app_main(void) {
    setup();
    while (true) loop();
}
