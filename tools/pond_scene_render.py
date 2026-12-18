# -*- coding: utf-8 -*-
# 1:1 port of main/pond.h drawing code (water, pads, koi, pellets, ripples, caustics)
# rendered at S x device resolution, float RGB, no 5-6-5 quantisation -> clean PNG
import math, zlib, struct, sys

S = 2
W, H = 320 * S, 240 * S
TAU = math.pi * 2
POND_PADS = 10

# ---------------- canvas ----------------
img = [0.0] * (W * H * 3)

def blend(x, y, c, a):
    x = int(x); y = int(y)
    if x < 0 or y < 0 or x >= W or y >= H or a <= 0:
        return
    i = (y * W + x) * 3
    a = a / 256.0
    if a > 1.0: a = 1.0
    img[i]   += (c[0] - img[i]) * a
    img[i+1] += (c[1] - img[i+1]) * a
    img[i+2] += (c[2] - img[i+2]) * a

def addpx(x, y, r, g, b, q):
    x = int(x); y = int(y)
    if x < 0 or y < 0 or x >= W or y >= H or q <= 0:
        return
    i = (y * W + x) * 3
    k = q / 256.0
    img[i]   += r * k
    img[i+1] += g * k
    img[i+2] += b * k

def hsh(x, y):
    h = (int(x) * 374761393 + int(y) * 668265263) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return h ^ (h >> 16)

def clampf(v, lo, hi): return lo if v < lo else (hi if v > hi else v)

def dev(x, y):
    return int(x / S), int(y / S)

# ---------------- geometry ----------------
PADDEF = [(0.155, 0.245, 21.0), (0.600, 0.155, 16.0), (0.865, 0.575, 18.0),
          (0.315, 0.775, 17.0), (0.545, 0.605, 12.0), (0.045, 0.635, 15.0),
          (0.235, 0.135, 8.0), (0.700, 0.720, 10.0), (0.760, 0.180, 7.0),
          (0.400, 0.520, 6.0)]
PEBDEF = [(0.20, 0.58, 13.0, 8.0, 1), (0.47, 0.26, 9.0, 6.0, 0), (0.75, 0.47, 12.0, 7.0, 1),
          (0.35, 0.92, 9.0, 6.0, 0), (0.90, 0.88, 10.0, 6.0, 1), (0.10, 0.86, 8.0, 5.0, 0),
          (0.62, 0.86, 7.0, 5.0, 1), (0.30, 0.40, 6.0, 4.0, 0), (0.86, 0.20, 6.0, 4.0, 1)]

pads = []
for (fx, fy, r) in PADDEF:
    pads.append({'x': fx * W, 'y': fy * H, 'r': r * S, 'flower': (fx == 0.600 or fx == 0.545),
                 'bloom': 0.0})

# ---------------- water ----------------
MQ = 340.0
def build_water():
    cx, cy = W * 0.44, H * 0.40
    invx, invy = 1.0 / (W * 0.70), 1.0 / (H * 0.86)
    for y in range(H):
        dy0 = (y - cy) * invy
        for x in range(W):
            dx = (x - cx) * invx
            rr2 = dx * dx + dy0 * dy0
            kk = 1.0 / (1.0 + rr2 * 1.5)
            kk = kk * kk * (3.0 - 2.0 * kk)
            n = (hsh(*dev(x, y)) >> 11) % 5 - 2
            r = (7.0 + 17.0 * kk) * MQ / 256.0 + n
            g = (30.0 + 40.0 * kk) * MQ / 256.0 + n * 2
            b = (38.0 + 36.0 * kk) * MQ / 256.0 + n
            for (pfx, pfy, prx, pry, warm) in PEBDEF:
                px, py = pfx * W, pfy * H
                ex = (x + 0.5 - px) / (prx * S)
                ey = (y + 0.5 - py) / (pry * S)
                q = ex * ex + ey * ey
                if q < 1.0:
                    l = (1.0 - q) ** 1.4
                    lift = 1.0 - 0.35 * (ex * 0.7 + ey * 0.7)
                    k9 = int(l * lift * 3.5)
                    r += (34 if warm else 22) * k9 / 256.0
                    g += (29 if warm else 20) * k9 / 256.0
                    b += 16 * k9 / 256.0
                elif q < 1.30:
                    k9 = int((1.30 - q) * 60.0)
                    r -= r * k9 / 256.0; g -= g * k9 / 256.0; b -= b * k9 / 256.0
            for p in pads:
                sx2 = (x + 0.5 - (p['x'] + 1.0 * S)) / (p['r'] * 0.96)
                sy2 = (y + 0.5 - (p['y'] + 3.0 * S)) / (p['r'] * 0.88)
                sd = sx2 * sx2 + sy2 * sy2
                if sd < 1.0:
                    fq = 1.0 - sd
                    k9 = int(66.0 * fq * fq)
                    r -= r * k9 / 256.0; g -= g * k9 / 256.0; b -= b * k9 / 256.0
            i = (y * W + x) * 3
            img[i] = clampf(r, 0, 255); img[i+1] = clampf(g, 0, 255); img[i+2] = clampf(b, 0, 255)

