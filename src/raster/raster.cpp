// 奶家人街区 —— 光栅化、消隐与纹理（03 胡梓悦）
// 职责：三角形覆盖、重心坐标、Z 缓冲、纹理采样与透视校正，输出可见片元。
#include "street.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <unordered_map>
#include <unordered_set>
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

// ---------------------------------------------------------------------------
// 相机光栅路径使用的软件 mipmap 与三线性采样。
// 公共 sampleTexture() 仍保留为最近邻基础采样，供接口测试和无光屏幕导数的
// 光追路径使用；这里只在逐像素光栅化时根据 UV 屏幕变化率选择过滤层级。
// ---------------------------------------------------------------------------

struct MipLevel {
    int width = 0;
    int height = 0;
    std::vector<RGB> pixels;
};

struct MipChain {
    std::vector<MipLevel> levels;
};

struct CachedMipChain {
    std::shared_ptr<const Texture> owner;  // 防止缓存期间纹理解放后地址被复用
    MipChain chain;
};

RGB mixColor(const RGB &a, const RGB &b, float t) {
    return RGB{
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
    };
}

int wrapRepeatCoord(int coord, int size) {
    coord %= size;
    if (coord < 0) {
        coord += size;
    }
    return coord;
}

MipChain buildMipChain(const Texture &texture) {
    MipChain chain;
    MipLevel base;
    base.width = texture.width;
    base.height = texture.height;
    base.pixels = texture.pixels;
    chain.levels.push_back(std::move(base));

    while (chain.levels.back().width > 1 || chain.levels.back().height > 1) {
        const MipLevel &prev = chain.levels.back();
        MipLevel next;
        next.width = std::max(1, prev.width / 2);
        next.height = std::max(1, prev.height / 2);
        next.pixels.resize(static_cast<std::size_t>(next.width) * next.height);

        for (int y = 0; y < next.height; ++y) {
            const int sy0 = 2 * y;
            const int sy1 = std::min(sy0 + 1, prev.height - 1);
            for (int x = 0; x < next.width; ++x) {
                const int sx0 = 2 * x;
                const int sx1 = std::min(sx0 + 1, prev.width - 1);
                const RGB &p00 = prev.pixels[sy0 * prev.width + sx0];
                const RGB &p10 = prev.pixels[sy0 * prev.width + sx1];
                const RGB &p01 = prev.pixels[sy1 * prev.width + sx0];
                const RGB &p11 = prev.pixels[sy1 * prev.width + sx1];

                RGB &dst = next.pixels[y * next.width + x];
                dst.r = (p00.r + p10.r + p01.r + p11.r) * 0.25f;
                dst.g = (p00.g + p10.g + p01.g + p11.g) * 0.25f;
                dst.b = (p00.b + p10.b + p01.b + p11.b) * 0.25f;
            }
        }
        chain.levels.push_back(std::move(next));
    }

    return chain;
}

class MipChainCache {
public:
    CachedMipChain &get(const std::shared_ptr<const Texture> &texture) {
        const Texture *key = texture.get();
        auto it = chains_.find(key);
        if (it == chains_.end()) {
            CachedMipChain entry;
            entry.owner = texture;
            entry.chain = buildMipChain(*texture);
            it = chains_.emplace(key, std::move(entry)).first;
        }
        return it->second;
    }

    void sweep(const std::unordered_set<const Texture *> &liveTextures) {
        for (auto it = chains_.begin(); it != chains_.end();) {
            if (liveTextures.find(it->first) == liveTextures.end()) {
                it = chains_.erase(it);
            } else {
                ++it;
            }
        }
    }

private:
    std::unordered_map<const Texture *, CachedMipChain> chains_;
};

MipChainCache &mipChainCache() {
    static MipChainCache cache;
    return cache;
}

RGB sampleMipLevel(const MipLevel &level, V2 uv) {
    const float u = repeatUV(uv.x);
    const float v = repeatUV(uv.y);

    // 纹素中心位于 (i+0.5)/size；减 0.5 后用 floor 得到双线性的左下纹素。
    const float fx = u * static_cast<float>(level.width) - 0.5f;
    const float fy = v * static_cast<float>(level.height) - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const int xi0 = wrapRepeatCoord(x0, level.width);
    const int yi0 = wrapRepeatCoord(y0, level.height);
    const int xi1 = wrapRepeatCoord(x0 + 1, level.width);
    const int yi1 = wrapRepeatCoord(y0 + 1, level.height);

    const RGB &c00 = level.pixels[yi0 * level.width + xi0];
    const RGB &c10 = level.pixels[yi0 * level.width + xi1];
    const RGB &c01 = level.pixels[yi1 * level.width + xi0];
    const RGB &c11 = level.pixels[yi1 * level.width + xi1];

    const RGB lower = mixColor(c00, c10, tx);
    const RGB upper = mixColor(c01, c11, tx);
    return mixColor(lower, upper, ty);
}

struct UvDerivatives {
    V2 dx{};  // 每向右一个屏幕像素的 UV 变化
    V2 dy{};  // 每向下一个屏幕像素的 UV 变化
};

