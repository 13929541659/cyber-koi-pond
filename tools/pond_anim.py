# -*- coding: utf-8 -*-
# Drives pond_scene_render.py frame by frame -> PNG sequence for a looping preview GIF.
# Reuses the exact drawing code of main/pond.h (ported), so the motion matches the firmware.
import math, os, struct, sys, zlib, time

SRC = r"C:\Users\Admin\WorkBuddy\glowtank\pond_scene_render.py"
src = open(SRC, encoding="utf-8").read()
src = src.rsplit("\nmain()", 1)[0]
g = {"__name__": "pondanim"}
exec(compile(src, SRC, "exec"), g)

W, H, S = g["W"], g["H"], g["S"]
img, pads = g["img"], g["pads"]
build_tables, build_water, build_caustic = g["build_tables"], g["build_water"], g["build_caustic"]
caustics, draw_koi, draw_pad = g["caustics"], g["draw_koi"], g["draw_pad"]
addpx, blend, ripple, pellet = g["addpx"], g["blend"], g["ripple"], g["pellet"]
clampf = g["clampf"]

build_tables()
build_water()
WATER = list(img)
build_caustic()

# ---------------- display curve (same as the still render) ----------------
GAMMA, GAIN, SAT, CON = 0.90, 1.12, 1.38, 1.10
LUT = [int(clampf(255.0 * ((i / 255.0) ** GAMMA) * GAIN, 0, 255)) for i in range(256)]


def write_png(path):
    rows = []
    for y in range(H):
        line = bytearray()
        for x in range(W):
            i = (y * W + x) * 3
            r = LUT[int(clampf(img[i], 0, 255))]
            gg = LUT[int(clampf(img[i + 1], 0, 255))]
            b = LUT[int(clampf(img[i + 2], 0, 255))]
            lum = 0.299 * r + 0.587 * gg + 0.114 * b
            r = lum + (r - lum) * SAT
            gg = lum + (gg - lum) * SAT
            b = lum + (b - lum) * SAT
            r = 255.0 * ((r / 255.0 - 0.5) * CON + 0.5)
            gg = 255.0 * ((gg / 255.0 - 0.5) * CON + 0.5)
            b = 255.0 * ((b / 255.0 - 0.5) * CON + 0.5)
            line += bytes((int(clampf(r, 0, 255)), int(clampf(gg, 0, 255)), int(clampf(b, 0, 255))))
        rows.append(bytes(line))
    raw = bytearray()
    for line in rows:
        raw.append(0)
        raw += line

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))
    open(path, "wb").write(png)


# ---------------- cast: each koi on a closed elliptical path ----------------
CAST = [
    dict(kind=0, cx=0.42, cy=0.44, ax=0.150, ay=0.105, w=1.0472, ph=0.0, z=0.12, mouth_ph=0.0),
    dict(kind=1, cx=0.63, cy=0.585, ax=0.175, ay=0.120, w=1.0472, ph=2.6, z=0.26, mouth_ph=2.4),
    dict(kind=2, cx=0.285, cy=0.705, ax=0.105, ay=0.075, w=2.0944, ph=4.0, z=0.40, mouth_ph=1.1),
]
FEED = [(0.500, 0.545, 2.0), (0.538, 0.575, 1.7), (0.472, 0.580, 1.6), (0.512, 0.605, 1.9)]


def fish_state(c, t):
    a = c["w"] * t + c["ph"]
    x = c["cx"] * W + c["ax"] * W * math.cos(a)
    y = c["cy"] * H + c["ay"] * H * math.sin(a)
    dx = -c["ax"] * W * c["w"] * math.sin(a)
    dy = c["ay"] * H * c["w"] * math.cos(a)
    # heading in device space (y grows downwards)
    h = math.atan2(dy, dx)
    spd = math.hypot(dx, dy) / 45.0
    curv = abs(math.sin(a - 0.6)) * 0.55
    return dict(x=x, y=y, h=h, kind=c["kind"], z=c["z"],
                tail=t * 3.6 + c["ph"], turn=0.22 + curv * 0.30,
                v=clampf(spd * 0.10, 0.0, 0.30), hv=1.0,
                mouth=clampf(0.18 + 0.72 * (0.5 + 0.5 * math.sin(t * 2.0 + c["mouth_ph"])), 0, 1))


def frame(t):
    img[:] = WATER
    caustics(t)
    for gy in range(8):
        for gx in range(10):
            ph = gx * 37 + gy * 91 + t * 26.0
            x = (gx + 0.5) * (W / 10.0) + math.sin(ph) * 4.0 * S
            y = (gy + 0.5) * (H / 8.0) + math.cos(ph * 1.7) * 3.0 * S
            q = 8 + int((math.sin(ph * 2.3) + 1) * 0.5 * 8)
            addpx(x, y, 175, 232, 198, q)
            if q > 17:
                addpx(x + S, y, 140, 215, 186, q // 2)
    for c in CAST:
        draw_koi(fish_state(c, t))
    for (px, py, pr) in FEED:
        tt = (t * 0.55 + px * 3.1) % 1.0
        ripple(px * W, py * H, tt, 1.5)
        pellet(px * W, py * H, pr * S)
    pads[4]["bloom"] = 0.55 + 0.30 * (0.5 + 0.5 * math.sin(t * 0.5))
    pads[5]["bloom"] = 0.55 + 0.30 * (0.5 + 0.5 * math.sin(t * 0.5 + 2.5))
    for i in range(g["POND_PADS"]):
        draw_pad(i, t)
    for (px, py) in ((0.44 * W, 0.52 * H), (0.30 * W, 0.68 * H)):
        ripple(px, py, (t * 0.4) % 1.0, 1.1)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else r"C:\Users\Admin\WorkBuddy\pond_anim"
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 24
    dt = float(sys.argv[3]) if len(sys.argv) > 3 else 0.12
    os.makedirs(out, exist_ok=True)
    t0 = time.time()
    for i in range(n):
        frame(26.0 + i * dt)
        write_png(os.path.join(out, "f%03d.png" % i))
        print("frame", i, " %.1fs" % (time.time() - t0), flush=True)
    print("done", n)


main()

