// 奶家人街区 —— 预设、场景与计算算例（已有实现 + scene 模块自测）
// 覆盖：preset 三个实验快照与独立复位、recoverUV、inShadow、logRow；
//       scene：canopy 细分计数、OBJ 读取与材质、buildScene 装配 #1～#9 / 纹理 / 快照放置；
//       pipeline：transform 投影、cutNear 交点属性、clipCull 实验一 A–D 近平面裁剪。
#include "street.hpp"
#include "../src/scene/lod.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace street;

namespace {

int g_failures = 0;

bool nearf(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

bool nearV3(const V3 &a, const V3 &b, float eps = 1e-4f) {
    return nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps) && nearf(a.z, b.z, eps);
}

bool nearRGB(const RGB &a, const RGB &b, float eps = 1e-4f) {
    return nearf(a.r, b.r, eps) && nearf(a.g, b.g, eps) && nearf(a.b, b.b, eps);
}

bool nearV2(const V2 &a, const V2 &b, float eps = 1e-4f) {
    return nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps);
}

struct Bounds {
    V3 lo{1e9f, 1e9f, 1e9f};
    V3 hi{-1e9f, -1e9f, -1e9f};
    V3 center() const {
        return V3{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    }
};

Bounds boundsOf(const Mesh &m) {
    Bounds b;
    for (const V3 &p : m.positions) {
        b.lo.x = std::min(b.lo.x, p.x);
        b.lo.y = std::min(b.lo.y, p.y);
        b.lo.z = std::min(b.lo.z, p.z);
        b.hi.x = std::max(b.hi.x, p.x);
        b.hi.y = std::max(b.hi.y, p.y);
        b.hi.z = std::max(b.hi.z, p.z);
    }
    return b;
}

const Mesh *findMesh(const Scene &scene, int object) {
    for (const Mesh &m : scene.meshes) {
        if (m.object == object) {
            return &m;
        }
    }
    return nullptr;
}

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

void checkDefaultState() {
    State s = preset(0, false);
    CHECK(s.experiment == 0);
    CHECK(s.after == false);
    CHECK(nearV3(s.camera.position, V3{0.8f, 1.6f, 17.4f}));   // 默认态 C0：南岸马路对面
    CHECK(nearf(s.camera.vFovDeg, 60.0f));
    CHECK(nearf(s.camera.aspect, 4.0f / 3.0f));
    CHECK(nearf(s.camera.nearPlane, 1.0f));
    CHECK(nearf(s.camera.farPlane, 40.0f));
    CHECK(s.width == 640 && s.height == 480);
    CHECK(s.shading == ShadeMode::Phong);
    CHECK(s.experiment == 0 && !s.showShadowMap && !s.bounce);
}

void checkExperiment1() {
    // 实验一：只移动相机 C0=(0,1.5,8) -> C1=(0,1.5,7)，保持水平朝向 -Z。
    State before = preset(1, false);
    State after = preset(1, true);
    CHECK(before.experiment == 1 && before.after == false);
    CHECK(after.experiment == 1 && after.after == true);
    CHECK(nearV3(before.camera.position, V3{0.0f, 1.5f, 8.0f}));
    CHECK(nearV3(after.camera.position, V3{0.0f, 1.5f, 7.0f}));
    CHECK(nearf(before.camera.target.x, before.camera.position.x));
    CHECK(nearf(before.camera.target.y, before.camera.position.y));
    CHECK(before.camera.target.z < before.camera.position.z);        // 朝向 -Z
    CHECK(nearf(after.camera.target.x, after.camera.position.x));
    CHECK(nearf(after.camera.target.y, after.camera.position.y));
    CHECK(after.camera.target.z < after.camera.position.z);
    CHECK(nearV3(before.baffle, after.baffle));                      // 其他参数不变
    CHECK(nearRGB(before.wallAlbedo, after.wallAlbedo));
}

void checkExperiment2() {
    // 实验二：固定 S=(0,1.5,4) 与 L=(3,4,0)，仅挡板中心 B=(1.5,2,0) -> B'=(2.7,2,0)。
    State before = preset(2, false);
    State after = preset(2, true);
    CHECK(before.experiment == 2 && after.experiment == 2);
    CHECK(nearV3(before.camera.position, V3{0.0f, 1.5f, 4.0f}));
    CHECK(nearV3(before.camera.target, V3{0.0f, 0.0f, 0.0f}));
    CHECK(nearV3(after.camera.position, V3{0.0f, 1.5f, 4.0f}));
    CHECK(nearV3(after.camera.target, V3{0.0f, 0.0f, 0.0f}));
    CHECK(nearV3(before.light, V3{3.0f, 4.0f, 0.0f}));
    CHECK(nearV3(after.light, V3{3.0f, 4.0f, 0.0f}));
    CHECK(nearV3(before.baffle, V3{1.5f, 2.0f, 0.0f}));
    CHECK(nearV3(after.baffle, V3{2.7f, 2.0f, 0.0f}));
    // 前后快照之间只有挡板 X 与 after 标志不同。
    CHECK(nearf(before.baffle.y, after.baffle.y));
    CHECK(nearf(before.baffle.z, after.baffle.z));
    CHECK(nearRGB(before.wallAlbedo, after.wallAlbedo));
    CHECK(before.shading == after.shading);
    CHECK(before.bounce == after.bounce);
    CHECK(before.showShadowMap == after.showShadowMap);
    CHECK(before.width == after.width && before.height == after.height);
}

void checkExperiment3() {
    // 实验三：沿用 S、L、B'，只把反光墙反射率从红 (0.8,0.1,0.1) 换成蓝 (0.1,0.1,0.8)。
    State before = preset(3, false);
    State after = preset(3, true);
    CHECK(before.experiment == 3 && after.experiment == 3);
    CHECK(nearV3(before.camera.position, V3{0.0f, 1.5f, 4.0f}));
    CHECK(nearV3(before.camera.target, V3{0.0f, 0.0f, 0.0f}));
    CHECK(nearV3(before.light, V3{3.0f, 4.0f, 0.0f}));
    CHECK(nearV3(before.baffle, V3{2.7f, 2.0f, 0.0f}));
    CHECK(nearV3(after.baffle, V3{2.7f, 2.0f, 0.0f}));
    CHECK(nearRGB(before.wallAlbedo, RGB{0.8f, 0.1f, 0.1f}));        // 红
    CHECK(nearRGB(after.wallAlbedo, RGB{0.1f, 0.1f, 0.8f}));         // 蓝
    CHECK(before.bounce && after.bounce);
    CHECK(nearV3(before.camera.position, after.camera.position));
    CHECK(nearV3(before.camera.target, after.camera.target));
    CHECK(nearV3(before.light, after.light));
}

void checkPresetIndependence() {
    // 每次从默认状态开始：改动上一次的返回值不应影响下一次 preset。
    State a = preset(2, true);
    a.camera.position.x = 99.0f;
    a.shading = ShadeMode::Flat;
    a.showShadowMap = true;
    State b = preset(2, true);
    CHECK(nearf(b.camera.position.x, 0.0f));
    CHECK(b.shading == ShadeMode::Phong);
    CHECK(!b.showShadowMap);
    State c = preset(3, false);
    CHECK(nearRGB(c.wallAlbedo, RGB{0.8f, 0.1f, 0.1f}));
    CHECK(nearV3(c.baffle, V3{2.7f, 2.0f, 0.0f}));
}

void checkRecoverUV() {
    // 计划书算例：UV/w = (0.25,0)、1/w = 0.5 -> 恢复值 (0.5, 0)。
    V2 uv = recoverUV(V2{0.25f, 0.0f}, 0.5f);
    CHECK(nearf(uv.x, 0.5f));
    CHECK(nearf(uv.y, 0.0f));
    V2 bad = recoverUV(V2{0.25f, 0.75f}, 0.0f);
    CHECK(nearf(bad.x, 0.0f) && nearf(bad.y, 0.0f));
}

void checkInShadow() {
    // 计划书算例：5 与 2.5+0.01 先遮挡；5 与 5+0.01 后可达。
    CHECK(inShadow(5.0f, 2.5f));
    CHECK(!inShadow(5.0f, 5.0f));
    CHECK(inShadow(5.0f, 4.98f));
    CHECK(!inShadow(5.0f, 4.999f));
    CHECK(inShadow(5.0f, 4.995f, 0.0f));
}

void checkLogRow() {
    const std::string path = "checks_log_tmp.csv";
    std::error_code ec;
    std::filesystem::remove(path, ec);

    LogRow r1;
    r1.experiment = 2;
    r1.state = "after";
    r1.object = 5;
    r1.sample = V3{0.0f, 0.0f, 0.0f};
    r1.key = "lightDepth";
    r1.value = 5.0;
    logRow(path, r1);
    logRow(path, r1);

    std::ifstream in(path);
    std::string line;
    int lines = 0;
    for (; std::getline(in, line);) {
        ++lines;
        if (lines == 1) {
            CHECK(line == "experiment,state,object,x,y,z,key,value");
        }
        if (lines == 2) {
            CHECK(line.find("2,after,5,") == 0);
            CHECK(line.find("lightDepth,5") != std::string::npos);
        }
    }
    CHECK(lines == 3);
    in.close();
    std::filesystem::remove(path, ec);
}

// ---------------------------------------------------------------- scene 自测

void checkCanopy() {
    Mesh c8 = canopy(8);
    CHECK(c8.object == 4);
    CHECK(c8.faces.size() == 128);          // 8×8 单元 × 2 三角形
    CHECK(c8.positions.size() == 256);      // 每单元拷贝 4 个角点
    CHECK(c8.uvs.size() == c8.positions.size());
    CHECK(c8.normals.size() == c8.positions.size());
    Mesh c16 = canopy(16);
    CHECK(c16.faces.size() == 512);         // 16×16 × 2
    Mesh cLow = canopy(0);                  // 下限保护
    CHECK(cLow.faces.size() == 2);

    bool valid = true;
    bool down = true;
    bool unit = true;
    const int pCount = static_cast<int>(c8.positions.size());
    const int tCount = static_cast<int>(c8.uvs.size());
    const int nCount = static_cast<int>(c8.normals.size());
    for (const auto &f : c8.faces) {
        for (const Corner &c : f) {
            if (c.position < 0 || c.position >= pCount || c.uv < 0 || c.uv >= tCount ||
                c.normal < 0 || c.normal >= nCount) {
                valid = false;
                continue;
            }
            const V3 &n = c8.normals[static_cast<std::size_t>(c.normal)];
            if (n.y >= 0.0f) {
                down = false;
            }
            const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
            if (!nearf(len, 1.0f, 1e-3f)) {
                unit = false;
            }
        }
    }
    CHECK(valid);
    CHECK(down);      // 法线统一朝下，游客从下方可见
    CHECK(unit);

    // 面绕序与顶点法线同向：几何法线 (p1-p0)×(p2-p0) 与三个顶点法线之和的点积为正，
    // 这样流水线按绕序做背面剔除后，从下方仰视仍是正面，雨棚底面不会被剔除。
    bool wind = true;
    for (const auto &f : c8.faces) {
        const V3 &p0 = c8.positions[static_cast<std::size_t>(f[0].position)];
        const V3 &p1 = c8.positions[static_cast<std::size_t>(f[1].position)];
        const V3 &p2 = c8.positions[static_cast<std::size_t>(f[2].position)];
        const V3 &n0 = c8.normals[static_cast<std::size_t>(f[0].normal)];
        const V3 &n1 = c8.normals[static_cast<std::size_t>(f[1].normal)];
        const V3 &n2 = c8.normals[static_cast<std::size_t>(f[2].normal)];
        const float ux = p1.x - p0.x, uy = p1.y - p0.y, uz = p1.z - p0.z;
        const float vx = p2.x - p0.x, vy = p2.y - p0.y, vz = p2.z - p0.z;
        const float gx = uy * vz - uz * vy;
        const float gy = uz * vx - ux * vz;
        const float gz = ux * vy - uy * vx;
        const float d = gx * (n0.x + n1.x + n2.x) + gy * (n0.y + n1.y + n2.y)
                      + gz * (n0.z + n1.z + n2.z);
        if (d <= 0.0f) {
            wind = false;
        }
    }
    CHECK(wind);      // 绕序与法线一致（朝下），从下方仰视为正面

    const Bounds b = boundsOf(c8);
    CHECK(nearf(b.lo.x, -1.8f, 0.01f) && nearf(b.hi.x, 5.0f, 0.01f));
    CHECK(nearf(b.lo.z, -5.2f, 0.01f) && nearf(b.hi.z, -2.0f, 0.01f));
    CHECK(b.lo.y >= 2.95f - 1e-3f && b.hi.y <= 3.85f + 1e-3f);
}

void checkLoadObjAssets() {
    Mesh nl = loadObj("assets/models/little.obj", 1);
    Mesh nd = loadObj("assets/models/naidan.obj", 2);
    Mesh nw = loadObj("assets/models/naiwa.obj", 3);
    CHECK(nl.object == 1 && nd.object == 2 && nw.object == 3);
    CHECK(nl.name == "little" && nd.name == "naidan" && nw.name == "naiwa");
    CHECK(nl.faces.size() > 500 && nd.faces.size() > 500 && nw.faces.size() > 500);
    CHECK(nl.positions.size()==68910 && nl.normals.size()==nl.positions.size());
    // 三件模型均通过 OBJ / MTL 读取 UV 和线性 PPM 贴图。
    CHECK(!nl.uvs.empty() && nl.material.texture && nl.material.texture->width == 1536 &&
          nl.material.texture->height == 1024 && nl.material.texture->pixels.size()==1536u*1024u);
    if(nl.material.texture && nl.faces.size()==137658){
        Scene local;
        local.meshes.push_back(nl);
        const auto body=nearest(local,{{0,.8f,3},{0,0,-1}});
        CHECK(body && body->texColor.r>.7f && body->texColor.g>.4f && body->texColor.b<.35f);
        for (float x : {-.222f,.216f}) {
            const auto pupil=nearest(local,{{x,1.249f,3},{0,0,-1}});
            CHECK(pupil && pupil->texColor.r<.15f && pupil->texColor.g<.15f);
        }
    }
    CHECK(nd.material.texture && nd.material.texture->width == 512 && nd.material.texture->height == 341);
    CHECK(nw.material.texture && nw.material.texture->width == 512 && nw.material.texture->height == 512);
    CHECK(!nd.material.texture->pixels.empty() &&
          !nw.material.texture->pixels.empty());
    CHECK(nl.faces.size()==137658);
    CHECK(nd.faces.size()==35628);
    CHECK(nw.faces.size()==62594);
    // 脚底贴地、身高可辨认；三件轮廓不同（小奶娃最矮、荷塘奶娃最高）
    const Bounds bn = boundsOf(nl);
    const Bounds bd = boundsOf(nd);
    const Bounds bw = boundsOf(nw);
    CHECK(nearf(bn.lo.y, 0.0f, 0.02f) && nearf(bd.lo.y, 0.0f, 0.02f) && nearf(bw.lo.y, 0.0f, 0.02f));
    CHECK(nearf(bn.hi.y,1.53f) && nearf(bd.hi.y,1.65f) && nearf(bw.hi.y,1.85f));
    CHECK(bn.hi.y+0.1f < bd.hi.y && bd.hi.y+0.15f < bw.hi.y);
    CHECK(nl.faces.size() != nd.faces.size() && nd.faces.size() != nw.faces.size());
    // 角点索引全部有效
    bool valid = true;
    for (const auto &f : nl.faces) {
        for (const Corner &c : f) {
            if (c.position < 0 || c.position >= static_cast<int>(nl.positions.size()) ||
                c.uv < 0 || c.uv >= static_cast<int>(nl.uvs.size()) ||
                c.normal < 0 || c.normal >= static_cast<int>(nl.normals.size())) {
                valid = false;
            }
        }
    }
    CHECK(valid);
}

void checkLoadObjParser() {
    // 边界算例：四边形扇形三角化、负索引、同一位置在不同面使用不同 UV、v//vn 省略 UV
    const std::string path = "checks_obj_tmp.obj";
    {
        std::ofstream out(path);
        out << "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
            << "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
            << "vn 0 0 1\n"
            << "f 1/1/1 2/2/1 3/3/1 4/4/1\n"     // 四边形 -> 2 个三角形
            << "f -4/2/1 -3/1/1 -2/4/1\n"      // 负索引 + 与上面不同的 UV
            << "f 1//1 2//1 3//1\n";           // 省略 UV
    }
    Mesh m = loadObj(path, 7);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    CHECK(m.object == 7);
    CHECK(m.positions.size() == 4 && m.uvs.size() == 4 && m.normals.size() == 1);
    CHECK(m.faces.size() == 4);                // 2 + 1 + 1
    if (m.faces.size() == 4) {
        // 第一个三角形：位置 0,1,2，UV 0,1,2
        CHECK(m.faces[0][0].position == 0 && m.faces[0][1].position == 1 && m.faces[0][2].position == 2);
        CHECK(m.faces[0][0].uv == 0 && m.faces[0][1].uv == 1 && m.faces[0][2].uv == 2);
        // 负索引面：位置 (-4,-3,-2) -> (0,1,2)，UV 分别为 (1,0,3)
        CHECK(m.faces[2][0].position == 0 && m.faces[2][1].position == 1 && m.faces[2][2].position == 2);
        CHECK(m.faces[2][0].uv == 1 && m.faces[2][1].uv == 0 && m.faces[2][2].uv == 3);
        // 省略 UV 的面：uv 记为 -1，法线索引为 0
        CHECK(m.faces[3][0].uv == -1 && m.faces[3][0].normal == 0 && m.faces[3][0].position == 0);
    }
}

void checkViewerScene() {
    State s = preset(0, false);
    s.camera = follow(0);
    ViewerScene viewer;
    const Scene& all = viewer.prepare(s, 8, false);
    const auto* points = all.meshes[0].positions.data();
    const auto* atlas = all.meshes[14].material.texture.get();
    const auto depth = shadowMap(all, s).depth;
    const size_t accents = all.meshes[14].faces.size();
    const Scene& visible = viewer.prepare(s, 8);
    CHECK(visible.meshes[14].faces.size() < accents);
    CHECK(shadowMap(visible, s).depth == depth);
    for (int n : {16, 2, 4, 8}) {
        s.light.x += .5f;
        s.baffle.z += .1f;
        const Scene& next = viewer.prepare(s, n, false);
        CHECK(next.meshes[0].positions.data() == points);
        CHECK(next.meshes[14].material.texture.get() == atlas);
        CHECK(next.meshes[14].faces.size() == accents);
        CHECK(next.meshes[3].faces.size() == size_t(2*n*n));
    }
    const Scene& exact = viewer.prepare(preset(2,true), 2);
    CHECK(exact.meshes[3].faces.size() == 128);
    CHECK(exact.meshes[0].faces.size() == 137658);
    CHECK(exact.meshes[14].faces.size() > accents);
    CHECK(viewer.prepare(s, 8).meshes[0].positions.data() == points);
}

void checkExhibitLod() {
    State s = preset(0, false);
    Scene sc = buildScene(s, 8);
    ExhibitLod lod;
    lod.reset(sc);
    const size_t originals[] = {137658, 40564, 62594};
    const size_t middle[] = {14000, 6500 + 4936, 9600};
    const size_t far[] = {3199, 1500 + 4936, 2400};
    const V3 feet[] = {{-3.42f,.010f,7.04f},{.95f,.009f,-4.15f},{8.38f,.022f,-6.36f}};
    for (int i = 0; i < 3; ++i) {
        auto count = [&](float distance) {
            s.camera.position = {feet[i].x, feet[i].y + .85f, feet[i].z + distance};
            lod.update(sc, s);
            return sc.meshes[i].faces.size();
        };
        CHECK(count(10) == far[i]);
        CHECK(count(6.8f) == far[i]);
        CHECK(count(5) == middle[i]);
        CHECK(count(6.8f) == middle[i]);
        CHECK(count(2) == originals[i]);
        CHECK(count(3.4f) == originals[i]);
        CHECK(count(4) == middle[i]);
        CHECK(count(3.4f) == middle[i]);
    }
    for (int e = 1; e <= 3; ++e) {
        s = preset(e, false);
        lod.update(sc, s);
        for (int i = 0; i < 3; ++i) CHECK(sc.meshes[i].faces.size() == originals[i]);
    }
}

void checkBuildScene() {
    const State states[] = {
        preset(0, false), preset(1, false), preset(1, true), preset(2, false),
        preset(2, true), preset(3, false), preset(3, true),
    };
    for (const State &st : states) {
        Scene sc = buildScene(st, 8);
        CHECK(sc.meshes.size() == 15);       // #1～#9 实验对象 + #10～#15 巷子建筑
        CHECK(sc.textures.size() == 2);
        for (int id = 1; id <= 15; ++id) {
            const Mesh *m = findMesh(sc, id);
            CHECK(m != nullptr);
            if (m) {
                CHECK(!m->faces.empty() && !m->positions.empty());
            }
        }
        CHECK(sc.textures[0] && sc.textures[0]->width == 256 && sc.textures[0]->height == 256);
        CHECK(sc.textures[0] && sc.textures[0]->pixels.size() == 256u * 256u);
        CHECK(sc.textures[1] && sc.textures[1]->width == 180 && sc.textures[1]->height == 128);
        CHECK(sc.textures[1] && sc.textures[1]->pixels.size() == 180u * 128u);

        const Mesh *can = findMesh(sc, 4);
        CHECK(can && can->faces.size() == 128);

        // #5 砖面、#8 招牌各自引用共享纹理
        const Mesh *plaza = findMesh(sc, 5);
        const Mesh *sign = findMesh(sc, 8);
        CHECK(plaza && sign);
        if (plaza && sign) {
            CHECK(plaza->material.texture == sc.textures[0]);
            CHECK(sign->material.texture == sc.textures[1]);
            // #5 砖面铺满街区：覆盖雨棚投影、三件展品、灯杆、墙脚、招牌与相机脚下，y=0
            const Bounds bp = boundsOf(*plaza);
            CHECK(nearf(bp.lo.y, 0.0f, 1e-4f) && nearf(bp.hi.y, 0.0f, 1e-4f));
            CHECK(bp.lo.x <= -5.0f && bp.hi.x >= 5.0f);
            CHECK(bp.lo.z <= -5.2f && bp.hi.z >= 8.4f);
            // #8 招牌下沿落地（上沿仍为 A/D 的 y=1.5）
            const Bounds bs = boundsOf(*sign);
            CHECK(nearf(bs.lo.y, 0.0f, 1e-3f));
            CHECK(nearf(bs.hi.y, 1.5f, 1e-3f));
        }

        // #6 挡板：板体（y ≥ 1.0 的顶点）包围盒中心 = state.baffle
        // （实验二改前 1.5 / 改后 2.7；实验三 2.7），支撑杆落地 y=0
        const Mesh *baffle = findMesh(sc, 6);
        CHECK(baffle != nullptr);
        if (baffle) {
            Bounds board;
            for (const V3 &p : baffle->positions) {
                if (p.y >= 1.0f) {
                    board.lo.x = std::min(board.lo.x, p.x);
                    board.lo.y = std::min(board.lo.y, p.y);
                    board.lo.z = std::min(board.lo.z, p.z);
                    board.hi.x = std::max(board.hi.x, p.x);
                    board.hi.y = std::max(board.hi.y, p.y);
                    board.hi.z = std::max(board.hi.z, p.z);
                }
            }
            CHECK(nearV3(board.center(), st.baffle, 1e-3f));
            CHECK(nearf(boundsOf(*baffle).lo.y, 0.0f, 1e-3f));
        }

        // #2 奶蛋：buildScene 在 OBJ 上追加了一把黑色手持雨伞
        // （伞顶过蛋顶 1.65；伞的所有角点 UV 指向 naidan.ppm 的纯黑像素 (472,65)）
        const Mesh *egg = findMesh(sc, 2);
        CHECK(egg != nullptr);
        if (egg) {
            const Bounds be = boundsOf(*egg);
            CHECK(be.hi.y > 2.3f && be.hi.y < 2.6f);       // 伞尖约 2.46（本地高度，世界同值）
            CHECK(be.hi.x > 1.5f);                          // 伞面伸到奶蛋右侧 +X
            const V2 kBlackUV{472.5f / 512.0f, 65.5f / 341.0f};
            int blackCorners = 0;
            for (const auto &f : egg->faces) {
                for (const Corner &c : f) {
                    if (c.uv >= 0 && nearV2(egg->uvs[static_cast<std::size_t>(c.uv)], kBlackUV, 1e-4f)) {
                        ++blackCorners;
                    }
                }
            }
            CHECK(blackCorners >= 9000);                    // 双面伞布和弯柄共用原黑色纹素
            CHECK(egg->material.texture != nullptr);
            if (egg->material.texture) {
                const Texture &tx = *egg->material.texture;
                CHECK(tx.width == 512 && tx.height == 341);
                if (tx.width == 512 && tx.height == 341) {
                    const RGB &px = tx.pixels[65u * static_cast<std::size_t>(tx.width) + 472u];
                    CHECK(px.r < 0.02f && px.g < 0.02f && px.b < 0.02f);   // 伞的 UV 采到纯黑
                }
            }
        }

        // #7 路灯：灯杆落地，灯头/灯臂覆盖灯位 L
        const Mesh *lamp = findMesh(sc, 7);
        CHECK(lamp != nullptr);
        if (lamp) {
            const Bounds bl = boundsOf(*lamp);
            CHECK(nearf(bl.lo.y, 0.0f, 1e-3f));
            CHECK(bl.lo.x < st.light.x && bl.hi.x > st.light.x + 0.2f);
            CHECK(bl.lo.z < st.light.z && bl.hi.z > st.light.z);
            CHECK(bl.hi.y >= st.light.y);
        }

        // #9 反光墙反射率 = state.wallAlbedo（实验三红 / 蓝）
        const Mesh *wall = findMesh(sc, 9);
        CHECK(wall != nullptr);
        if (wall) {
            CHECK(nearRGB(wall->material.albedo, st.wallAlbedo));
        }
    }

    // #8 条纹招牌：上沿 A / D 的位置与 UV 必须和计划书一致，正面法线朝 +X
    Scene sc = buildScene(preset(1, true), 8);
    const Mesh *sign = findMesh(sc, 8);
    CHECK(sign != nullptr);
    if (sign) {
        bool foundA = false;
        bool foundD = false;
        bool facing = true;
        for (const auto &f : sign->faces) {
            for (const Corner &c : f) {
                const V3 &p = sign->positions[static_cast<std::size_t>(c.position)];
                const V2 uv = c.uv >= 0 ? sign->uvs[static_cast<std::size_t>(c.uv)] : V2{};
                if (nearV3(p, V3{-0.38f, 1.5f, 6.6f}) && nearV2(uv, V2{0.0f, 0.0f})) {
                    foundA = true;
                }
                if (nearV3(p, V3{-0.38f, 1.5f, 5.4f}) && nearV2(uv, V2{1.0f, 0.0f})) {
                    foundD = true;
                }
                if (c.normal >= 0) {
                    const V3 &n = sign->normals[static_cast<std::size_t>(c.normal)];
                    if (n.x < 0.99f) {
                        facing = false;
                    }
                }
            }
        }
        CHECK(foundA);
        CHECK(foundD);
        CHECK(facing);
    }

    // 模型脚底接触各自的台面，三展点互不重叠。
    const Mesh *a=findMesh(sc,1), *b=findMesh(sc,2), *c=findMesh(sc,3);
    CHECK(a && b && c);
    if(a && b && c){
        auto first=boundsOf(*a), second=boundsOf(*b), third=boundsOf(*c);
        CHECK(nearf(first.lo.y,.010f,1e-4f) && nearf(second.lo.y,.009f,1e-4f) && nearf(third.lo.y,.022f,1e-4f));
        CHECK(first.lo.z > second.hi.z + 6 && third.lo.x > second.hi.x + 4);
    }
    const auto *streetParts=findMesh(sc,15);
    CHECK(streetParts && streetParts->material.texture && streetParts->material.texture->height==1537);
    // 复位后对象编号与名称保持不变
    const char *names[15] = {
        "little", "naidan", "naiwa", "canopy", "brick-plaza",
        "baffle", "street-lamp", "stripe-sign", "west-wall",
        "west-shops", "east-shops", "north-house", "alley-roofs", "shop-wood", "street-accents",
    };
    Scene sc3 = buildScene(preset(3, false), 8);
    for (int id = 1; id <= 15; ++id) {
        const Mesh *m = findMesh(sc3, id);
        CHECK(m != nullptr);
        if (m) {
            CHECK(m->name == names[id - 1]);
        }
    }

    // 实验二改前 -> 改后：只有 #6 挡板位置改变，其余网格（含建筑）顶点完全相同
    Scene before2 = buildScene(preset(2, false), 8);
    Scene after2 = buildScene(preset(2, true), 8);
    const int unchanged[] = {1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    for (int id : unchanged) {
        const Mesh *mb = findMesh(before2, id);
        const Mesh *ma = findMesh(after2, id);
        CHECK(mb && ma && mb->positions.size() == ma->positions.size());
        if (mb && ma && mb->positions.size() == ma->positions.size()) {
            bool same = true;
            for (std::size_t k = 0; k < mb->positions.size(); ++k) {
                if (!nearV3(mb->positions[k], ma->positions[k])) {
                    same = false;
                    break;
                }
            }
            CHECK(same);
        }
    }
    const Mesh *bb = findMesh(before2, 6);
    const Mesh *ba = findMesh(after2, 6);
    CHECK(bb && ba);
    if (bb && ba) {
        CHECK(nearf(boundsOf(*bb).center().x, 1.5f, 1e-3f));
        CHECK(nearf(boundsOf(*ba).center().x, 2.7f, 1e-3f));
    }

    // 雨棚 16 段 -> 512 个三角形
    Scene sc16 = buildScene(preset(0, false), 16);
    const Mesh *c16 = findMesh(sc16, 4);
    CHECK(c16 && c16->faces.size() == 512);
}

// tour 模块（陈方卓）：follow 路线与连续性、handleKey 按键语义、drawMap 小地图绘制。
void checkTour() {
    const Camera c0 = follow(0.0f);
    CHECK(nearV3(c0.position, V3{0.8f, 1.6f, 17.4f}, 1e-3f));          // 起点 C0：南岸马路对面
    CHECK(c0.position.z > 16.0f && c0.target.z < c0.position.z - 2.0f &&
          c0.target.x < 0.5f);                                        // 起点在南岸马路对面，视线指向茶室门口的 #1
    const Camera cEnd = follow(1.0f);
    CHECK(nearV3(cEnd.position, V3{7.05f, 1.5f, -3.30f}, 1e-2f));       // 荷塘南岸终点

    float bestToS = 1e9f;
    bool continuous = true;
    V3 prev = c0.position;
    for (int i = 1; i <= 400; ++i) {
        const Camera c = follow(static_cast<float>(i) / 400.0f);
        const float dxS = c.position.x - 0.0f;
        const float dyS = c.position.y - 1.5f;
        const float dzS = c.position.z - 4.0f;
        const float dS = std::sqrt(dxS * dxS + dyS * dyS + dzS * dzS);
        if (dS < bestToS) {
            bestToS = dS;
        }
        const float dx = c.position.x - prev.x;
        const float dy = c.position.y - prev.y;
        const float dz = c.position.z - prev.z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > 0.5f) {
            continuous = false;
        }
        prev = c.position;
    }
    CHECK(bestToS < 0.05f);        // 路线经过 S=(0,1.5,4)
    CHECK(continuous);             // 全程无跳变

    const Camera cMid = follow(0.5f);   // 过 S 之后视线向下看 P / 展台
    CHECK(cMid.target.y < cMid.position.y);
    for (int i = 0; i <= 10; ++i) {
        const Camera c = follow(static_cast<float>(i) / 10.0f);
        CHECK(nearf(c.up.y, 1.0f, 1e-4f));
        CHECK(nearf(c.vFovDeg, 60.0f, 1e-3f));
        CHECK(nearf(c.aspect, 4.0f / 3.0f, 1e-4f));
    }

    // handleKey：空格暂停/继续；H 回到 S 并看向 P；1～3 复位；Enter 切前后态；F/M/T 切换
    State s = preset(0, false);
    CHECK(!s.paused);
    handleKey(' ', s);
    CHECK(s.paused);
    handleKey(' ', s);
    CHECK(!s.paused);

    s.camera.position = V3{1.0f, 2.0f, 3.0f};
    handleKey('H', s);
    CHECK(nearV3(s.camera.position, V3{0.0f, 1.5f, 4.0f}, 1e-4f));
    CHECK(nearV3(s.camera.target, V3{0.0f, 0.0f, 0.0f}, 1e-4f));

    s = preset(0, false);
    handleKey('2', s);
    CHECK(s.experiment == 2 && !s.after);
    CHECK(nearV3(s.camera.position, V3{0.0f, 1.5f, 4.0f}, 1e-4f));
    CHECK(nearV3(s.camera.target, V3{0.0f, 0.0f, 0.0f}, 1e-4f));
    CHECK(nearf(s.baffle.x, 1.5f, 1e-4f));
    handleKey(13, s);              // Enter：实验二改前 -> 改后，只动挡板 X
    CHECK(s.experiment == 2 && s.after);
    CHECK(nearf(s.baffle.x, 2.7f, 1e-4f));
    CHECK(nearV3(s.camera.position, V3{0.0f, 1.5f, 4.0f}, 1e-4f));

    State m = preset(0, false);    // 默认 Phong；循环次序 Flat -> Gouraud -> Phong
    handleKey('F', m);
    CHECK(m.shading == ShadeMode::Flat);
    handleKey('F', m);
    CHECK(m.shading == ShadeMode::Gouraud);
    handleKey('f', m);
    CHECK(m.shading == ShadeMode::Phong);
    handleKey('M', m);
    CHECK(m.showShadowMap);
    handleKey('m', m);
    CHECK(!m.showShadowMap);
    handleKey('T', m);
    CHECK(m.bounce);

    // drawMap：640×480 帧上确实写入像素；过小的帧不改动、不越界
    Image img(640, 480);
    drawMap(img, preset(0, false));
    int lit = 0;
    for (const RGB &p : img.pixels) {
        if (p.r + p.g + p.b > 0.01f) {
            ++lit;
        }
    }
    CHECK(lit > 500);
    Image tiny(64, 48);
    drawMap(tiny, preset(0, false));
    bool untouched = true;
    for (const RGB &p : tiny.pixels) {
        if (p.r > 0.0f || p.g > 0.0f || p.b > 0.0f) {
            untouched = false;
        }
    }
    CHECK(untouched);
}

// ------------------------------------------------------------- pipeline 自测

// 把一个网格的全部三角形经 transform 送入裁剪空间（测试用最小装配）。
std::vector<Tri> transformMesh(const Mesh &mesh, const Camera &camera) {
    std::vector<Tri> tris;
    tris.reserve(mesh.faces.size());
    for (const auto &f : mesh.faces) {
        Tri t;
        t.object = mesh.object;
        for (int k = 0; k < 3; ++k) {
            const Corner &c = f[k];
            Vertex v;
            v.position = mesh.positions[static_cast<std::size_t>(c.position)];
            if (c.uv >= 0) {
                v.uv = mesh.uvs[static_cast<std::size_t>(c.uv)];
            }
            if (c.normal >= 0) {
                v.normal = mesh.normals[static_cast<std::size_t>(c.normal)];
            }
            v.color = RGB{1.0f, 1.0f, 1.0f};
            t.v[k] = transform(v, camera);
        }
        tris.push_back(t);
    }
    return tris;
}

void checkPipeline() {
    const float kPi = 3.14159265358979323846f;
    const float tan30 = std::tan(30.0f * kPi / 180.0f);
    const float aspect = 4.0f / 3.0f;

    // --- transform：C0=(0,1.5,8) 看向 -Z，A=(-0.38,1.5,6.6) 正向深度 1.4 ---
    State before = preset(1, false);
    State after = preset(1, true);
    const V3 A{-0.38f, 1.5f, 6.6f};
    const V3 D{-0.38f, 1.5f, 5.4f};

    Vertex va;
    va.position = A;
    va.normal = V3{1.0f, 0.0f, 0.0f};
    va.uv = V2{0.0f, 0.0f};
    va.color = RGB{0.25f, 0.5f, 0.75f};
    const Vertex ta = transform(va, before.camera);
    CHECK(nearf(ta.clip.w, 1.4f, 1e-4f));                    // 8 - 6.6
    CHECK(nearV3(ta.position, A));                           // 世界属性保持不变
    CHECK(nearV2(ta.uv, V2{0.0f, 0.0f}));
    CHECK(nearRGB(ta.color, RGB{0.25f, 0.5f, 0.75f}));
    CHECK(nearV3(ta.normal, V3{1.0f, 0.0f, 0.0f}));
    // NDC：x = (X / depth) / (tan30 * aspect)，y = (Y - 1.5) / (depth * tan30)
    CHECK(nearf(ta.clip.x / ta.clip.w, -0.38f / (1.4f * tan30 * aspect), 1e-4f));
    CHECK(nearf(ta.clip.y / ta.clip.w, 0.0f, 1e-5f));
    // C1=(0,1.5,7)：A 深度 0.4（近平面之前），D 深度 1.6
    const Vertex ta1 = transform(va, after.camera);
    CHECK(nearf(ta1.clip.w, 0.4f, 1e-4f));
    CHECK(nearf(ta1.clip.x / ta1.clip.w, -0.38f / (0.4f * tan30 * aspect), 1e-4f));
    Vertex vd;
    vd.position = D;
    vd.uv = V2{1.0f, 0.0f};
    vd.normal = V3{1.0f, 0.0f, 0.0f};                       // 招牌正面法线朝 +X
    const Vertex td1 = transform(vd, after.camera);
    CHECK(nearf(td1.clip.w, 1.6f, 1e-4f));

    // 近 / 远平面映射到 NDC z = -1 / +1；东 / 上方向为正
    Vertex nearV;
    nearV.position = V3{0.0f, 1.5f, 7.0f};                   // C0 前方 1 m
    const Vertex tnear = transform(nearV, before.camera);
    CHECK(nearf(tnear.clip.w, 1.0f, 1e-4f));
    CHECK(nearf(tnear.clip.z / tnear.clip.w, -1.0f, 1e-4f));
    Vertex farV;
    farV.position = V3{0.0f, 1.5f, -32.0f};                  // C0 前方 40 m
    const Vertex tfar = transform(farV, before.camera);
    CHECK(nearf(tfar.clip.w, 40.0f, 1e-4f));
    CHECK(nearf(tfar.clip.z / tfar.clip.w, 1.0f, 1e-4f));
    Vertex eastV;
    eastV.position = V3{1.0f, 2.5f, 7.0f};                   // C0 前方 1 m，东 1 m、上 1 m
    const Vertex te = transform(eastV, before.camera);
    CHECK(nearf(te.clip.x / te.clip.w, 1.0f / (tan30 * aspect), 1e-4f));
    CHECK(nearf(te.clip.y / te.clip.w, 1.0f / tan30, 1e-4f));

    // --- cutNear：A→D 的 t=0.5 交点 I=(-0.38,1.5,6.0)，UV=(0.5,0) ---
    va.color = RGB{1.0f, 0.0f, 0.0f};
    vd.color = RGB{0.0f, 0.0f, 1.0f};
    const Vertex taA = transform(va, after.camera);
    const Vertex tdD = transform(vd, after.camera);
    const Vertex vi = cutNear(taA, tdD, 0.5f);
    CHECK(nearV3(vi.position, V3{-0.38f, 1.5f, 6.0f}, 1e-4f));
    CHECK(nearV2(vi.uv, V2{0.5f, 0.0f}, 1e-4f));
    CHECK(nearf(vi.clip.w, 1.0f, 1e-4f));                    // (0.4 + 1.6) / 2
    CHECK(nearf(vi.clip.z, 0.5f * (taA.clip.z + tdD.clip.z), 1e-4f));
    CHECK(nearV3(vi.normal, V3{1.0f, 0.0f, 0.0f}, 1e-5f));
    CHECK(nearf(vi.color.r, 0.5f, 1e-5f) && nearf(vi.color.b, 0.5f, 1e-5f));
    // 两端法线不同：插值后归一化，颜色 / UV 仍按 t 线性插值
    Vertex nA = va;
    Vertex nB = vd;
    nA.normal = V3{0.0f, 1.0f, 0.0f};
    nB.normal = V3{1.0f, 0.0f, 0.0f};
    const Vertex vMid = cutNear(transform(nA, after.camera), transform(nB, after.camera), 0.5f);
    CHECK(nearf(vMid.normal.x, vMid.normal.y, 1e-5f));
    CHECK(nearf(vMid.normal.z, 0.0f, 1e-5f));
    CHECK(nearf(vMid.normal.x * vMid.normal.x + vMid.normal.y * vMid.normal.y, 1.0f, 1e-5f));

    // --- clipCull 背面剔除：NDC 逆时针为正面 ---
    auto clipTri = [](V2 p0, V2 p1, V2 p2) {
        Tri t;
        const V2 p[3] = {p0, p1, p2};
        for (int k = 0; k < 3; ++k) {
            t.v[k].clip = V4{p[k].x, p[k].y, 0.0f, 1.0f};
        }
        return t;
    };
    const Tri ccw = clipTri(V2{-0.5f, -0.5f}, V2{0.5f, -0.5f}, V2{0.0f, 0.5f});
    const Tri cw = clipTri(V2{-0.5f, -0.5f}, V2{0.0f, 0.5f}, V2{0.5f, -0.5f});
    CHECK(clipCull({ccw}).size() == 1);
    CHECK(clipCull({cw}).empty());

    // --- 实验一 #8 招牌上沿 A–D：C0 完整保留；C1 裁掉 A，只留 I–D ---
    Scene scBefore = buildScene(before, 8);
    const Mesh *signBefore = findMesh(scBefore, 8);
    CHECK(signBefore != nullptr);
    if (signBefore) {
        std::vector<Tri> tris = transformMesh(*signBefore, before.camera);
        std::vector<Tri> visible = clipCull(tris);
        CHECK(!visible.empty());
        bool hasA = false;
        bool hasD = false;
        bool inside = true;
        for (const Tri &t : visible) {
            CHECK(t.object == 8);
            for (const Vertex &v : t.v) {
                if (nearV3(v.position, A, 1e-4f) && nearV2(v.uv, V2{0.0f, 0.0f}, 1e-4f)) {
                    hasA = true;
                }
                if (nearV3(v.position, D, 1e-4f) && nearV2(v.uv, V2{1.0f, 0.0f}, 1e-4f)) {
                    hasD = true;
                }
                if (v.clip.w < 1.0f - 1e-4f || std::fabs(v.clip.x) > v.clip.w + 1e-4f ||
                    std::fabs(v.clip.y) > v.clip.w + 1e-4f || std::fabs(v.clip.z) > v.clip.w + 1e-4f) {
                    inside = false;
                }
            }
        }
        CHECK(hasA);
        CHECK(hasD);
        CHECK(inside);
    }

    Scene scAfter = buildScene(after, 8);
    const Mesh *signAfter = findMesh(scAfter, 8);
    CHECK(signAfter != nullptr);
    if (signAfter) {
        std::vector<Tri> tris = transformMesh(*signAfter, after.camera);
        std::vector<Tri> visible = clipCull(tris);
        CHECK(!visible.empty());
        bool hasA = false;
        bool hasI = false;
        bool hasD = false;
        bool inside = true;
        for (const Tri &t : visible) {
            CHECK(t.object == 8);
            for (const Vertex &v : t.v) {
                if (nearV3(v.position, A, 1e-4f)) {
                    hasA = true;
                }
                if (nearV3(v.position, V3{-0.38f, 1.5f, 6.0f}, 1e-4f) &&
                    nearV2(v.uv, V2{0.5f, 0.0f}, 1e-4f) && nearf(v.clip.w, 1.0f, 1e-4f)) {
                    hasI = true;
                }
                if (nearV3(v.position, D, 1e-4f) && nearV2(v.uv, V2{1.0f, 0.0f}, 1e-4f)) {
                    hasD = true;
                }
                if (v.clip.w < 1.0f - 1e-4f || std::fabs(v.clip.x) > v.clip.w + 1e-4f ||
                    std::fabs(v.clip.y) > v.clip.w + 1e-4f || std::fabs(v.clip.z) > v.clip.w + 1e-4f) {
                    inside = false;
                }
                if (v.position.z > 6.0f + 1e-4f) {           // 裁后不越过近平面（C1 下 z=6）
                    inside = false;
                }
            }
        }
        CHECK(!hasA);                                        // A 被近平面裁掉
        CHECK(hasI);                                         // t=0.5，UV=(0.5,0)
        CHECK(hasD);                                         // 远端 D 保留
        CHECK(inside);
    }
}

// ---------------------------------------------------------------- trace 自测

void checkTraceNearest() {
    Scene sc3Before = buildScene(preset(3, false), 8);   // 红墙
    Scene sc3After = buildScene(preset(3, true), 8);     // 蓝墙

    // 1. 实验三追迹验证：P=(0,0,0) -> Q=(-2,1,-0.7) 必须命中 #9 反光墙
    const V3 P{0.0f, 0.0f, 0.0f};
    const V3 Q{-2.0f, 1.0f, -0.7f};
    const float expectedT_PQ = std::sqrt(2.0f * 2.0f + 1.0f * 1.0f + 0.7f * 0.7f);
    const Ray rayPQ{P, V3{Q.x - P.x, Q.y - P.y, Q.z - P.z}};

    const std::optional<Hit> hitRed = nearest(sc3Before, rayPQ);
    CHECK(hitRed.has_value());
    if (hitRed.has_value()) {
        CHECK(hitRed->object == 9);
        CHECK(nearf(hitRed->t, expectedT_PQ, 1e-3f));
        CHECK(nearV3(hitRed->point, Q, 1e-3f));
        CHECK(nearV3(hitRed->normal, V3{1.0f, 0.0f, 0.0f}, 1e-3f));
        CHECK(nearRGB(hitRed->texColor, RGB{0.8f, 0.1f, 0.1f}, 1e-3f));
    }

    const std::optional<Hit> hitBlue = nearest(sc3After, rayPQ);
    CHECK(hitBlue.has_value());
    if (hitBlue.has_value()) {
        CHECK(hitBlue->object == 9);
        CHECK(nearV3(hitBlue->point, Q, 1e-3f));
        CHECK(nearRGB(hitBlue->texColor, RGB{0.1f, 0.1f, 0.8f}, 1e-3f));
    }

    // 2. 实验二 / 实验三相机中心主射线：S=(0,1.5,4) -> P=(0,0,0) 命中 #5 砖纹广场，深度约 4.2720
    const V3 S{0.0f, 1.5f, 4.0f};
    const float expectedT_SP = std::sqrt(1.5f * 1.5f + 4.0f * 4.0f);
    const std::optional<Hit> hitP = nearest(sc3Before, Ray{S, V3{P.x - S.x, P.y - S.y, P.z - S.z}});
    CHECK(hitP.has_value());
    if (hitP.has_value()) {
        CHECK(hitP->object == 5);
        CHECK(nearf(hitP->t, expectedT_SP, 1e-3f));
        CHECK(nearV3(hitP->point, P, 1e-3f));
        CHECK(nearV3(hitP->normal, V3{0.0f, 1.0f, 0.0f}, 1e-3f));
    }

    // 3. 挡板遮挡验证：P=(0,0,0) -> L=(3,4,0) 在 B=(1.5,2,0) 时被 #6 挡板遮挡，移至 B'=(2.7,2,0) 后畅通
    const V3 L{3.0f, 4.0f, 0.0f};
    const Ray rayPL{P, V3{L.x - P.x, L.y - P.y, L.z - P.z}};
    Scene sc2Before = buildScene(preset(2, false), 8);
    const std::optional<Hit> hitBaffle = nearest(sc2Before, rayPL);
    CHECK(hitBaffle.has_value() && hitBaffle->object == 6 && hitBaffle->t < 5.0f);

    const std::optional<Hit> hitClear = nearest(sc3Before, rayPL);
    CHECK(!hitClear.has_value() || hitClear->t >= 5.0f - 1e-3f);

    // 4. Q=(-2,1,-0.7) -> L=(3,4,0) 光路畅通（无中间遮挡）
    const float distQL = std::sqrt(5.0f * 5.0f + 3.0f * 3.0f + 0.7f * 0.7f);
    const std::optional<Hit> hitQL = nearest(sc3Before, Ray{Q, V3{L.x - Q.x, L.y - Q.y, L.z - Q.z}});
    CHECK(!hitQL.has_value() || hitQL->t >= distQL - 1e-3f);

    // 5. #8 条纹招牌交点验证：从 C1=(0,1.5,7) 射向 I=(-0.38,1.5,6.0)，命中 #8 且 UV=(0.5,0)
    const V3 C1{0.0f, 1.5f, 7.0f};
    const V3 I{-0.38f, 1.5f, 6.0f};
    const std::optional<Hit> hitI = nearest(sc3Before, Ray{C1, V3{I.x - C1.x, I.y - C1.y, I.z - C1.z}});
    CHECK(hitI.has_value());
    if (hitI.has_value()) {
        CHECK(hitI->object == 8);
        CHECK(nearV3(hitI->point, I, 1e-3f));
        CHECK(nearV2(hitI->uv, V2{0.5f, 0.0f}, 1e-3f));
    }

    // 6. 空射线返回 std::nullopt
    CHECK(!nearest(sc3Before, Ray{V3{0.0f, 10.0f, 0.0f}, V3{0.0f, 1.0f, 0.0f}}).has_value());
}

void checkTraceFrame() {
    const Scene scRed = buildScene(preset(3, false), 8);   // 红墙
    const Scene scBlue = buildScene(preset(3, true), 8);   // 蓝墙
    const State redOn = preset(3, false);                 // 实验三默认 bounce=true
    const State blueOn = preset(3, true);
    State redOff = preset(3, false);
    redOff.bounce = false;
    State blueOff = preset(3, true);
    blueOff.bounce = false;

    // 整帧出图（关回弹，出图快）：验证尺寸与 P 处直射（中心像素对应 P=(0,0,0)）
    const Image imgRedOff = trace(scRed, redOff);
    const Image imgBlueOff = trace(scBlue, blueOff);
    for (const Image *img : {&imgRedOff, &imgBlueOff}) {
        CHECK(img->width == 320 && img->height == 240);
        CHECK(img->pixels.size() == 320u * 240u);
    }
    const std::size_t mid = 120u * 320u + 160u;
    if (imgRedOff.pixels.size() == 320u * 240u && imgBlueOff.pixels.size() == 320u * 240u) {
        const RGB r0 = imgRedOff.pixels[mid];
        const RGB b0 = imgBlueOff.pixels[mid];
        CHECK(nearRGB(r0, b0, 1e-4f));                       // 直射不随墙色变化
        // P 命中 #5 红砖，材质本身为低蓝通道的红色，因此按实际纹理量级检查直射非零。
        CHECK(r0.r > 0.30f && r0.g > 0.12f && r0.b > 0.06f);
    }

    // 回弹项在 P 处单点计算（oneBounce 16 条次级射线，与 trace 内 bounce=true 同一函数），
    // 避免在 ctest 里跑 2 次全帧回弹（每帧约 48s）。直接与回弹分开比较，才能看清“红减蓝增”：
    // 红墙 -> 蓝墙后，间接光的红通道下降、蓝通道上升。
    const std::optional<Hit> hitRed = nearest(scRed, Ray{V3{0.0f, 1.5f, 4.0f}, V3{0.0f, -1.5f, -4.0f}});
    const std::optional<Hit> hitBlue = nearest(scBlue, Ray{V3{0.0f, 1.5f, 4.0f}, V3{0.0f, -1.5f, -4.0f}});
    CHECK(hitRed.has_value() && hitBlue.has_value());
    if (hitRed.has_value() && hitBlue.has_value()) {
        CHECK(hitRed->object == 5 && hitBlue->object == 5);   // P 处命中 #5 红砖地面
        const RGB bounceRed = oneBounce(scRed, redOn, *hitRed);
        const RGB bounceBlue = oneBounce(scBlue, blueOn, *hitBlue);
        for (const RGB &c : {bounceRed, bounceBlue}) {
            CHECK(std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b));
            CHECK(c.r >= 0.0f && c.g >= 0.0f && c.b >= 0.0f);
        }
        CHECK(bounceRed.r > 1e-4f && bounceBlue.b > 1e-4f);   // 回弹非零
        CHECK(bounceRed.r > bounceBlue.r + 1e-4f);            // 红墙 -> 蓝墙：间接光红通道减少
        CHECK(bounceBlue.b > bounceRed.b + 1e-4f);            // 红墙 -> 蓝墙：间接光蓝通道增加
        CHECK(bounceRed.r > bounceRed.b + 1e-4f);             // 红墙回弹整体偏红
        // 叠加直射后与 trace 的口径一致：红墙像素比蓝墙更红、蓝更少
        const RGB r1{direct(hitRed->point, hitRed->normal, hitRed->texColor, redOn, false).r + bounceRed.r,
                     direct(hitRed->point, hitRed->normal, hitRed->texColor, redOn, false).g + bounceRed.g,
                     direct(hitRed->point, hitRed->normal, hitRed->texColor, redOn, false).b + bounceRed.b};
        const RGB b1{direct(hitBlue->point, hitBlue->normal, hitBlue->texColor, blueOn, false).r + bounceBlue.r,
                     direct(hitBlue->point, hitBlue->normal, hitBlue->texColor, blueOn, false).g + bounceBlue.g,
                     direct(hitBlue->point, hitBlue->normal, hitBlue->texColor, blueOn, false).b + bounceBlue.b};
        CHECK(r1.r > b1.r && b1.b > r1.b);
        CHECK(r1.r > 0.3f && b1.b > 0.06f);
    }
}

