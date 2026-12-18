# Koi art laboratory: three fish at 2x supersample on pond water, no pads/caustics.
# Everything here is the same maths that will be ported into main/pond.h.
import math, struct, zlib, sys

W, H = 640, 480          # 320x240 at 2x
SS = 2

def hsh(x, y):
    x = (x * 0x1f1f1f1f + 0x9e3779b9) & 0xffffffff
    y = (y * 0x85ebca6b + 0xc2b2ae35) & 0xffffffff
    h = (x ^ ((y << 13) & 0xffffffff)) & 0xffffffff
    h = (h ^ (h >> 15)) * 0x27d4eb2f & 0xffffffff
    return (h ^ (h >> 13)) & 0xffffffff

def pack(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.p = [[0] * w for _ in range(h)]
    def blend(self, x, y, c, a):
        if x < 0 or y < 0 or x >= self.w or y >= self.h or a <= 0:
            return
        if a > 255: a = 255
        old = self.p[y][x]
        r = (old >> 11) << 3; g = ((old >> 5) & 63) << 2; b = (old & 31) << 3
        r += (c[0] - r) * a >> 8; g += (c[1] - g) * a >> 8; b += (c[2] - b) * a >> 8
        self.p[y][x] = pack(max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)))

cv = Canvas(W, H)
for y in range(H):
    for x in range(W):
        dx = (x - W * 0.44) / (W * 0.70); dy = (y - H * 0.40) / (H * 0.86)
        rr = dx * dx + dy * dy
        kk = 1.0 / (1.0 + rr * 1.5); kk = kk * kk * (3 - 2 * kk)
        n = ((hsh(x, y) >> 11) % 5) - 2
        cv.p[y][x] = pack(int(10 + 24 * kk) + n, int(36 + 46 * kk) + n * 2, int(44 + 40 * kk) + n)

def sm(a):  # smoothstep
    a = 0.0 if a < 0 else (1.0 if a > 1 else a)
    return a * a * (3 - 2 * a)

# ---------------------------------------------------------------- fins
# A fin is a membrane fanned out from a root: narrow at the base, flaring wide,
# with pale ray striations and a feathered, dissolving tip - the look of the long
# white butterfly-koi fins in the reference shots.
DEBUG_FIN = False
def fin(cx, cy, ang, ln, hw, membrane, raycol, alpha, rays, curl=0.0, wav=0.0, wph=0.0):
    ca, sa = math.cos(ang), math.sin(ang)
    R = int(ln + 3)
    for yy in range(int(cy) - R, int(cy) + R + 1):
        if yy < 0 or yy >= H: continue
        row = cv.p[yy]
        for xx in range(int(cx) - R, int(cx) + R + 1):
            if xx < 0 or xx >= W: continue
            dx, dy = xx + 0.5 - cx, yy + 0.5 - cy
            u = (dx * ca + dy * sa) / ln
            if u < 0.0 or u > 1.0: continue
            v = (-dx * sa + dy * ca)
            v -= curl * u * u * ln                      # the fan sweeps back as it opens
            if wav != 0.0:
                v -= wav * (u ** 0.5) * math.sin(wph - u * 2.6)
            # the fan opens out quickly, then the outer edge curls back in
            wid = hw * (0.50 + 1.25 * (u ** 0.55)) * (1.0 - 0.35 * u ** 3)
            wid *= 1.0 + 0.035 * math.cos((u * 2.2 + (0.30 if v < 0 else 0.10)) * math.pi * 1.5)
            if wid < 0.4: continue
            av = abs(v) / wid
            if av > 1.0: continue
            cov = (1.0 - av ** 2.2) ** 0.55
            # faint ray striations; the membrane between them is brighter, not darker
            ray = 0.86 + 0.14 * math.cos(v / wid * rays * math.pi)
            # only the very trailing edge frays, and only a little
            fray = 1.0
            if u > 0.80:
                fray = 0.72 + 0.28 * (0.5 + 0.5 * math.cos(v / wid * (rays * 2.0) * math.pi))
            a = alpha * cov * (1.0 - 0.62 * u ** 2.5) * fray
            if DEBUG_FIN: a = 255
            if a < 2: continue
            m = ray * (0.22 + 0.78 * u)
            c = (int(raycol[0] + (membrane[0] - raycol[0]) * m),
                 int(raycol[1] + (membrane[1] - raycol[1]) * m),
                 int(raycol[2] + (membrane[2] - raycol[2]) * m))
            old = row[xx]
            r = (old >> 11) << 3; g = ((old >> 5) & 63) << 2; b = (old & 31) << 3
            r += (c[0] - r) * int(a) >> 8; g += (c[1] - g) * int(a) >> 8; b += (c[2] - b) * int(a) >> 8
            row[xx] = pack(max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)))

