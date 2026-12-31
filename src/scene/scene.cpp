// 奶家人街区 —— 场景与资源（01 胡智杰）
// 职责：OBJ 读取、#4 双三次 Bézier 雨棚采样、按状态快照装配 #1～#9 与两张纹理。
//
// 资源根目录解析顺序：环境变量 STREET_ASSETS_DIR -> 当前目录 / 上级目录中的 assets/。
// 构建后 CMake 会把 assets/ 复制到 street.exe 同目录，双击运行即可找到。
// 纹理全部为线性 RGB 的 PPM(P6)：场景两张由 tools/gen_textures.py 生成，
// 展品由 Naiwa Hub GLB 转为 OBJ，以 UV 采样 PPM 贴图，来源见 assets/models/NOTICE.md。
#include "street.hpp"
#include "lod.hpp"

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
//   沿 X 覆盖 -1.8..5.0（覆盖北侧展厅；两端各留 0.2m 与墙面脱开），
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

// #5 砖纹铺地：y=0 的水平矩形 x∈[-5.2,12.2]、z∈[-5.6,8.4]，覆盖步行街与广场
//    （南口招牌、茶室展位、雨棚投影、灯杆、反光墙脚和 S/C0 相机脚下都有砖面），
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
    const float uMax = (x1 - x0) * perMeter;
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
    // 保留原实验接影面的两个三角形，东侧单独续铺至荷塘，衔接处 UV 连续。
    constexpr float edge = 12.2f;
    const float endU = (edge-x0)*perMeter;
    const V3 east[4] = {p[1], {edge,0,z1}, {edge,0,z0}, p[2]};
    const V2 eastUV[4] = {uv[1], {endU,0}, {endU,vMax}, uv[2]};
    addQuadAuto(m, east, eastUV, n);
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

// 位置为脚底中心，朝向为绕 Y 轴旋转的弧度。模型和台座共用这组坐标。
struct Exhibit { V3 center; float yaw; };
constexpr Exhibit exhibits[] = {
    {{-3.42f, .010f,  7.04f},  .65f},  // 茶室
    {{  .95f, .009f, -4.15f}, 0.00f},  // 雨棚
    {{ 8.38f, .022f, -6.36f}, -.23f},  // 荷塘
};
#include "street.inl"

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

static Scene assembleScene(const State &state, int subdivisions, bool reduced,
                           std::array<size_t,2>& lampStarts) {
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

    // #1～#3 三件展品（OBJ，本地原点在脚底中心，先旋转再平移）
    // 各展位分布于茶室、北侧雨棚与东侧池塘，避开实验光路。
    // 同一资源目录只解析一次 OBJ，重设实验时复制网格，避免重复解析几十万行文本。
    static thread_local std::filesystem::path cachedDir;
    static thread_local std::array<Mesh,3> models;
    if(cachedDir!=assets || models[0].faces.empty() || models[1].faces.empty() || models[2].faces.empty()){
        const char* files[]={"little.obj","naidan.obj","naiwa.obj"};

        for(int i=0;i<3;i++){
            models[i]=loadObj((assets/"models"/files[i]).string(),i+1);
            const float sn=std::sin(exhibits[i].yaw),cs=std::cos(exhibits[i].yaw);
            auto turn=[&](V3 p){return V3{cs*p.x+sn*p.z,p.y,cs*p.z-sn*p.x};};
            for(auto& v:models[i].positions)v=add3(turn(v),exhibits[i].center);
            for(auto& n:models[i].normals)n=turn(n);
        }
        cachedDir=assets;
    }
    scene.meshes.reserve(15);
    for(const auto& m:models) scene.meshes.push_back(m);

    // #4 双三次 Bézier 波浪雨棚（覆盖奶蛋展位，法线朝下）
    scene.meshes.push_back(canopy(subdivisions));

    // #5～#9 按快照放置的常设场景
    scene.meshes.push_back(makePlaza(brick));             // #5 砖纹铺地，接影面（巷子地面铺到两侧墙脚）
    scene.meshes.push_back(makeBaffle(state.baffle));     // #6 挡板中心 B / B′
    scene.meshes.push_back(makeLamp(state.light));        // #7 路灯，灯位 L
    scene.meshes.push_back(makeSign(stripe));             // #8 条纹招牌，A-D 上沿
    scene.meshes.push_back(makeWall(state.wallAlbedo));   // #9 西侧建筑一层里的反光墙 R

    streetBlock(scene,assets,state.light,reduced,lampStarts);
    return scene;
}


// Each .lod entry selects a corner of the original OBJ, preserving the
// independent position, UV and normal indices, even across texture seams.
void ExhibitLod::reset(const Scene& full) {
    models = {};
    const auto dir = assetsDir() / "models";
    for (size_t i = 0; i < models.size() && i < full.meshes.size(); ++i) {
        const Mesh& mesh = full.meshes[i];
        if (mesh.object != int(i + 1) || mesh.faces.empty()) continue;
        std::ifstream in(dir / (mesh.name + ".lod"));
        size_t base = 0;
        if (!(in >> base) || !base || base > mesh.faces.size() ||
            (i != 1 && base != mesh.faces.size())) continue;
        auto read = [&](Faces& faces) {
            size_t count = 0;
            if (!(in >> count) || !count || count >= base) return false;
            faces.resize(count);
            for (auto& tri : faces) {
                for (auto& corner : tri) {
                    size_t index;
                    if (!(in >> index) || index / 3 >= base) return false;
                    corner = mesh.faces[index / 3][index % 3];
                }
            }
            // streetBlock appends umbrella geometry after the egg's OBJ.
            faces.insert(faces.end(), mesh.faces.begin() + base, mesh.faces.end());
            return true;
        };
        auto& levels = models[i];
        levels.ready = read(levels.faces[1]) && read(levels.faces[2]);
    }
}

void ExhibitLod::update(Scene& scene, const State& state) {
    for (size_t i = 0; i < models.size() && i < scene.meshes.size(); ++i) {
        auto& levels = models[i];
        auto& mesh = scene.meshes[i];
        if (!levels.ready || mesh.object != int(i + 1)) continue;
        const V3 center = add3(exhibits[i].center, {0, 0.85f, 0});
        const float distance = length3(sub3(state.camera.position, center));
        // Hysteresis prevents flicker near a boundary. All experiments use originals.
        const float nearLimit = levels.active == 0 ? 3.5f : 3.2f;
        const float farLimit = levels.active == 2 ? 6.5f : 7.0f;
        const int next = state.experiment != 0 || distance <= nearLimit ? 0 :
                         distance <= farLimit ? 1 : 2;
        if (next == levels.active) continue;
        mesh.faces.swap(levels.faces[levels.active]);
        mesh.faces.swap(levels.faces[next]);
        levels.active = next;
    }
}

Scene buildScene(const State& state, int subdivisions) {
    std::array<size_t,2> unused{};
    return assembleScene(state, subdivisions, false, unused);
}

#include "viewer.inl"

} // namespace street
