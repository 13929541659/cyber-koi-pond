// Koi pond, seen from directly above: floating lily pads + 2-3 red/gold koi.
// Included by tank.h inside namespace gt, after the pixel helpers.
// No frame-time allocations; the water backdrop and the caustic mask are baked once.
#pragma once

#include "pond_types.h"
#include "esp_timer.h"

#ifndef POND_CAUS
#define POND_CAUS 1
#endif

static void disc(float, float, float, RGB8, int);                       // shared AA rasterizers
static void tri(float, float, float, float, float, float, RGB8, int);

static PondState &pond = creatures.pond;   // alias into the shared creature storage
static void pondBuildCaustic();            // baked once, called from pondInit
static void pondBakePad(int idx);          // leaf body sprite, baked once
static inline void pondRipple(float x, float y, float str);

// pad spots as fractions of the pond, plus radius and whether it carries a flower
static const float PADDEF[POND_PADS][3] = {
  { 0.155f, 0.245f, 21.f }, { 0.600f, 0.155f, 16.f }, { 0.865f, 0.575f, 18.f },
  { 0.315f, 0.775f, 17.f }, { 0.545f, 0.605f, 12.f }, { 0.045f, 0.635f, 15.f },
  { 0.235f, 0.135f,  8.f }, { 0.700f, 0.720f, 10.f }, { 0.760f, 0.180f,  7.f },
  { 0.400f, 0.520f,  6.f },
};
// submerged pebbles in the baked floor, fractions of the pond (last value: warm stone)
static const float PEBDEF[9][5] = {
  { 0.20f, 0.58f, 13.f, 8.f, 1.f }, { 0.47f, 0.26f, 9.f, 6.f, 0.f }, { 0.75f, 0.47f, 12.f, 7.f, 1.f },
  { 0.35f, 0.92f, 9.f, 6.f, 0.f }, { 0.90f, 0.88f, 10.f, 6.f, 1.f }, { 0.10f, 0.86f, 8.f, 5.f, 0.f },
  { 0.62f, 0.86f, 7.f, 5.f, 1.f }, { 0.30f, 0.40f, 6.f, 4.f, 0.f }, { 0.86f, 0.20f, 6.f, 4.f, 1.f },
};
// 每通道一张表：RGB8 只有 3 字节，按元素随机索引会触发 4 字节非对齐读（LoadStoreError）
// 体色 / 斑色：白（红白）、山吹（金黄）、昭和（黑红斑）
static const uint8_t KOI_BR[3] = { 240, 241, 233 }, KOI_BG[3] = { 241, 186, 236 }, KOI_BB[3] = { 238,  74, 236 };
static const uint8_t KOP_R[3] = { 186, 222,  44 }, KOP_G[3] = {  26, 126,  46 }, KOP_B[3] = {  26,  26,  56 };

static int pondMQ8 = 240;

// half-width factor of the body, 0 = nose, 1 = tail root (measured off real koi photos:
// blunt rounded snout, widest just behind the gill covers, then a long fast taper into a
// very thin peduncle that the big caudal fan hangs off)
static inline float koiProfile(float t) {
  // koi seen from above: a broad, blunt head (about half the body width at the snout) that
  // swells to the gill covers, a slight shoulder, then the long taper to the peduncle
  if (t < 0.32f) {
    // a narrow, rounded snout that opens out smoothly to the gill covers
    float a = t * (1.f / 0.32f);
    float h = 0.38f + 0.64f * sqrtf(a);
    if (t < 0.04f) h *= 0.80f + 0.20f * (t * 25.f);          // round off the very tip
    return h > 1.02f ? 1.02f : h;
  }
  if (t < 0.60f) return 1.02f - 0.20f * ((t - 0.32f) * (1.f / 0.28f));
  if (t < 0.80f) return 0.82f - 0.33f * ((t - 0.60f) * (1.f / 0.20f));
  { float v = 0.49f - 0.25f * ((t - 0.80f) * (1.f / 0.16f)); return v < 0.10f ? 0.10f : v; }
}

// constant tables, built once: body profile (Q8) and the patch mask of each variety
static uint8_t koiPQ[65];
static float koiIPQ[65];
static uint8_t koiPatch[3][33][17];
static float koiBend[25];                  // per-koi spine bend along t, rebuilt each frame
static bool koiTabReady = false;
static void koiBuildTables() {
  if (koiTabReady) return;
  for (int i = 0; i <= 64; i++) {
    const float pf = koiProfile(i / 64.f);
    // scale 200, not 255: the profile peaks at 1.02, and at a 255 scale that peak overflowed the
    // byte and wrapped to ~4 -- a 2 px slice of every koi just behind the gill covers vanished,
    // so the head looked cut off from the body
    koiPQ[i] = (uint8_t)(pf * 200.f + 0.5f);
    koiIPQ[i] = 1.f / (pf < 0.02f ? 0.02f : pf);
  }
  // bu along body, bvc across offset, ru radius along, rv radius across.
  // The plates are wide across (rv > 1) and short along, so they wrap over the back as
  // irregular saddles instead of reading as round polka dots.
  static const float BL[3][5][4] = {
    { { 0.255f,  0.05f, 0.150f, 2.10f }, { 0.545f, -0.35f, 0.115f, 1.55f }, { 0.790f,  0.20f, 0.090f, 1.60f },
      { 0.070f,  0.00f, 0.070f, 1.10f }, { 0.960f, -0.10f, 0.035f, 0.75f } },                                   // kohaku
    { { 0.330f,  0.00f, 0.300f, 1.90f }, { 0.700f,  0.15f, 0.130f, 1.20f }, { 0.900f, -0.25f, 0.045f, 0.55f },
      { 0.000f,  0.00f, 0.001f, 0.10f }, { 0.000f,  0.00f, 0.001f, 0.10f } },                                   // yamabuki
    { { 0.150f, -0.55f, 0.120f, 0.90f }, { 0.345f,  0.55f, 0.130f, 0.85f }, { 0.500f, -0.50f, 0.080f, 0.70f },
      { 0.665f,  0.50f, 0.140f, 1.00f }, { 0.855f, -0.40f, 0.070f, 0.70f } },                                   // shiro / showa
  };
  for (int k = 0; k < 3; k++)
    for (int i = 0; i <= 32; i++) {
      const float t = i / 32.f;
      for (int j = 0; j <= 16; j++) {
        const float qn = j / 8.f - 1.f;                       // -1 .. 1 across the body
        float m = 0.f;
        for (int b = 0; b < 5; b++) {
          const float bu = BL[k][b][0], bvc = BL[k][b][1], ru = BL[k][b][2], rv = BL[k][b][3];
          const float du = (t - bu) / ru, dv = (qn - bvc) / rv;
          float dd = du * du + dv * dv;
          // ragged, blotchy edge: two long sines plus a short one, none of them in step
          dd += 0.20f * fsin(t * 17.f + qn * 5.f) + 0.14f * fsin(qn * 9.f - t * 13.f) + 0.08f * fsin(t * 41.f + qn * 21.f);
          float a = (dd - 0.55f) * 1.7f;
          a = a < 0.f ? 0.f : (a > 1.f ? 1.f : a);
          const float mm = 1.f - a * a * (3.f - 2.f * a);
          if (mm > m) m = mm;
        }
        koiPatch[k][i][j] = (uint8_t)(m * 255.f + 0.5f);
      }
    }
  koiTabReady = true;
}

// a rotated soft ellipse; used for the koi's shadow
static void pondEll(float cx, float cy, float rx, float ry, RGB8 c, int a, float rot) {
  const float ca = fcos(rot), sa = fsin(rot);
  const int R = (int)((rx > ry ? rx : ry) + 2.f);
  const int x0 = (int)cx - R, x1 = (int)cx + R, y0 = (int)cy - R, y1 = (int)cy + R;
  const float imin = 1.f / (rx < ry ? rx : ry);
  for (int y = y0; y <= y1; y++) {
    const float dy = y + 0.5f - cy;
    for (int x = x0; x <= x1; x++) {
      const float dx = x + 0.5f - cx;
      const float ex = (dx * ca + dy * sa) / rx, ey = (-dx * sa + dy * ca) / ry;
      const float d = sqrtf(ex * ex + ey * ey);
      float cov = (1.f - d) * imin * 2.f;
      if (cov <= 0.f) continue;
      if (cov > 1.f) cov = 1.f;
      blendPx(x, y, c, (int)(cov * a));
    }
  }
}