# ---------------------------------------------------------------- body
def prof(t):
    if t < 0.32:
        h = 0.38 + 0.64 * math.sqrt(t / 0.32)
        if t < 0.04: h *= 0.80 + 0.20 * (t * 25.0)
        return min(h, 1.02)
    if t < 0.60: return 1.02 - 0.20 * ((t - 0.32) / 0.28)
    if t < 0.80: return 0.82 - 0.33 * ((t - 0.60) / 0.20)
    return max(0.17, 0.49 - 0.25 * ((t - 0.80) / 0.16))

# kind 0: kohaku, crimson plates on white
# kind 1: yamabuki ogon, one gold mass
# kind 2: showa, sumi and red
BODY = [(240, 241, 238), (243, 186, 74), (233, 236, 236)]
PATCH = [(186, 26, 26), (222, 126, 26), (44, 46, 56)]
COOL = (84, 122, 138)
BLOBS = [
    # kohaku: two big crimson plates that wrap across the back, a smaller saddle aft,
    # and a cap over the head - never round polka dots
    ((0.255, 0.05, 0.150, 2.10), (0.545, -0.35, 0.115, 1.55), (0.790, 0.20, 0.090, 1.60),
     (0.070, 0.00, 0.070, 1.10), (0.960, -0.10, 0.035, 0.75)),
    ((0.330, 0.00, 0.300, 1.90), (0.700, 0.15, 0.130, 1.20), (0.900, -0.25, 0.045, 0.55),
     (0.000, 0.00, 0.001, 0.10), (0.000, 0.00, 0.001, 0.10)),
    # showa: sumi patches ride the flanks in broken ribbons
    ((0.150, -0.55, 0.120, 0.90), (0.345, 0.55, 0.130, 0.85), (0.500, -0.50, 0.080, 0.70),
     (0.665, 0.50, 0.140, 1.00), (0.855, -0.40, 0.070, 0.70)),
]

def patch(kind, t, qn, x, y):
    m = 0.0
    for (bu, bvc, ru, rv) in BLOBS[kind]:
        du = (t - bu) / ru
        dv = (qn - bvc) / rv
        dd = du * du + dv * dv
        # ragged, blotchy edges: two long sines plus per-pixel grain
        dd += 0.20 * math.sin(t * 17.0 + qn * 5.0) + 0.14 * math.sin(qn * 9.0 - t * 13.0)
        dd += 0.08 * math.sin(t * 41.0 + qn * 21.0)
        dd += (((hsh(x * 3 + 1, y * 3 + 5) >> 9) % 11) - 5) * 0.022
        mm = 1 - sm((dd - 0.55) * 1.7)
        if mm > m: m = mm
    return m

