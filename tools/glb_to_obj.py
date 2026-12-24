"""Naiwa Hub GLB -> 单材质 OBJ + MTL + PPM 转换与减面工具（纯标准库 + ffmpeg 解图）。

用法:
  python glb_to_obj.py <input.glb> <输出前缀> <目标高度m> [--grid N] [--max-tex 512]

--grid N: 顶点聚类减面（把最长边分成 N 格，格内顶点合并到代表位置；
          每个面的角点仍保留原顶点的 UV / 法线，贴图基本不跑位）。
输出:
  <前缀>.obj / <前缀>.mtl / <前缀>.ppm
说明:
  * 处理奶蛋和奶娃的单材质模型，小奶娃使用 little_to_obj.py；贴图取 baseColorTexture，
    没有则回退到 emissiveTexture（奶蛙 GLB 的配色烘焙在自发光贴图里）。
  * 统一缩放至目标高度、脚底 minY=0、XZ 居中；面朝 +Z。
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile

FFMPEG = "ffmpeg"


# ----------------------------- GLB / accessor -----------------------------

def read_glb(path):
    data = open(path, "rb").read()
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and version == 2, "not a GLB v2"
    off = 12
    js = None
    blob = b""
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8: off + 8 + clen]
        if ctype == 0x4E4F534A:
            js = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            blob = chunk
        off += 8 + clen
    return js, blob


COMP = {
    5120: ("b", 1, 127.0), 5121: ("B", 1, 255.0),
    5122: ("h", 2, 32767.0), 5123: ("H", 2, 65535.0),
    5125: ("I", 4, 4294967295.0), 5126: ("f", 4, 1.0),
}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT2": 4, "MAT3": 9, "MAT4": 16}


def accessor(js, blob, idx):
    a = js["accessors"][idx]
    fmt, size, norm = COMP[a["componentType"]]
    n = NCOMP[a["type"]]
    count = a["count"]
    bv = js["bufferViews"][a["bufferView"]]
    base = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride") or size * n
    out = []
    for i in range(count):
        t = struct.unpack_from("<%d%s" % (n, fmt), blob, base + i * stride)
        if a.get("normalized") and fmt in "bBhHI":
            t = tuple(max(-1.0, v / norm) if fmt in "bh" else v / norm for v in t)
        out.append(t[0] if n == 1 else t)
    return out


# ----------------------------- 矩阵 -----------------------------

def mat_identity():
    return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]


def mat_mul(a, b):
    r = [0.0] * 16
    for i in range(4):
        for j in range(4):
            r[i * 4 + j] = sum(a[i * 4 + k] * b[k * 4 + j] for k in range(4))
    return r


def mat_from_trs(t, q, s):
    x, y, z, w = q
    xx, yy, zz = x * x, y * y, z * z
    xy, xz, yz = x * y, x * z, y * z
    wx, wy, wz = w * x, w * y, w * z
    R = [
        1 - 2 * (yy + zz), 2 * (xy - wz), 2 * (xz + wy),
        2 * (xy + wz), 1 - 2 * (xx + zz), 2 * (yz - wx),
        2 * (xz - wy), 2 * (yz + wx), 1 - 2 * (xx + yy),
    ]
    m = mat_identity()
    for i in range(3):
        for j in range(3):
            m[i * 4 + j] = R[i * 3 + j] * s[j]
        m[i * 4 + 3] = t[i]
    return m


def node_matrix(node):
    if "matrix" in node:
        gl = node["matrix"]
        return [gl[c * 4 + r] for r in range(4) for c in range(4)]
    return mat_from_trs(node.get("translation", [0, 0, 0]),
                        node.get("rotation", [0, 0, 0, 1]),
                        node.get("scale", [1, 1, 1]))


def xform_point(m, p):
    x, y, z = p
    return (
        m[0] * x + m[1] * y + m[2] * z + m[3],
        m[4] * x + m[5] * y + m[6] * z + m[7],
        m[8] * x + m[9] * y + m[10] * z + m[11],
    )


def normal_matrix(m):
    a, b, c = m[0], m[1], m[2]
    d, e, f = m[4], m[5], m[6]
    g, h, i = m[8], m[9], m[10]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    if abs(det) < 1e-12:
        return (a, b, c, d, e, f, g, h, i)
    inv = [
        (e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det,
        (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
        (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det,
    ]
    return (inv[0], inv[3], inv[6], inv[1], inv[4], inv[7], inv[2], inv[5], inv[8])


def xform_dir(n, p):
    x, y, z = p
    nx = n[0] * x + n[1] * y + n[2] * z
    ny = n[3] * x + n[4] * y + n[5] * z
    nz = n[6] * x + n[7] * y + n[8] * z
    l = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
    return (nx / l, ny / l, nz / l)


# ----------------------------- 图片转 PPM -----------------------------

def image_to_ppm(raw, mime, max_tex, out_ppm):
    if raw[:2] == b"\xff\xd8":
        ext = ".jpg"
    elif raw[:8] == b"\x89PNG\r\n\x1a\n":
        ext = ".png"
    else:
        ext = ".webp" if raw[:4] == b"RIFF" else ".bin"
    with tempfile.TemporaryDirectory() as td:
        src = os.path.join(td, "tex" + ext)
        open(src, "wb").write(raw)
        vf = ("scale='min(%d,iw)':'min(%d,ih)':force_original_aspect_ratio=decrease:flags=lanczos"
              % (max_tex, max_tex))
        cmd = [FFMPEG, "-y", "-v", "error", "-i", src, "-vf", vf, "-frames:v", "1",
               "-pix_fmt", "rgb24", "-f", "image2", "-c:v", "ppm", out_ppm]
        subprocess.run(cmd, check=True)
    # 统计尺寸
    with open(out_ppm, "rb") as f:
        head = f.read(64)
    toks = head.split()
    return int(toks[1]), int(toks[2])


# ----------------------------- 主流程 -----------------------------

def convert(src, prefix, target_height, grid=0, max_tex=512):
    js, blob = read_glb(src)
    nodes = js.get("nodes", [])
    meshes = js.get("meshes", [])
    materials = js.get("materials", [])
    textures = js.get("textures", [])
    images = js.get("images", [])

    roots = js["scenes"][js.get("scene", 0)]["nodes"] if js.get("scenes") else list(range(len(nodes)))
    mesh_nodes = []

    def walk(ni, parent):
        n = nodes[ni]
        world = mat_mul(parent, node_matrix(n))
        if "mesh" in n:
            mesh_nodes.append((n["mesh"], world))
        for c in n.get("children", []):
            walk(c, world)

    for r in roots:
        walk(r, mat_identity())

    # 只取单 primitive / 单材质
    prims = []
    for mi, wm in mesh_nodes:
        nm = normal_matrix(wm)
        for p in meshes[mi].get("primitives", []):
            if p.get("mode", 4) != 4:
                continue
            attr = p["attributes"]
            pos = [xform_point(wm, v) for v in accessor(js, blob, attr["POSITION"])]
            nrm = ([xform_dir(nm, v) for v in accessor(js, blob, attr["NORMAL"])]
                   if "NORMAL" in attr else [(0.0, 1.0, 0.0)] * len(pos))
            uv = accessor(js, blob, attr["TEXCOORD_0"]) if "TEXCOORD_0" in attr else [(0.0, 0.0)] * len(pos)
            idx = accessor(js, blob, p["indices"]) if "indices" in p else list(range(len(pos)))
            prims.append({"pos": pos, "nrm": nrm, "uv": uv, "idx": idx,
                          "material": p.get("material", 0)})
    if len(prims) != 1:
        raise RuntimeError("expected exactly 1 triangle primitive, got %d" % len(prims))
    prim = prims[0]

    # 归一化：XZ 居中、minY=0、按高度缩放
    xs = [v[0] for v in prim["pos"]]
    ys = [v[1] for v in prim["pos"]]
    zs = [v[2] for v in prim["pos"]]
    miny, maxy = min(ys), max(ys)
    cx, cz = (min(xs) + max(xs)) * 0.5, (min(zs) + max(zs)) * 0.5
    s = target_height / (maxy - miny)

    def tr(v):
        return ((v[0] - cx) * s, (v[1] - miny) * s, (v[2] - cz) * s)

    pos = [tr(v) for v in prim["pos"]]
    uv = prim["uv"]
    nrm = prim["nrm"]
    idx = prim["idx"]

    # 顶点聚类减面
    tri_count_raw = len(idx) // 3
    if grid and grid > 0:
        bx0 = min(p[0] for p in pos); bx1 = max(p[0] for p in pos)
        by0 = min(p[1] for p in pos); by1 = max(p[1] for p in pos)
        bz0 = min(p[2] for p in pos); bz1 = max(p[2] for p in pos)
        cell = max(bx1 - bx0, by1 - by0, bz1 - bz0) / float(grid)
        buckets = {}
        for i, p in enumerate(pos):
            key = (int((p[0] - bx0) / cell), int((p[1] - by0) / cell), int((p[2] - bz0) / cell))
            buckets.setdefault(key, []).append(i)
        vmap = [0] * len(pos)
        vpos = []
        for members in buckets.values():
            cx2 = sum(pos[m][0] for m in members) / len(members)
            cy2 = sum(pos[m][1] for m in members) / len(members)
            cz2 = sum(pos[m][2] for m in members) / len(members)
            cid = len(vpos)
            vpos.append((cx2, cy2, cz2))
            for m in members:
                vmap[m] = cid
        faces = []
        seen = set()
        for k in range(0, len(idx) - 2, 3):
            a, b, c = vmap[idx[k]], vmap[idx[k + 1]], vmap[idx[k + 2]]
            if a == b or b == c or a == c:
                continue
            key = tuple(sorted((a, b, c)))
            if key in seen:
                continue
            seen.add(key)
            # 角点属性仍取原顶点
            faces.append((a, b, c, idx[k], idx[k + 1], idx[k + 2]))
        face_tris = [(f[0], f[1], f[2], f[3], f[4], f[5]) for f in faces]
        # 聚类后脚底会抬高几厘米：整体下移，保证 minY=0 落地
        miny2 = min(p[1] for p in vpos)
        vpos = [(p[0], p[1] - miny2, p[2]) for p in vpos]
    else:
        vpos = pos
        face_tris = []
        for k in range(0, len(idx) - 2, 3):
            a, b, c = idx[k], idx[k + 1], idx[k + 2]
            if a == b or b == c or a == c:
                continue
            face_tris.append((a, b, c, a, b, c))

    # 贴图：baseColorTexture；否则 emissiveTexture（奶蛙）
    mat_i = prim["material"]
    mat = materials[mat_i] if 0 <= mat_i < len(materials) else {}
    pbr = mat.get("pbrMetallicRoughness", {})
    factor = pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])
    tex_info = pbr.get("baseColorTexture")
    if tex_info is None and mat.get("emissiveTexture") is not None:
        tex_info = mat["emissiveTexture"]
        ef = mat.get("emissiveFactor", [1.0, 1.0, 1.0])
        factor = [ef[0] * factor[0], ef[1] * factor[1], ef[2] * factor[2], 1.0]
    ppm_path = prefix + ".ppm"
    tex_w = tex_h = 0
    mat_name = mat.get("name", "material")
    if tex_info is not None:
        tex = textures[tex_info["index"]]
        img = images[tex["source"]]
        bv = js["bufferViews"][img["bufferView"]]
        raw = blob[bv.get("byteOffset", 0): bv.get("byteOffset", 0) + bv["byteLength"]]
        tex_w, tex_h = image_to_ppm(raw, img.get("mimeType", ""), max_tex, ppm_path)
    else:
        # 无贴图：写 4x4 纯色 PPM
        c = [max(0, min(255, int(x * 255))) for x in factor[:3]]
        with open(ppm_path, "wb") as f:
            f.write(b"P6\n4 4\n255\n" + bytes(c) * 16)
        tex_w = tex_h = 4

    # 写出 OBJ / MTL
    name = os.path.splitext(os.path.basename(prefix))[0]
    mtl_path = prefix + ".mtl"
    obj_path = prefix + ".obj"
    with open(mtl_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# %s <- Naiwa Hub (%s)；转换/减面：tools/glb_to_obj.py\n" % (name, mat_name))
        f.write("newmtl %s\nKa 0.10 0.10 0.10\nKd 1.0 1.0 1.0\nKs 0.16 0.16 0.16\nNs 24.0\nillum 2\nmap_Kd %s.ppm\n"
                % (name, name))

    vt_index = {}
    vn_index = {}
    vt_list = []
    vn_list = []
    corner_rows = []

    def get_vt(u, v):
        key = (round(u, 4), round(v, 4))
        i = vt_index.get(key)
        if i is None:
            i = len(vt_list)
            vt_index[key] = i
            vt_list.append(key)
        return i

    def get_vn(n):
        key = (round(n[0], 3), round(n[1], 3), round(n[2], 3))
        i = vn_index.get(key)
        if i is None:
            i = len(vn_list)
            vn_index[key] = i
            vn_list.append(key)
        return i

    for (a, b, c, oa, ob, oc) in face_tris:
        corners = []
        for vi, oi in ((a, oa), (b, ob), (c, oc)):
            u, v = uv[oi]
            corners.append((vi + 1, get_vt(u, v) + 1, get_vn(nrm[oi]) + 1))
        corner_rows.append(corners)

    with open(obj_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# 奶家人街区展品 %s\n# 来源：Naiwa Hub https://naiwahub.com/zh/assets\n# 转换/减面：tools/glb_to_obj.py\n" % name)
        f.write("mtllib %s.mtl\no %s\n" % (name, name))
        for p in vpos:
            f.write("v %.4f %.4f %.4f\n" % p)
        for t in vt_list:
            f.write("vt %.4f %.4f\n" % t)
        for n in vn_list:
            f.write("vn %.4f %.4f %.4f\n" % n)
        f.write("usemtl %s\ns off\n" % name)
        for corners in corner_rows:
            f.write("f " + " ".join("%d/%d/%d" % c for c in corners) + "\n")

    print("%-8s raw_tris=%-6d out_tris=%-5d v=%-5d vt=%-5d vn=%-5d tex=%dx%d obj=%.0fKB ppm=%.0fKB" % (
        name, tri_count_raw, len(face_tris), len(vpos), len(vt_list), len(vn_list),
        tex_w, tex_h, os.path.getsize(obj_path) / 1024.0, os.path.getsize(ppm_path) / 1024.0))


if __name__ == "__main__":
    if len(sys.argv) < 4:
        print(__doc__)
        sys.exit(1)
    args = sys.argv[1:]
    src, prefix, th = args[0], args[1], float(args[2])
    grid = 0
    max_tex = 512
    i = 3
    while i < len(args):
        if args[i] == "--grid":
            grid = int(args[i + 1]); i += 2
        elif args[i] == "--max-tex":
            max_tex = int(args[i + 1]); i += 2
        else:
            i += 1
    convert(src, prefix, th, grid=grid, max_tex=max_tex)
