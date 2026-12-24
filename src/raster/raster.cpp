// 奶家人街区 —— 光栅化、消隐与纹理（03 胡梓悦）
// 职责：三角形覆盖、重心坐标、Z 缓冲、纹理采样与透视校正，输出可见片元。
#include "street.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace street {
namespace {

constexpr float kRasterEps = 1e-6f;

struct ScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
};

V3 add3(const V3 &a, const V3 &b) {
    return V3{a.x + b.x, a.y + b.y, a.z + b.z};
}

V3 mul3(const V3 &a, float s) {
    return V3{a.x * s, a.y * s, a.z * s};
}

float dot3(const V3 &a, const V3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

V3 normalize3(const V3 &v) {
    const float len = std::sqrt(dot3(v, v));
    if (len < 1e-12f) {
        return V3{0.0f, 1.0f, 0.0f};
    }
    return mul3(v, 1.0f / len);
}

// 屏幕空间有向边函数 E_AB(P) = (P-A) × (B-A)。
float edgeFunction(const ScreenPoint &a, const ScreenPoint &b, float px, float py) {
    return (px - a.x) * (b.y - a.y) - (py - a.y) * (b.x - a.x);
}

// 砖面 UV 会大于 1，因此使用 Repeat 寻址；负 UV 也归一化到 [0,1)。
float repeatUV(float value) {
    return value - std::floor(value);
}

} // namespace

V2 recoverUV(const V2 &uvOverW, float invW) {
    // 透视正确的纹理坐标 = (UV/w) / (1/w)。
    if (std::fabs(invW) < 1e-8f) {
        return V2{0.0f, 0.0f};
    }
    return V2{uvOverW.x / invW, uvOverW.y / invW};
}

RGB sampleTexture(const Material &mat, const V2 &uv) {
    // 无贴图时直接返回材质颜色；有贴图时材质 albedo 作为乘色。
    if (!mat.texture || mat.texture->width <= 0 || mat.texture->height <= 0 ||
        mat.texture->pixels.empty()) {
        return mat.albedo;
    }

    const Texture &texture = *mat.texture;
    const float u = repeatUV(uv.x);
    const float v = repeatUV(uv.y);

    // Texture 按左上角原点逐行存储；场景 UV 的 v=0 对应图像顶部，因此不做上下翻转。
    int x = static_cast<int>(u * static_cast<float>(texture.width));
    int y = static_cast<int>(v * static_cast<float>(texture.height));
    x = std::clamp(x, 0, texture.width - 1);
    y = std::clamp(y, 0, texture.height - 1);

    const RGB &texel =
        texture.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(texture.width) +
                       static_cast<std::size_t>(x)];

    return RGB{
        texel.r * mat.albedo.r,
        texel.g * mat.albedo.g,
        texel.b * mat.albedo.b,
    };
}

