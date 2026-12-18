#pragma once
// 小智语音的“字幕层”：贴底一行白字（中文 16px 点阵 + ASCII），不抢屏幕所有权。
// 真接上 ASR/TTS 之后，只需要把识别/回复文本喂给 vuSay()，这里不用改。
#include "cn_font.h"

static int vuState = 0;           // 0 idle / 1 listen / 2 think / 3 speak
static float vuT = 0.f;
static char vuText[128] = "";
static int vuChars = 0;           // 已吐出的“字”数（按码点，不是字节）
static const float VU_CPS = 14.f; // 打字机速度：字/秒
static float vuLevel = 0.f;       // 0..1，TTS 播放时由音频回调写入
static int vuDemo = 0;

static const char *VU_WELCOME = "\xe5\xb0\x8f\xe8\x9f\xb9\xe5\xb0\x8f\xe8\x9f\xb9";  // 小蟹小蟹
static const char *VU_DEMO[] = {
    "\xe6\x88\x91\xe5\x9c\xa8\xe5\x90\xac",                                          // 我在听
    "\xe8\xae\xa9\xe6\x88\x91\xe6\x83\xb3\xe6\x83\xb3",                              // 让我想想
    "\xe4\xbb\x8a\xe5\xa4\xa9\xe7\x9a\x84\xe9\xb1\xbc\xe5\xbe\x88\xe6\xb4\xbb\xe6\xb3\xbc",  // 今天的鱼很活泼
    "\xe8\x9e\x83\xe4\xbb\x99\xe5\x8f\x88\xe6\x83\xb3\xe5\x8e\xbb\xe5\xa4\xb9\xe9\xb1\xbc\xe5\xb0\xbe\xe5\xb7\xb4\xe4\xba\x86",  // 螃蟹又想去夹鱼尾巴了
    "\xe7\x82\xb9\xe6\x88\x91\xe4\xb8\x80\xe4\xb8\x8b\xe5\x86\x8d\xe8\xaf\xb4\xe4\xb8\x80\xe5\x8f\xa5",  // 点我一下再说一句
    "\xe6\xb5\xb7\xe5\xba\x95\xe4\xbb\x8a\xe5\xa4\xa9\xe5\xbe\x88\xe5\xae\x89\xe9\x9d\x99",  // 海底今天很安静
};
static const int VU_DEMO_N = 6;

// ---- UTF-8 解码 / 字库查找 ----
static int vuUtf8(const char **ps) {
  const unsigned char *s = (const unsigned char *)*ps;
  int cp, n;
  if (s[0] < 0x80) { cp = s[0]; n = 1; }
  else if ((s[0] & 0xE0) == 0xC0) { cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F); n = 2; }
  else if ((s[0] & 0xF0) == 0xE0) { cp = ((s[0] & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); n = 3; }
  else { cp = ((s[0] & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F); n = 4; }
  *ps += n;
  return cp;
}
static int vuFind(int cp) {
  int lo = 0, hi = CN_COUNT - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (CN_CP[mid] == cp) return mid;
    if (CN_CP[mid] < cp) lo = mid + 1; else hi = mid - 1;
  }
  return -1;
}
static int vuCpCount(const char *t) {
  int n = 0; while (*t) { vuUtf8(&t); n++; } return n;
}
static int vuWidthOf(const char *t) {
  int w = 0;
  while (*t) {
    int cp = vuUtf8(&t);
    int i = vuFind(cp);
    w += (i >= 0) ? CN_WIDTH[i] : 8;
  }
  return w;
}
static int vuDrawRun(int x, int y, const char *t, int q) {
  int cx = x;
  while (*t) {
    int cp = vuUtf8(&t);
    if (cp == ' ') { cx += 4; continue; }
    int i = vuFind(cp);
    if (i < 0) { cx += 8; continue; }
    const uint16_t *gph = CN_GLYPH[i];
    int w = CN_WIDTH[i];
    for (int r = 0; r < 16; r++) {
      uint16_t bits = gph[r];
      for (int b = 0; b < w; b++)
        if (bits & (0x8000 >> b)) addPx(cx + b, y + r, 255, 255, 255, q);
    }
    cx += w;
    if (w == 16) cx += 1;   // 汉字之间留一点气
  }
  return cx - x;
}

