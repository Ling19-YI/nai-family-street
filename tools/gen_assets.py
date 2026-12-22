#!/usr/bin/env python3
"""奶家人街区 —— 占位资源生成器（胡智杰）

生成三件原创低模展品（OBJ + MTL）与两张线性 RGB 纹理（PPM P6）：
  assets/models/nailong.obj / .mtl   #1 奶龙（黄，圆胖小龙：角、尾巴、短手短脚）
  assets/models/naidan.obj  / .mtl   #2 奶蛋（奶白，蛋形身体）
  assets/models/naiwa.obj   / .mtl   #3 奶娃（粉，大头娃娃 + 两个小揪揪）
  assets/textures/brick.ppm           #5 砖纹广场（256×256，可平铺）
  assets/textures/stripe.ppm          #8 条纹招牌（180×128，9 条竖条纹，u=0.5 在条纹中央）

所有权与许可：以上网格与纹理均由本脚本程序化生成，为本组原创占位资源，
不含任何第三方模型/贴图；之后若要换成精修模型，保持文件名与对象编号不变即可。
所有文件在仓库内以 LF 保存，线性 RGB 直接写入 0..255。
"""
import math
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS = os.path.join(ROOT, "assets", "models")
TEX = os.path.join(ROOT, "assets", "textures")


# ----------------------------- 向量辅助 -----------------------------
def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def normalize(v):
    length = math.sqrt(dot(v, v))
    if length < 1e-12:
        return (0.0, 1.0, 0.0)
    return (v[0] / length, v[1] / length, v[2] / length)


def rotate_euler(v, deg):
    """先绕 X、再绕 Y、最后绕 Z 旋转（角度制）。"""
    x, y, z = v
    for axis, ang in zip(("x", "y", "z"), deg):
        a = math.radians(ang)
        c, s = math.cos(a), math.sin(a)
        if axis == "x":
            y, z = y * c - z * s, y * s + z * c
        elif axis == "y":
            x, z = x * c + z * s, -x * s + z * c
        else:
            x, y = x * c - y * s, x * s + y * c
    return (x, y, z)


class Mesh:
    """三角网格：每个三角独立存位置/UV/法线索引，绕序按法线自动校正为逆时针。"""

    def __init__(self):
        self.v = []
        self.vt = []
        self.vn = []
        self.f = []

    def add_tri(self, pts, uvs, nrms):
        nrms = [normalize(n) for n in nrms]
        g = cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))
        avg = (sum(n[0] for n in nrms), sum(n[1] for n in nrms), sum(n[2] for n in nrms))
        order = [0, 1, 2] if dot(g, avg) >= 0.0 else [0, 2, 1]
        corners = []
        for i in order:
            self.v.append(pts[i])
            self.vt.append(uvs[i])
            self.vn.append(nrms[i])
            corners.append((len(self.v), len(self.vt), len(self.vn)))
        self.f.append(corners)

    def bounds(self):
        xs = [p[0] for p in self.v]
        ys = [p[1] for p in self.v]
        zs = [p[2] for p in self.v]
        return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


def add_ellipsoid(mesh, center, radii, seg=14, rings=9, rot=None, egg=0.0):
    """参数曲面求值 + 数值法线；egg>0 时上部收窄成蛋形。"""
    rx, ry, rz = radii
    rot = rot or (0.0, 0.0, 0.0)

    def surface(phi, theta):
        cp, sp = math.cos(phi), math.sin(phi)
        ct, st = math.cos(theta), math.sin(theta)
        k = 1.0 - egg * sp if egg else 1.0
        local = (rx * cp * k * ct, ry * sp, rz * cp * k * st)
        rotated = rotate_euler(local, rot)
        return add(center, rotated)

    def frame(phi, theta):
        e = 1e-3
        p = surface(phi, theta)
        du = sub(surface(phi, theta + e), surface(phi, theta - e))
        dv = sub(surface(min(phi + e, math.pi / 2), theta), surface(max(phi - e, -math.pi / 2), theta))
        n = normalize(cross(dv, du))
        return p, n, (theta / (2.0 * math.pi), 0.5 - phi / math.pi)

    def param(phi, theta):
        return frame(max(-math.pi / 2, min(math.pi / 2, phi)), theta)

    for i in range(rings):
        phi0 = -math.pi / 2 + math.pi * i / rings
        phi1 = -math.pi / 2 + math.pi * (i + 1) / rings
        for j in range(seg):
            t0 = 2.0 * math.pi * j / seg
            t1 = 2.0 * math.pi * (j + 1) / seg
            a = param(phi0, t0)
            b = param(phi1, t0)
            c = param(phi1, t1)
            d = param(phi0, t1)
            if i == 0:          # 底极点
                mesh.add_tri([a[0], b[0], c[0]], [a[2], b[2], c[2]], [a[1], b[1], c[1]])
            elif i == rings - 1:  # 顶极点
                mesh.add_tri([a[0], b[0], d[0]], [a[2], b[2], d[2]], [a[1], b[1], d[1]])
            else:
                mesh.add_tri([a[0], b[0], c[0]], [a[2], b[2], c[2]], [a[1], b[1], c[1]])
                mesh.add_tri([a[0], c[0], d[0]], [a[2], c[2], d[2]], [a[1], c[1], d[1]])