// one translucent fin: narrow at the root, flaring out, fading at the tip, with faint rays
static const float RAYTAB[64] = {   // cos over one period, 64 steps, for the fin rays
   1.000f, 0.995f, 0.981f, 0.957f, 0.924f, 0.882f, 0.831f, 0.773f,
   0.707f, 0.634f, 0.556f, 0.471f, 0.383f, 0.290f, 0.195f, 0.098f,
   0.000f,-0.098f,-0.195f,-0.290f,-0.383f,-0.471f,-0.556f,-0.634f,
  -0.707f,-0.773f,-0.831f,-0.882f,-0.924f,-0.957f,-0.981f,-0.995f,
  -1.000f,-0.995f,-0.981f,-0.957f,-0.924f,-0.882f,-0.831f,-0.773f,
  -0.707f,-0.634f,-0.556f,-0.471f,-0.383f,-0.290f,-0.195f,-0.098f,
   0.000f, 0.098f, 0.195f, 0.290f, 0.383f, 0.471f, 0.556f, 0.634f,
   0.707f, 0.773f, 0.831f, 0.882f, 0.924f, 0.957f, 0.981f, 0.995f,
};
// A fin is a membrane fanned out from a root: narrow at the base, flaring wide, curling
// back as it opens, with pale ray striations and a tip that dissolves into the water -
// the long, sweeping butterfly-koi fins from the reference photographs.
// Everything that depends on u alone comes from a 33-entry table: no sqrt per pixel.
static float SQRTU[33];
static float FINWAV[33];                 // sideways bend of a fin along its length, per u
static float finWavA = 0.f, finWavPh = 0.f;
static bool sqrtuReady = false;
static inline void finMakeTab() {
  if (sqrtuReady) return;
  for (int i = 0; i <= 32; i++) SQRTU[i] = sqrtf(i / 32.f);
  sqrtuReady = true;
}
static void pondFin(float cx, float cy, float ang, float ln, float hw, RGB8 mem, RGB8 raycol,
                    int alpha, float rays, float curl) {
  finMakeTab();
  const float ca = fcos(ang), sa = fsin(ang);
  const bool wavy = finWavA != 0.f;
  if (wavy) {   // the fin itself travels: the tip lags the root and swings wider
    for (int i = 0; i <= 32; i++)
      FINWAV[i] = finWavA * SQRTU[i] * fsin(finWavPh - (i * (1.f / 32.f)) * 3.1f);
  }
  const int R = (int)(ln + 3.f);
  const int x0 = (int)cx - R, x1 = (int)cx + R, y0 = (int)cy - R, y1 = (int)cy + R;
  const float iLn = 32.f / ln;
  const float r = (float)(mem.r - raycol.r), g = (float)(mem.g - raycol.g), b = (float)(mem.b - raycol.b);
  for (int y = y0; y <= y1; y++) {
    const float dy = y + 0.5f - cy;
    int xa = x0, xb = x1;
    if (fabsf(ca) > 0.02f) {                               // clip the row to the fan's u-range
      const float k = dy * sa;
      float d1 = (0.f - k) / ca, d2 = (ln - k) / ca;
      if (d1 > d2) { const float tq = d1; d1 = d2; d2 = tq; }
      const int ia = (int)ceilf(cx + d1 - 0.5f), ib = (int)floorf(cx + d2 - 0.5f);
      if (ia > xa) xa = ia;
      if (ib < xb) xb = ib;
      if (xa > xb) continue;
    }
    for (int x = xa; x <= xb; x++) {
      const float dx = x + 0.5f - cx;
      float uu = (dx * ca + dy * sa) * iLn;                  // 0 .. 32 along the fin
      if (uu < 0.f || uu > 32.f) continue;
      const float u = uu * (1.f / 32.f);
      const float su = SQRTU[(int)uu];
      float v = (-dx * sa + dy * ca);
      v -= curl * u * u * ln;                                // the fan sweeps back as it opens
      if (wavy) v -= FINWAV[(int)uu];                        // ...and undulates along its length
      float wid = hw * (0.50f + 1.25f * su) * (1.f - 0.35f * u * u * u);
      // soft scalloped edge that travels outward, so the membrane never reads as a rigid plate
      wid *= 1.f + 0.035f * RAYTAB[(int)((u * 2.2f + (v < 0.f ? 0.30f : 0.10f)) * 47.f) & 63];
      if (wid < 0.4f) continue;
      const float av = fabsf(v) * (1.f / wid);
      if (av > 1.f) continue;
      const float edge = 1.f - av;
      float cov = edge * (1.45f - 0.45f * av);               // soft, translucent edge
      cov *= 1.f - 0.62f * u * u * su;                       // the tip fades into the water
      if (cov < 0.03f) continue;
      // faint ray striations; the membrane between them is the brighter part
      const float rq = (0.86f + 0.14f * RAYTAB[(int)(av * rays * 47.f) & 63]) * (0.22f + 0.78f * u);
      int cr = (int)(raycol.r + r * rq), cg = (int)(raycol.g + g * rq), cb = (int)(raycol.b + b * rq);
      if (cr < 0) cr = 0; if (cr > 255) cr = 255;
      if (cg < 0) cg = 0; if (cg > 255) cg = 255;
      if (cb < 0) cb = 0; if (cb > 255) cb = 255;
      const RGB8 c = { (uint8_t)cr, (uint8_t)cg, (uint8_t)cb };
      blendPx(x, y, c, (int)(cov * alpha));
    }
  }
}

// soft splat: one sample spread over the four nearest pixels, so thin rings stay continuous
static inline void blendFx(float x, float y, RGB8 c, int a) {
  const int xi = (int)x, yi = (int)y;
  const int fx = (int)((x - (float)xi) * 256.f), fy = (int)((y - (float)yi) * 256.f);
  const int a00 = (a * (256 - fx) * (256 - fy)) >> 16;
  const int a10 = (a * fx * (256 - fy)) >> 16;
  const int a01 = (a * (256 - fx) * fy) >> 16;
  const int a11 = (a * fx * fy) >> 16;
  if (a00 > 1) blendPx(xi, yi, c, a00);
  if (a10 > 1) blendPx(xi + 1, yi, c, a10);
  if (a01 > 1) blendPx(xi, yi + 1, c, a01);
  if (a11 > 1) blendPx(xi + 1, yi + 1, c, a11);
}

static void pondInit() {
  PondState &p = creatures.pond;
  koiBuildTables();
  pondBuildCaustic();
  memset(&p, 0, sizeof(PondState));
  p.nKoi = (uint8_t)(2 + (xr() & 1));                       // 2 or 3 koi
  for (int i = 0; i < p.nKoi; i++) {
    PondKoi &k = p.koi[i];
    k.kind = i == 0 ? 0 : i == 1 ? 1 : (uint8_t)(xr() & 1);  // one red, one gold, third random
    k.x = rnd(W * 0.25f, W * 0.75f); k.y = rnd(H * 0.3f, H * 0.7f);
    k.h = rnd(0.f, TAUF); k.v = 0.03f;
    k.tx = rnd(W * 0.2f, W * 0.8f); k.ty = rnd(H * 0.2f, H * 0.8f);
    k.tail = rnd(0.f, TAUF); k.dashT = 0.f;
    k.z = rnd(0.f, 0.45f); k.zt = rnd(0.05f, 0.6f); k.turn = 0.f;
    k.mouth = 0.f; k.eatT = 0.f; k.pauseT = 0.f; k.veer = 0.f;
  }
  for (int i = 0; i < POND_PADS; i++) {
    p.pad[i].x = PADDEF[i][0] * W; p.pad[i].y = PADDEF[i][1] * H;
    p.pad[i].r = PADDEF[i][2] * (W / 320.f);
    p.pad[i].flower = (uint8_t)(i == 1 || i == 3 || i == 6);
    // each lotus keeps its own calendar, so the pond never blooms all at once
    p.pad[i].period = rnd(52.f, 104.f);
    p.pad[i].bloomT = p.pad[i].flower ? rnd(0.f, p.pad[i].period) : 0.f;
    p.pad[i].bloom = 0.f;
    pondBakePad(i);                                         // leaf body baked once
  }
  p.windT = rnd(800.f, 2200.f);
  p.t = 0.f;
}

static void pondFeed(float x) {
  PondState &p = creatures.pond;
  int placed = 0;
  for (int i = 0; i < POND_MAX_PELLET && placed < 5; i++) {
    PondPellet &q = p.pel[i];
    if (q.on) continue;
    q.on = true;
    // a pinch falls in a loose patch, not a column: the fish then spread over it and race
    q.x = clampf(x + rnd(-16.f, 16.f), 9.f, W - 9.f);
    q.y = clampf(rnd(H * 0.22f, H * 0.78f), 9.f, H - 9.f);
    q.r = rnd(1.5f, 2.3f);
    q.vy = rnd(0.0004f, 0.0011f);                 // each pellet drifts its own way
    q.w = rnd(0.f, TAUF);
    q.owner = 255;
    pondRipple(q.x, q.y, 1.6f);                   // the splash when it hits the surface
    placed++;
  }
}

