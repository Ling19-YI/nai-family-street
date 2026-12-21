// 奶家人街区 —— 光栅化、消隐与纹理（03 胡梓悦）
// 职责：三角形覆盖、重心坐标、Z 缓冲、纹理采样与透视校正，输出可见片元。
#include "street.hpp"

#include <cmath>

namespace street {

V2 recoverUV(const V2 &uvOverW, float invW) {
    // 已有基础实现：恢复透视正确的纹理坐标 = (UV/w) / (1/w)。
    if (std::fabs(invW) < 1e-8f) {
        return V2{0.0f, 0.0f};             // 分母无效（w 趋近 0 或退化）
    }
    return V2{uvOverW.x / invW, uvOverW.y / invW};
}

RGB sampleTexture(const Material &mat, const V2 &uv) {
    (void)uv;
    // TODO(胡梓悦): 若 mat.texture 非空，按 UV 原点（左上）与边界规则做纹理寻址，
    // 返回线性纹理色（乘 mat.albedo）；贴图为空时返回 mat.albedo。
    return mat.albedo;
}

std::vector<Fragment> rasterize(const std::vector<Tri> &tris, const Scene &scene, DepthMap &z) {
    (void)tris;
    (void)scene;
    (void)z;
    // TODO(胡梓悦):
    //   * 对每个裁后三角形做屏幕映射与重心坐标覆盖测试；
    //   * 用 1/w 做深度测试并更新 Z 缓冲（z 与帧同尺寸，保存最近正向深度）；
    //   * 按屏幕重心权重分别插值 UV/w、1/w 后调用 recoverUV 得到透视正确 UV；
    //   * 采样纹理，输出可见片元的世界位置、法线、UV、纹理色与深度给任颖。
    // 自测：交换两个重叠三角形的绘制顺序，前景仍可见；recoverUV((0.25,0), 0.5) == (0.5,0)。
    return {};
}

} // namespace street