def add_cone(mesh, base, direction, height, radius, seg=12):
    """以 base 为底面圆心、沿 direction 伸出 height 的圆锥（带底盖）。"""
    w = normalize(direction)
    helper = (0.0, 0.0, 1.0) if abs(w[2]) < 0.9 else (1.0, 0.0, 0.0)
    u = normalize(cross(w, helper))
    v = normalize(cross(w, u))
    apex = add(base, mul(w, height))
    ring = []
    for j in range(seg + 1):
        t = 2.0 * math.pi * j / seg
        radial = add(mul(u, math.cos(t)), mul(v, math.sin(t)))
        p = add(base, mul(radial, radius))
        n = normalize(add(mul(radial, height), mul(w, radius)))
        ring.append((p, n, (j / seg, 1.0)))
    for j in range(seg):
        p0, n0, uv0 = ring[j]
        p1, n1, uv1 = ring[j + 1]
        apex_uv = (0.5 * (uv0[0] + uv1[0]), 0.0)
        mesh.add_tri([p0, p1, apex], [uv0, uv1, apex_uv], [n0, n1, normalize(add(n0, n1))])
        # 底盖（法线 -w）
        mesh.add_tri([base, p0, p1], [(0.5, 0.5), uv0, uv1], [mul(w, -1.0)] * 3)