static inline void pondRipple(float x, float y, float str = 1.f) {
  PondState &p = creatures.pond;
  for (int i = 0; i < POND_MAX_RIPPLE; i++) if (!p.rip[i].on) { p.rip[i] = { true, x, y, 0.f, str }; return; }
  // no free slot: replace the oldest, so a feeding splash is never swallowed
  int w = 0;
  for (int i = 1; i < POND_MAX_RIPPLE; i++) if (p.rip[i].t > p.rip[w].t) w = i;
  if (str >= 1.f) p.rip[w] = { true, x, y, 0.f, str };
}

// distance from a point to a pad's edge, used for avoidance
static inline float pondPadClear(float x, float y, int i) {
  const PondPad &q = creatures.pond.pad[i];
  const float dx = x - q.x, dy = y - q.y;
  return sqrtf(dx * dx + dy * dy) - q.r * 0.94f;
}

static void pondStep(uint32_t dtMs) {
  PondState &p = creatures.pond;
  float dt = dtMs > 48 ? 48.f : (float)dtMs, kt = dt / 16.667f;
  p.t += dt * 0.001f;
  pondMQ8 = (int)((0.45f + 0.55f * dayLight) * 256.f);

  // lotus calendars: bud, open for a long while, wilt, then rest before the next one
  for (int i = 0; i < POND_PADS; i++) {
    PondPad &q = p.pad[i];
    if (!q.flower) continue;
    q.bloomT += dt * 0.001f;
    if (q.bloomT > q.period) { q.bloomT = 0.f; q.period = rnd(58.f, 118.f); }
    const float u = q.bloomT * (1.f / q.period);
    float o;
    if (u < 0.12f) o = u * (1.f / 0.12f);
    else if (u < 0.60f) o = 1.f;
    else if (u < 0.78f) o = 1.f - (u - 0.60f) * (1.f / 0.18f);
    else o = 0.f;
    q.bloom = o;
  }
  // a puff of wind now and then, so the surface is never glassy
  p.windT -= dt;
  if (p.windT <= 0.f) {
    p.windT = rnd(2000.f, 4800.f);
    pondRipple(rnd(24.f, W - 24.f), rnd(20.f, H - 20.f), 0.55f);
  }
  // pellets drift apart on the film, which is what scatters the fish instead of one knot
  for (int i = 0; i < POND_MAX_PELLET; i++) {
    PondPellet &q = p.pel[i];
    if (!q.on) continue;
    q.w += dt * 0.0011f;
    q.x = clampf(q.x + fcos(q.w) * q.vy * dt, 6.f, W - 6.f);
    q.y = clampf(q.y + fsin(q.w * 1.3f) * q.vy * dt, 6.f, H - 6.f);
  }

  // who is racing for which crumb: the nearest koi owns it, the rest close in from the flank, so two
  // or three fish converge on the same pellet and one of them loses it - that is what feeding looks like
  uint8_t pelOwner[POND_MAX_PELLET];
  for (int j = 0; j < POND_MAX_PELLET; j++) {
    pelOwner[j] = 255;
    const PondPellet &q = p.pel[j];
    if (!q.on) continue;
    float bd2 = 1e9f;
    for (int i = 0; i < p.nKoi; i++) {
      const float ex = q.x - p.koi[i].x, ey = q.y - p.koi[i].y;
      const float d2 = ex * ex + ey * ey;
      if (d2 < bd2) { bd2 = d2; pelOwner[j] = (uint8_t)i; }
    }
  }

  for (int i = 0; i < p.nKoi; i++) {
    PondKoi &k = p.koi[i];
    const float c = fcos(k.h), s = fsin(k.h);
    int best = -1; float bd = 1e9f;
    for (int j = 0; j < POND_MAX_PELLET; j++) {
      const PondPellet &q = p.pel[j];
      if (!q.on) continue;
      float dx = q.x - k.x, dy = q.y - k.y, d2 = dx * dx + dy * dy;
      if (d2 < bd) { bd = d2; best = j; }
    }
    // a fish that just swallowed hangs there for a moment before it looks for the next crumb
    if (k.pauseT > 0.f) { k.pauseT -= dt; best = -1; }

    float gx, gy;
    if (best >= 0) {
      const PondPellet &q = p.pel[best];
      gx = q.x; gy = q.y;
      if (pelOwner[best] != (uint8_t)i) {
        // not its crumb: swing wide and come at it from one side instead of boring straight in
        const float ex = q.x - k.x, ey = q.y - k.y, el = sqrtf(ex * ex + ey * ey) + 0.001f;
        const float sd = (c * ey - s * ex) >= 0.f ? 1.f : -1.f;
        gx += (-ey / el) * 10.f * sd;
        gy += (ex / el) * 10.f * sd;
      }
    } else {
      // the aim point itself keeps drifting, so the path is a slow arc instead of a straight line
      gx = k.tx + fsin(p.t * 0.23f + i * 2.3f) * 16.f;
      gy = k.ty + fcos(p.t * 0.19f + i * 1.7f) * 12.f;
    }

    float dx = gx - k.x, dy = gy - k.y, d = sqrtf(dx * dx + dy * dy) + 0.001f;
    float err = (c * dy - s * dx) / d;                    // sin of the heading error

    // lily pads are obstacles when the fish rides high in the water
    if (k.z < 0.55f) {
      for (int j = 0; j < POND_PADS; j++) {
        const float clr = pondPadClear(k.x, k.y, j);
        if (clr > 16.f) continue;
        const PondPad &q = p.pad[j];
        const float ax = k.x - q.x, ay = k.y - q.y;
        err += (c * ay - s * ax) * 0.02f * ((16.f - clr) * (1.f / 16.f));
      }
    }
    // keep a little water between two fish: racing for one crumb they would otherwise overlap
    for (int o = 0; o < p.nKoi; o++) {
      if (o == i) continue;
      const PondKoi &q = p.koi[o];
      const float ox = k.x - q.x, oy = k.y - q.y;
      const float od = sqrtf(ox * ox + oy * oy) + 0.001f;
      if (od < 14.f) err += (c * oy - s * ox) * 0.11f * ((14.f - od) * (1.f / 14.f));
    }
    // having lost the crumb, it swerves off empty-mouthed
    if (k.veer != 0.f) err += k.veer * 1.05f;
    k.veer += (0.f - k.veer) * (dt * (1.f / 640.f));

    // steering: the heading is driven through an angular-velocity state, so a koi
    // eases into a turn and carries it through instead of chattering frame to frame
    float want = err * 0.0016f;                       // rad per ms
    if (want > 0.0017f) want = 0.0017f;
    if (want < -0.0017f) want = -0.0017f;
    k.hv += (want - k.hv) * (dt * (1.f / 280.f));     // ~0.28 s to settle: wide, easy arcs
    k.h += k.hv * dt;
    float tn = fabsf(k.hv) * (1.f / 0.0017f);
    if (tn > 1.f) tn = 1.f;
    k.turn += (tn - k.turn) * (dt * (1.f / 320.f));

    // swim rhythm: one slow breathing cycle per fish, no hard cruise/push steps
    float push;
    if (best >= 0) push = 1.f;
    else {
      k.dashT -= dt;
      if (k.dashT < 0.f) { k.dashT = rnd(2600.f, 5600.f); k.zt = rnd(0.05f, 0.75f); }
      const float sw = 0.5f + 0.5f * fsin(p.t * 0.42f + i * 2.1f);
      push = 0.74f + 0.52f * sw * sw;                 // a long glide, then a soft surge
    }

    // coming up on a crumb it slows and sucks; after a gulp it hangs almost still
    float vT;
    if (k.pauseT > 0.f) vT = 0.006f;
    else vT = (best >= 0 ? 0.078f : 0.030f) * push * (1.f + 0.55f * k.burst);
    if (best >= 0 && d < 13.f) vT *= 0.55f + 0.45f * (d * (1.f / 13.f));   // brakes into the gulp
    k.v += (vT - k.v) * (dt * (1.f / 420.f));          // heavy speed inertia
    k.burst += (0.f - k.burst) * (dt * (1.f / 620.f)); // the snatch surge fades out

    // the jaws part as it closes on the pellet
    const float wantMouth = (best >= 0 && d < 12.f) ? clampf((12.f - d) * 0.40f, 0.f, 1.f) : 0.f;
    k.mouth += (wantMouth - k.mouth) * (dt * (1.f / 80.f));

    if (best >= 0) k.zt = 0.02f;                      // feeding fish come up
    else if (k.pauseT > 0.f) k.zt = 0.f;
    k.z += (k.zt - k.z) * (dt * (1.f / 900.f));
    k.z = clampf(k.z, 0.f, 1.f);

    const float mg = 20.f;
    if (k.x < mg) { k.tx = rnd(W * 0.4f, W * 0.85f); k.ty = clampf(k.ty + rnd(-40.f, 40.f), 30.f, H - 30.f); }
    if (k.x > W - mg) { k.tx = rnd(W * 0.15f, W * 0.6f); k.ty = clampf(k.ty + rnd(-40.f, 40.f), 30.f, H - 30.f); }
    if (k.y < mg) { k.ty = rnd(H * 0.4f, H * 0.85f); k.tx = clampf(k.tx + rnd(-50.f, 50.f), 30.f, W - 30.f); }
    if (k.y > H - mg) { k.ty = rnd(H * 0.15f, H * 0.6f); k.tx = clampf(k.tx + rnd(-50.f, 50.f), 30.f, W - 30.f); }

    k.x += c * k.v * dt; k.y += s * k.v * dt;
    k.x = clampf(k.x, 8.f, W - 8.f); k.y = clampf(k.y, 8.f, H - 8.f);

    // one steady beat: the wave keeps its own tempo, so the body never looks like it stalls
    const float prevTail = k.tail;
    k.tail += (0.038f + k.v * 1.70f + k.turn * 0.030f) * kt;
    if (k.z < 0.45f && (int)(prevTail * (1.f / PIF)) != (int)(k.tail * (1.f / PIF))) {
      const float sc2 = 1.05f - 0.18f * k.z, Lb = 60.f * (W / 320.f) * sc2;
      // the ring starts behind the peduncle, where the tail actually churns the film
      pondRipple(k.x - c * Lb * 0.70f, k.y - s * Lb * 0.70f);
    }

    if (best >= 0 && d < 6.0f) {
      PondPellet &q = p.pel[best];
      // the pellet is drawn into the mouth before it is gone: a suck, not a delete
      q.x += (k.x + c * 2.f - q.x) * (dt * 0.012f);
      q.y += (k.y + s * 2.f - q.y) * (dt * 0.012f);
      k.eatT += dt;
      if (k.eatT > 110.f) {
        q.on = false;
        k.eatT = 0.f;
        pondRipple(q.x, q.y, 2.0f);                     // the gulp throws a hard ring
        pondRipple(k.x + c * 8.f + rnd(-3.f, 3.f), k.y + s * 8.f + rnd(-3.f, 3.f), 0.85f);
        k.mouth = 1.f;
        k.pauseT = rnd(240.f, 600.f);                   // it hangs there and works its mouth
        k.burst = 0.9f; k.v = 0.046f; k.dashT = rnd(900.f, 1800.f);
        // whoever was racing for the same crumb veers off, empty-mouthed
        for (int o = 0; o < p.nKoi; o++) {
          if (o == i) continue;
          PondKoi &r = p.koi[o];
          const float ox = r.x - q.x, oy = r.y - q.y;
          if (ox * ox + oy * oy > 34.f * 34.f) continue;
          const float sd = (fcos(r.h) * oy - fsin(r.h) * ox) >= 0.f ? 1.f : -1.f;
          r.veer = sd * 1.0f;
          r.burst = 0.55f;
        }
      }
    } else {
      k.eatT += (0.f - k.eatT) * (dt * (1.f / 240.f));
    }
    if (best < 0 && k.pauseT <= 0.f && d < 14.f) { k.tx = rnd(24.f, W - 24.f); k.ty = rnd(24.f, H - 24.f); }
  }
  for (int i = 0; i < POND_MAX_RIPPLE; i++) {
    PondRipple &r = p.rip[i];
    if (!r.on) continue;
    r.t += dt * 0.0009f;
    if (r.t > 1.f) r.on = false;
  }
}