// ---------------------------------------------------------------- light 自测
// 复核任颖 feat/light（shadowMap + direct）：实验二深度图中心由 2.46 变为 4.99，
// inShadow 由 true 翻 false；direct 在 P 处 0.92（未遮挡）/ 0.12（被遮挡，只剩环境光）。
void checkLight() {
    Scene scBefore = buildScene(preset(2, false), 8);
    Scene scAfter = buildScene(preset(2, true), 8);

    const DepthMap mapBefore = shadowMap(scBefore, preset(2, false));
    const DepthMap mapAfter = shadowMap(scAfter, preset(2, true));
    CHECK(mapBefore.width == 320 && mapBefore.height == 240);
    CHECK(mapAfter.width == 320 && mapAfter.height == 240);
    CHECK(mapBefore.depth.size() == 320u * 240u);
    CHECK(mapAfter.depth.size() == 320u * 240u);
    if (mapBefore.depth.size() == 320u * 240u && mapAfter.depth.size() == 320u * 240u) {
        const std::size_t center = (240u / 2u) * 320u + (320u / 2u);
        const float before = mapBefore.depth[center];
        const float after = mapAfter.depth[center];
        // 中心像素对应灯视轴 L→P：改前读到挡板前表面（≈2.45），改后读到地砖上的 P（≈5.00）
        CHECK(std::isfinite(before) && before > 2.43f && before < 2.47f);
        CHECK(std::isfinite(after) && after > 4.97f && after < 5.03f);
        // 接收点 P 的灯空间深度恰为 5；render 接入时显式用 bias=0.02
        CHECK(inShadow(5.0f, before, 0.02f));
        CHECK(!inShadow(5.0f, after, 0.02f));
    }

    // direct：P=(0,0,0)、N=(0,1,0)、albedo=1 → 环境 0.12 + 0.8·(25/25) = 0.92
    const State st = preset(2, true);
    const RGB lit = direct(V3{0.0f, 0.0f, 0.0f}, V3{0.0f, 1.0f, 0.0f}, RGB{1.0f, 1.0f, 1.0f}, st, false);
    CHECK(nearf(lit.r, 0.92f, 1e-3f) && nearf(lit.g, 0.92f, 1e-3f) && nearf(lit.b, 0.92f, 1e-3f));
    const RGB blocked = direct(V3{0.0f, 0.0f, 0.0f}, V3{0.0f, 1.0f, 0.0f}, RGB{1.0f, 1.0f, 1.0f}, st, true);
    CHECK(nearf(blocked.r, 0.12f, 1e-3f) && nearf(blocked.g, 0.12f, 1e-3f) && nearf(blocked.b, 0.12f, 1e-3f));
    // 彩色 albedo 按通道比例缩放：0.12a + a·0.8
    const RGB colored = direct(V3{0.0f, 0.0f, 0.0f}, V3{0.0f, 1.0f, 0.0f}, RGB{0.8f, 0.1f, 0.1f}, st, false);
    CHECK(nearf(colored.r, 0.8f * 0.92f, 1e-3f) && nearf(colored.g, 0.1f * 0.92f, 1e-3f));
}

