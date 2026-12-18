#pragma once
// Included inside gt. 物理屏 240x320 (ES3C28P)，本移植默认横屏 320x240。
// 美术参考系沿用原项目：172 宽 × 320 高（所有手调常量都在这个系里）。
// 保持生物几何用原生像素，只对栖息地和景物做映射。
static constexpr int FRAME_PIXELS = 240 * 320, MAX_SIDE = 320;
static constexpr int REF_W = 172, REF_H = 320;
// 数组按两种朝向里更大的那个开：横屏 BW=81/BH=60，竖屏 BW=61/BH=80；
// 焦散区：横屏 160x32，竖屏 120x42
static constexpr int BLOOM_CELLS = 81 * 80, CAUSTIC_CELLS = 160 * 42;
static bool landscape = true;
static int W = 320, H = 240, BW = 81, BH = 60;
static int VCX = 160, VCY = 112, CAUS_TOP = 177, CGW = 160, CGH = 32;
static constexpr float SURFACE = 9.f;
static float WATER_BOT = 198.f, RAY_BOT = 185.f, depthScale = 1.f;
static inline float layoutX(float x) { return x * (float)W / (float)REF_W; }
static inline int layoutXi(int x) { return x * W / REF_W; }
static inline float referenceX(float x) { return x * (float)REF_W / (float)W; }
static inline int waterCol() { return (H - 51) > 1 ? (H - 51) : 1; }   // 9 .. H-42 的高度
static inline float layoutY(float y) {
  if (!landscape || y <= SURFACE) return y;
  return y <= 278.f ? SURFACE + (y - SURFACE) * depthScale : H - (320.f - y);
}
static inline int layoutYi(int y) {
  if (!landscape || y <= 9) return y;
  return y <= 278 ? 9 + (y - 9) * waterCol() / 269 : H - (320 - y);
}
// layoutYi 的逆映射：把屏上 y 换回 172x320 参考系的 y
static inline int refYOf(int y) {
  if (!landscape || y <= 9) return y;
  int col = waterCol();
  return y <= col + 9 ? 9 + (y - 9) * 269 / col : 320 - (H - y);
}
static void configureLayout(bool horizontal) {
  landscape = horizontal; W = horizontal ? 320 : 240; H = horizontal ? 240 : 320;
  WATER_BOT = H - 42.f; depthScale = (WATER_BOT - SURFACE) / 269.f;
  RAY_BOT = layoutY(258.f); VCX = W / 2; VCY = H * 150 / 320;
  BW = W / 4 + 1; BH = H / 4;
  CAUS_TOP = H * 59 / 80; CGW = W / 2; CGH = (H - CAUS_TOP + 1) / 2;
}