// ---- water backdrop: deep green, light pooling in the middle, baked once per row ----
static void pondBakeRow(int y, uint16_t *dst) {
  uint16_t *row = dst + y * W;
  const float cx = W * 0.44f, cy = H * 0.40f;
  const float invx = 1.f / (W * 0.70f), invy = 1.f / (H * 0.86f);
  const float dy0 = (y - cy) * invy;
  const int mq = pondMQ8;
  for (int x = 0; x < W; x++) {
    const float dx = (x - cx) * invx;
    const float rr2 = dx * dx + dy0 * dy0;
    float kk = 1.f / (1.f + rr2 * 1.5f);
    kk = kk * kk * (3.f - 2.f * kk);
    int n = (int)((hh(x, y) >> 11) % 5) - 2;
    int r = (int)((7.f + 17.f * kk) * mq / 256.f) + n;
    int g = (int)((30.f + 40.f * kk) * mq / 256.f) + n * 2;
    int b = (int)((38.f + 36.f * kk) * mq / 256.f) + n;
    for (int i = 0; i < 9; i++) {                                 // pebbles half sunk in the mud
      const float px = PEBDEF[i][0] * W, py = PEBDEF[i][1] * H;
      float ex = (x + 0.5f - px) / PEBDEF[i][2], ey = (y + 0.5f - py) / PEBDEF[i][3];
      float q = ex * ex + ey * ey;
      const int warm = PEBDEF[i][4] > 0;
      if (q < 1.f) {                                              // stone body, lit from the upper left
        const float l = powf(1.f - q, 1.4f);
        const float lift = 1.f - 0.35f * (ex * 0.7f + ey * 0.7f);
        const int k9 = (int)(l * lift * 3.5f);
        r += (warm ? 34 : 22) * k9 / 256;
        g += (warm ? 29 : 20) * k9 / 256;
        b += 16 * k9 / 256;
      } else if (q < 1.30f) {                                     // soft contact shadow round it
        const int k9 = (int)((1.30f - q) * 60.f);
        r -= r * k9 / 256; g -= g * k9 / 256; b -= b * k9 / 256;
      }
    }
    for (int i = 0; i < POND_PADS; i++) {                        // lily pads cast a fixed soft shadow
      const PondPad &q = creatures.pond.pad[i];
      if (q.r < 1.f) continue;
      const float sx2 = (x + 0.5f - (q.x + 1.0f)) / (q.r * 0.96f);
      const float sy2 = (y + 0.5f - (q.y + 3.0f)) / (q.r * 0.88f);
      const float sd = sx2 * sx2 + sy2 * sy2;
      if (sd < 1.f) {
        const float f = 1.f - sd;
        const int k9 = (int)(66.f * f * f);
        r -= r * k9 / 256; g -= g * k9 / 256; b -= b * k9 / 256;
      }
    }
    row[x] = pack565d(r, g, b, x, y);
  }
}

// ---- lily pads: notch, radial veins, creased rim, water beads, lotus ----
// the leaf body never changes except for a sub-pixel bob, so it is baked once into
// a relative-offset sprite; per frame we only re-blend it, which is ~3x cheaper
struct PadPx { int16_t dx, dy; uint8_t r, g, b, a; };
static PadPx *padSpr[POND_PADS];
static int padSprN[POND_PADS];

static void pondBakePad(int idx) {
  const PondPad &p = pond.pad[idx];
  const float cx = p.x, cy = p.y;
  const float rx = p.r, ry = p.r * 0.93f, irx = 1.f / rx, iry = 1.f / ry;
  const float na = p.x * 0.11f + p.y * 0.05f;
  const float nax = fcos(na), nay = fsin(na);
  const int seed = idx * 91;
  const int x0 = (int)(cx - rx - 5), x1 = (int)(cx + rx + 5);
  const int y0 = (int)(cy - ry - 3), y1 = (int)(cy + ry + 5);
  int n = 0;
  for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
    const float ey = (y + 0.5f - cy) * iry, ex = (x + 0.5f - cx) * irx;
    const float d2 = ex * ex + ey * ey;
    if (d2 >= 1.f) continue;
    const float wav = 1.f + 0.045f * (ex * ex - ey * ey) + 0.075f * ex * ey;
    const float d = sqrtf(d2) * wav;
    if (d >= 1.f) continue;
    if (d > 0.20f && (ex * nax + ey * nay) / (sqrtf(d2) + 1e-4f) > 0.9955f) continue;
    n++;
  }
  if (n == 0) { padSpr[idx] = nullptr; padSprN[idx] = 0; return; }
  PadPx *s = (PadPx *)heap_caps_malloc(n * sizeof(PadPx), MALLOC_CAP_SPIRAM);
  if (!s) s = (PadPx *)malloc(n * sizeof(PadPx));
  if (!s) { padSpr[idx] = nullptr; padSprN[idx] = 0; return; }
  int k = 0;
  for (int y = y0; y <= y1; y++) {
    const float ey = (y + 0.5f - cy) * iry;
    for (int x = x0; x <= x1; x++) {
      const float ex = (x + 0.5f - cx) * irx;
      const float d2 = ex * ex + ey * ey;
      if (d2 >= 1.f) continue;
      // a leaf is not a disc: push the outline in and out a little, no trig needed
      const float wav = 1.f + 0.045f * (ex * ex - ey * ey) + 0.075f * ex * ey;
      const float d = sqrtf(d2) * wav;
      if (d >= 1.f) continue;
      if (d > 0.20f && (ex * nax + ey * nay) / (sqrtf(d2) + 1e-4f) > 0.9955f) continue;
      const float in = 1.f - d;
      const float lift = 0.5f + 0.5f * (-ex * 0.7f - ey * 0.7f);
      const float zz = ex / (d + 1e-4f);
      const float t1 = 2.f * zz * zz - 1.f;
      float v8 = (t1 - 0.72f) * 5.f;
      v8 = clampf(v8, 0.f, 1.f) * clampf((d - 0.20f) * 5.f, 0.f, 1.f);
      const int nn = (int)(hh(x + seed, y) % 5) - 2;
      // 16 fine veins: Chebyshev recurrence on cos(theta), no trig in the bake loop
      const float t2 = 2.f * zz * zz - 1.f;
      const float t4 = 2.f * t2 * t2 - 1.f;
      const float t8 = 2.f * t4 * t4 - 1.f;
      const float t16 = 2.f * t8 * t8 - 1.f;
      float vine = t16 > 0.f ? t16 * t16 * t16 : 0.f;
      vine *= clampf((d - 0.16f) * 4.f, 0.f, 1.f) * clampf((0.93f - d) * 6.f, 0.f, 1.f);
      float r = 33.f + 34.f * in + 20.f * v8 + 7.f * lift + 7.f * vine + (float)nn;
      float g = 70.f + 44.f * in + 34.f * v8 + 7.f * lift + 11.f * vine + (float)nn;
      float b = 36.f + 22.f * in + 11.f * v8 + 4.f * vine + (float)nn;
      if (d > 0.86f) { const float e = (d - 0.86f) * 190.f + 3.f; r -= e * 0.8f; g -= e; b -= e * 0.85f; }
      else if (d > 0.72f) { r += 8.f; g += 12.f; b += 4.f; }
      if (d < 0.10f) { r += 8.f; g += 12.f; b += 4.f; }
      float cov = (1.f - d) * rx * 3.f;
      if (cov > 1.f) cov = 1.f;
      s[k].dx = (int16_t)(x - (int)cx); s[k].dy = (int16_t)(y - (int)cy);
      s[k].r = (uint8_t)clampi((int)r, 0, 255);
      s[k].g = (uint8_t)clampi((int)g, 0, 255);
      s[k].b = (uint8_t)clampi((int)b, 0, 255);
      s[k].a = (uint8_t)(int)(cov * 252.f);
      k++;
    }
  }
  padSpr[idx] = s; padSprN[idx] = k;
}

