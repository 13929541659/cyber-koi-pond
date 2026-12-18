// ======================================================================
// 螃蟹：底栖，红壳 + 两只大钳 + 两根眼柄（形象参考用户给的卡通蟹），
// 但用本缸的像素 + 辉光画法呈现，跟鱼群风格统一。
// 行为：砂面横向爬行 → 停下扒砂觅食 / 抬头张望 → 鱼从近处经过时追两步夹鱼尾，
//       把鱼吓跑 → 再回到爬行。全部状态由定时器 + 距离触发，无脚本。
// ======================================================================
enum { CB_CRAWL, CB_FORAGE, CB_LOOK, CB_CHASE };

struct CrabState {
  float x, y, dir, v;
  float legPh, clawPh, clawOpen, stalk;
  int mode;
  float timer, chaseX;
};
static CrabState crab;
static float crabAlert = 0.f;    // >0 时附近的鱼会四散躲避
static bool crabOn = false;      // 只有普通场景才有这只蟹

static void crabReset() {
  crab.x = W * 0.5f;
  crab.dir = frand() < 0.5f ? -1.f : 1.f;
  crab.y = floorAt(crab.x) - 5.f;
  crab.mode = CB_CRAWL;
  crab.timer = rnd(2000.f, 4000.f);
  crab.legPh = crab.clawPh = crab.stalk = 0.f;
  crab.clawOpen = 0.35f;
  crab.v = 0.f;
  crab.chaseX = crab.x;
  crabAlert = 0.f;
}

static void crabUpdate() {
  crabOn = (theme == REALISTIC || theme == FANTASY);
}

static void crabStep(float dt, float k) {
  if (!crabOn) { crabAlert = 0.f; return; }

  // 找前方贴底的鱼：只有靠近砂面的鱼才会被追
  int near = -1; float nd = 1e9f;
  for (int i = 0; i < nFish; i++) {
    const Fish &f = fish[i];
    if (f.y < crab.y - 34.f) continue;
    float dx = f.x - crab.x;
    if (dx * crab.dir < 0.f) continue;
    float d = fabsf(dx);
    if (d < 80.f && d < nd) { nd = d; near = i; }
  }

  crab.timer -= dt;

  switch (crab.mode) {
    case CB_CRAWL:
      crab.v += (11.f - crab.v) * 0.12f * k;
      crab.legPh += crab.v * 0.10f * k;
      if (near >= 0 && crab.timer < 900.f) {                 // 巡逻中顺手追一下
        if (frand() < 0.02f * k) {
          crab.mode = CB_CHASE;
          crab.timer = rnd(520.f, 950.f);
          crab.chaseX = crab.x + crab.dir * (nd + 10.f);
        }
      } else if (crab.timer <= 0.f) {
        crab.mode = frand() < 0.45f ? CB_FORAGE : CB_LOOK;
        crab.timer = crab.mode == CB_FORAGE ? rnd(1300.f, 2900.f) : rnd(900.f, 1800.f);
      }
      break;

    case CB_FORAGE:                                          // 原地扒砂子，钳子空夹
      crab.v *= 0.85f;
      crab.legPh += 0.45f * k;
      if (frand() < 0.03f * k) crab.clawOpen = frand() < 0.5f ? 0.12f : 0.82f;
      if (crab.timer <= 0.f) { crab.mode = CB_CRAWL; crab.timer = rnd(2200.f, 5000.f); }
      break;

    case CB_LOOK:                                            // 抬头张望，眼柄立起来
      crab.v *= 0.82f;
      crab.stalk += (1.f - crab.stalk) * 0.10f * k;
      if (crab.timer <= 0.f) { crab.mode = CB_CRAWL; crab.timer = rnd(2000.f, 4500.f); }
      break;

    case CB_CHASE:                                           // 追两步，夹鱼尾巴
      crab.v += (34.f - crab.v) * 0.20f * k;
      crab.legPh += crab.v * 0.18f * k;
      crab.clawOpen = 0.85f + 0.15f * fsin(crab.legPh * 3.f);
      crabAlert = 1.f;
      if (crab.dir > 0 ? (crab.x >= crab.chaseX) : (crab.x <= crab.chaseX))
        crab.timer = fminf(crab.timer, 1.f);
      if (crab.timer <= 0.f) {
        crab.mode = CB_CRAWL; crab.timer = rnd(1800.f, 3600.f);
        crab.clawOpen = 0.30f;
      }
      break;
  }

  crab.x += crab.dir * crab.v * dt * 0.001f;
  if (crab.x < 12.f) { crab.x = 12.f; crab.dir = 1.f; }
  if (crab.x > W - 12.f) { crab.x = W - 12.f; crab.dir = -1.f; }

  float ground = floorAt(crab.x) - 5.f;
  crab.y += (ground - crab.y) * 0.22f * k;

  crab.clawPh += dt * 0.001f * (1.6f + (crab.mode == CB_CHASE ? 7.f : 0.f));
  if (crab.mode != CB_CHASE) crab.stalk += (0.f - crab.stalk) * 0.04f * k;
  crabAlert = (crab.mode == CB_CHASE) ? 1.f : crabAlert * powf(0.94f, k);
}

// 一段渐隐的粗线（腿、眼柄用）
static void crabSeg(int x0, int y0, int x1, int y1, RGB8 c, int a) {
  int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
  if (n < 1) n = 1;
  for (int i = 0; i <= n; i++) {
    int x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n;
    blendPx(x, y, c, a);
    blendPx(x, y + 1, c, a * 3 / 5);
  }
}