static void vuListen() {
  vuState = 1; vuT = 0.f; vuText[0] = 0; vuChars = 0; vuLevel = 0.f;
}
static void vuSay(const char *t) {
  if (!t) t = "";
  strncpy(vuText, t, sizeof(vuText) - 1);
  vuText[sizeof(vuText) - 1] = 0;
  vuChars = 0; vuState = 3; vuT = 0.f;
}

static void vuStep(float dt) {
  vuT += dt;
  if (vuState == 1) {                       // 听：3 秒没有结果就转“想”
    vuLevel = .55f + .45f * fabsf(fsin(tms * .011f));
    if (vuT > 3.f) { vuState = 2; vuT = 0.f; }
  } else if (vuState == 2) {                // 想：1.2 秒后吐一句
    if (vuT > 1.2f) { vuSay(VU_DEMO[vuDemo % VU_DEMO_N]); vuDemo++; }
  } else if (vuState == 3) {
    int n = vuCpCount(vuText);
    float shown = vuT * VU_CPS;
    vuChars = shown >= (float)n ? n : (int)shown;
    vuLevel = .25f + .75f * fabsf(fsin(tms * .019f));
    if (vuT > (float)n / VU_CPS + 3.4f) { vuState = 0; vuT = 0.f; vuText[0] = 0; vuChars = 0; }
  } else {
    vuLevel = 0.f;
  }
}

static void vuDraw() {
  if (vuState == 0) return;
  const int y = H - 24;                          // 贴底一行，压在螃蟹爬行带上
  for (int yy = y - 5; yy < y + 19; yy++)        // 暗底，白字才压得住
    for (int x = 3; x < W - 3; x++) blendPx(x, yy, {4, 6, 10}, 170);

  if (vuState == 1 || vuState == 2) {
    for (int k = 0; k < 3; k++) {                // 听/想：三个跳动的点
      float ph = vuState == 1 ? fsin(tms * .008f + k * 1.1f) : fsin(tms * .014f + k * 0.7f);
      int h = 4 + (int)(3.5f + 3.5f * ph);
      if (h > 12) h = 12;
      for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < 4; xx++) addPx(9 + k * 8 + xx, y + 12 - yy, 255, 255, 255, 235);
    }
    return;
  }
  // 说：左边电平柱 + 右侧白字逐字吐出
  for (int k = 0; k < 4; k++) {
    float a = vuLevel * (.55f + .45f * fabsf(fsin(tms * .017f + k * 1.7f)));
    int h = 3 + (int)(a * 10.f);
    for (int yy = 0; yy < h; yy++)
      for (int xx = 0; xx < 3; xx++) addPx(9 + k * 5 + xx, y + 14 - yy, 255, 255, 255, 200);
  }
  char shown[128];
  const char *p = vuText; int shownBytes = 0, cnt = 0;
  while (*p && cnt < vuChars) { const char *q = p; vuUtf8(&q); shownBytes += (int)(q - p); p = q; cnt++; }
  memcpy(shown, vuText, shownBytes); shown[shownBytes] = 0;
  int tw = vuWidthOf(shown);
  int tx = 30;
  if (tw < W - 40) tx = 30 + ((W - 40) - tw) / 2;   // 居中在电平柱右侧
  if (tx + tw > W - 4) tx = W - 4 - tw;
  if (tx < 30) tx = 30;
  vuDrawRun(tx, y, shown, 255);
}

static void voiceUiStep(float dt) { vuStep(dt); }
static void voiceUiDraw() { vuDraw(); }