// a lotus on a pad: a pointed bud when closed, then three rings of petals unfolding outward,
// each petal a soft ellipse with a darker tip and a pale heart; a seed pod shows at full bloom
static void pondDrawFlower(float cx, float cy, float fr, float open) {
  const float sw = fsin(pond.t * 0.5f + cx * 0.06f) * 0.10f;
  if (open < 0.10f) {                                     // tight bud, leaning a little
    pondEll(cx, cy - fr * 0.16f, fr * 0.22f, fr * 0.44f, RGB8{ 214, 128, 158 }, 225, -1.35f + sw);
    pondEll(cx, cy - fr * 0.24f, fr * 0.13f, fr * 0.30f, RGB8{ 240, 172, 194 }, 235, -1.35f + sw);
    return;
  }
  const float o = open * open * (3.f - 2.f * open);        // gentle ease
  for (int ring = 2; ring >= 0; ring--) {
    const int n = ring == 2 ? 11 : (ring == 1 ? 9 : 6);
    const float rr = fr * (0.12f + 0.30f * o) * (0.55f + 0.45f * (float)(2 - ring) * 0.5f);
    const float len = fr * (0.34f + 0.30f * o) * (ring == 2 ? 1.f : (ring == 1 ? 0.86f : 0.66f));
    const float wid = len * (ring == 2 ? 0.33f : (ring == 1 ? 0.31f : 0.29f));
    const RGB8 col = ring == 2 ? RGB8{ 246, 162, 190 } : (ring == 1 ? RGB8{ 252, 202, 216 } : RGB8{ 255, 240, 242 });
    const RGB8 tip = ring == 2 ? RGB8{ 232, 130, 164 } : RGB8{ 244, 176, 198 };
    for (int i = 0; i < n; i++) {
      const float a = (float)i * (TAUF / (float)n) + (ring == 1 ? 0.35f : 0.f) + (ring == 0 ? 0.62f : 0.f)
                    + sw * (ring == 2 ? 1.f : 0.5f);
      const float px = cx + fcos(a) * rr, py = cy + fsin(a) * rr;
      pondEll(px, py, len * 0.50f, wid, col, 218 + ring * 10, a);
      pondEll(px + fcos(a) * len * 0.40f, py + fsin(a) * len * 0.40f, len * 0.26f, wid * 0.62f, tip, 165, a);
    }
  }
  if (o > 0.45f) {                                        // seed pod in the heart
    disc(cx, cy, fr * 0.15f, RGB8{ 246, 222, 138 }, 240);
    disc(cx, cy, fr * 0.08f, RGB8{ 226, 190, 96 }, 220);
    for (int i = 0; i < 5; i++) {
      const float a = (float)i * (TAUF / 5.f) + 0.3f;
      addPx((int)(cx + fcos(a) * fr * 0.10f), (int)(cy + fsin(a) * fr * 0.10f), 60, 44, 26, 120);
    }
  } else {
    disc(cx, cy, fr * 0.10f, RGB8{ 250, 214, 120 }, 210);
  }
}

static void pondDrawPadIndex(int idx) {
  const PondPad &p = pond.pad[idx];
  const float bob = fsin(pond.t * 0.55f + p.x * 0.07f) * 0.45f;
  const float cx = p.x, cy = p.y + bob;
  if (padSpr[idx]) {                                   // fast path: blit the baked leaf
    const PadPx *s = padSpr[idx];
    const int ax = (int)cx, ay = (int)cy;
    for (int i = 0; i < padSprN[idx]; i++)
      blendPx(ax + s[i].dx, ay + s[i].dy, RGB8{ s[i].r, s[i].g, s[i].b }, s[i].a);
    for (int i = 0; i < 3; i++) {                      // water beads sitting on the leaf
      const uint32_t hb = hh(idx * 91 + i * 17, 5);
      const float bx = cx + ((float)(hb % 100) * 0.01f - 0.5f) * p.r * 1.3f;
      const float by = cy + ((float)((hb >> 8) % 100) * 0.01f - 0.5f) * p.r * 1.3f;
      if (((bx - cx) / p.r) * ((bx - cx) / p.r) + ((by - cy) / (p.r * 0.93f)) * ((by - cy) / (p.r * 0.93f)) > 0.70f) continue;
      disc(bx, by, 1.5f, RGB8{ 208, 236, 216 }, 145);
      addPx((int)bx, (int)(by - 1.f), 70, 82, 72, 80);
    }
    if (p.flower) {
      const float fx = cx + p.r * 0.14f, fy = cy - p.r * 0.93f * 0.16f, fr = p.r * 0.46f;
      pondDrawFlower(fx, fy, fr, p.bloom);
    }
    return;
  }
  const float rx = p.r, ry = p.r * 0.93f, irx = 1.f / rx, iry = 1.f / ry;
  const float na = p.x * 0.11f + p.y * 0.05f;                       // notch direction, fixed per pad
  const float nax = fcos(na), nay = fsin(na);
  const int seed = idx * 91;
  const int x0 = (int)(cx - rx - 5), x1 = (int)(cx + rx + 5);
  const int y0 = (int)(cy - ry - 3), y1 = (int)(cy + ry + 5);
  for (int y = y0; y <= y1; y++) {
    const float ey = (y + 0.5f - cy) * iry;
    for (int x = x0; x <= x1; x++) {
      const float ex = (x + 0.5f - cx) * irx;
      const float d2 = ex * ex + ey * ey;
      if (d2 >= 1.f) continue;                           // the shadow is baked into the water
      const float d = sqrtf(d2);
      if (d > 0.20f && (ex * nax + ey * nay) / (d + 1e-4f) > 0.9955f) continue;   // the slit
      const float in = 1.f - d;
      const float lift = 0.5f + 0.5f * (-ex * 0.7f - ey * 0.7f);                   // lit from the upper left
      const float zz = ex / (d + 1e-4f);
      const float t1 = 2.f * zz * zz - 1.f;                                       // 8 veins, no atan
      float v8 = (t1 - 0.72f) * 5.f;
      v8 = clampf(v8, 0.f, 1.f) * clampf((d - 0.20f) * 5.f, 0.f, 1.f);
      const int nn = (int)(hh(x + seed, y) % 5) - 2;
      float r = 33.f + 34.f * in + 20.f * v8 + 7.f * lift + (float)nn;
      float g = 70.f + 44.f * in + 34.f * v8 + 7.f * lift + (float)nn;
      float b = 36.f + 22.f * in + 11.f * v8 + (float)nn;
      if (d > 0.86f) { const float e = (d - 0.86f) * 190.f + 3.f; r -= e * 0.8f; g -= e; b -= e * 0.85f; }
      else if (d > 0.72f) { r += 8.f; g += 12.f; b += 4.f; }
      if (d < 0.10f) { r += 8.f; g += 12.f; b += 4.f; }
      float cov = (1.f - d) * rx * 3.f;
      if (cov > 1.f) cov = 1.f;
      blendPx(x, y, RGB8{ (uint8_t)clampi((int)r, 0, 255), (uint8_t)clampi((int)g, 0, 255), (uint8_t)clampi((int)b, 0, 255) }, (int)(cov * 252.f));
    }
  }
  for (int i = 0; i < 3; i++) {                            // water beads sitting on the leaf
    const uint32_t hb = hh(seed + i * 17, 5);
    const float bx = cx + ((float)(hb % 100) * 0.01f - 0.5f) * rx * 1.3f;
    const float by = cy + ((float)((hb >> 8) % 100) * 0.01f - 0.5f) * ry * 1.3f;
    if (((bx - cx) / rx) * ((bx - cx) / rx) + ((by - cy) / ry) * ((by - cy) / ry) > 0.70f) continue;
    disc(bx, by, 1.5f, RGB8{ 208, 236, 216 }, 145);
    addPx((int)bx, (int)(by - 1.f), 70, 82, 72, 80);
  }
  if (p.flower) {                                          // lotus: outer petals flat, inner ones upright
    const float fx = cx + rx * 0.16f, fy = cy - ry * 0.14f, fr = rx * 0.36f;
    for (int ring = 0; ring < 2; ring++) {
      const int n = ring ? 8 : 6;
      const float rr = ring ? fr * 0.95f : fr * 0.52f;
      for (int i = 0; i < n; i++) {
        const float a = (float)i * (TAUF / (float)n) + (ring ? 0.4f : 0.f) + pond.t * 0.06f;
        const RGB8 col = ring ? RGB8{ 246, 168, 196 } : RGB8{ 255, 236, 240 };
        pondEll(fx + fcos(a) * rr * 0.66f, fy + fsin(a) * rr * 0.66f,
                rr * 0.42f, rr * 0.26f, col, 240, a);
      }
    }
    disc(fx, fy, fr * 0.30f, RGB8{ 250, 214, 96 }, 250);
    disc(fx, fy, fr * 0.16f, RGB8{ 255, 246, 190 }, 250);
  }
}