RGB sampleTextureFiltered(const Material &material, const MipChain &chain,
                          const V2 &uv, const UvDerivatives &derivatives) {
    if (chain.levels.empty()) {
        return material.albedo;
    }

    const MipLevel &base = chain.levels.front();
    const float dudxTex = derivatives.dx.x * static_cast<float>(base.width);
    const float dvdxTex = derivatives.dx.y * static_cast<float>(base.height);
    const float dudyTex = derivatives.dy.x * static_cast<float>(base.width);
    const float dvdyTex = derivatives.dy.y * static_cast<float>(base.height);

    const float footprintX = std::sqrt(dudxTex * dudxTex + dvdxTex * dvdxTex);
    const float footprintY = std::sqrt(dudyTex * dudyTex + dvdyTex * dvdyTex);
    const float footprint = std::max(footprintX, footprintY);

    // 放大时 footprint < 1，LOD 截到 0，只做基础层双线性；缩小时在相邻 mip 层间三线性混合。
    float lod = std::log2(std::max(footprint, 1e-6f));
    lod = std::clamp(lod, 0.0f, static_cast<float>(chain.levels.size() - 1));

    const int level0 = static_cast<int>(std::floor(lod));
    const float fraction = lod - static_cast<float>(level0);
    const int level1 = std::min(level0 + 1, static_cast<int>(chain.levels.size() - 1));

    RGB texel;
    if (level1 == level0 || fraction <= 1e-6f) {
        texel = sampleMipLevel(chain.levels[level0], uv);
    } else {
        const RGB color0 = sampleMipLevel(chain.levels[level0], uv);
        const RGB color1 = sampleMipLevel(chain.levels[level1], uv);
        texel = mixColor(color0, color1, fraction);
    }

    return RGB{
        texel.r * material.albedo.r,
        texel.g * material.albedo.g,
        texel.b * material.albedo.b,
    };
}

// 仿射量 f 在三角形屏幕空间中的 x/y 梯度。面积为有向边函数面积，绕序为负时同样成立。
struct AffineGradient {
    float dx = 0.0f;
    float dy = 0.0f;
};

AffineGradient affineGradient(float f0, float f1, float f2,
                              const ScreenPoint &s0, const ScreenPoint &s1,
                              const ScreenPoint &s2, float area) {
    const float dx1 = s1.x - s0.x;
    const float dy1 = s1.y - s0.y;
    const float dx2 = s2.x - s0.x;
    const float dy2 = s2.y - s0.y;
    const float df1 = f1 - f0;
    const float df2 = f2 - f0;

    return AffineGradient{
        (df1 * dy2 - dy1 * df2) / area,
        (dx1 * df2 - df1 * dx2) / area,
    };
}

// A=UV/w、B=1/w 均为屏幕仿射量；透视校正 UV=A/B，因此 dUV 用商的导数计算。
float quotientUvGradient(float numerator, float denominator,
                         float gradNumerator, float gradDenominator) {
    return (gradNumerator * denominator - numerator * gradDenominator) /
           (denominator * denominator);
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
    std::unordered_set<const Texture *> liveTextures;
    for (const Mesh &mesh : scene.meshes) {
        if (mesh.object >= 1 && mesh.object < kMaxObjectId &&
            materials[static_cast<std::size_t>(mesh.object)] == nullptr) {
            materials[static_cast<std::size_t>(mesh.object)] = &mesh.material;
        }
        if (mesh.material.texture) {
            liveTextures.insert(mesh.material.texture.get());
        }
    }
    mipChainCache().sweep(liveTextures);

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

        const MipChain *mipChain = nullptr;
        if (material->texture) {
            mipChain = &mipChainCache().get(material->texture).chain;
        }

        // 1/w 与 UV/w 在屏幕空间都是仿射量，可在三角形外统一求导，供每个片元选 LOD。
        const float invW0 = 1.0f / w0;
        const float invW1 = 1.0f / w1;
        const float invW2 = 1.0f / w2;
        const float uOverW0 = v0.uv.x * invW0;
        const float uOverW1 = v1.uv.x * invW1;
        const float uOverW2 = v2.uv.x * invW2;
        const float vOverW0 = v0.uv.y * invW0;
        const float vOverW1 = v1.uv.y * invW1;
        const float vOverW2 = v2.uv.y * invW2;

        const AffineGradient gradInvW =
            affineGradient(invW0, invW1, invW2, s0, s1, s2, area);
        const AffineGradient gradUOverW =
            affineGradient(uOverW0, uOverW1, uOverW2, s0, s1, s2, area);
        const AffineGradient gradVOverW =
            affineGradient(vOverW0, vOverW1, vOverW2, s0, s1, s2, area);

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

                UvDerivatives uvDerivatives;
                uvDerivatives.dx = V2{
                    quotientUvGradient(uvOverW.x, invW, gradUOverW.dx, gradInvW.dx),
                    quotientUvGradient(uvOverW.y, invW, gradVOverW.dx, gradInvW.dx),
                };
                uvDerivatives.dy = V2{
                    quotientUvGradient(uvOverW.x, invW, gradUOverW.dy, gradInvW.dy),
                    quotientUvGradient(uvOverW.y, invW, gradVOverW.dy, gradInvW.dy),
                };

                const RGB texColor =
                    mipChain != nullptr
                        ? sampleTextureFiltered(*material, *mipChain, uv, uvDerivatives)
                        : material->albedo;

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