def draw_koi(kx, ky, h, kind, tail, z, bend_amt=0.30, L=120.0, turn_amt=0.0, mouth=0.0):
    c, s = math.cos(h), math.sin(h)
    L = L * (1.05 - 0.18 * z)
    Wd = L * 0.132
    haze = 1.0 - 0.26 * z
    base = tuple(int(BODY[kind][i] * haze + (16, 44, 38)[i] * (1 - haze)) for i in range(3))
    pat = tuple(int(PATCH[kind][i] * haze + (16, 44, 38)[i] * (1 - haze)) for i in range(3))
    cool = tuple(int(COOL[i] * haze + (16, 44, 38)[i] * (1 - haze)) for i in range(3))

    # shadow on the mud
    for yy in range(int(ky - L * 0.5), int(ky + L * 0.5)):
        for xx in range(int(kx - L * 0.5), int(kx + L * 0.5)):
            dx, dy = xx + 0.5 - (kx + 3 + 5 * z), yy + 0.5 - (ky + 4 + 5 * z)
            u = dx * c + dy * s; v = -dx * s + dy * c
            q = (u / (L * 0.30)) ** 2 + (v / (L * 0.10)) ** 2
            if q < 1.0:
                cv.blend(xx, yy, (3, 16, 12), int((1 - q) * (44 - 12 * z)))

    amp = 0.24 + 0.30 * bend_amt
    ph = tail * 1.15
    bend = [((0.05 + 1.55 * (i / 24) ** 2 + 0.30 * (i / 24)) * Wd * amp
             * math.sin(ph - (i / 24) * 3.55))
            + Wd * 0.92 * turn_amt * (0.30 * (i / 24) + 0.75 * (i / 24) ** 2)
            - Wd * 0.035 * amp * math.sin(ph + 0.9) * (max(0.0, 1.0 - (i / 24) / 0.30) ** 2)
            for i in range(25)]

    # caudal fin: body-coloured root, only the trailing edge pales into glass
    tbx = kx - c * L * 0.49 - s * bend[24]
    tby = ky - s * L * 0.49 + c * bend[24]
    tling = 0.55 * math.atan2(bend[24] - bend[16], L * 0.333)   # smoothed trailing tangent
    mT = patch(kind, 0.97, 0.0, 0, 0)
    r0 = tuple(int(base[i] + (pat[i] - base[i]) * mT) for i in range(3))
    mem = tuple(int(r0[i] + ((232, 230, 226)[i] - r0[i]) * 0.72) for i in range(3))
    ray = tuple(int(r0[i] + ((226, 224, 220)[i] - r0[i]) * 0.16) for i in range(3))
    sw = 0.13 + 0.075 * math.sin(tail * 1.15 - 1.85)
    fan_sp = 0.82 + 0.05 * math.sin(tail * 1.15 - 1.55) + 0.12 * amp
    twav = Wd * (0.20 + 0.07 * amp)
    twph = tail * 1.15 - 1.5
    for sd in (-1, 1):
        fin(tbx, tby, h + math.pi + tling + sd * sw, L * 0.36, Wd * fan_sp, mem, ray, 128, 2,
            sd * -0.16, twav, twph)
    fin(tbx, tby, h + math.pi + tling, L * 0.31, Wd * 0.46, mem, ray, 100, 2, 0.16, Wd * 0.14, twph)

    # ---- body
    ex0 = L * 0.52
    for yy in range(int(ky - ex0), int(ky + ex0)):
        if yy < 0 or yy >= H: continue
        for xx in range(int(kx - ex0), int(kx + ex0)):
            if xx < 0 or xx >= W: continue
            dx, dy = xx + 0.5 - kx, yy + 0.5 - ky
            u = dx * c + dy * s
            t = 0.5 - u / L
            if t < 0 or t > 1: continue
            v0 = -dx * s + dy * c
            hw = Wd * prof(t)
            if t < 0.05:                                     # round off the snout
                hw *= 1.0 - 0.30 * ((0.03 - t) / 0.03) ** 2
            if hw < 0.5: continue
            qa = abs(v0 - bend[int(t * 24)])
            if qa > hw * 1.0: continue
            qn = (v0 - bend[int(t * 24)]) / hw
            q = abs(qn)
            cov = min(1.0, (hw - qa) * 1.6 + 0.5)

            m = patch(kind, t, qn, xx, yy)
            rr = base[0] + (pat[0] - base[0]) * m
            gg = base[1] + (pat[1] - base[1]) * m
            bb = base[2] + (pat[2] - base[2]) * m
            qq = q * q
            # rounded volume: flanks fall off, belly line darker, head a touch brighter
            sh = 1.07 - 0.62 * qq - 0.12 * qn - 0.05 * t + 0.04 * sm(1.0 - t * 3.0)
            rr *= sh; gg *= sh; bb *= sh
            f = qq * 0.85                                       # flanks pick up the cold water
            rr += (cool[0] - rr) * f * 0.62
            gg += (cool[1] - gg) * f * 0.62
            bb += (cool[2] - bb) * f * 0.62
            if q > 0.90:                                        # soft dark outline
                k2 = min(1.0, (q - 0.90) * 8.0)
                rr += (26 - rr) * k2 * 0.62
                gg += (38 - gg) * k2 * 0.62
                bb += (40 - bb) * k2 * 0.62
            # wet sheen: a bright sliver just left of the spine plus a faint second one
            sp = 1.0 - ((qn - 0.24) ** 2) * 9.0
            if sp > 0:
                g2 = sp * 26
                rr += g2 * 0.55; gg += g2 * 0.62; bb += g2 * 0.58
            sp2 = 1.0 - ((qn + 0.42) ** 2) * 60.0
            if sp2 > 0:
                g2 = sp2 * 14
                rr += g2 * 0.40; gg += g2 * 0.46; bb += g2 * 0.50
            mot = ((hsh(xx * 2 + 7, yy * 2 + 11) >> 9) % 9) - 4          # scale mottle
            rr += mot * 0.75; gg += mot * 0.75; bb += mot * 0.65
            cv.blend(xx, yy, (int(max(0, min(255, rr))), int(max(0, min(255, gg))), int(max(0, min(255, bb)))),
                     int(cov * 252))

    # ---- paired fins: big sweeping pectorals, smaller pelvics
    pmem = (238, 244, 246) if kind != 1 else (252, 220, 158)
    pray = (168, 192, 202) if kind != 1 else (224, 166, 88)
    for sd in (-1, 1):
        # roots sit inside the flank, the fans trail backward hugging the body
        bu, bv = L * 0.145, sd * Wd * 0.70
        bx, by = kx + c * bu - s * bv, ky + s * bu + c * bv
        fa = h + sd * (2.55 + math.sin(tail * 1.0) * 0.10)
        fin(bx, by, fa, L * 0.30, Wd * 0.42, pmem, pray, 78, 3, 0.0)
        bu2, bv2 = -L * 0.20, sd * Wd * 0.52
        bx2, by2 = kx + c * bu2 - s * bv2, ky + s * bu2 + c * bv2
        fa2 = h + sd * (2.80 + math.sin(tail * 1.0 + 1.4) * 0.12)
        fin(bx2, by2, fa2, L * 0.20, Wd * 0.34, pmem, pray, 72, 2, 0.0)

    # ---- mouth: shut = short line at the tip; open = pale lips round a dark throat
    if mouth > 0.22:
        def mouth_disc(du0, rl, rw, col, aa):
            nx, ny = kx + c * (L * 0.480 + du0), ky + s * (L * 0.480 + du0)
            R = max(rl, rw) + 2
            for yy in range(int(ny - R), int(ny + R) + 1):
                for xx in range(int(nx - R), int(nx + R) + 1):
                    du = (xx + 0.5 - nx) * c + (yy + 0.5 - ny) * s
                    dv = -(xx + 0.5 - nx) * s + (yy + 0.5 - ny) * c
                    q = (du / rl) ** 2 + (dv / rw) ** 2
                    if q < 1.0:
                        cv.blend(xx, yy, col, int(aa * (1 - 0.35 * q)))
        mw = Wd * (0.16 + 0.26 * mouth)
        ml = Wd * (0.10 + 0.20 * mouth)
        mouth_disc(0.0, ml, mw, (228, 186, 174), 150 * mouth)
        mouth_disc(1.0, ml * 0.80, mw * 0.78, (46, 22, 20), 190 * mouth)
        mouth_disc(1.6, ml * 0.32, mw * 0.30, (120, 52, 44), 110 * mouth)
    else:
        for i in (-1, 0, 1):
            mv = i * Wd * 0.26
            cv.blend(int(kx + c * (L * 0.487) - s * mv), int(ky + s * (L * 0.487) + c * mv), (34, 30, 30), 96)

    # ---- eyes and barbels
    for sd in (-1, 1):
        bu, bv = L * 0.335, sd * Wd * 0.70
        ex, ey = kx + c * bu - s * bv, ky + s * bu + c * bv
        for dy2 in (-1.0, 0.0, 1.0):
            for dx2 in (-1.0, 0.0, 1.0):
                cv.blend(int(ex + dx2), int(ey + dy2), (14, 14, 16), 210)
        cv.blend(int(ex - 0.5), int(ey - 0.5), (168, 168, 172), 150)
        wx = kx + c * (L * 0.47) - s * (sd * Wd * 0.34)
        wy = ky + s * (L * 0.47) + c * (sd * Wd * 0.34)
        cv.blend(int(wx), int(wy), (150, 158, 150), 110)