// ---- koi from above ----
static void pondDrawKoi(const PondKoi &k) {
  koiBuildTables();
  const float c = fcos(k.h), s = fsin(k.h);
  const float sc = 1.05f - 0.18f * k.z;
  const float L = 60.f * (W / 320.f) * sc, Wd = L * 0.132f;          // Wd is a half width
  const int kind = k.kind > 2 ? 2 : k.kind;
  const float haze = 1.f - 0.26f * k.z;                             // deeper fish sit in a green veil
  const int br = clampi((int)(KOI_BR[kind] * haze + 16.f * (1.f - haze)), 0, 255);
  const int bg = clampi((int)(KOI_BG[kind] * haze + 44.f * (1.f - haze)), 0, 255);
  const int bb = clampi((int)(KOI_BB[kind] * haze + 38.f * (1.f - haze)), 0, 255);
  const int pr = clampi((int)(KOP_R[kind] * haze + 16.f * (1.f - haze)), 0, 255);
  const int pg = clampi((int)(KOP_G[kind] * haze + 44.f * (1.f - haze)), 0, 255);
  const int pb = clampi((int)(KOP_B[kind] * haze + 38.f * (1.f - haze)), 0, 255);
  const int cr = clampi((int)(96.f * haze + 16.f * (1.f - haze)), 0, 255);   // cool flank light
  const int cg = clampi((int)(128.f * haze + 44.f * (1.f - haze)), 0, 255);
  const int cb = clampi((int)(150.f * haze + 38.f * (1.f - haze)), 0, 255);

  // shadow on the floor, pushed away as the fish sinks
  pondEll(k.x + 2.5f + 5.f * k.z, k.y + 3.5f + 5.f * k.z, L * 0.26f, L * 0.11f,
          RGB8{ 4, 18, 14 }, (int)(46.f - 12.f * k.z), k.h);

  // spine bend: a long travelling wave (about half a wavelength along the body, as in real
  // koi), a small counter-sway at the head, plus a C-curve through the waist when steering
  const float amp = 0.24f + 0.30f * k.turn + 1.20f * k.v;
  const float trn = 0.92f * (k.turn > 1.15f ? 1.15f : k.turn) * (k.hv >= 0.f ? -1.f : 1.f);
  const float ph = k.tail * 1.15f;
  const float hds = Wd * 0.035f * amp * fsin(ph + 0.9f);      // head yaws against the tail
  for (int i = 0; i < 25; i++) {
    const float t = i * (1.f / 24.f);
    const float tw = 0.05f + 1.55f * t * t + 0.30f * t;
    // the counter-sway dies out with a squared falloff and reaches zero with zero slope, so the
    // head never hinges off the shoulders at a single joint
    const float hu = t * (1.f / 0.30f);
    const float hd = hu < 1.f ? (1.f - hu) * (1.f - hu) : 0.f;
    koiBend[i] = tw * Wd * amp * fsin(ph - t * 3.55f)
               + Wd * trn * (0.30f * t + 0.75f * t * t)
               - hds * hd;
  }

  // caudal fin first, so the body covers its root: a broad translucent fan, two lobes and a soft middle
  const float tailLen = L * 0.36f;
  const float tbx = k.x - c * L * 0.49f - s * koiBend[24];
  const float tby = k.y - s * L * 0.49f + c * koiBend[24];
  // the fan follows the body wave, so the tail trails instead of pointing straight back. The tangent
  // is taken across a third of the body, not the last slice: the short baseline made the whole fan
  // snap round on every beat, which read as flapping instead of swimming
  const float tling = 0.55f * atanf((koiBend[24] - koiBend[16]) / (L * 0.333f));
  // the caudal fin is the body carried out: its root takes the peduncle's own colour and only the
  // trailing edge pales into glass. A fixed white plate made the tail read as plastic, and it also
  // read as a separate object instead of the end of the fish
  const float mT = koiPatch[kind][31][8] * (1.f / 255.f);
  const int tr0 = clampi((int)(br + (pr - br) * mT), 0, 255);
  const int tg0 = clampi((int)(bg + (pg - bg) * mT), 0, 255);
  const int tb0 = clampi((int)(bb + (pb - bb) * mT), 0, 255);
  const RGB8 tMem = { (uint8_t)(tr0 + (232 - tr0) * 72 / 100), (uint8_t)(tg0 + (230 - tg0) * 72 / 100),
                      (uint8_t)(tb0 + (226 - tb0) * 72 / 100) };
  const RGB8 tRay = { (uint8_t)(tr0 + (226 - tr0) * 16 / 100), (uint8_t)(tg0 + (224 - tg0) * 16 / 100),
                      (uint8_t)(tb0 + (220 - tb0) * 16 / 100) };
  // the lobes scull slowly behind the peduncle and lag along their length, so the trailing edge
  // travels wider than the root - the flow of a real koi tail rather than a metronome flap
  const float swb = 0.13f + 0.075f * fsin(ph - 1.85f);
  const float fanSp = 0.82f + 0.05f * fsin(ph - 1.55f) + 0.12f * amp;   // the fan breathes open
  finWavA = Wd * (0.20f + 0.07f * amp);                 // tip travel, in pixels
  finWavPh = ph - 1.5f;                                 // the fin trails the peduncle
  pondFin(tbx, tby, k.h + PIF + tling + swb, tailLen, Wd * fanSp, tMem, tRay, 128, 2.f, -0.16f);
  pondFin(tbx, tby, k.h + PIF + tling - swb, tailLen, Wd * fanSp, tMem, tRay, 128, 2.f,  0.16f);
  finWavA = Wd * 0.14f;                                 // the soft middle web follows, damped
  pondFin(tbx, tby, k.h + PIF + tling, tailLen * 0.86f, Wd * 0.46f, tMem, tRay, 100, 2.f, 0.16f);
  finWavA = 0.f;                                        // paired fins stay rigid fans

  // the body never reaches past half its length from the centre, so this box is already generous
  const float ex0 = L * 0.56f;
  const int x0 = (int)(k.x - ex0), x1 = (int)(k.x + ex0);
  const int y0 = (int)(k.y - ex0), y1 = (int)(k.y + ex0);
  const float iL = 1.f / L, invWd = 1.f / Wd;
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      const float dx = x + 0.5f - k.x, dy = y + 0.5f - k.y;
      const float u = dx * c + dy * s;                     // along the body, + toward the head
      const float t = 0.5f - u * iL;                       // 0 nose .. 1 tail root
      if (t < 0.f || t > 1.f) continue;
      const float v0 = (-dx * s + dy * c);
      const float tf = t * 64.f;
      int pi = (int)tf; if (pi > 63) pi = 63;
      const float pf = tf - (float)pi;
      // interpolate the profile and the spine: reading them at the nearest step left half-pixel
      // stair-cases in the silhouette, which read as a nick in the neck on the small screen
      const float pq0 = (float)koiPQ[pi], pq1 = (float)koiPQ[pi + 1];
      const float hw = Wd * (pq0 + (pq1 - pq0) * pf) * (1.f / 200.f);
      if (hw < 0.45f) continue;
      const float bf = t * 24.f;
      int bi = (int)bf; if (bi > 23) bi = 23;
      const float b0 = koiBend[bi], b1 = koiBend[bi + 1];
      const float qa = fabsf(v0 - (b0 + (b1 - b0) * (bf - (float)bi)));   // distance across
      if (qa > hw * 1.02f) continue;
      const float q = qa * koiIPQ[pi] * invWd;                  // -1 .. 1 across, no divide
      float cov = (hw - qa) * 1.6f + 0.5f;
      if (cov > 1.f) cov = 1.f;

      const float qn = v0 > 0.f ? q : -q;                        // signed
      int ji = (int)((qn + 1.f) * 8.f); if (ji < 0) ji = 0; if (ji > 16) ji = 16;
      const float tfp = t * 32.f;
      int ti = (int)tfp; if (ti > 31) ti = 31;
      const float tp = tfp - (float)ti;
      // jitter the patch lookup: real sumi and hi plates have ragged, blotchy edges,
      // never the clean transverse bands a straight table read gives
      const uint32_t h1 = hh(x * 5 + 3, y * 7 + 1);
      int ti2 = ti + (int)((h1 >> 10) & 3) - 1;
      int ji2 = ji + (int)((h1 >> 20) & 3) - 1;
      if (ti2 < 0) ti2 = 0; if (ti2 > 31) ti2 = 31;
      if (ji2 < 0) ji2 = 0; if (ji2 > 16) ji2 = 16;
      const float m0 = koiPatch[kind][ti2][ji2], m1 = koiPatch[kind][ti2 + 1][ji2];
      const float m = (m0 + (m1 - m0) * tp) * (1.f / 255.f);
      float rr = br + (pr - br) * m, gg = bg + (pg - bg) * m, bl = bb + (pb - bb) * m;

      const float qq = q * q;
      // rounded, not plastic: a broad falloff toward both flanks plus light from the upper left
      float sh = 1.07f - 0.62f * qq - 0.12f * qn - 0.05f * t;
      rr *= sh; gg *= sh; bl *= sh;
      const float f = qq * 0.85f;                                            // flanks turn cool and dim
      rr += (cr - rr) * f * 0.62f; gg += (cg - gg) * f * 0.62f; bl += (cb - bl) * f * 0.62f;
      if (q > 0.90f) {                                                       // soft dark outline
        const float k2 = clampf((q - 0.90f) * 8.f, 0.f, 1.f);
        rr += (26.f - rr) * k2 * 0.62f; gg += (38.f - gg) * k2 * 0.62f; bl += (40.f - bl) * k2 * 0.62f;
      }
      const float dv2 = qn - 0.24f;
      const float sp = 1.f - dv2 * dv2 * 9.f;                                // broad wet sheen along the back
      if (sp > 0.f) { const float g2 = sp * 26.f; rr += g2 * 0.55f; gg += g2 * 0.62f; bl += g2 * 0.58f; }
      const int mot = (int)((hh(x * 3 + 7, y * 3 + 11) >> 9) % 9) - 4;         // fine scale mottle
      rr += mot * 0.7f; gg += mot * 0.7f; bl += mot * 0.6f;
      blendPx(x, y, RGB8{ (uint8_t)clampi((int)rr, 0, 255), (uint8_t)clampi((int)gg, 0, 255),
                          (uint8_t)clampi((int)bl, 0, 255) }, (int)(cov * 250.f));
    }
  }

  // paired fins: roots sit inside the flank and both pairs trail backward hugging the body,
  // so they read as attached to the fish instead of as blades floating beside it
  const RGB8 fMem = { (uint8_t)clampi((int)(br * 0.24f + 148.f), 0, 255),
                      (uint8_t)clampi((int)(bg * 0.22f + 152.f), 0, 255),
                      (uint8_t)clampi((int)(bb * 0.22f + 154.f), 0, 255) };
  const RGB8 fRay = { (uint8_t)clampi((int)(br * 0.50f + 92.f), 0, 255),
                      (uint8_t)clampi((int)(bg * 0.42f + 108.f), 0, 255),
                      (uint8_t)clampi((int)(bb * 0.40f + 116.f), 0, 255) };
  for (int sd = -1; sd <= 1; sd += 2) {
    // when steering, the pectorals flare out and brighten to catch water, as in the photos
    const float fl = k.turn > 1.f ? 1.f : (k.turn < 0.f ? 0.f : k.turn);
    const int pa = (int)(62.f + 30.f * fl);
    const float bu = L * 0.145f, bv = (float)sd * Wd * 0.70f;
    const float bx = k.x + c * bu - s * bv, by = k.y + s * bu + c * bv;
    const float fa = k.h + (float)sd * (2.72f - 0.42f * fl + fsin(k.tail * 1.0f) * 0.10f);
    pondFin(bx, by, fa, L * (0.30f + 0.05f * fl), Wd * (0.42f + 0.08f * fl), fMem, fRay, pa, 3.f, 0.0f);

    const float bu2 = -L * 0.20f, bv2 = (float)sd * Wd * 0.52f;
    const float bx2 = k.x + c * bu2 - s * bv2, by2 = k.y + s * bu2 + c * bv2;
    const float fa2 = k.h + (float)sd * (2.80f - 0.30f * fl + fsin(k.tail * 1.0f + 1.4f) * 0.12f);
    pondFin(bx2, by2, fa2, L * 0.20f, Wd * 0.34f, fMem, fRay, 72 + (int)(22.f * fl), 2.f, 0.0f);
  }

  // the mouth: shut it is a short dark line across the tip; open it is a round throat with a pale lip,
  // which is the one thing that tells you a koi is actually taking food off the surface
  const float mo = k.mouth;
  if (mo < 0.22f) {
    for (int i = -1; i <= 1; i++) {
      const float mv = (float)i * Wd * 0.26f;
      blendPx((int)(k.x + c * (L * 0.487f) - s * mv), (int)(k.y + s * (L * 0.487f) + c * mv),
              RGB8{ 34, 30, 30 }, 96);
    }
  } else {
    const float nx = k.x + c * (L * 0.480f), ny = k.y + s * (L * 0.480f);
    const float mw = Wd * (0.16f + 0.26f * mo);      // across the jaw
    const float ml = Wd * (0.10f + 0.20f * mo);      // along the snout: shorter, so it stays a slit
    pondEll(nx, ny, ml, mw, RGB8{ 228, 186, 174 }, (int)(150.f * mo), k.h);   // pale lips
    pondEll(nx + c * 1.0f, ny + s * 1.0f, ml * 0.80f, mw * 0.78f,
            RGB8{ 46, 22, 20 }, (int)(190.f * mo), k.h);                      // the dark throat
    pondEll(nx + c * 1.6f, ny + s * 1.6f, ml * 0.32f, mw * 0.30f,
            RGB8{ 120, 52, 44 }, (int)(110.f * mo), k.h);                     // depth inside
  }

  // eyes sit just behind the brow, and the barbels trail off the corners of the mouth
  for (int sd = -1; sd <= 1; sd += 2) {
    const float bu = L * 0.335f, bv = (float)sd * Wd * 0.70f;
    const float ex = k.x + c * bu - s * bv, ey = k.y + s * bu + c * bv;
    disc(ex + c * 0.4f, ey + s * 0.4f, 1.0f, RGB8{ 16, 16, 18 }, 120);        // socket shadow
    disc(ex, ey, 0.85f, RGB8{ 14, 14, 16 }, 215);
    disc(ex - 0.35f, ey - 0.35f, 0.40f, RGB8{ 172, 172, 176 }, 140);
    // two pale barbels whisker forward from the snout, so the head does not end in a straight cut
    for (int bi = 0; bi < 2; bi++) {
      const float bl = L * (0.045f + 0.020f * (float)bi);
      const float bw = (float)sd * Wd * (0.30f + 0.13f * (float)bi);
      const float bx = k.x + c * (L * 0.50f + bl * 0.5f) - s * bw;
      const float by = k.y + s * (L * 0.50f + bl * 0.5f) + c * bw;
      blendPx((int)bx, (int)by, RGB8{ 156, 168, 158 }, 90);
      blendPx((int)(bx + c * 0.7f), (int)(by + s * 0.7f), RGB8{ 140, 152, 144 }, 70);
    }
  }
}