Vertex rasterTestVertex(float ndcX, float ndcY, float depth, const V2 &uv) {
    Vertex v;
    v.position = V3{ndcX * depth, ndcY * depth, -depth};
    v.normal = V3{0.0f, 0.0f, 1.0f};
    v.uv = uv;
    v.clip = V4{ndcX * depth, ndcY * depth, 0.0f, depth};
    return v;
}

Tri rasterTestTriangle(float depth, int object) {
    Tri t;
    t.object = object;
    t.v[0] = rasterTestVertex(-0.8f, -0.8f, depth, V2{0.0f, 0.0f});
    t.v[1] = rasterTestVertex(0.8f, -0.8f, depth, V2{1.0f, 0.0f});
    t.v[2] = rasterTestVertex(-0.8f, 0.8f, depth, V2{0.0f, 1.0f});
    return t;
}

void checkRaster() {
    Texture texture;
    texture.width = 2;
    texture.height = 2;
    texture.pixels = {
        RGB{1.0f, 0.0f, 0.0f}, RGB{0.0f, 1.0f, 0.0f},
        RGB{0.0f, 0.0f, 1.0f}, RGB{1.0f, 1.0f, 1.0f},
    };

    Material material;
    material.texture = std::make_shared<Texture>(texture);
    material.albedo = RGB{1.0f, 0.5f, 0.25f};

    // Repeat 寻址：(1.25,-0.25) 落在第 0 列、第 1 行的蓝色纹素，并乘材质颜色。
    const RGB sampled = sampleTexture(material, V2{1.25f, -0.25f});
    CHECK(nearRGB(sampled, RGB{0.0f, 0.0f, 0.25f}));

    // 同一材质送入光栅路径时，高频 UV 缩小到远小于一个纹素间距，应选到最后一级
    // 1×1 mip（四纹素均值 0.5 灰），而不是在最近邻纹素之间随机跳变。
    Scene filteredScene;
    Mesh filteredMesh;
    filteredMesh.object = 8;
    filteredMesh.material = material;
    filteredScene.meshes.push_back(filteredMesh);

    Tri minifiedTriangle = rasterTestTriangle(2.0f, 8);
    for (int i = 0; i < 3; ++i) {
        minifiedTriangle.v[i].uv.x *= 100.0f;
        minifiedTriangle.v[i].uv.y *= 100.0f;
    }

    DepthMap minifiedDepth(8, 8);
    const std::vector<Fragment> minifiedFragments =
        rasterize(std::vector<Tri>{minifiedTriangle}, filteredScene, minifiedDepth);
    CHECK(!minifiedFragments.empty());

    bool mipAverageOk = !minifiedFragments.empty();
    for (const Fragment &fragment : minifiedFragments) {
        mipAverageOk = mipAverageOk &&
                       nearRGB(fragment.texColor, RGB{0.5f, 0.25f, 0.125f}, 1e-3f);
    }
    CHECK(mipAverageOk);

    DepthMap depthMap(8, 8);
    const std::vector<Tri> triangles{rasterTestTriangle(2.0f, 8)};
    std::vector<Fragment> fragments = rasterize(triangles, Scene{}, depthMap);
    CHECK(!fragments.empty());

    bool depthOk = true;
    bool objectOk = true;
    bool uvOk = true;
    for (const Fragment &fragment : fragments) {
        depthOk = depthOk && nearf(fragment.depth, 2.0f, 1e-3f);
        objectOk = objectOk && fragment.object == 8;
        uvOk = uvOk && fragment.uv.x >= -1e-3f && fragment.uv.x <= 1.01f &&
               fragment.uv.y >= -1e-3f && fragment.uv.y <= 1.01f;
    }
    CHECK(depthOk);
    CHECK(objectOk);
    CHECK(uvOk);

    // 远处三角形先提交、近处三角形后提交，最终返回片元都应来自近处。
    DepthMap overlapDepth(8, 8);
    const std::vector<Tri> farThenNear{
        rasterTestTriangle(5.0f, 6), rasterTestTriangle(2.0f, 8)};
    std::vector<Fragment> visible = rasterize(farThenNear, Scene{}, overlapDepth);
    CHECK(!visible.empty());
    bool nearestOnly = true;
    for (const Fragment &fragment : visible) {
        nearestOnly = nearestOnly && fragment.depth <= 2.0f + 1e-3f;
    }
    CHECK(nearestOnly);

    // 透视校正算例：4×4 视口中屏幕三角形为 (0,0),(4,0),(0,4)，
    // 像素中心 (0.5,0.5) 的重心权重为 (0.75,0.125,0.125)。
    // 取 w=(1,2,4)、u=(0,1,0)，则 invW=27/32、u=(1/16)/(27/32)=2/27，
    // 深度由 1/invW 恢复为 32/27；直接线性插值会得到不同结果。
    DepthMap perspectiveDepth(4, 4);
    Tri perspectiveTri;
    perspectiveTri.object = 8;
    const float ndcX[3] = {-1.0f, 1.0f, -1.0f};
    const float ndcY[3] = {1.0f, 1.0f, -1.0f};
    const float depths[3] = {1.0f, 2.0f, 4.0f};
    const float us[3] = {0.0f, 1.0f, 0.0f};
    for (int i = 0; i < 3; ++i) {
        perspectiveTri.v[i].position = V3{0.0f, 0.0f, -depths[i]};
        perspectiveTri.v[i].normal = V3{0.0f, 0.0f, 1.0f};
        perspectiveTri.v[i].uv = V2{us[i], 0.0f};
        perspectiveTri.v[i].clip = V4{
            ndcX[i] * depths[i], ndcY[i] * depths[i], 0.0f, depths[i]};
    }

    std::vector<Fragment> perspectiveFragments =
        rasterize(std::vector<Tri>{perspectiveTri}, Scene{}, perspectiveDepth);
    const Fragment *cornerPixel = nullptr;
    for (const Fragment &fragment : perspectiveFragments) {
        if (fragment.x == 0 && fragment.y == 0) {
            cornerPixel = &fragment;
        }
    }
    CHECK(cornerPixel != nullptr);
    if (cornerPixel != nullptr) {
        CHECK(nearf(cornerPixel->depth, 32.0f / 27.0f, 1e-3f));
        CHECK(nearf(cornerPixel->uv.x, 2.0f / 27.0f, 1e-3f));
    }
}

} // namespace

int main() {
    checkDefaultState();
    checkExperiment1();
    checkExperiment2();
    checkExperiment3();
    checkPresetIndependence();
    checkRecoverUV();
    checkRaster();
    checkInShadow();
    checkLogRow();
    checkCanopy();
    checkLoadObjAssets();
    checkLoadObjParser();
    checkBuildScene();
    checkExhibitLod();
    checkViewerScene();
    checkTour();
    checkPipeline();
    checkTraceNearest();
    checkTraceFrame();
    checkLight();

    if (g_failures == 0) {
        std::printf("checks: all passed\n");
        return 0;
    }
    std::printf("checks: %d failure(s)\n", g_failures);
    return 1;
}
