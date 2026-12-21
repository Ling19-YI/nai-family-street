// 奶家人街区 —— 预设与计算算例（已有基础实现的函数自测）
// 覆盖：preset 三个实验的改前 / 改后快照与独立复位、recoverUV、inShadow、logRow。
#include "street.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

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
    CHECK(nearV3(s.camera.position, V3{0.0f, 1.5f, 8.0f}));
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

} // namespace

int main() {
    checkDefaultState();
    checkExperiment1();
    checkExperiment2();
    checkExperiment3();
    checkPresetIndependence();
    checkRecoverUV();
    checkInShadow();
    checkLogRow();

    if (g_failures == 0) {
        std::printf("checks: all passed\n");
        return 0;
    }
    std::printf("checks: %d failure(s)\n", g_failures);
    return 1;
}