// ---- moving light: a baked caustic mask sampled at two drifting offsets ----
static uint8_t *pondCaus = nullptr;
static uint8_t CAUS_R[256], CAUS_G[256], CAUS_B[256];   // mask -> additive delta in 5/6/5 units
static void pondBuildCaustic() {
  if (pondCaus) return;
  // small enough for internal RAM, and it is read twice per pixel every frame: keep it off PSRAM
  pondCaus = (uint8_t *)heap_caps_aligned_alloc(64, (size_t)W * H, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!pondCaus) pondCaus = (uint8_t *)heap_caps_aligned_alloc(64, (size_t)W * H, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!pondCaus) return;
  for (int m = 0; m < 256; m++) {                         // light colour of the caustic, pre-scaled
    CAUS_R[m] = (uint8_t)((((m * 88) >> 8) * 108 / 256) >> 3);
    CAUS_G[m] = (uint8_t)((((m * 126) >> 8) * 108 / 256) >> 2);
    CAUS_B[m] = (uint8_t)((((m * 124) >> 8) * 108 / 256) >> 3);
  }
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      // real caustics are the nodal lines of a shallow wave field: thin, curved and
      // unevenly spaced, never a woven diamond mesh
      const float fxx = (float)x, fyy = (float)y;
      const float h = 0.64f * fsin(fxx * 0.171f + fyy * 0.089f + 0.4f)
                    + 0.54f * fsin(fxx * -0.076f + fyy * 0.197f + 1.9f)
                    + 0.46f * fsin(fxx * 0.137f + fyy * -0.150f + 3.1f)
                    + 0.36f * fsin(fxx * 0.225f + fyy * 0.211f + 5.0f)
                    + 0.30f * fsin(fxx * -0.204f + fyy * 0.062f + 2.4f);
      float a = 1.f - fabsf(h) * 1.95f;
      if (a < 0.f) a = 0.f;
      float m = a * a * (3.f - 2.f * a) * (0.35f + 0.65f * a);
      const float br = 0.5f + 0.5f * fsin(fxx * 0.041f + fyy * 0.033f + 0.7f);
      m *= 0.62f + 0.38f * br;
      // broad light pooling, so the middle of the pond is brighter than the corners
      float g = 0.5f + 0.5f * fsin(fxx * 0.011f + fyy * 0.014f + 1.9f);
      g = g * g;
      g = 0.55f + 0.45f * g;
      pondCaus[y * W + x] = (uint8_t)clampi((int)(m * g * 200.f), 0, 255);
    }
  }
}

