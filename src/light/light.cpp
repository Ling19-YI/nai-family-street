// 奶家人街区 —— 交互光照与阴影（05 任颖）
// 职责：局部光照、Flat/Gouraud/Phong 着色、灯视角深度图与逐片元阴影。
#include "street.hpp"

namespace street {

bool inShadow(float receiver, float closest, float bias) {
    // 已有基础实现：沿同一灯视轴比较接收深度与阴影图最近深度，正偏移抑制自遮挡。
    return receiver > closest + bias;
}

DepthMap shadowMap(const Scene &scene, const State &state) {
    (void)scene;
    (void)state;
    // TODO(任颖): 从灯 L=(3,4,0) 看向 P=(0,0,0) 生成深度图（沿灯视轴正向深度）。
    // 灯或物体（挡板）移动后须重算；实验二灯深度图中心预计由 2.5 变为 5。
    return DepthMap{};
}

RGB direct(const V3 &point, const V3 &normal, const RGB &albedo, const State &state, bool blocked) {
    (void)point;
    (void)normal;
    (void)albedo;
    (void)state;
    (void)blocked;
    // TODO(任颖): 漫反射 + 高光等直射贡献；blocked 为 true（被遮挡）时该灯只贡献环境光 / 0。
    // 光栅路径与光追路径共用本函数。
    return RGB{0.0f, 0.0f, 0.0f};
}

Image render(const Scene &scene, const State &state) {
    (void)scene;
    // TODO(任颖):
    //   1) 光源遍：生成灯深度图（shadowMap）；
    //   2) 相机遍：变换 / 裁剪 / 光栅后，在片元阶段对三种着色模式都做阴影测试（inShadow），
    //      调用 direct 计算颜色并写回图像；
    //   3) state.showShadowMap 为真时输出灯深度图灰度预览。
    return Image(state.width, state.height);
}

} // namespace street
