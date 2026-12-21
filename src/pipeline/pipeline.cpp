// 奶家人街区 —— 三维变换与视景体裁剪（02 何朗熙）
// 职责：观察坐标系、透视投影、齐次六面裁剪、背面剔除，输出裁后顶点及插值属性。
#include "street.hpp"

namespace street {

Vertex transform(const Vertex &input, const Camera &camera) {
    (void)camera;
    Vertex out = input;
    // TODO(何朗熙): 由 camera 构造视图矩阵与透视投影矩阵（垂直视角 60°、宽高比 4:3、
    // 近远面 1 / 40），把世界顶点变换到裁剪空间写入 out.clip（w 同时写入 clip.w）。
    // 骨架占位：直接透传世界坐标，w = 1。
    out.clip = V4{input.position.x, input.position.y, input.position.z, 1.0f};
    return out;
}

std::vector<Tri> clipCull(const std::vector<Tri> &input) {
    (void)input;
    // TODO(何朗熙): 对每个三角形依次用六个裁剪面裁剪，重组三角形；按约定绕序剔除背面。
    // 实验一自测：C0 下 A-D 整条边保留；C1 下只保留 I-D（t = 0.5，I.Z = 6，I 的 UV = (0.5, 0)）。
    return {};
}

Vertex cutNear(const Vertex &a, const Vertex &b, float t) {
    (void)a;
    (void)b;
    (void)t;
    // TODO(何朗熙): 在透视除法之前，用边参数 t 同步插值位置、法线、UV 与颜色，生成新顶点。
    // 注意：位置在裁剪空间线性插值；属性插值须与后续透视校正约定一致。
    return a;
}

} // namespace street
