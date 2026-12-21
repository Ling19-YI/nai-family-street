// 奶家人街区 —— 接口链接检查
// 取全部 21 个公共函数的地址并确认非空：任何声明与定义不一致都会在链接期暴露。
#include "street.hpp"

#include <cstdio>

using namespace street;

namespace {

template <typename Fn>
bool linked(Fn fn) {
    return fn != nullptr;
}

} // namespace

int main() {
    int ok = 0;
    // scene（胡智杰）
    ok += linked(&loadObj) ? 1 : 0;
    ok += linked(&canopy) ? 1 : 0;
    ok += linked(&buildScene) ? 1 : 0;
    // pipeline（何朗熙）
    ok += linked(&transform) ? 1 : 0;
    ok += linked(&clipCull) ? 1 : 0;
    ok += linked(&cutNear) ? 1 : 0;
    // raster（胡梓悦）
    ok += linked(&recoverUV) ? 1 : 0;
    ok += linked(&sampleTexture) ? 1 : 0;
    ok += linked(&rasterize) ? 1 : 0;
    // tour（陈方卓）
    ok += linked(&preset) ? 1 : 0;
    ok += linked(&follow) ? 1 : 0;
    ok += linked(&drawMap) ? 1 : 0;
    ok += linked(&handleKey) ? 1 : 0;
    // light（任颖）
    ok += linked(&inShadow) ? 1 : 0;
    ok += linked(&shadowMap) ? 1 : 0;
    ok += linked(&direct) ? 1 : 0;
    ok += linked(&render) ? 1 : 0;
    // trace（黄邵辉）
    ok += linked(&nearest) ? 1 : 0;
    ok += linked(&oneBounce) ? 1 : 0;
    ok += linked(&trace) ? 1 : 0;
    ok += linked(&logRow) ? 1 : 0;

    std::printf("interfaces: %d/21 functions linked\n", ok);
    return ok == 21 ? 0 : 1;
}