static void pondCaustics() {
  if (!pondCaus) return;
  const uint32_t tg = (uint32_t)(pond.t * 1000.f);
  // both sheets slide at their own speed and wobble a little, so the light never looks like a sliding texture
  int ox1 = (int)(tg / 450.f + 7.f * fsin(pond.t * 0.7f)) % W, oy1 = (int)(tg / 770.f + 5.f * fcos(pond.t * 0.9f)) % H;
  int ox2 = -(int)(tg / 610.f + 6.f * fcos(pond.t * 0.55f)) % W, oy2 = -(int)(tg / 900.f + 4.f * fsin(pond.t * 0.75f)) % H;
  if (ox2 < 0) ox2 += W; if (oy2 < 0) oy2 += H;
  // the light is soft and low-amplitude, so it is resolved on a 2x2 grid and stamped into
  // all four pixels: half the work, and the caustic mesh is smooth enough that it cannot show
  for (int y = 0; y < H; y += 2) {
    const uint8_t *r0 = pondCaus + ((y + oy1) % H) * W;
    const uint8_t *r1 = pondCaus + ((y + oy2) % H) * W;
    const bool y2 = (y + 1) < H;
    uint16_t *row = fb + y * W;
    uint16_t *row2 = row + W;
    for (int x = (ox1 & 1); x < W; x += 2) {
      int p1 = x + ox1; if (p1 >= W) p1 -= W;
      int p2 = x + ox2; if (p2 >= W) p2 -= W;
      const int m0 = r0[p1], m1 = r1[p2];
      const int m = m0 > m1 ? m0 : m1;
      if (m < 24) continue;
      const int dr = CAUS_R[m], dg = CAUS_G[m], db = CAUS_B[m];
      for (int dy = 0; dy < (y2 ? 2 : 1); dy++) {
        uint16_t *q = dy ? row2 : row;
        for (int dx = 0; dx < 2; dx++) {
          const int xx = x + dx;
          if (xx >= W) break;
          const uint16_t p = q[xx];
          int r = (p >> 11) + dr; if (r > 31) r = 31;
          int g = ((p >> 5) & 63) + dg; if (g > 63) g = 63;
          int b = (p & 31) + db; if (b > 31) b = 31;
          q[xx] = (uint16_t)((r << 11) | (g << 5) | b);
        }
      }
    }
  }
}

static void renderPond() {
  PondState &p = creatures.pond;
  static uint32_t acc[5] = { 0,0,0,0,0 }; static int nF = 0;
  uint32_t tA = micros();
  if (POND_CAUS) pondCaustics();
  uint32_t tB = micros();
  // surface glitter: sparse flecks that drift and twinkle
  for (int gy = 0; gy < 8; gy++) for (int gx = 0; gx < 10; gx++) {
    const float ph = (float)(gx * 37 + gy * 91);
    const float x = (gx + 0.5f) * (W / 10.f) + (float)isin((uint16_t)(bam(ph) + tph(KT_C1))) * (4.f / 16384.f);
    const float y = (gy + 0.5f) * (H / 8.f) + (float)icos((uint16_t)(bam(ph * 1.7f) + tph(KT_C2))) * (3.f / 16384.f);
    const int q = 8 + ((isin((uint16_t)(bam(ph * 2.3f) + tph(KT_C3))) + 16384) >> 12);
    addPx((int)x, (int)y, 175, 232, 198, q);
    if (q > 17) addPx((int)x + 1, (int)y, 140, 215, 186, q >> 1);
  }
  // deepest first so the nearer fish overlap them
  int order[POND_MAX_KOI];
  for (int i = 0; i < p.nKoi; i++) order[i] = i;
  for (int i = 1; i < p.nKoi; i++) {
    const int cur = order[i];
    int j = i - 1;
    while (j >= 0 && p.koi[order[j]].z < p.koi[cur].z) { order[j + 1] = order[j]; j--; }
    order[j + 1] = cur;
  }
  for (int i = 0; i < p.nKoi; i++) pondDrawKoi(p.koi[order[i]]);
  uint32_t tC = micros();

  for (int i = 0; i < POND_MAX_PELLET; i++) {
    const PondPellet &q = p.pel[i];
    if (!q.on) continue;
    disc(q.x + 0.8f, q.y + 1.f, q.r + 0.9f, RGB8{ 10, 24, 16 }, 100);
    disc(q.x, q.y, q.r, RGB8{ 172, 128, 62 }, 245);
  }
  // pads float on the surface, so they occlude whatever swims underneath
  for (int i = 0; i < POND_PADS; i++) pondDrawPadIndex(i);
  uint32_t tD = micros();
  // surface rings left by tail beats: soft, slightly oval crests that grow and fade
  for (int i = 0; i < POND_MAX_RIPPLE; i++) {
    const PondRipple &r = p.rip[i];
    if (!r.on) continue;
    const float fade = 1.f - r.t;
    const float f2 = fade * fade;
    if (f2 <= 0.03f) continue;
    const int qa = (int)(f2 * 118.f * r.a);
    const float ph = r.x * 0.13f + r.y * 0.07f;
    for (int ring = 0; ring < 2; ring++) {
      const float rad = ring ? 2.4f + r.t * 19.f : 1.1f + r.t * 9.f;
      const int q = ring ? qa : qa * 3 / 4;
      const int n = 44 + (int)(rad * 8.f);
      for (int a = 0; a < n; a++) {
        const float an = (float)a * (TAUF / (float)n);
        // never a perfect circle: it breathes, goes a touch oval, and fades on the far side
        const float wob = 1.f + 0.10f * fsin(an * 3.f + ph) + 0.055f * fsin(an * 5.f - ph * 1.7f);
        const float rr = rad * wob;
        const float px = r.x + fcos(an) * rr, py = r.y + fsin(an) * rr * 0.82f;
        const int qq = (int)((float)q * (0.45f + 0.55f * (0.5f + 0.5f * fsin(an - 0.9f))));
        if (qq <= 0) continue;
        blendFx(px, py, RGB8{ 208, 248, 228 }, qq);
      }
    }
  }
  uint32_t tE = micros();
  acc[0] += tB - tA; acc[1] += tC - tB; acc[2] += tD - tC; acc[3] += tE - tD; acc[4] += tE - tA;
  if (++nF >= 60) {
    printf("PONDPROF caus %lu koi %lu pads %lu rip %lu tot %lu (us/frame)\n",
           (unsigned long)(acc[0] / nF), (unsigned long)(acc[1] / nF), (unsigned long)(acc[2] / nF),
           (unsigned long)(acc[3] / nF), (unsigned long)(acc[4] / nF));
    acc[0]=acc[1]=acc[2]=acc[3]=acc[4]=0; nF = 0;
  }
}
