#!/usr/bin/env python3
"""奶家人街区 —— 场景两张程序纹理生成器（原创，纯标准库）

生成（线性 RGB 直接写入 0..255）：
  assets/textures/brick.ppm   #5 砖纹广场（256×256，可平铺）
  assets/textures/stripe.ppm  #8 条纹招牌（180×128，9 条竖条纹，u=0.5 位于黄条中央）

用法: python tools/gen_textures.py
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX = os.path.join(ROOT, "assets", "textures")


def clamp01(x):
    return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def hash01(a, b, c=0):
    x = (a * 374761393 + b * 668265263 + c * 1442695041 + 1013904223) & 0xFFFFFFFF
    x = ((x ^ (x >> 13)) * 1274126177) & 0xFFFFFFFF
    x ^= x >> 16
    return (x & 0xFFFFFF) / float(0xFFFFFF)


def write_ppm(path, w, h, pixels):
    with open(path, "wb") as f:
        f.write(b"P6\n%d %d\n255\n" % (w, h))
        for r, g, b in pixels:
            f.write(bytes((int(clamp01(r) * 255.0 + 0.5), int(clamp01(g) * 255.0 + 0.5),
                           int(clamp01(b) * 255.0 + 0.5))))
    print("%-14s %dx%d linear-PPM" % (os.path.basename(path), w, h))


def build_bricks():
    w = h = 256
    bw, bh, mortar = 64, 32, 4
    px = []
    for y in range(h):
        row = y // bh
        offset = (bw // 2) if (row % 2) else 0
        for x in range(w):
            sx = (x + offset) % w
            col = sx // bw
            lx, ly = sx % bw, y % bh
            if lx < mortar or ly < mortar:
                grain = (hash01(x, y, 7) - 0.5) * 0.04
                c = (0.10 + grain, 0.095 + grain, 0.09 + grain)
            else:
                v = 0.82 + 0.36 * hash01(col, row, 3) + (hash01(x, y, 11) - 0.5) * 0.05
                c = (0.46 * v, 0.21 * v, 0.115 * v)
            px.append(c)
    write_ppm(os.path.join(TEX, "brick.ppm"), w, h, px)


def build_stripes():
    w, h = 180, 128
    stripes = 9
    sw = w // stripes
    px = []
    yellow = (0.92, 0.74, 0.12)
    red = (0.58, 0.08, 0.07)
    for y in range(h):
        shade = 0.92 + 0.08 * (1.0 - y / float(h - 1))
        for x in range(w):
            k = min(stripes - 1, x // sw)
            base = yellow if (k % 2 == 0) else red
            px.append((base[0] * shade, base[1] * shade, base[2] * shade))
    write_ppm(os.path.join(TEX, "stripe.ppm"), w, h, px)


if __name__ == "__main__":
    os.makedirs(TEX, exist_ok=True)
    build_bricks()
    build_stripes()