std::vector<Fragment> rasterize(const std::vector<Tri> &tris, const Scene &scene, DepthMap &z) {
    std::vector<Fragment> fragments;

    const int width = z.width;
    const int height = z.height;
    if (width <= 0 || height <= 0 ||
        z.depth.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
        return fragments;
    }

    // Tri 只保存对象编号，材质需要从 Scene 的对应 Mesh 取得。
    // 对象编号为小整数（#1～#9 实验对象 + #10～#15 巷子建筑），用小数组避免每个三角形遍历全部 Mesh。
    constexpr int kMaxObjectId = 32;
    std::array<const Material *, kMaxObjectId> materials{};
    for (const Mesh &mesh : scene.meshes) {
        if (mesh.object >= 1 && mesh.object < kMaxObjectId &&
            materials[static_cast<std::size_t>(mesh.object)] == nullptr) {
            materials[static_cast<std::size_t>(mesh.object)] = &mesh.material;
        }
    }

    // 先为每个像素保存本轮最近片元。这样即使远处三角形先提交、近处三角形后提交，
    // 返回数组中也不会残留已经被覆盖的旧片元。
    std::vector<Fragment> closestFragments(z.depth.size());
    std::vector<unsigned char> written(z.depth.size(), 0);

    for (const Tri &tri : tris) {
        const Vertex &v0 = tri.v[0];
        const Vertex &v1 = tri.v[1];
        const Vertex &v2 = tri.v[2];

        const float w0 = v0.clip.w;
        const float w1 = v1.clip.w;
        const float w2 = v2.clip.w;
        if (w0 <= kRasterEps || w1 <= kRasterEps || w2 <= kRasterEps) {
            continue;
        }

        // 透视除法得到 NDC，再按左上角原点映射到窗口像素坐标。
        const ScreenPoint s0{
            (v0.clip.x / w0 * 0.5f + 0.5f) * static_cast<float>(width),
            (0.5f - v0.clip.y / w0 * 0.5f) * static_cast<float>(height),
        };
        const ScreenPoint s1{
            (v1.clip.x / w1 * 0.5f + 0.5f) * static_cast<float>(width),
            (0.5f - v1.clip.y / w1 * 0.5f) * static_cast<float>(height),
        };
        const ScreenPoint s2{
            (v2.clip.x / w2 * 0.5f + 0.5f) * static_cast<float>(width),
            (0.5f - v2.clip.y / w2 * 0.5f) * static_cast<float>(height),
        };

        const float area = edgeFunction(s0, s1, s2.x, s2.y);
        if (std::fabs(area) < 1e-8f) {
            continue;
        }

        const int minX = std::max(
            0, static_cast<int>(std::floor(std::min({s0.x, s1.x, s2.x}))));
        const int maxX = std::min(
            width - 1, static_cast<int>(std::ceil(std::max({s0.x, s1.x, s2.x}))));
        const int minY = std::max(
            0, static_cast<int>(std::floor(std::min({s0.y, s1.y, s2.y}))));
        const int maxY = std::min(
            height - 1, static_cast<int>(std::ceil(std::max({s0.y, s1.y, s2.y}))));

        if (minX > maxX || minY > maxY) {
            continue;
        }

        const Material defaultMaterial;
        const Material *material = &defaultMaterial;
        if (tri.object >= 1 && tri.object < kMaxObjectId &&
            materials[static_cast<std::size_t>(tri.object)] != nullptr) {
            material = materials[static_cast<std::size_t>(tri.object)];
        }

        for (int y = minY; y <= maxY; ++y) {
            for (int x = minX; x <= maxX; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float py = static_cast<float>(y) + 0.5f;

                // 重心坐标（barycentric coordinates）。面积为负时三个分子同为负，
                // 除以有向面积后 λ 仍为正，因此不依赖三角形绕序的正负。
                const float e0 = edgeFunction(s1, s2, px, py);
                const float e1 = edgeFunction(s2, s0, px, py);
                const float e2 = edgeFunction(s0, s1, px, py);

                const float lambda0 = e0 / area;
                const float lambda1 = e1 / area;
                const float lambda2 = e2 / area;

                if (lambda0 < -kRasterEps || lambda1 < -kRasterEps ||
                    lambda2 < -kRasterEps) {
                    continue;
                }

                // 透视校正：屏幕空间中 1/w 与 UV/w 是仿射变化的。
                const float invW = lambda0 / w0 + lambda1 / w1 + lambda2 / w2;
                if (invW <= kRasterEps) {
                    continue;
                }

                // w 是沿视轴的正向深度；1/w 插值后再取倒数得到片元深度。
                const float depth = 1.0f / invW;
                const std::size_t index =
                    static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                    static_cast<std::size_t>(x);

                // Z-Buffer 深度测试：正向深度越小越近。
                if (depth >= z.depth[index]) {
                    continue;
                }
                z.depth[index] = depth;

                // 世界位置与法线同样使用透视校正权重 q_i = (λ_i / w_i) / Σ(λ_j / w_j)。
                const float q0 = (lambda0 / w0) / invW;
                const float q1 = (lambda1 / w1) / invW;
                const float q2 = (lambda2 / w2) / invW;

                const V3 position = add3(
                    add3(mul3(v0.position, q0), mul3(v1.position, q1)),
                    mul3(v2.position, q2));

                const V3 interpolatedNormal = add3(
                    add3(mul3(v0.normal, q0), mul3(v1.normal, q1)),
                    mul3(v2.normal, q2));
                const V3 normal = normalize3(interpolatedNormal);

                const V2 uvOverW{
                    lambda0 * v0.uv.x / w0 + lambda1 * v1.uv.x / w1 +
                        lambda2 * v2.uv.x / w2,
                    lambda0 * v0.uv.y / w0 + lambda1 * v1.uv.y / w1 +
                        lambda2 * v2.uv.y / w2,
                };
                const V2 uv = recoverUV(uvOverW, invW);
                const RGB texColor = sampleTexture(*material, uv);

                Fragment fragment;
                fragment.x = x;
                fragment.y = y;
                fragment.depth = depth;
                fragment.object = tri.object;
                fragment.position = position;
                fragment.normal = normal;
                fragment.uv = uv;
                fragment.texColor = texColor;

                closestFragments[index] = fragment;
                written[index] = 1;
            }
        }
    }

    fragments.reserve(z.depth.size());
    for (std::size_t i = 0; i < z.depth.size(); ++i) {
        if (written[i] != 0) {
            fragments.push_back(closestFragments[i]);
        }
    }
    return fragments;
}

} // namespace street