static void crabBlob(int cx, int cy, int rx, int ry, RGB8 top, RGB8 bot, int a) {
  for (int yy = -ry; yy <= ry; yy++) {
    int half = (int)((float)rx * sqrtf(fmaxf(0.f, 1.f - (float)(yy * yy) / (float)(ry * ry))));
    for (int xx = -half; xx <= half; xx++) {
      float t = (float)(yy + ry) / (2.f * (float)ry);
      RGB8 c = { (uint8_t)(top.r + (bot.r - top.r) * t),
                 (uint8_t)(top.g + (bot.g - top.g) * t),
                 (uint8_t)(top.b + (bot.b - top.b) * t) };
      int aa = a;
      if (abs(xx) >= half || abs(yy) >= ry) aa = a * 2 / 3;   // 边缘压一圈，免得糊
      blendPx(cx + xx, cy + yy, c, aa);
    }
  }
}

static void crabDebug();
static void crabDraw() {
  if (!crabOn) return;

  float lit = 0.72f + 0.28f * ambF;   // 螃蟹本身是亮色主体，别让它被暗场吃掉
  int a = (int)(lit * 255.f);
  int cx = (int)(crab.x + 0.5f), cy = (int)(crab.y + 0.5f);
  int d = crab.dir > 0.f ? 1 : -1;

  const int RX = 10, RY = 7;
  RGB8 shellTop = { 255, 62, 44 }, shellBot = { 196, 30, 26 };
  RGB8 clawC = { 255, 86, 62 }, legC = { 208, 48, 36 };
  RGB8 stalkC = { 196, 206, 168 }, eyeC = { 24, 22, 28 };

  // 影子
  for (int i = -12; i <= 12; i++) {
    int q = 70 - abs(i) * 5;
    if (q > 0) blendPx(cx + i, cy + RY + 1, RGB8{ 12, 20, 26 }, q);
  }

  // 深色底描边，让红壳从暗砂面里跳出来
  crabBlob(cx, cy, RX + 1, RY + 1, RGB8{ 30, 8, 8 }, RGB8{ 18, 5, 5 }, (int)(a * 0.9f));

  // 六条腿：左右各三条，按 legPh 交替抬落
  for (int s = 0; s < 3; s++) {
    for (int side = -1; side <= 1; side += 2) {
      float ph = crab.legPh + s * 2.1f + (side > 0 ? 0.f : 3.14f);
      int lift = (int)(fabsf(fsin(ph)) * 2.f);
      int bx = cx + side * (RX - 2) + d * s * 2;
      int tx = bx + side * 4;
      int ty = cy + RY - 1 - lift;
      crabSeg(bx, cy + 2, tx, ty, legC, a * 3 / 4);
    }
  }

  // 两只钳子：前侧，张开程度由 clawOpen 控制
  for (int side = -1; side <= 1; side += 2) {
    int px = cx + side * (RX + 2) + d * 3;
    int py = cy - 2 + (int)(0.6f * (1.f - crab.clawOpen) * 3.f);
    int gap = 2 + (int)(crab.clawOpen * 4.f);
    crabBlob(px, py - gap, 4, 3, clawC, { 170, 52, 36 }, a);
    crabBlob(px, py + gap, 4, 3, clawC, { 170, 52, 36 }, a);
    blendPx(px, py, RGB8{ 90, 26, 22 }, a * 2 / 3);
  }

  // 身体
  crabBlob(cx, cy, RX, RY, shellTop, shellBot, a);
  // 壳顶高光
  for (int i = -5; i <= 5; i++) blendPx(cx + i, cy - RY + 1, RGB8{ 255, 150, 116 }, (a * (60 - abs(i) * 8)) / 100);

  // 眼柄 + 眼睛
  for (int side = -1; side <= 1; side += 2) {
    int bx = cx + side * 3 + d;
    int len = 6 + (int)(crab.stalk * 4.f) + (int)(fsin(crab.legPh * 0.7f + side) * 1.0f);
    int tx = bx + side * 1;
    int ty = cy - RY - len;
    crabSeg(bx, cy - RY + 1, tx, ty, stalkC, a * 3 / 4);
    blendPx(tx, ty, eyeC, a);
    blendPx(tx + 1, ty, eyeC, a);
    blendPx(tx, ty + 1, eyeC, a);
    blendPx(tx, ty, RGB8{ 255, 255, 255 }, a * 2 / 5);
  }

  // 辉光：跟鱼一样给一层柔光
  blit(crab.x, crab.y - 1.f, 15.f * GLOW, 0.30f * lit, RGB8{ 255, 96, 70 });

  static int dbgN = 0;
  if (++dbgN == 120) crabDebug();
}

static void crabDebug() {
  int cx = (int)crab.x, cy = (int)crab.y, red = 0, n = 0;
  for (int dy = -9; dy <= 9; dy++) for (int dx = -13; dx <= 13; dx++) {
    int x = cx + dx, y = cy + dy;
    if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H) continue;
    uint16_t p = fb[y * W + x];
    int r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
    n++;
    if (r >= 18 && r > g + 8 && r > b + 8) red++;
  }
  printf("CRABDBG x=%d y=%d mode=%d red=%d/%d\n", cx, cy, crab.mode, red, n);
}