def write_obj(name, mesh, kd, ks, ns):
    obj_path = os.path.join(MODELS, name + ".obj")
    mtl_path = os.path.join(MODELS, name + ".mtl")
    with open(mtl_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# 奶家人街区原创占位材质（tools/gen_assets.py 生成）\n")
        f.write("newmtl %s\n" % name)
        f.write("Ka 0.10 0.10 0.10\n")
        f.write("Kd %.4f %.4f %.4f\n" % kd)
        f.write("Ks %.4f %.4f %.4f\n" % ks)
        f.write("Ns %.1f\n" % ns)
        f.write("illum 2\n")
    with open(obj_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# 奶家人街区原创占位模型 # %s（tools/gen_assets.py 生成）\n" % name)
        f.write("mtllib %s.mtl\n" % name)
        f.write("o %s\n" % name)
        for p in mesh.v:
            f.write("v %.4f %.4f %.4f\n" % p)
        for t in mesh.vt:
            f.write("vt %.4f %.4f\n" % t)
        for n in mesh.vn:
            f.write("vn %.4f %.4f %.4f\n" % n)
        f.write("usemtl %s\n" % name)
        f.write("s off\n")
        for tri in mesh.f:
            f.write("f %s\n" % " ".join("%d/%d/%d" % c for c in tri))
    lo, hi = mesh.bounds()
    print("%-8s tris=%-4d verts=%-4d bounds=(%.2f..%.2f, %.2f..%.2f, %.2f..%.2f)" % (
        name, len(mesh.f), len(mesh.v), lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))


# ----------------------------- 三件展品 -----------------------------
def build_nailong():
    m = Mesh()
    # 身体 + 鼓肚皮 + 大头 + 吻部
    add_ellipsoid(m, (0.0, 0.80, 0.0), (0.56, 0.62, 0.48))
    add_ellipsoid(m, (0.0, 0.70, 0.22), (0.44, 0.48, 0.34))
    add_ellipsoid(m, (0.0, 1.64, 0.06), (0.52, 0.45, 0.47))
    add_ellipsoid(m, (0.0, 1.52, 0.42), (0.30, 0.19, 0.22))
    # 眼睛凸起
    add_ellipsoid(m, (-0.21, 1.78, 0.40), (0.09, 0.115, 0.075), seg=10, rings=6)
    add_ellipsoid(m, (0.21, 1.78, 0.40), (0.09, 0.115, 0.075), seg=10, rings=6)
    # 两只小角
    add_cone(m, (-0.23, 2.00, 0.00), (-0.28, 1.0, -0.12), 0.30, 0.085, seg=10)
    add_cone(m, (0.23, 2.00, 0.00), (0.28, 1.0, -0.12), 0.30, 0.085, seg=10)
    # 短手
    add_ellipsoid(m, (-0.58, 0.98, 0.18), (0.15, 0.28, 0.16), rot=(0, 0, -28))
    add_ellipsoid(m, (0.58, 0.98, 0.18), (0.15, 0.28, 0.16), rot=(0, 0, 28))
    # 短脚
    add_ellipsoid(m, (-0.29, 0.12, 0.12), (0.23, 0.12, 0.30))
    add_ellipsoid(m, (0.29, 0.12, 0.12), (0.23, 0.12, 0.30))
    # 尾巴
    add_cone(m, (0.0, 0.60, -0.40), (0.0, -0.38, -1.0), 0.62, 0.20, seg=12)
    write_obj("nailong", m, (0.95, 0.76, 0.16), (0.25, 0.22, 0.12), 24.0)


def build_naidan():
    m = Mesh()
    # 蛋形身体（上窄下宽）+ 小脸 + 眼睛
    add_ellipsoid(m, (0.0, 0.80, 0.0), (0.48, 0.80, 0.45), seg=16, rings=11, egg=0.22)
    add_ellipsoid(m, (0.0, 0.98, 0.34), (0.25, 0.16, 0.13))
    add_ellipsoid(m, (-0.145, 1.08, 0.42), (0.06, 0.078, 0.052), seg=10, rings=6)
    add_ellipsoid(m, (0.145, 1.08, 0.42), (0.06, 0.078, 0.052), seg=10, rings=6)
    # 小短手、小脚
    add_ellipsoid(m, (-0.47, 0.78, 0.06), (0.11, 0.17, 0.11), rot=(0, 0, 24))
    add_ellipsoid(m, (0.47, 0.78, 0.06), (0.11, 0.17, 0.11), rot=(0, 0, -24))
    add_ellipsoid(m, (-0.20, 0.09, 0.10), (0.15, 0.09, 0.20))
    add_ellipsoid(m, (0.20, 0.09, 0.10), (0.15, 0.09, 0.20))
    # 头顶小尖
    add_cone(m, (0.0, 1.54, 0.0), (0.20, 1.0, 0.0), 0.18, 0.075, seg=10)
    write_obj("naidan", m, (0.96, 0.91, 0.78), (0.16, 0.15, 0.13), 16.0)


def build_naiwa():
    m = Mesh()
    # 大头 + 两个小揪揪 + 小身子 + 鼓肚皮
    add_ellipsoid(m, (0.0, 1.34, 0.02), (0.45, 0.42, 0.42))
    add_ellipsoid(m, (-0.34, 1.70, -0.02), (0.16, 0.16, 0.16), seg=12, rings=8)
    add_ellipsoid(m, (0.34, 1.70, -0.02), (0.16, 0.16, 0.16), seg=12, rings=8)
    add_ellipsoid(m, (0.0, 0.58, 0.0), (0.37, 0.46, 0.31))
    add_ellipsoid(m, (0.0, 0.55, 0.22), (0.26, 0.29, 0.15))
    # 小鼻头
    add_ellipsoid(m, (0.0, 1.26, 0.42), (0.10, 0.08, 0.075), seg=10, rings=6)
    # 小手
    add_ellipsoid(m, (-0.42, 0.70, 0.10), (0.12, 0.27, 0.13), rot=(0, 0, -38))
    add_ellipsoid(m, (0.42, 0.70, 0.10), (0.12, 0.27, 0.13), rot=(0, 0, 38))
    # 小短腿
    add_ellipsoid(m, (-0.17, 0.16, 0.04), (0.14, 0.16, 0.16))
    add_ellipsoid(m, (0.17, 0.16, 0.04), (0.14, 0.16, 0.16))
    write_obj("naiwa", m, (0.95, 0.62, 0.55), (0.20, 0.16, 0.15), 20.0)


# ----------------------------- 纹理 -----------------------------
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
            f.write(bytes((int(clamp01(r) * 255.0 + 0.5), int(clamp01(g) * 255.0 + 0.5), int(clamp01(b) * 255.0 + 0.5))))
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


def main():
    os.makedirs(MODELS, exist_ok=True)
    os.makedirs(TEX, exist_ok=True)
    build_nailong()
    build_naidan()
    build_naiwa()
    build_bricks()
    build_stripes()


if __name__ == "__main__":
    main()
