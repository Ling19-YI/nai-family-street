// 奶家人街区 —— 场景与资源（01 胡智杰）
// 职责：OBJ 读取、#4 双三次 Bézier 雨棚采样、按状态快照装配 #1～#9 与两张纹理。
//
// 资源根目录解析顺序：环境变量 STREET_ASSETS_DIR -> 当前目录 / 上级目录中的 assets/。
// 构建后 CMake 会把 assets/ 复制到 street.exe 同目录，双击运行即可找到。
// 纹理全部为线性 RGB 的 PPM(P6)：场景两张由 tools/gen_textures.py 生成，
// 展品模型（OBJ+MTL+PPM）由 tools/glb_to_obj.py 从 Naiwa Hub GLB 转换减面，来源见 assets/models/NOTICE.md。
#include "street.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace street {
namespace {

constexpr float kPi = 3.14159265358979323846f;

// ---------------------------------------------------------------------------
// 小工具
// ---------------------------------------------------------------------------

V3 add3(const V3 &a, const V3 &b) { return V3{a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 sub3(const V3 &a, const V3 &b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 mul3(const V3 &a, float s) { return V3{a.x * s, a.y * s, a.z * s}; }
float dot3(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

V3 cross3(const V3 &a, const V3 &b) {
    return V3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

V3 norm3(const V3 &v) {
    const float len = std::sqrt(dot3(v, v));
    if (len < 1e-12f) {
        return V3{0.0f, 1.0f, 0.0f};
    }
    return V3{v.x / len, v.y / len, v.z / len};
}

float length3(const V3 &v) { return std::sqrt(dot3(v, v)); }

std::filesystem::path assetsDir() {
    if (const char *env = std::getenv("STREET_ASSETS_DIR")) {
        std::filesystem::path p(env);
        std::error_code ec;
        if (std::filesystem::exists(p / "models", ec)) {
            return p;
        }
    }
    static const char *kCandidates[] = {
        "assets",
        "../assets",
        "../../assets",
        "../../../assets",
    };
    for (const char *candidate : kCandidates) {
        std::filesystem::path p(candidate);
        std::error_code ec;
        if (std::filesystem::exists(p / "models", ec)) {
            return p;
        }
    }
    return std::filesystem::path("assets");
}

// 读取 P6 PPM（线性 RGB，0..255 直接映射为 0..1）
bool loadPPM(const std::filesystem::path &path, Texture &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::string magic;
    int w = 0;
    int h = 0;
    int maxv = 0;
    in >> magic >> w >> h >> maxv;
    if (magic != "P6" || w <= 0 || h <= 0 || maxv != 255) {
        return false;
    }
    in.get(); // 头部与数据之间的单个空白字符
    const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<unsigned char> raw(count * 3);
    in.read(reinterpret_cast<char *>(raw.data()), static_cast<std::streamsize>(raw.size()));
    if (in.gcount() != static_cast<std::streamsize>(raw.size())) {
        return false;
    }
    out.width = w;
    out.height = h;
    out.pixels.resize(count);
    for (std::size_t i = 0; i < count; ++i) {
        out.pixels[i] = RGB{
            raw[i * 3 + 0] / 255.0f,
            raw[i * 3 + 1] / 255.0f,
            raw[i * 3 + 2] / 255.0f,
        };
    }
    return true;
}

Material makeMaterial(const RGB &albedo, const RGB &specular, float shininess,
                      std::shared_ptr<const Texture> texture = nullptr) {
    Material m;
    m.albedo = albedo;
    m.specular = specular;
    m.shininess = shininess;
    m.texture = std::move(texture);
    return m;
}

void translateMesh(Mesh &mesh, const V3 &offset) {
    for (V3 &p : mesh.positions) {
        p = add3(p, offset);
    }
}

// ---------------------------------------------------------------------------
// 合成几何辅助
// ---------------------------------------------------------------------------

// 追加一个三角形，并按顶点法线方向自动校正绕序（保证正面朝法线一侧）。
void addTriAuto(Mesh &mesh, const V3 p[3], const V2 uv[3], const V3 n[3]) {
    const V3 geo = cross3(sub3(p[1], p[0]), sub3(p[2], p[0]));
    const V3 avg = add3(add3(n[0], n[1]), n[2]);
    int order[3] = {0, 1, 2};
    if (dot3(geo, avg) < 0.0f) {
        order[1] = 2;
        order[2] = 1;
    }
    std::array<Corner, 3> face{};
    for (int k = 0; k < 3; ++k) {
        const int i = order[k];
        mesh.positions.push_back(p[i]);
        mesh.uvs.push_back(uv[i]);
        mesh.normals.push_back(norm3(n[i]));
        face[k] = Corner{
            static_cast<int>(mesh.positions.size()) - 1,
            static_cast<int>(mesh.uvs.size()) - 1,
            static_cast<int>(mesh.normals.size()) - 1,
        };
    }
    mesh.faces.push_back(face);
}

void addQuadAuto(Mesh &mesh, const V3 p[4], const V2 uv[4], const V3 n[4]) {
    const V3 ta[3] = {p[0], p[1], p[2]};
    const V2 ta_uv[3] = {uv[0], uv[1], uv[2]};
    const V3 ta_n[3] = {n[0], n[1], n[2]};
    addTriAuto(mesh, ta, ta_uv, ta_n);
    const V3 tb[3] = {p[0], p[2], p[3]};
    const V2 tb_uv[3] = {uv[0], uv[2], uv[3]};
    const V3 tb_n[3] = {n[0], n[2], n[3]};
    addTriAuto(mesh, tb, tb_uv, tb_n);
}

// 轴对齐长方体：中心 c，半长 h；六个面各自平面法线
void addBox(Mesh &mesh, const V3 &c, const V3 &h) {
    const V3 p[8] = {
        V3{c.x - h.x, c.y - h.y, c.z - h.z},
        V3{c.x + h.x, c.y - h.y, c.z - h.z},
        V3{c.x + h.x, c.y + h.y, c.z - h.z},
        V3{c.x - h.x, c.y + h.y, c.z - h.z},
        V3{c.x - h.x, c.y - h.y, c.z + h.z},
        V3{c.x + h.x, c.y - h.y, c.z + h.z},
        V3{c.x + h.x, c.y + h.y, c.z + h.z},
        V3{c.x - h.x, c.y + h.y, c.z + h.z},
    };
    const V2 uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    struct Face {
        int a, b, c, d;
        V3 n;
    };
    const Face faces[6] = {
        {4, 5, 6, 7, V3{0, 0, 1}},   // +Z
        {1, 0, 3, 2, V3{0, 0, -1}},  // -Z
        {5, 1, 2, 6, V3{1, 0, 0}},   // +X
        {0, 4, 7, 3, V3{-1, 0, 0}},  // -X
        {7, 6, 2, 3, V3{0, 1, 0}},   // +Y
        {0, 1, 5, 4, V3{0, -1, 0}},  // -Y
    };
    for (const Face &f : faces) {
        const V3 qp[4] = {p[f.a], p[f.b], p[f.c], p[f.d]};
        const V3 qn[4] = {f.n, f.n, f.n, f.n};
        addQuadAuto(mesh, qp, uv, qn);
    }
}

void addCylinder(Mesh &mesh, const V3 &a, const V3 &b, float radius, int seg) {
    const V3 ab = sub3(b, a);
    const float h = length3(ab);
    if (h < 1e-6f) {
        return;
    }
    const V3 w = mul3(ab, 1.0f / h);
    const V3 helper = (std::fabs(w.z) < 0.9f) ? V3{0, 0, 1} : V3{1, 0, 0};
    const V3 u = norm3(cross3(w, helper));
    const V3 v = norm3(cross3(w, u));
    for (int j = 0; j < seg; ++j) {
        const float t0 = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(seg);
        const float t1 = 2.0f * kPi * static_cast<float>(j + 1) / static_cast<float>(seg);
        const float c0 = std::cos(t0), s0 = std::sin(t0);
        const float c1 = std::cos(t1), s1 = std::sin(t1);
        const V3 r0 = add3(mul3(u, c0), mul3(v, s0));
        const V3 r1 = add3(mul3(u, c1), mul3(v, s1));
        const V3 p00 = add3(a, mul3(r0, radius));
        const V3 p10 = add3(b, mul3(r0, radius));
        const V3 p11 = add3(b, mul3(r1, radius));
        const V3 p01 = add3(a, mul3(r1, radius));
        const V2 uv0{static_cast<float>(j) / seg, 1.0f};
        const V2 uv1{static_cast<float>(j) / seg, 0.0f};
        const V2 uv2{static_cast<float>(j + 1) / seg, 0.0f};
        const V2 uv3{static_cast<float>(j + 1) / seg, 1.0f};
        const V3 q1p[3] = {p00, p10, p11};
        const V2 q1uv[3] = {uv0, uv1, uv2};
        const V3 q1n[3] = {r0, r0, r1};
        addTriAuto(mesh, q1p, q1uv, q1n);
        const V3 q2p[3] = {p00, p11, p01};
        const V2 q2uv[3] = {uv0, uv2, uv3};
        const V3 q2n[3] = {r0, r1, r1};
        addTriAuto(mesh, q2p, q2uv, q2n);
        // 底盖与顶盖
        const V3 capB[3] = {a, p01, p00};
        const V2 capUV[3] = {{0.5f, 0.5f}, uv3, uv0};
        const V3 capBn[3] = {mul3(w, -1.0f), mul3(w, -1.0f), mul3(w, -1.0f)};
        addTriAuto(mesh, capB, capUV, capBn);
        const V3 capT[3] = {b, p10, p11};
        const V3 capTn[3] = {w, w, w};
        addTriAuto(mesh, capT, capUV, capTn);
    }
}

void addSphere(Mesh &mesh, const V3 &c, float r, int seg, int stacks) {
    auto at = [&](int i, int j, V3 &p, V3 &n, V2 &uv) {
        const float phi = -0.5f * kPi + kPi * static_cast<float>(i) / static_cast<float>(stacks);
        const float theta = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(seg);
        const float cp = std::cos(phi), sp = std::sin(phi);
        const float ct = std::cos(theta), st = std::sin(theta);
        n = V3{cp * ct, sp, cp * st};
        p = V3{c.x + r * n.x, c.y + r * n.y, c.z + r * n.z};
        uv = V2{static_cast<float>(j) / seg, 1.0f - static_cast<float>(i) / stacks};
    };
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < seg; ++j) {
            V3 p00, n00, p10, n10, p11, n11, p01, n01;
            V2 u00, u10, u11, u01;
            at(i, j, p00, n00, u00);
            at(i + 1, j, p10, n10, u10);
            at(i + 1, j + 1, p11, n11, u11);
            at(i, j + 1, p01, n01, u01);
            if (i == 0) {
                const V3 p[3] = {p00, p10, p11};
                const V2 uv[3] = {u00, u10, u11};
                const V3 n[3] = {n00, n10, n11};
                addTriAuto(mesh, p, uv, n);
            } else if (i == stacks - 1) {
                const V3 p[3] = {p00, p10, p01};
                const V2 uv[3] = {u00, u10, u01};
                const V3 n[3] = {n00, n10, n01};
                addTriAuto(mesh, p, uv, n);
            } else {
                const V3 pa[3] = {p00, p10, p11};
                const V2 uva[3] = {u00, u10, u11};
                const V3 na[3] = {n00, n10, n11};
                addTriAuto(mesh, pa, uva, na);
                const V3 pb[3] = {p00, p11, p01};
                const V2 uvb[3] = {u00, u11, u01};
                const V3 nb[3] = {n00, n11, n01};
                addTriAuto(mesh, pb, uvb, nb);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// #4 雨棚控制网：4×4 双三次 Bézier 控制点（米）
//   沿 X 覆盖 -1.8..5.0（横跨两侧建筑之间的巷子，罩住三座展台；两端各留 0.2m 与墙面脱开），
//   沿 Z 覆盖 -5.2..-2.0；Y 在 2.95..3.85 之间起伏形成波浪。法线统一朝下（游客从下方仰视）。
// ---------------------------------------------------------------------------

constexpr float kCanopyX0 = -1.8f;
constexpr float kCanopyX1 = 5.0f;
constexpr float kCanopyX[4] = {kCanopyX0, kCanopyX0 + (kCanopyX1 - kCanopyX0) / 3.0f,
                               kCanopyX0 + 2.0f * (kCanopyX1 - kCanopyX0) / 3.0f, kCanopyX1};
constexpr float kCanopyZ[4] = {-2.0f, -2.0f - 3.2f / 3.0f, -2.0f - 6.4f / 3.0f, -5.2f};
constexpr float kCanopyY[4][4] = {
    {3.15f, 3.65f, 3.15f, 3.65f},
    {3.75f, 2.95f, 3.75f, 2.95f},
    {3.05f, 3.85f, 3.05f, 3.85f},
    {3.80f, 3.00f, 3.80f, 3.00f},
};

// 三次 Bernstein 基函数与导数（控制点下标 0..3）
float bez(int i, float t) {
    const float s = 1.0f - t;
    switch (i) {
    case 0: return s * s * s;
    case 1: return 3.0f * s * s * t;
    case 2: return 3.0f * s * t * t;
    default: return t * t * t;
    }
}

float dbez(int i, float t) {
    const float s = 1.0f - t;
    switch (i) {
    case 0: return -3.0f * s * s;
    case 1: return 3.0f * s * s - 6.0f * s * t;
    case 2: return 6.0f * s * t - 3.0f * t * t;
    default: return 3.0f * t * t;
    }
}

V3 canopyPoint(float u, float v) {
    V3 p{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const float w = bez(i, u) * bez(j, v);
            p.x += w * kCanopyX[i];
            p.y += w * kCanopyY[i][j];
            p.z += w * kCanopyZ[j];
        }
    }
    return p;
}

// 法线 = (∂P/∂v × ∂P/∂u) 归一化，朝下；与面绕序一致
V3 canopyNormal(float u, float v) {
    V3 du{0.0f, 0.0f, 0.0f};
    V3 dv{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const V3 ctrl{kCanopyX[i], kCanopyY[i][j], kCanopyZ[j]};
            const float wu = dbez(i, u) * bez(j, v);
            const float wv = bez(i, u) * dbez(j, v);
            du.x += wu * ctrl.x;
            du.y += wu * ctrl.y;
            du.z += wu * ctrl.z;
            dv.x += wv * ctrl.x;
            dv.y += wv * ctrl.y;
            dv.z += wv * ctrl.z;
        }
    }
    return norm3(cross3(dv, du));
}

// ---------------------------------------------------------------------------
// #5～#9 按快照生成的程序化网格
// ---------------------------------------------------------------------------

// #5 砖纹铺地：y=0 的水平矩形 x∈[-5.2,5.2]、z∈[-5.6,8.4]，覆盖步行街与广场
//    （南口招牌、三件展品、雨棚投影、灯杆、反光墙脚和 S/C0 相机脚下都有砖面），
//    UV 按每 5/3 m 平铺一格（与原 5×5 广场 3×3 的密度一致），法线 +Y。
//    P=(0,0,0) 在其上，作为实验二的接影面 T₁。
Mesh makePlaza(const std::shared_ptr<const Texture> &brick) {
    Mesh m;
    m.object = 5;
    m.name = "brick-plaza";
    m.material = makeMaterial(RGB{1.0f, 1.0f, 1.0f}, RGB{0.08f, 0.08f, 0.08f}, 8.0f, brick);
    const float x0 = -5.2f;
    const float x1 = 5.2f;
    const float z0 = -5.6f;
    const float z1 = 8.4f;
    const float perMeter = 3.0f / 5.0f;              // 每米 0.6 个 UV 单位 → 每格 5/3 m
    const float uMax = (x1 - x0) * perMeter;         // 6.24
    const float vMax = (z1 - z0) * perMeter;         // 8.4
    const V3 p[4] = {
        V3{x0, 0.0f, z1},
        V3{x1, 0.0f, z1},
        V3{x1, 0.0f, z0},
        V3{x0, 0.0f, z0},
    };
    const V2 uv[4] = {{0.0f, 0.0f}, {uMax, 0.0f}, {uMax, vMax}, {0.0f, vMax}};
    const V3 n[4] = {{0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}};
    addQuadAuto(m, p, uv, n);
    return m;
}

// #6 挡板：竖直小长方体，板体中心 = state.baffle（B / B′），板面朝 X（厚 0.06m）；
//    板底接一根细支撑杆落地（杆在板正下方，不挡 L→P 的灯光路径）。
Mesh makeBaffle(const V3 &center) {
    Mesh m;
    m.object = 6;
    m.name = "baffle";
    m.material = makeMaterial(RGB{0.42f, 0.44f, 0.50f}, RGB{0.15f, 0.15f, 0.16f}, 16.0f);
    addBox(m, center, V3{0.03f, 0.45f, 0.32f});
    addCylinder(m, V3{center.x, 0.0f, center.z},
                V3{center.x, std::max(0.0f, center.y - 0.45f), center.z}, 0.02f, 8);
    return m;
}

// #7 路灯：灯杆立在 (L.x, 0, L.z)，灯头在 L 的东侧，光源点 L 本身不被自身几何遮挡
Mesh makeLamp(const V3 &L) {
    Mesh m;
    m.object = 7;
    m.name = "street-lamp";
    m.material = makeMaterial(RGB{0.26f, 0.29f, 0.33f}, RGB{0.35f, 0.35f, 0.35f}, 48.0f);
    const V3 poleTop{L.x, std::max(0.0f, L.y - 0.28f), L.z};
    addCylinder(m, V3{L.x, 0.0f, L.z}, poleTop, 0.045f, 10);
    const V3 headCenter{L.x + 0.30f, L.y + 0.04f, L.z};
    addCylinder(m, poleTop, headCenter, 0.03f, 8);
    addSphere(m, headCenter, 0.14f, 10, 6);
    return m;
}

// #8 条纹招牌：落地竖直平面 x=-0.38，朝 +X；上沿 A(-0.38,1.5,6.6) -> D(-0.38,1.5,5.4)，
//    UV 自 A(0,0) 到 D(1,0)，下沿落地 y=0、UV 自 (0,1) 到 (1,1)。
//    实验一交点 I 位于 z=6.0，u=(6.6-6.0)/1.2=0.5。
Mesh makeSign(const std::shared_ptr<const Texture> &stripe) {
    Mesh m;
    m.object = 8;
    m.name = "stripe-sign";
    m.material = makeMaterial(RGB{1.0f, 1.0f, 1.0f}, RGB{0.10f, 0.10f, 0.10f}, 12.0f, stripe);
    const float x = -0.38f;
    const float top = 1.5f;
    const float bottom = 0.0f;
    const V3 p[4] = {
        V3{x, top, 6.6f},     // A 上沿近端，UV(0,0)
        V3{x, bottom, 6.6f},
        V3{x, bottom, 5.4f},
        V3{x, top, 5.4f},     // D 上沿远端，UV(1,0)
    };
    const V2 uv[4] = {{0.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}};
    const V3 n[4] = {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    addQuadAuto(m, p, uv, n);
    return m;
}

// #9 西侧反光墙 R：x=-2 的竖直平面 y∈[0,3]、z∈[-2.5,1.5]，朝 +X；
//    反射率即材质 albedo = state.wallAlbedo（红 / 蓝由 preset 切换）。Q(-2,1,-0.7) 在其上。
Mesh makeWall(const RGB &albedo) {
    Mesh m;
    m.object = 9;
    m.name = "west-wall";
    m.material = makeMaterial(albedo, RGB{0.04f, 0.04f, 0.04f}, 8.0f);
    const float x = -2.0f;
    const V3 p[4] = {
        V3{x, 0.0f, 1.5f},
        V3{x, 0.0f, -2.5f},
        V3{x, 3.0f, -2.5f},
        V3{x, 3.0f, 1.5f},
    };
    const V2 uv[4] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    const V3 n[4] = {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    addQuadAuto(m, p, uv, n);
    return m;
}

// ---------------------------------------------------------------------------
// 街头巷子：两侧连续建筑 + 北端挡头房（#10～#15）
//   巷子净宽 x∈[-2.0, 5.2]（西侧建筑立面 x=-2.0，东侧立面 x=5.2），z∈[-5.6, 8.3]；
//   #9 反光墙正好嵌在西侧建筑一层立面中（z∈[-2.5,1.5]、y∈[0,3]），其上是同一栋楼
//   的二层（y∈[3,4.7]），不再是广场中间独立凸出的一面墙。
//   #10 西侧店铺墙体、#11 东侧店铺墙体、#12 北端茶楼墙体、#13 坡屋顶与檐口、
//   #14 木门 / 木窗 / 梁柱、#15 遮阳雨棚与红灯笼。
// ---------------------------------------------------------------------------

void addBoxSpan(Mesh &m, float x0, float x1, float y0, float y1, float z0, float z1) {
    addBox(m, V3{0.5f * (x0 + x1), 0.5f * (y0 + y1), 0.5f * (z0 + z1)},
           V3{0.5f * (x1 - x0), 0.5f * (y1 - y0), 0.5f * (z1 - z0)});
}

// 沿 Z 延伸的双坡屋顶（屋脊沿 Z）：x0/x1 为后檐 / 前檐，ridgeX 为屋脊，z0..z1 为长度
void addRoofZ(Mesh &m, float x0, float x1, float ridgeX, float eaveY, float ridgeY,
              float z0, float z1) {
    const V3 b0{x0, eaveY, z0}, b1{x0, eaveY, z1};
    const V3 f0{x1, eaveY, z0}, f1{x1, eaveY, z1};
    const V3 r0{ridgeX, ridgeY, z0}, r1{ridgeX, ridgeY, z1};
    const float dy = ridgeY - eaveY;
    const V3 nBack = norm3(V3{-dy, ridgeX - x0, 0.0f});
    const V3 nFront = norm3(V3{dy, x1 - ridgeX, 0.0f});
    const V3 nDown{0.0f, -1.0f, 0.0f};
    const V3 nZm{0.0f, 0.0f, -1.0f};
    const V3 nZp{0.0f, 0.0f, 1.0f};
    const V2 uv4[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const V2 uv3[3] = {{0, 0}, {1, 0}, {0.5f, 1}};
    {
        const V3 p[4] = {b0, b1, r1, r0};
        const V3 n[4] = {nBack, nBack, nBack, nBack};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[4] = {f1, f0, r0, r1};
        const V3 n[4] = {nFront, nFront, nFront, nFront};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[4] = {b0, f0, f1, b1};        // 檐底（从街上看得到的过梁底面）
        const V3 n[4] = {nDown, nDown, nDown, nDown};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[3] = {b0, r0, f0};            // z0 山墙
        const V3 n[3] = {nZm, nZm, nZm};
        addTriAuto(m, p, uv3, n);
    }
    {
        const V3 p[3] = {f1, r1, b1};            // z1 山墙
        const V3 n[3] = {nZp, nZp, nZp};
        addTriAuto(m, p, uv3, n);
    }
}

// 沿 X 延伸的双坡屋顶（屋脊沿 X）：zBack/zFront 为后檐 / 前檐，ridgeZ 为屋脊
void addRoofX(Mesh &m, float x0, float x1, float zBack, float zFront, float ridgeZ,
              float eaveY, float ridgeY) {
    const V3 b0{x0, eaveY, zBack}, b1{x1, eaveY, zBack};
    const V3 f0{x0, eaveY, zFront}, f1{x1, eaveY, zFront};
    const V3 r0{x0, ridgeY, ridgeZ}, r1{x1, ridgeY, ridgeZ};
    const float dy = ridgeY - eaveY;
    const V3 nFront = norm3(V3{0.0f, zFront - ridgeZ, dy});
    const V3 nBack = norm3(V3{0.0f, zBack - ridgeZ, dy});
    const V3 nDown{0.0f, -1.0f, 0.0f};
    const V3 nXm{-1.0f, 0.0f, 0.0f};
    const V3 nXp{1.0f, 0.0f, 0.0f};
    const V2 uv4[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const V2 uv3[3] = {{0, 0}, {1, 0}, {0.5f, 1}};
    {
        const V3 p[4] = {f0, f1, r1, r0};
        const V3 n[4] = {nFront, nFront, nFront, nFront};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[4] = {b1, b0, r0, r1};
        const V3 n[4] = {nBack, nBack, nBack, nBack};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[4] = {b0, b1, f1, f0};
        const V3 n[4] = {nDown, nDown, nDown, nDown};
        addQuadAuto(m, p, uv4, n);
    }
    {
        const V3 p[3] = {b0, f0, r0};            // x0 山墙
        const V3 n[3] = {nXm, nXm, nXm};
        addTriAuto(m, p, uv3, n);
    }
    {
        const V3 p[3] = {f1, b1, r1};            // x1 山墙
        const V3 n[3] = {nXp, nXp, nXp};
        addTriAuto(m, p, uv3, n);
    }
}

// 贴在 X 向立面（faceX）上的盒体：dir=+1 朝 +X（西侧立面），dir=-1 朝 -X（东侧立面）
void addFacadeBoxX(Mesh &m, float faceX, float dir, float outD, float inD,
                   float y0, float y1, float z0, float z1) {
    float x0, x1;
    if (dir > 0.0f) {
        x0 = faceX - inD;
        x1 = faceX + outD;
    } else {
        x0 = faceX - outD;
        x1 = faceX + inD;
    }
    addBoxSpan(m, x0, x1, y0, y1, z0, z1);
}

// 贴在 Z 向立面（faceZ）上的盒体：dir=+1 朝 +Z（北端茶楼朝南的立面）
void addFacadeBoxZ(Mesh &m, float faceZ, float dir, float outD, float inD,
                   float x0, float x1, float y0, float y1) {
    float z0, z1;
    if (dir > 0.0f) {
        z0 = faceZ - inD;
        z1 = faceZ + outD;
    } else {
        z0 = faceZ - outD;
        z1 = faceZ + inD;
    }
    addBoxSpan(m, x0, x1, y0, y1, z0, z1);
}

// 木格窗：四边外框 + 一竖一横窗棂 + 窗台（墙面本色充当窗纸）
void addWindowX(Mesh &wood, float faceX, float dir, float zc, float w, float yc, float h) {
    const float bar = 0.07f;
    const float yb = yc - 0.5f * h, yt = yc + 0.5f * h;
    const float zb = zc - 0.5f * w, zt = zc + 0.5f * w;
    addFacadeBoxX(wood, faceX, dir, 0.07f, 0.02f, yb, yt, zb, zb + bar);
    addFacadeBoxX(wood, faceX, dir, 0.07f, 0.02f, yb, yt, zt - bar, zt);
    addFacadeBoxX(wood, faceX, dir, 0.07f, 0.02f, yt - bar, yt, zb + bar, zt - bar);
    addFacadeBoxX(wood, faceX, dir, 0.07f, 0.02f, yb, yb + bar, zb + bar, zt - bar);
    addFacadeBoxX(wood, faceX, dir, 0.04f, 0.02f, yb + bar, yt - bar, zc - 0.022f, zc + 0.022f);
    addFacadeBoxX(wood, faceX, dir, 0.04f, 0.02f, yc - 0.022f, yc + 0.022f, zb + bar, zt - bar);
    addFacadeBoxX(wood, faceX, dir, 0.14f, 0.02f, yb - 0.08f, yb, zb - 0.09f, zt + 0.09f);
}

void addWindowZ(Mesh &wood, float faceZ, float dir, float xc, float w, float yc, float h) {
    const float bar = 0.07f;
    const float yb = yc - 0.5f * h, yt = yc + 0.5f * h;
    const float xb = xc - 0.5f * w, xt = xc + 0.5f * w;
    addFacadeBoxZ(wood, faceZ, dir, 0.07f, 0.02f, xb, xb + bar, yb, yt);
    addFacadeBoxZ(wood, faceZ, dir, 0.07f, 0.02f, xt - bar, xt, yb, yt);
    addFacadeBoxZ(wood, faceZ, dir, 0.07f, 0.02f, xb + bar, xt - bar, yt - bar, yt);
    addFacadeBoxZ(wood, faceZ, dir, 0.07f, 0.02f, xb + bar, xt - bar, yb, yb + bar);
    addFacadeBoxZ(wood, faceZ, dir, 0.04f, 0.02f, xc - 0.022f, xc + 0.022f, yb + bar, yt - bar);
    addFacadeBoxZ(wood, faceZ, dir, 0.04f, 0.02f, xb + bar, xt - bar, yc - 0.022f, yc + 0.022f);
    addFacadeBoxZ(wood, faceZ, dir, 0.14f, 0.02f, xb - 0.09f, xt + 0.09f, yb - 0.08f, yb);
}

// 木门：门框（两根门柱 + 门楣）+ 门扇 + 腰线
void addDoorX(Mesh &wood, float faceX, float dir, float zc, float w, float h) {
    const float jamb = 0.11f;
    const float zb = zc - 0.5f * w, zt = zc + 0.5f * w;
    addFacadeBoxX(wood, faceX, dir, 0.10f, 0.02f, 0.0f, h + 0.14f, zb - jamb, zb);
    addFacadeBoxX(wood, faceX, dir, 0.10f, 0.02f, 0.0f, h + 0.14f, zt, zt + jamb);
    addFacadeBoxX(wood, faceX, dir, 0.14f, 0.02f, h, h + 0.16f, zb - jamb, zt + jamb);
    addFacadeBoxX(wood, faceX, dir, 0.05f, 0.0f, 0.02f, h, zb, zt);
    addFacadeBoxX(wood, faceX, dir, 0.07f, 0.0f, 0.52f * h, 0.52f * h + 0.08f, zb, zt);
}

void addDoorZ(Mesh &wood, float faceZ, float dir, float xc, float w, float h) {
    const float jamb = 0.11f;
    const float xb = xc - 0.5f * w, xt = xc + 0.5f * w;
    addFacadeBoxZ(wood, faceZ, dir, 0.10f, 0.02f, xb - jamb, xb, 0.0f, h + 0.14f);
    addFacadeBoxZ(wood, faceZ, dir, 0.10f, 0.02f, xt, xt + jamb, 0.0f, h + 0.14f);
    addFacadeBoxZ(wood, faceZ, dir, 0.14f, 0.02f, xb - jamb, xt + jamb, h, h + 0.16f);
    addFacadeBoxZ(wood, faceZ, dir, 0.05f, 0.0f, xb, xt, 0.02f, h);
    addFacadeBoxZ(wood, faceZ, dir, 0.07f, 0.0f, xb, xt, 0.52f * h, 0.52f * h + 0.08f);
}

void addPostX(Mesh &wood, float faceX, float dir, float zc, float y0, float y1) {
    addFacadeBoxX(wood, faceX, dir, 0.09f, 0.02f, y0, y1, zc - 0.08f, zc + 0.08f);
}

void addBeamX(Mesh &wood, float faceX, float dir, float z0, float z1, float y0, float y1) {
    addFacadeBoxX(wood, faceX, dir, 0.08f, 0.02f, y0, y1, z0, z1);
}

void addPostZ(Mesh &wood, float faceZ, float dir, float xc, float y0, float y1) {
    addFacadeBoxZ(wood, faceZ, dir, 0.09f, 0.02f, xc - 0.08f, xc + 0.08f, y0, y1);
}

void addBeamZ(Mesh &wood, float faceZ, float dir, float x0, float x1, float y0, float y1) {
    addFacadeBoxZ(wood, faceZ, dir, 0.08f, 0.02f, x0, x1, y0, y1);
}

// 红色遮阳雨棚（斜板 + 前沿垂边）
void addAwningX(Mesh &acc, float faceX, float dir, float zc, float w) {
    const float z0 = zc - 0.5f * w - 0.22f, z1 = zc + 0.5f * w + 0.22f;
    const float xa = faceX + dir * 0.52f;
    addBoxSpan(acc, std::min(faceX, xa), std::max(faceX, xa), 2.52f, 2.60f, z0, z1);
    const float xb = faceX + dir * 0.44f;
    addBoxSpan(acc, std::min(xb, xa), std::max(xb, xa), 2.36f, 2.60f, z0, z1);
}

void addAwningZ(Mesh &acc, float faceZ, float dir, float xc, float w) {
    const float x0 = xc - 0.5f * w - 0.22f, x1 = xc + 0.5f * w + 0.22f;
    const float za = faceZ + dir * 0.52f;
    addBoxSpan(acc, x0, x1, 2.62f, 2.70f, std::min(faceZ, za), std::max(faceZ, za));
    const float zb = faceZ + dir * 0.44f;
    addBoxSpan(acc, x0, x1, 2.46f, 2.70f, std::min(zb, za), std::max(zb, za));
}

// 红灯笼：细吊杆 + 球体
void addLantern(Mesh &acc, float x, float y, float z, float topY) {
    addCylinder(acc, V3{x, y + 0.10f, z}, V3{x, topY, z}, 0.012f, 6);
    addSphere(acc, V3{x, y, z}, 0.14f, 8, 4);
}

// #10 西侧店铺墙体（立面 x=-2.0）：北段、#9 上方的二层、南段
Mesh makeWestShops() {
    Mesh m;
    m.object = 10;
    m.name = "west-shops";
    m.material = makeMaterial(RGB{0.80f, 0.69f, 0.50f}, RGB{0.10f, 0.10f, 0.09f}, 10.0f);
    addBoxSpan(m, -5.0f, -2.0f, 0.0f, 4.9f, -5.6f, -2.5f);   // 北段两间
    addBoxSpan(m, -5.0f, -2.0f, 3.0f, 4.7f, -2.5f, 1.5f);     // #9 墙上方二层
    addBoxSpan(m, -5.0f, -2.0f, 0.0f, 4.4f, 1.5f, 8.3f);      // 南段两间
    return m;
}

// #11 东侧店铺墙体（立面 x=5.2，朝 -X）
Mesh makeEastShops() {
    Mesh m;
    m.object = 11;
    m.name = "east-shops";
    m.material = makeMaterial(RGB{0.60f, 0.58f, 0.54f}, RGB{0.10f, 0.10f, 0.10f}, 10.0f);
    addBoxSpan(m, 5.2f, 8.0f, 0.0f, 4.2f, -5.6f, -1.6f);
    addBoxSpan(m, 5.2f, 8.0f, 0.0f, 5.1f, -1.6f, 2.2f);
    addBoxSpan(m, 5.2f, 8.0f, 0.0f, 4.5f, 2.2f, 8.3f);
    return m;
}

// #12 北端挡头茶楼（立面 z=-5.6，朝 +Z），封住巷子北口
Mesh makeNorthHouse() {
    Mesh m;
    m.object = 12;
    m.name = "north-house";
    m.material = makeMaterial(RGB{0.62f, 0.48f, 0.35f}, RGB{0.10f, 0.09f, 0.08f}, 10.0f);
    addBoxSpan(m, -2.0f, 5.2f, 0.0f, 5.0f, -8.0f, -5.6f);
    return m;
}

// #13 各栋坡屋顶（深灰瓦面，带出檐与檐底）
Mesh makeAlleyRoofs() {
    Mesh m;
    m.object = 13;
    m.name = "alley-roofs";
    m.material = makeMaterial(RGB{0.17f, 0.18f, 0.21f}, RGB{0.10f, 0.10f, 0.11f}, 24.0f);
    addRoofZ(m, -5.12f, -1.72f, -3.42f, 4.9f, 6.05f, -5.72f, -2.42f);   // 西·北段
    addRoofZ(m, -5.12f, -1.72f, -3.42f, 4.7f, 5.80f, -2.58f, 1.58f);    // 西·#9 上方
    addRoofZ(m, -5.12f, -1.72f, -3.42f, 4.4f, 5.55f, 1.42f, 8.38f);     // 西·南段
    addRoofZ(m, 4.92f, 8.12f, 6.52f, 4.2f, 5.35f, -5.72f, -1.52f);      // 东·北段
    addRoofZ(m, 4.92f, 8.12f, 6.52f, 5.1f, 6.25f, -1.68f, 2.28f);       // 东·中段
    addRoofZ(m, 4.92f, 8.12f, 6.52f, 4.5f, 5.65f, 2.12f, 8.38f);        // 东·南段
    addRoofX(m, -2.25f, 5.45f, -8.12f, -5.32f, -6.72f, 5.0f, 6.2f);     // 北端茶楼
    return m;
}

// #14 木构件：各立面木门、木格窗、腰梁与角柱
Mesh makeShopWood() {
    Mesh m;
    m.object = 14;
    m.name = "shop-wood";
    m.material = makeMaterial(RGB{0.23f, 0.13f, 0.07f}, RGB{0.12f, 0.10f, 0.08f}, 18.0f);
    const float kW = -2.0f;      // 西侧立面 x
    const float kE = 5.2f;       // 东侧立面 x
    const float kZ = -5.6f;      // 北端立面 z

    // --- 西侧：北段（z -5.6..-2.5，高 4.9）---
    addDoorX(m, kW, +1.0f, -4.35f, 0.95f, 2.05f);
    addWindowX(m, kW, +1.0f, -3.25f, 1.00f, 1.65f, 1.05f);
    addWindowX(m, kW, +1.0f, -4.55f, 0.90f, 3.75f, 0.95f);
    addWindowX(m, kW, +1.0f, -3.35f, 0.90f, 3.75f, 0.95f);
    addBeamX(m, kW, +1.0f, -5.6f, -2.5f, 2.96f, 3.10f);
    addBeamX(m, kW, +1.0f, -5.6f, -2.5f, 4.70f, 4.86f);

    // --- 西侧：#9 反光墙上方二层（z -2.5..1.5，y 3.0..4.7）---
    addWindowX(m, kW, +1.0f, -1.55f, 0.90f, 3.82f, 0.90f);
    addWindowX(m, kW, +1.0f, 0.55f, 0.90f, 3.82f, 0.90f);
    addBeamX(m, kW, +1.0f, -2.5f, 1.5f, 2.94f, 3.12f);      // 压住 #9 墙顶与二层交界
    addBeamX(m, kW, +1.0f, -2.5f, 1.5f, 4.52f, 4.66f);

    // --- 西侧：南段（z 1.5..8.3，高 4.4）---
    addDoorX(m, kW, +1.0f, 2.95f, 0.95f, 2.05f);
    addWindowX(m, kW, +1.0f, 4.15f, 1.10f, 1.70f, 1.05f);
    addWindowX(m, kW, +1.0f, 5.35f, 1.00f, 1.70f, 1.05f);
    addDoorX(m, kW, +1.0f, 7.35f, 0.95f, 2.05f);
    addWindowX(m, kW, +1.0f, 2.70f, 0.90f, 3.58f, 0.92f);
    addWindowX(m, kW, +1.0f, 4.05f, 0.90f, 3.58f, 0.92f);
    addWindowX(m, kW, +1.0f, 5.70f, 0.90f, 3.58f, 0.92f);
    addWindowX(m, kW, +1.0f, 7.25f, 0.90f, 3.58f, 0.92f);
    addBeamX(m, kW, +1.0f, 1.5f, 8.3f, 2.96f, 3.10f);
    addBeamX(m, kW, +1.0f, 1.5f, 8.3f, 4.20f, 4.34f);
    // 西侧木柱（分间角柱；#9 两侧立柱从地面起，把墙框进同一栋楼）
    addPostX(m, kW, +1.0f, -5.52f, 0.0f, 4.9f);
    addPostX(m, kW, +1.0f, -2.50f, 0.0f, 4.9f);
    addPostX(m, kW, +1.0f, 1.50f, 0.0f, 4.4f);
    addPostX(m, kW, +1.0f, 8.22f, 0.0f, 4.4f);

    // --- 东侧：北段（z -5.6..-1.6，高 4.2）---
    addDoorX(m, kE, -1.0f, -4.55f, 0.95f, 2.05f);
    addWindowX(m, kE, -1.0f, -3.35f, 1.00f, 1.65f, 1.00f);
    addWindowX(m, kE, -1.0f, -2.30f, 0.90f, 1.65f, 1.00f);
    addWindowX(m, kE, -1.0f, -4.75f, 0.90f, 3.40f, 0.92f);
    addWindowX(m, kE, -1.0f, -3.50f, 0.90f, 3.40f, 0.92f);
    addWindowX(m, kE, -1.0f, -2.30f, 0.90f, 3.40f, 0.92f);
    addBeamX(m, kE, -1.0f, -5.6f, -1.6f, 2.96f, 3.10f);
    addBeamX(m, kE, -1.0f, -5.6f, -1.6f, 4.02f, 4.16f);

    // --- 东侧：中段（z -1.6..2.2，高 5.1）---
    addDoorX(m, kE, -1.0f, 0.35f, 1.30f, 2.15f);
    addWindowX(m, kE, -1.0f, -0.95f, 0.95f, 1.68f, 1.02f);
    addWindowX(m, kE, -1.0f, 1.55f, 0.95f, 1.68f, 1.02f);
    addWindowX(m, kE, -1.0f, -0.90f, 0.90f, 3.85f, 0.95f);
    addWindowX(m, kE, -1.0f, 0.35f, 0.90f, 3.85f, 0.95f);
    addWindowX(m, kE, -1.0f, 1.50f, 0.90f, 3.85f, 0.95f);
    addBeamX(m, kE, -1.0f, -1.6f, 2.2f, 2.96f, 3.10f);
    addBeamX(m, kE, -1.0f, -1.6f, 2.2f, 4.92f, 5.06f);

    // --- 东侧：南段（z 2.2..8.3，高 4.5）---
    addDoorX(m, kE, -1.0f, 3.15f, 0.95f, 2.05f);
    addWindowX(m, kE, -1.0f, 4.65f, 1.05f, 1.70f, 1.05f);
    addWindowX(m, kE, -1.0f, 6.55f, 1.05f, 1.70f, 1.05f);
    addWindowX(m, kE, -1.0f, 2.90f, 0.90f, 3.68f, 0.92f);
    addWindowX(m, kE, -1.0f, 4.55f, 0.90f, 3.68f, 0.92f);
    addWindowX(m, kE, -1.0f, 6.75f, 0.90f, 3.68f, 0.92f);
    addBeamX(m, kE, -1.0f, 2.2f, 8.3f, 2.96f, 3.10f);
    addBeamX(m, kE, -1.0f, 2.2f, 8.3f, 4.30f, 4.44f);
    // 东侧木柱
    addPostX(m, kE, -1.0f, -5.52f, 0.0f, 4.2f);
    addPostX(m, kE, -1.0f, -1.60f, 0.0f, 5.1f);
    addPostX(m, kE, -1.0f, 2.20f, 0.0f, 5.1f);
    addPostX(m, kE, -1.0f, 8.22f, 0.0f, 4.5f);

    // --- 北端茶楼（立面 z=-5.6，x -2..5.2，高 5.0）---
    addDoorZ(m, kZ, +1.0f, 1.60f, 1.50f, 2.20f);
    addWindowZ(m, kZ, +1.0f, -0.55f, 1.10f, 1.72f, 1.05f);
    addWindowZ(m, kZ, +1.0f, 3.15f, 1.10f, 1.72f, 1.05f);
    addWindowZ(m, kZ, +1.0f, 4.35f, 1.00f, 1.72f, 1.05f);
    addWindowZ(m, kZ, +1.0f, -0.85f, 0.95f, 3.85f, 0.95f);
    addWindowZ(m, kZ, +1.0f, 0.75f, 0.95f, 3.85f, 0.95f);
    addWindowZ(m, kZ, +1.0f, 2.45f, 0.95f, 3.85f, 0.95f);
    addWindowZ(m, kZ, +1.0f, 4.10f, 0.95f, 3.85f, 0.95f);
    addBeamZ(m, kZ, +1.0f, -2.0f, 5.2f, 2.96f, 3.10f);
    addBeamZ(m, kZ, +1.0f, -2.0f, 5.2f, 4.82f, 4.96f);
    addPostZ(m, kZ, +1.0f, -1.90f, 0.0f, 5.0f);
    addPostZ(m, kZ, +1.0f, 5.10f, 0.0f, 5.0f);
    return m;
}

// #15 街面点缀：各店门口的红色遮阳雨棚与红灯笼
Mesh makeStreetAccents() {
    Mesh m;
    m.object = 15;
    m.name = "street-accents";
    m.material = makeMaterial(RGB{0.74f, 0.15f, 0.10f}, RGB{0.30f, 0.20f, 0.15f}, 28.0f);
    addAwningX(m, -2.0f, +1.0f, -4.35f, 0.95f);     // 西·北段店门
    addAwningX(m, -2.0f, +1.0f, 2.95f, 0.95f);      // 西·南段两扇门
    addAwningX(m, -2.0f, +1.0f, 7.35f, 0.95f);
    addAwningX(m, 5.2f, -1.0f, -4.55f, 0.95f);      // 东·北段
    addAwningX(m, 5.2f, -1.0f, 0.35f, 1.30f);       // 东·中段双开门
    addAwningX(m, 5.2f, -1.0f, 3.15f, 0.95f);       // 东·南段
    addAwningZ(m, -5.6f, +1.0f, 1.60f, 1.50f);      // 北端茶楼大门

    // 灯笼挂在腰梁下（y=2.66），吊杆顶到腰梁（y=2.96）
    addLantern(m, -1.62f, 2.66f, -4.92f, 2.96f);
    addLantern(m, -1.62f, 2.66f, -3.78f, 2.96f);
    addLantern(m, -1.62f, 2.66f, 2.52f, 2.96f);
    addLantern(m, -1.62f, 2.66f, 3.38f, 2.96f);
    addLantern(m, -1.62f, 2.66f, 6.92f, 2.96f);
    addLantern(m, -1.62f, 2.66f, 7.78f, 2.96f);
    addLantern(m, 4.82f, 2.66f, -5.08f, 2.96f);
    addLantern(m, 4.82f, 2.66f, -4.02f, 2.96f);
    addLantern(m, 4.82f, 2.66f, -0.22f, 2.96f);
    addLantern(m, 4.82f, 2.66f, 0.92f, 2.96f);
    addLantern(m, 4.82f, 2.66f, 2.72f, 2.96f);
    addLantern(m, 4.82f, 2.66f, 3.58f, 2.96f);
    addLantern(m, 0.42f, 2.72f, -5.30f, 2.96f);
    addLantern(m, 2.78f, 2.72f, -5.30f, 2.96f);
    return m;
}

// ---------------------------------------------------------------------------
// #2 奶蛋的黑色手持雨伞（追加到奶蛋 Mesh 上，共用它的材质与贴图）
// 伞杆立在蛋身右侧（+X）稍前（+Z），不穿蛋身（蛋最大半径 0.727）也不挡脸；
// 伞面半径 0.85 m、伞顶 2.46 m，高于蛋顶 1.65 m。
// 伞的所有角点 UV 都指向 naidan.ppm 里右侧瞳孔处的纯黑像素 (472, 65)
// （周围 5×5 全为 (1,1,1) 的中性黑，双线性采样也安全），因此不改材质/贴图就得到黑色。
// ---------------------------------------------------------------------------

constexpr float kUmbX = 0.78f;           // 伞杆（本地坐标，奶蛋脚底中心为原点）
constexpr float kUmbZ = 0.15f;
constexpr float kUmbTipY = 2.36f;        // 伞面顶点高度
constexpr float kUmbPoleR = 0.022f;
constexpr int kUmbRibs = 8;
constexpr int kUmbRing = kUmbRibs * 2;
constexpr V2 kUmbrellaUV{472.5f / 512.0f, 65.5f / 341.0f};

void appendUmbrella(Mesh &mesh) {
    const std::size_t uvStart = mesh.uvs.size();
    const V3 tip{kUmbX, kUmbTipY, kUmbZ};

    // 16 点伞沿：偶数点为伞骨尖（半径 0.85，y=2.02），奇数点为骨间凹点（半径 0.74，y=1.94）
    V3 ring[kUmbRing];
    for (int i = 0; i < kUmbRing; ++i) {
        const float ang = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kUmbRing);
        const bool rib = (i % 2) == 0;
        const float r = rib ? 0.85f : 0.74f;
        const float y = rib ? 2.02f : 1.94f;
        ring[i] = V3{kUmbX + r * std::cos(ang), y, kUmbZ + r * std::sin(ang)};
    }
    // 锥面外法线：向上偏外（sign=+1 外表面，-1 内表面）
    auto radialNormal = [](int i, float sign) -> V3 {
        const float ang = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kUmbRing);
        return norm3(V3{sign * std::cos(ang) * 0.34f, sign * 0.85f, sign * std::sin(ang) * 0.34f});
    };
    for (int i = 0; i < kUmbRing; ++i) {
        const int j = (i + 1) % kUmbRing;
        const V3 triP[3] = {tip, ring[i], ring[j]};
        const V2 triUV[3] = {kUmbrellaUV, kUmbrellaUV, kUmbrellaUV};
        // 外表面法线朝上；内表面位置相同、法线朝下（addTriAuto 自动翻转绕序），从下方仰视可见
        const V3 outN[3] = {V3{0.0f, 1.0f, 0.0f}, radialNormal(i, 1.0f), radialNormal(j, 1.0f)};
        const V3 inN[3] = {V3{0.0f, -1.0f, 0.0f}, radialNormal(i, -1.0f), radialNormal(j, -1.0f)};
        addTriAuto(mesh, triP, triUV, outN);
        addTriAuto(mesh, triP, triUV, inN);
    }

    // 伞杆（从把手高度伸进伞面内部）
    addCylinder(mesh, V3{kUmbX, 0.55f, kUmbZ}, V3{kUmbX, 2.20f, kUmbZ}, kUmbPoleR, 10);
    // 伞尖
    addCylinder(mesh, V3{kUmbX, kUmbTipY, kUmbZ}, V3{kUmbX, 2.45f, kUmbZ}, 0.012f, 6);
    addSphere(mesh, V3{kUmbX, 2.46f, kUmbZ}, 0.03f, 6, 4);
    // J 形把手：竖直到 y=0.47，再朝 +Z（观众方向）弯出 0.16 m，端头圆球
    addCylinder(mesh, V3{kUmbX, 0.55f, kUmbZ}, V3{kUmbX, 0.47f, kUmbZ}, kUmbPoleR, 8);
    addCylinder(mesh, V3{kUmbX, 0.47f, kUmbZ}, V3{kUmbX, 0.47f, kUmbZ + 0.16f}, kUmbPoleR, 8);
    addSphere(mesh, V3{kUmbX, 0.47f, kUmbZ + 0.16f}, 0.036f, 6, 4);

    // 伞共用奶蛋的贴图：把所有新增 UV 指向贴图中的黑色像素
    for (std::size_t i = uvStart; i < mesh.uvs.size(); ++i) {
        mesh.uvs[i] = kUmbrellaUV;
    }
}

} // namespace

// ===========================================================================
// 公共接口实现
// ===========================================================================

Mesh loadObj(const std::string &path, int id) {
    Mesh mesh;
    mesh.object = id;
    const std::filesystem::path file(path);
    mesh.name = file.stem().string();

    std::ifstream in(file);
    if (!in) {
        std::fprintf(stderr, "street: loadObj 打不开文件 %s\n", path.c_str());
        return mesh;
    }

    struct RawCorner {
        int p = 0;
        int t = 0;
        int n = 0;
    };
    std::vector<std::array<RawCorner, 3>> rawFaces;
    std::string mtllibName;

    std::string line;
    while (std::getline(in, line)) {
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) {
            line.erase(hash);
        }
        std::istringstream ss(line);
        std::string tag;
        if (!(ss >> tag)) {
            continue;
        }
        if (tag == "v") {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (ss >> x >> y >> z) {
                mesh.positions.push_back(V3{x, y, z});
            }
        } else if (tag == "vt") {
            float u = 0.0f, v = 0.0f;
            if (ss >> u >> v) {
                mesh.uvs.push_back(V2{u, v});
            }
        } else if (tag == "vn") {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (ss >> x >> y >> z) {
                mesh.normals.push_back(V3{x, y, z});
            }
        } else if (tag == "mtllib") {
            if (mtllibName.empty()) {
                ss >> mtllibName;
            }
        } else if (tag == "f") {
            std::vector<RawCorner> poly;
            std::string tok;
            while (ss >> tok) {
                int val[3] = {0, 0, 0};
                std::size_t start = 0;
                for (int k = 0; k < 3; ++k) {
                    const std::size_t slash = tok.find('/', start);
                    const std::string piece = tok.substr(
                        start, slash == std::string::npos ? std::string::npos : slash - start);
                    if (!piece.empty()) {
                        try {
                            val[k] = std::stoi(piece);
                        } catch (...) {
                            val[k] = 0;
                        }
                    }
                    if (slash == std::string::npos) {
                        break;
                    }
                    start = slash + 1;
                }
                poly.push_back(RawCorner{val[0], val[1], val[2]});
            }
            // 多边形按扇形三角化：v0-vi-vi+1
            for (std::size_t k = 1; k + 1 < poly.size(); ++k) {
                rawFaces.push_back({poly[0], poly[k], poly[k + 1]});
            }
        }
    }

    // 解析索引：正数 1 起、负数相对当前末尾；缺失/越界的 UV、法线记为 -1
    auto resolve = [](int raw, int count) -> int {
        if (raw > 0) {
            const int i = raw - 1;
            return (i < count) ? i : -1;
        }
        if (raw < 0) {
            const int i = count + raw;
            return (i >= 0 && i < count) ? i : -1;
        }
        return -1;
    };
    const int posCount = static_cast<int>(mesh.positions.size());
    const int uvCount = static_cast<int>(mesh.uvs.size());
    const int nrmCount = static_cast<int>(mesh.normals.size());
    for (const auto &rf : rawFaces) {
        std::array<Corner, 3> tri{};
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            tri[k].position = resolve(rf[k].p, posCount);
            if (tri[k].position < 0) {
                ok = false;
                break;
            }
            tri[k].uv = resolve(rf[k].t, uvCount);
            tri[k].normal = resolve(rf[k].n, nrmCount);
        }
        if (ok) {
            mesh.faces.push_back(tri);
        }
    }

    // 读取 MTL（首个材质：Kd / Ks / Ns 与 map_Kd）
    if (!mtllibName.empty()) {
        const std::filesystem::path mtlPath = file.parent_path() / mtllibName;
        std::ifstream mtl(mtlPath);
        if (mtl) {
            std::string mline;
            while (std::getline(mtl, mline)) {
                const std::size_t hash = mline.find('#');
                if (hash != std::string::npos) {
                    mline.erase(hash);
                }
                std::istringstream ms(mline);
                std::string key;
                if (!(ms >> key)) {
                    continue;
                }
                if (key == "Kd") {
                    ms >> mesh.material.albedo.r >> mesh.material.albedo.g >> mesh.material.albedo.b;
                } else if (key == "Ks") {
                    ms >> mesh.material.specular.r >> mesh.material.specular.g >> mesh.material.specular.b;
                } else if (key == "Ns") {
                    ms >> mesh.material.shininess;
                } else if (key == "map_Kd") {
                    std::string texName;
                    ms >> texName;
                    if (!texName.empty()) {
                        const std::filesystem::path texPath = mtlPath.parent_path() / texName;
                        std::error_code ec;
                        if (std::filesystem::exists(texPath, ec)) {
                            auto tex = std::make_shared<Texture>();
                            if (loadPPM(texPath, *tex)) {
                                mesh.material.texture = tex;
                            }
                        }
                    }
                }
            }
        }
    }

    return mesh;
}

Mesh canopy(int subdivisions) {
    const int sub = std::max(1, subdivisions);
    Mesh m;
    m.object = 4;
    m.name = "canopy";
    m.material = makeMaterial(RGB{0.42f, 0.72f, 0.78f}, RGB{0.25f, 0.30f, 0.32f}, 36.0f);

    const int stride = sub + 1;
    const std::size_t gridCount = static_cast<std::size_t>(stride) * static_cast<std::size_t>(stride);
    std::vector<V3> gridPos(gridCount);
    std::vector<V2> gridUV(gridCount);
    std::vector<V3> gridNrm(gridCount);
    for (int i = 0; i <= sub; ++i) {
        for (int j = 0; j <= sub; ++j) {
            const float u = static_cast<float>(i) / static_cast<float>(sub);
            const float v = static_cast<float>(j) / static_cast<float>(sub);
            const std::size_t idx = static_cast<std::size_t>(i) * stride + j;
            gridPos[idx] = canopyPoint(u, v);
            gridUV[idx] = V2{u, v};
            gridNrm[idx] = canopyNormal(u, v);
        }
    }

    auto pushPoint = [&](int i, int j) -> Corner {
        const std::size_t idx = static_cast<std::size_t>(i) * stride + j;
        m.positions.push_back(gridPos[idx]);
        m.uvs.push_back(gridUV[idx]);
        m.normals.push_back(gridNrm[idx]);
        return Corner{
            static_cast<int>(m.positions.size()) - 1,
            static_cast<int>(m.uvs.size()) - 1,
            static_cast<int>(m.normals.size()) - 1,
        };
    };

    // 每个网格单元取相邻四点拆两个三角形；法线朝下，绕序与之匹配
    // （几何法线 (p1-p0)×(p2-p0) 也朝下，按绕序剔除背面时从下方仰视为正面）
    for (int i = 0; i < sub; ++i) {
        for (int j = 0; j < sub; ++j) {
            const Corner c00 = pushPoint(i, j);
            const Corner c10 = pushPoint(i + 1, j);
            const Corner c11 = pushPoint(i + 1, j + 1);
            const Corner c01 = pushPoint(i, j + 1);
            m.faces.push_back({c00, c11, c10});
            m.faces.push_back({c00, c01, c11});
        }
    }
    return m;
}

Scene buildScene(const State &state, int subdivisions) {
    Scene scene;
    const std::filesystem::path assets = assetsDir();

    // 两张共享纹理（线性 RGB，PPM）
    auto brick = std::make_shared<Texture>();
    if (!loadPPM(assets / "textures" / "brick.ppm", *brick)) {
        std::fprintf(stderr, "street: 缺少或无法读取纹理 %s（使用纯色占位）\n",
                     (assets / "textures" / "brick.ppm").string().c_str());
        *brick = Texture{1, 1, {RGB{0.45f, 0.24f, 0.13f}}};
    }
    auto stripe = std::make_shared<Texture>();
    if (!loadPPM(assets / "textures" / "stripe.ppm", *stripe)) {
        std::fprintf(stderr, "street: 缺少或无法读取纹理 %s（使用纯色占位）\n",
                     (assets / "textures" / "stripe.ppm").string().c_str());
        *stripe = Texture{1, 1, {RGB{0.92f, 0.74f, 0.12f}}};
    }
    scene.textures.push_back(brick);
    scene.textures.push_back(stripe);

    // #1～#3 三件展品（OBJ，本地原点在脚底中心，按展位平移；面朝南 +Z 迎接来客）
    // 展位在巷子净宽 x∈[-2.0, 5.2] 之内、雨棚下方，避开墙脚与漫游路线
    Mesh nailong = loadObj((assets / "models" / "nailong.obj").string(), 1);
    translateMesh(nailong, V3{-0.95f, 0.0f, -3.65f});
    scene.meshes.push_back(nailong);

    Mesh naidan = loadObj((assets / "models" / "naidan.obj").string(), 2);
    appendUmbrella(naidan);   // 奶蛋手持一把黑色雨伞（共用奶蛋材质，UV 指向贴图黑色瞳孔像素）
    translateMesh(naidan, V3{0.95f, 0.0f, -4.15f});
    scene.meshes.push_back(naidan);

    Mesh naiwa = loadObj((assets / "models" / "naiwa.obj").string(), 3);
    translateMesh(naiwa, V3{3.35f, 0.0f, -3.55f});
    scene.meshes.push_back(naiwa);

    // #4 双三次 Bézier 波浪雨棚（覆盖三座展台，法线朝下）
    scene.meshes.push_back(canopy(subdivisions));

    // #5～#9 按快照放置的常设场景
    scene.meshes.push_back(makePlaza(brick));             // #5 砖纹铺地，接影面（巷子地面铺到两侧墙脚）
    scene.meshes.push_back(makeBaffle(state.baffle));     // #6 挡板中心 B / B′
    scene.meshes.push_back(makeLamp(state.light));        // #7 路灯，灯位 L
    scene.meshes.push_back(makeSign(stripe));             // #8 条纹招牌，A-D 上沿
    scene.meshes.push_back(makeWall(state.wallAlbedo));   // #9 西侧建筑一层里的反光墙 R

    // #10～#15 街头巷子建筑群：两侧连续店铺、北端茶楼、坡屋顶、木构件与街面点缀
    scene.meshes.push_back(makeWestShops());   // #10 西侧店铺墙体
    scene.meshes.push_back(makeEastShops());   // #11 东侧店铺墙体
    scene.meshes.push_back(makeNorthHouse());  // #12 北端茶楼
    scene.meshes.push_back(makeAlleyRoofs());  // #13 坡屋顶与檐口
    scene.meshes.push_back(makeShopWood());    // #14 木门 / 木窗 / 梁柱
    scene.meshes.push_back(makeStreetAccents()); // #15 雨棚与红灯笼
    return scene;
}

} // namespace street