draw_koi(150, 150, 0.55, 0, 0.4, 0.10, 0.30, 120.0, 0.55, 1.0)
draw_koi(330, 250, 2.30, 1, 1.8, 0.20, 0.55, 120.0, -0.85, 0.55)
draw_koi(470, 400, -0.9, 2, 3.1, 0.05, 0.20)

rows = b''
for y in range(H):
    row = b'\x00'
    for x in range(W):
        p = cv.p[y][x]
        row += bytes((((p >> 11) & 31) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31))
    rows += row

def chunk(tag, data):
    c = tag + data
    return struct.pack('>I', len(data)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)

png = b'\x89PNG\r\n\x1a\n'
png += chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0))
png += chunk(b'IDAT', zlib.compress(rows, 9))
png += chunk(b'IEND', b'')
open('koi_art.png', 'wb').write(png)
print('wrote koi_art.png', W, H)
# ---- zoomed crop of the gold koi, 3x nearest neighbour, to inspect fin attachment
CX0, CY0, CW, CH, K = 240, 150, 200, 200, 3
zr = b''
for y in range(CH * K):
    zr += b'\x00'
    for x in range(CW * K):
        p = cv.p[CY0 + y // K][CX0 + x // K]
        zr += bytes((((p >> 11) & 31) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31))
zp = b'\x89PNG\r\n\x1a\n'
zp += chunk(b'IHDR', struct.pack('>IIBBBBB', CW * K, CH * K, 8, 2, 0, 0, 0))
zp += chunk(b'IDAT', zlib.compress(zr, 9))
zp += chunk(b'IEND', b'')
open('koi_zoom.png', 'wb').write(zp)
print('wrote koi_zoom.png')


