# ---------------- caustics ----------------
CAUS = None
def build_caustic():
    global CAUS
    CAUS = [0] * ((W//S) * (H//S))
    for y in range(H):
        fyy = y / float(S)
        for x in range(W):
            fxx = x / float(S)
            h = (0.64 * math.sin(fxx * 0.171 + fyy * 0.089 + 0.4)
                 + 0.54 * math.sin(fxx * -0.076 + fyy * 0.197 + 1.9)
                 + 0.46 * math.sin(fxx * 0.137 + fyy * -0.150 + 3.1)
                 + 0.36 * math.sin(fxx * 0.225 + fyy * 0.211 + 5.0)
                 + 0.30 * math.sin(fxx * -0.204 + fyy * 0.062 + 2.4))
            a = 1.0 - abs(h) * 1.95
            if a < 0: a = 0.0
            m = a * a * (3.0 - 2.0 * a) * (0.35 + 0.65 * a)
            br = 0.5 + 0.5 * math.sin(fxx * 0.041 + fyy * 0.033 + 0.7)
            m *= 0.62 + 0.38 * br
            gq = 0.5 + 0.5 * math.sin(fxx * 0.011 + fyy * 0.014 + 1.9)
            gq = gq * gq
            gq = 0.55 + 0.45 * gq
            CAUS[(y//S) * (W//S) + (x//S)] = int(clampf(m * gq * 200.0, 0, 255))

def caustics(t):
    CW, CH = W // S, H // S
    tg = int(t * 1000.0)
    ox1 = int(tg / 450.0 + 7.0 * math.sin(t * 0.7)) % CW
    oy1 = int(tg / 770.0 + 5.0 * math.cos(t * 0.9)) % CH
    ox2 = -int(tg / 610.0 + 6.0 * math.cos(t * 0.55)) % CW
    oy2 = -int(tg / 900.0 + 4.0 * math.sin(t * 0.75)) % CH
    if ox2 < 0: ox2 += CW
    if oy2 < 0: oy2 += CH
    for y in range(H):
        r0 = ((y // S + oy1) % CH) * CW
        r1 = ((y // S + oy2) % CH) * CW
        base = y * W
        for x in range(W):
            p1 = (x // S + ox1) % CW
            p2 = (x // S + ox2) % CW
            m0 = CAUS[r0 + p1]; m1 = CAUS[r1 + p2]
            m = m0 if m0 > m1 else m1
            if m < 24: continue
            # mask -> additive light, in 8-bit units (mirrors CAUS_R/G/B tables)
            dr = (((m * 88) >> 8) * 108 / 256.0) / 8.0
            dg = (((m * 126) >> 8) * 108 / 256.0) / 4.0
            db = (((m * 124) >> 8) * 108 / 256.0) / 8.0
            i = (base + x) * 3
            img[i] = clampf(img[i] + dr * 8.0, 0, 255)
            img[i+1] = clampf(img[i+1] + dg * 4.0, 0, 255)
            img[i+2] = clampf(img[i+2] + db * 8.0, 0, 255)

# ---------------- pads ----------------
def pond_ell(cx, cy, rx, ry, c, a, rot):
    ca, sa = math.cos(rot), math.sin(rot)
    R = int((rx if rx > ry else ry) + 2)
    imin = 1.0 / (rx if rx < ry else ry)
    for y in range(int(cy) - R, int(cy) + R + 1):
        dy = y + 0.5 - cy
        for x in range(int(cx) - R, int(cx) + R + 1):
            dx = x + 0.5 - cx
            ex = (dx * ca + dy * sa) / rx
            ey = (-dx * sa + dy * ca) / ry
            d = math.sqrt(ex * ex + ey * ey)
            cov = (1.0 - d) * imin * 2.0
            if cov <= 0: continue
            if cov > 1.0: cov = 1.0
            blend(x, y, c, int(cov * a))

def draw_flower(cx, cy, fr, open_, t):
    sw = math.sin(t * 0.5 + cx * 0.06) * 0.10
    if open_ < 0.10:
        pond_ell(cx, cy - fr * 0.16, fr * 0.22, fr * 0.44, (214, 128, 158), 225, -1.35 + sw)
        pond_ell(cx, cy - fr * 0.24, fr * 0.13, fr * 0.30, (240, 172, 194), 235, -1.35 + sw)
        return
    o = open_ * open_ * (3.0 - 2.0 * open_)
    for ring in (2, 1, 0):
        n = 11 if ring == 2 else (9 if ring == 1 else 6)
        rr = fr * (0.12 + 0.30 * o) * (0.55 + 0.45 * (2 - ring) * 0.5)
        ln = fr * (0.34 + 0.30 * o) * (1.0 if ring == 2 else (0.86 if ring == 1 else 0.66))
        wid = ln * (0.33 if ring == 2 else (0.31 if ring == 1 else 0.29))
        col = (246, 162, 190) if ring == 2 else ((252, 202, 216) if ring == 1 else (255, 240, 242))
        tip = (232, 130, 164) if ring == 2 else (244, 176, 198)
        for i in range(n):
            a = i * (TAU / n) + (0.35 if ring == 1 else 0.0) + (0.62 if ring == 0 else 0.0) + sw * (1.0 if ring == 2 else 0.5)
            px = cx + math.cos(a) * rr
            py = cy + math.sin(a) * rr
            pond_ell(px, py, ln * 0.50, wid, col, 218 + ring * 10, a)
            pond_ell(px + math.cos(a) * ln * 0.40, py + math.sin(a) * ln * 0.40,
                     ln * 0.26, wid * 0.62, tip, 165, a)
    if o > 0.45:
        pond_ell(cx, cy, fr * 0.15, fr * 0.15, (246, 222, 138), 240, 0)
        pond_ell(cx, cy, fr * 0.08, fr * 0.08, (226, 190, 96), 220, 0)
        for i in range(5):
            a = i * (TAU / 5.0) + 0.3
            addpx(cx + math.cos(a) * fr * 0.10, cy + math.sin(a) * fr * 0.10, 60, 44, 26, 120)
    else:
        pond_ell(cx, cy, fr * 0.10, fr * 0.10, (250, 214, 120), 210, 0)

def draw_pad(idx, t):
    p = pads[idx]
    bob = math.sin(t * 0.55 + p['x'] * 0.07) * 0.45 * S
    cx, cy = p['x'], p['y'] + bob
    r = p['r']
    rx, ry = r, r * 0.93
    irx, iry = 1.0 / rx, 1.0 / ry
    na = p['x'] * 0.11 + p['y'] * 0.05
    nax, nay = math.cos(na), math.sin(na)
    seed = idx * 91
    for y in range(int(cy - ry - 3), int(cy + ry + 5) + 1):
        ey = (y + 0.5 - cy) * iry
        for x in range(int(cx - rx - 5), int(cx + rx + 5) + 1):
            ex = (x + 0.5 - cx) * irx
            d2 = ex * ex + ey * ey
            if d2 >= 1.0: continue
            wav = 1.0 + 0.045 * (ex * ex - ey * ey) + 0.075 * ex * ey
            d = math.sqrt(d2) * wav
            if d >= 1.0: continue
            if d > 0.20 and (ex * nax + ey * nay) / (math.sqrt(d2) + 1e-4) > 0.9955: continue
            inn = 1.0 - d
            lift = 0.5 + 0.5 * (-ex * 0.7 - ey * 0.7)
            zz = ex / (d + 1e-4)
            t1 = 2.0 * zz * zz - 1.0
            v8 = clampf((t1 - 0.72) * 5.0, 0, 1) * clampf((d - 0.20) * 5.0, 0, 1)
            X, Y = dev(x, y)
            nn = (hsh(X + seed, Y) % 5) - 2
            t2 = 2.0 * t1 * t1 - 1.0
            t4 = 2.0 * t2 * t2 - 1.0
            t8 = 2.0 * t4 * t4 - 1.0
            t16 = 2.0 * t8 * t8 - 1.0
            vine = t16 ** 3 if t16 > 0 else 0.0
            vine *= clampf((d - 0.16) * 4.0, 0, 1) * clampf((0.93 - d) * 6.0, 0, 1)
            rr = 33.0 + 34.0 * inn + 20.0 * v8 + 7.0 * lift + 7.0 * vine + nn
            gg = 70.0 + 44.0 * inn + 34.0 * v8 + 7.0 * lift + 11.0 * vine + nn
            bb = 36.0 + 22.0 * inn + 11.0 * v8 + 4.0 * vine + nn
            if d > 0.86:
                e = (d - 0.86) * 190.0 + 3.0
                rr -= e * 0.8; gg -= e; bb -= e * 0.85
            elif d > 0.72:
                rr += 8.0; gg += 12.0; bb += 4.0
            if d < 0.10:
                rr += 8.0; gg += 12.0; bb += 4.0
            cov = (1.0 - d) * rx * 3.0
            if cov > 1.0: cov = 1.0
            blend(x, y, (clampf(rr, 0, 255), clampf(gg, 0, 255), clampf(bb, 0, 255)), int(cov * 252))
    for i in range(3):
        hb = hsh(seed + i * 17, 5)
        bx = cx + ((hb % 100) * 0.01 - 0.5) * rx * 1.3
        by = cy + (((hb >> 8) % 100) * 0.01 - 0.5) * ry * 1.3
        if ((bx - cx) / rx) ** 2 + ((by - cy) / ry) ** 2 > 0.70: continue
        pond_ell(bx, by, 1.5 * S, 1.5 * S, (208, 236, 216), 145, 0)
        addpx(bx, by - 1.0 * S, 70, 82, 72, 80)
    if p['flower']:
        fx = cx + rx * 0.16
        fy = cy - ry * 0.14
        draw_flower(fx, fy, rx * 0.36, p['bloom'], t)

# ---------------- koi ----------------
KOI_BR = (240, 241, 233); KOI_BG = (241, 186, 236); KOI_BB = (238, 74, 236)
KOP_R = (186, 222, 44);   KOP_G = (26, 126, 46);    KOP_B = (26, 26, 56)

def koi_profile(t):
    if t < 0.32:
        a = t / 0.32
        h = 0.38 + 0.64 * math.sqrt(a)
        if t < 0.04: h *= 0.80 + 0.20 * (t * 25.0)
        return 1.02 if h > 1.02 else h
    if t < 0.60: return 1.02 - 0.20 * ((t - 0.32) / 0.28)
    if t < 0.80: return 0.82 - 0.33 * ((t - 0.60) / 0.20)
    v = 0.49 - 0.25 * ((t - 0.80) / 0.16)
    return 0.10 if v < 0.10 else v

PQ = [0] * 65
IPQ = [1.0] * 65
PATCH = [[[0] * 17 for _ in range(33)] for _ in range(3)]

BLK = [
    [[0.255, 0.05, 0.150, 2.10], [0.545, -0.35, 0.115, 1.55], [0.790, 0.20, 0.090, 1.60],
     [0.070, 0.00, 0.070, 1.10], [0.960, -0.10, 0.035, 0.75]],
    [[0.330, 0.00, 0.300, 1.90], [0.700, 0.15, 0.130, 1.20], [0.900, -0.25, 0.045, 0.55],
     [0.000, 0.00, 0.001, 0.10], [0.000, 0.00, 0.001, 0.10]],
    [[0.150, -0.55, 0.120, 0.90], [0.345, 0.55, 0.130, 0.85], [0.500, -0.50, 0.080, 0.70],
     [0.665, 0.50, 0.140, 1.00], [0.855, -0.40, 0.070, 0.70]],
]

def build_tables():
    for i in range(65):
        pf = koi_profile(i / 64.0)
        PQ[i] = int(pf * 200.0 + 0.5)
        IPQ[i] = 1.0 / (pf if pf >= 0.02 else 0.02)
    for k in range(3):
        for i in range(33):
            t = i / 32.0
            for j in range(17):
                qn = j / 8.0 - 1.0
                m = 0.0
                for b in range(5):
                    bu, bvc, ru, rv = BLK[k][b]
                    du = (t - bu) / ru; dv = (qn - bvc) / rv
                    dd = du * du + dv * dv
                    dd += (0.20 * math.sin(t * 17.0 + qn * 5.0)
                           + 0.14 * math.sin(qn * 9.0 - t * 13.0)
                           + 0.08 * math.sin(t * 41.0 + qn * 21.0))
                    a = (dd - 0.55) * 1.7
                    a = 0.0 if a < 0 else (1.0 if a > 1 else a)
                    mm = 1.0 - a * a * (3.0 - 2.0 * a)
                    if mm > m: m = mm
                PATCH[k][i][j] = int(m * 255.0 + 0.5)

RAYTAB = [math.cos(i * TAU / 64.0) for i in range(64)]
SQRTU = [math.sqrt(i / 32.0) for i in range(33)]
FINWAV = [0.0] * 33
finWavA = 0.0
finWavPh = 0.0

def pond_fin(cx, cy, ang, ln, hw, mem, raycol, alpha, rays, curl):
    global FINWAV
    ca, sa = math.cos(ang), math.sin(ang)
    wavy = finWavA != 0.0
    if wavy:
        FINWAV = [finWavA * SQRTU[i] * math.sin(finWavPh - (i / 32.0) * 3.1) for i in range(33)]
    R = int(ln + 3)
    iLn = 32.0 / ln
    dr = mem[0] - raycol[0]; dg = mem[1] - raycol[1]; db = mem[2] - raycol[2]
    for y in range(int(cy) - R, int(cy) + R + 1):
        dy = y + 0.5 - cy
        for x in range(int(cx) - R, int(cx) + R + 1):
            dx = x + 0.5 - cx
            uu = (dx * ca + dy * sa) * iLn
            if uu < 0.0 or uu > 32.0: continue
            u = uu / 32.0
            su = SQRTU[int(uu)]
            v = (-dx * sa + dy * ca)
            v -= curl * u * u * ln
            if wavy: v -= FINWAV[int(uu)]
            wid = hw * (0.50 + 1.25 * su) * (1.0 - 0.35 * u * u * u)
            wid *= 1.0 + 0.035 * RAYTAB[int((u * 2.2 + (0.30 if v < 0 else 0.10)) * 47) & 63]
            if wid < 0.4: continue
            av = abs(v) / wid
            if av > 1.0: continue
            edge = 1.0 - av
            cov = edge * (1.45 - 0.45 * av)
            cov *= 1.0 - 0.62 * u * u * su
            if cov < 0.03: continue
            rq = (0.86 + 0.14 * RAYTAB[int(av * rays * 47) & 63]) * (0.22 + 0.78 * u)
            c = (clampf(raycol[0] + dr * rq, 0, 255), clampf(raycol[1] + dg * rq, 0, 255),
                 clampf(raycol[2] + db * rq, 0, 255))
            blend(x, y, c, int(cov * alpha))

def draw_koi(k):
    global finWavA, finWavPh
    c, s = math.cos(k['h']), math.sin(k['h'])
    sc = 1.05 - 0.18 * k['z']
    L = 60.0 * (W / 320.0) * sc
    Wd = L * 0.132
    kind = int(k['kind'])
    haze = 1.0 - 0.26 * k['z']
    br = clampf(KOI_BR[kind] * haze + 16.0 * (1 - haze), 0, 255)
    bg = clampf(KOI_BG[kind] * haze + 44.0 * (1 - haze), 0, 255)
    bb = clampf(KOI_BB[kind] * haze + 38.0 * (1 - haze), 0, 255)
    pr = clampf(KOP_R[kind] * haze + 16.0 * (1 - haze), 0, 255)
    pg = clampf(KOP_G[kind] * haze + 44.0 * (1 - haze), 0, 255)
    pb = clampf(KOP_B[kind] * haze + 38.0 * (1 - haze), 0, 255)
    cr = clampf(96.0 * haze + 16.0 * (1 - haze), 0, 255)
    cg = clampf(128.0 * haze + 44.0 * (1 - haze), 0, 255)
    cb = clampf(150.0 * haze + 38.0 * (1 - haze), 0, 255)

    pond_ell(k['x'] + 2.5 * S + 5 * S * k['z'], k['y'] + 3.5 * S + 5 * S * k['z'],
             L * 0.26, L * 0.11, (4, 18, 14), int(46 - 12 * k['z']), k['h'])

    amp = 0.24 + 0.30 * k['turn'] + 1.20 * k['v']
    trn = 0.92 * min(k['turn'], 1.15) * (-1.0 if k['hv'] >= 0 else 1.0)
    ph = k['tail'] * 1.15
    hds = Wd * 0.035 * amp * math.sin(ph + 0.9)
    bend = [0.0] * 25
    for i in range(25):
        t = i / 24.0
        tw = 0.05 + 1.55 * t * t + 0.30 * t
        hu = t / 0.30
        hd = (1 - hu) ** 2 if hu < 1 else 0.0
        bend[i] = tw * Wd * amp * math.sin(ph - t * 3.55) + Wd * trn * (0.30 * t + 0.75 * t * t) - hds * hd

    tailLen = L * 0.36
    tbx = k['x'] - c * L * 0.49 - s * bend[24]
    tby = k['y'] - s * L * 0.49 + c * bend[24]
    tling = 0.55 * math.atan((bend[24] - bend[16]) / (L * 0.333))
    mT = PATCH[kind][31][8] / 255.0
    tr0 = clampf(br + (pr - br) * mT, 0, 255)
    tg0 = clampf(bg + (pg - bg) * mT, 0, 255)
    tb0 = clampf(bb + (pb - bb) * mT, 0, 255)
    tMem = (tr0 + (232 - tr0) * 72 / 100.0, tg0 + (230 - tg0) * 72 / 100.0, tb0 + (226 - tb0) * 72 / 100.0)
    tRay = (tr0 + (226 - tr0) * 16 / 100.0, tg0 + (224 - tg0) * 16 / 100.0, tb0 + (220 - tb0) * 16 / 100.0)
    swb = 0.13 + 0.075 * math.sin(ph - 1.85)
    fanSp = 0.82 + 0.05 * math.sin(ph - 1.55) + 0.12 * amp
    finWavA = Wd * (0.20 + 0.07 * amp)
    finWavPh = ph - 1.5
    pond_fin(tbx, tby, k['h'] + math.pi + tling + swb, tailLen, Wd * fanSp, tMem, tRay, 128, 2.0, -0.16)
    pond_fin(tbx, tby, k['h'] + math.pi + tling - swb, tailLen, Wd * fanSp, tMem, tRay, 128, 2.0, 0.16)
    finWavA = Wd * 0.14
    pond_fin(tbx, tby, k['h'] + math.pi + tling, tailLen * 0.86, Wd * 0.46, tMem, tRay, 100, 2.0, 0.16)
    finWavA = 0.0

    ex0 = L * 0.56
    iL = 1.0 / L
    invWd = 1.0 / Wd
    for y in range(int(k['y'] - ex0), int(k['y'] + ex0) + 1):
        for x in range(int(k['x'] - ex0), int(k['x'] + ex0) + 1):
            dx = x + 0.5 - k['x']; dy = y + 0.5 - k['y']
            u = dx * c + dy * s
            t = 0.5 - u * iL
            if t < 0.0 or t > 1.0: continue
            v0 = -dx * s + dy * c
            tf = t * 64.0
            pi = int(tf)
            if pi > 63: pi = 63
            pf = tf - pi
            hw = Wd * (PQ[pi] + (PQ[pi + 1] - PQ[pi]) * pf) / 200.0
            if hw < 0.45: continue
            bf = t * 24.0
            bi = int(bf)
            if bi > 23: bi = 23
            b0, b1 = bend[bi], bend[bi + 1]
            qa = abs(v0 - (b0 + (b1 - b0) * (bf - bi)))
            if qa > hw * 1.02: continue
            q = qa * IPQ[pi] * invWd
            cov = (hw - qa) * 1.6 + 0.5
            if cov > 1.0: cov = 1.0
            qn = q if v0 > 0 else -q
            ji = int((qn + 1.0) * 8.0)
            ji = 0 if ji < 0 else (16 if ji > 16 else ji)
            tfp = t * 32.0
            ti = int(tfp)
            if ti > 31: ti = 31
            tp = tfp - ti
            X, Y = dev(x, y)
            h1 = hsh(X * 5 + 3, Y * 7 + 1)
            ti2 = ti + ((h1 >> 10) & 3) - 1
            ji2 = ji + ((h1 >> 20) & 3) - 1
            ti2 = 0 if ti2 < 0 else (31 if ti2 > 31 else ti2)
            ji2 = 0 if ji2 < 0 else (16 if ji2 > 16 else ji2)
            m0 = PATCH[kind][ti2][ji2]; m1 = PATCH[kind][ti2 + 1][ji2]
            m = (m0 + (m1 - m0) * tp) / 255.0
            rr = br + (pr - br) * m; gg = bg + (pg - bg) * m; bl = bb + (pb - bb) * m
            qq = q * q
            sh = 1.07 - 0.62 * qq - 0.12 * qn - 0.05 * t
            rr *= sh; gg *= sh; bl *= sh
            f = qq * 0.85
            rr += (cr - rr) * f * 0.62; gg += (cg - gg) * f * 0.62; bl += (cb - bl) * f * 0.62
            if q > 0.90:
                k2 = clampf((q - 0.90) * 8.0, 0, 1)
                rr += (26 - rr) * k2 * 0.62; gg += (38 - gg) * k2 * 0.62; bl += (40 - bl) * k2 * 0.62
            dv2 = qn - 0.24
            sp = 1.0 - dv2 * dv2 * 9.0
            if sp > 0:
                g2 = sp * 26.0
                rr += g2 * 0.55; gg += g2 * 0.62; bl += g2 * 0.58
            mot = ((hsh(X * 3 + 7, Y * 3 + 11) >> 9) % 9) - 4
            rr += mot * 0.7; gg += mot * 0.7; bl += mot * 0.6
            blend(x, y, (clampf(rr, 0, 255), clampf(gg, 0, 255), clampf(bl, 0, 255)), int(cov * 250))

    fMem = (clampf(br * 0.24 + 148, 0, 255), clampf(bg * 0.22 + 152, 0, 255), clampf(bb * 0.22 + 154, 0, 255))
    fRay = (clampf(br * 0.50 + 92, 0, 255), clampf(bg * 0.42 + 108, 0, 255), clampf(bb * 0.40 + 116, 0, 255))
    for sd in (-1, 1):
        fl = 1.0 if k['turn'] > 1 else (0.0 if k['turn'] < 0 else k['turn'])
        pa = int(62 + 30 * fl)
        bu = L * 0.145; bv = sd * Wd * 0.70
        bx = k['x'] + c * bu - s * bv; by = k['y'] + s * bu + c * bv
        fa = k['h'] + sd * (2.72 - 0.42 * fl + math.sin(k['tail']) * 0.10)
        pond_fin(bx, by, fa, L * (0.30 + 0.05 * fl), Wd * (0.42 + 0.08 * fl), fMem, fRay, pa, 3.0, 0.0)
        bu2 = -L * 0.20; bv2 = sd * Wd * 0.52
        bx2 = k['x'] + c * bu2 - s * bv2; by2 = k['y'] + s * bu2 + c * bv2
        fa2 = k['h'] + sd * (2.80 - 0.30 * fl + math.sin(k['tail'] + 1.4) * 0.12)
        pond_fin(bx2, by2, fa2, L * 0.20, Wd * 0.34, fMem, fRay, 72 + int(22 * fl), 2.0, 0.0)

    mo = k['mouth']
    if mo < 0.22:
        for i in (-1, 0, 1):
            mv = i * Wd * 0.26
            blend(k['x'] + c * (L * 0.487) - s * mv, k['y'] + s * (L * 0.487) + c * mv, (34, 30, 30), 96)
    else:
        nx = k['x'] + c * (L * 0.480); ny = k['y'] + s * (L * 0.480)
        mw = Wd * (0.16 + 0.26 * mo)
        ml = Wd * (0.10 + 0.20 * mo)
        pond_ell(nx, ny, ml, mw, (228, 186, 174), int(150 * mo), k['h'])
        pond_ell(nx + c * 1.0 * S, ny + s * 1.0 * S, ml * 0.80, mw * 0.78, (46, 22, 20), int(190 * mo), k['h'])
        pond_ell(nx + c * 1.6 * S, ny + s * 1.6 * S, ml * 0.32, mw * 0.30, (120, 52, 44), int(110 * mo), k['h'])

    for sd in (-1, 1):
        bu = L * 0.335; bv = sd * Wd * 0.70
        ex = k['x'] + c * bu - s * bv; ey = k['y'] + s * bu + c * bv
        pond_ell(ex + c * 0.4 * S, ey + s * 0.4 * S, 1.0 * S, 1.0 * S, (16, 16, 18), 120, 0)
        pond_ell(ex, ey, 0.85 * S, 0.85 * S, (14, 14, 16), 215, 0)
        pond_ell(ex - 0.35 * S, ey - 0.35 * S, 0.40 * S, 0.40 * S, (172, 172, 176), 140, 0)
        for bi in range(2):
            bl_ = L * (0.045 + 0.020 * bi)
            bw = sd * Wd * (0.30 + 0.13 * bi)
            bx = k['x'] + c * (L * 0.50 + bl_ * 0.5) - s * bw
            by = k['y'] + s * (L * 0.50 + bl_ * 0.5) + c * bw
            blend(bx, by, (156, 168, 158), 90)
            blend(bx + c * 0.7 * S, by + s * 0.7 * S, (140, 152, 144), 70)

# ---------------- pellets / ripples ----------------
def pellet(x, y, r):
    pond_ell(x + 0.8 * S, y + 1.0 * S, r + 0.9 * S, r + 0.9 * S, (10, 24, 16), 100, 0)
    pond_ell(x, y, r, r, (172, 128, 62), 245, 0)

def ripple(x, y, tt, a):
    fade = 1.0 - tt
    f2 = fade * fade
    if f2 <= 0.03: return
    qa = int(f2 * 118.0 * a)
    ph = x * 0.13 + y * 0.07
    for ring in range(2):
        rad = (2.4 + tt * 19.0) * S if ring else (1.1 + tt * 9.0) * S
        q = qa if ring else qa * 3 // 4
        n = 44 + int(rad * 8.0)
        for ai in range(n):
            an = ai * (TAU / n)
            wob = 1.0 + 0.10 * math.sin(an * 3.0 + ph) + 0.055 * math.sin(an * 5.0 - ph * 1.7)
            rr = rad * wob
            px = x + math.cos(an) * rr
            py = y + math.sin(an) * rr * 0.82
            qq = int(q * (0.45 + 0.55 * (0.5 + 0.5 * math.sin(an - 0.9))))
            if qq <= 0: continue
            blend(px, py, (208, 248, 228), qq)

# ---------------- scene ----------------
T = 12.3
K = [
    dict(x=W * 0.395, y=H * 0.415, h=1.05, kind=0, tail=1.9, z=0.12, turn=0.30, v=0.05, hv=1.0, mouth=0.55),
    dict(x=W * 0.625, y=H * 0.605, h=-2.45, kind=1, tail=4.2, z=0.26, turn=0.22, v=0.04, hv=-1.0, mouth=0.95),
    dict(x=W * 0.255, y=H * 0.705, h=1.30, kind=2, tail=0.7, z=0.40, turn=0.18, v=0.03, hv=1.0, mouth=0.0),
]

def main():
    build_tables()
    build_water()
    build_caustic()
    caustics(T)
    # glitter
    for gy in range(8):
        for gx in range(10):
            ph = gx * 37 + gy * 91
            x = (gx + 0.5) * (W / 10.0) + math.sin(ph) * 4.0 * S
            y = (gy + 0.5) * (H / 8.0) + math.cos(ph * 1.7) * 3.0 * S
            q = 8 + int((math.sin(ph * 2.3) + 1) * 0.5 * 8)
            addpx(x, y, 175, 232, 198, q)
            if q > 17:
                addpx(x + S, y, 140, 215, 186, q // 2)
    for k in sorted(K, key=lambda q: -q['z']):
        draw_koi(k)
    for (px, py, pr) in ((0.500 * W, 0.545 * H, 2.0 * S), (0.538 * W, 0.575 * H, 1.7 * S),
                         (0.472 * W, 0.580 * H, 1.6 * S), (0.512 * W, 0.605 * H, 1.9 * S)):
        ripple(px, py, 0.42, 1.6)
        pellet(px, py, pr)
    pads[5]['bloom'] = 0.0
    pads[4]['bloom'] = 0.85
    for i in range(POND_PADS):
        draw_pad(i, T)
    for (px, py) in ((0.44 * W, 0.52 * H), (0.30 * W, 0.68 * H)):
        ripple(px, py, 0.30, 1.2)

    # ---------- png ----------
    # display lift: the panel is emissive and the pond reads much brighter on glass than the
    # raw 5-6-5 values suggest. One global curve keeps every element consistent.
    GAMMA, GAIN = 0.90, 1.12
    SAT, CON = 1.38, 1.10
    lut = [int(clampf(255.0 * ((i / 255.0) ** GAMMA) * GAIN, 0, 255)) for i in range(256)]
    R = int(sys.argv[2]) if len(sys.argv) > 2 else 3      # nearest-neighbour zoom: a magnified panel frame
    rows = []
    for y in range(H):
        line = bytearray()
        for x in range(W):
            i = (y * W + x) * 3
            r = lut[int(clampf(img[i], 0, 255))]
            g = lut[int(clampf(img[i+1], 0, 255))]
            b = lut[int(clampf(img[i+2], 0, 255))]
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            r = lum + (r - lum) * SAT; g = lum + (g - lum) * SAT; b = lum + (b - lum) * SAT
            r = 255.0 * ((r / 255.0 - 0.5) * CON + 0.5)
            g = 255.0 * ((g / 255.0 - 0.5) * CON + 0.5)
            b = 255.0 * ((b / 255.0 - 0.5) * CON + 0.5)
            px = bytes((int(clampf(r, 0, 255)), int(clampf(g, 0, 255)), int(clampf(b, 0, 255))))
            line += px * R
        rows.append(bytes(line))
    raw = bytearray()
    for line in rows:
        for _ in range(R):
            raw.append(0)
            raw += line
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W * R, H * R, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
    out = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\WorkBuddy\glowtank\pond_scene.png"
    open(out, "wb").write(png)
    print("wrote", out, W * R, "x", H * R, "from", W, "x", H, "bytes", len(png))

main()









