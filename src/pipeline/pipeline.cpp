// 奶家人街区 —— 三维变换与视景体裁剪（02 何朗熙）
// 职责：观察坐标系、透视投影、齐次六面裁剪、背面剔除，输出裁后顶点及插值属性。
#include "street.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace street {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kClipEps = 1e-6f;

V3 sub3(const V3 &a, const V3 &b) {
    return V3{a.x - b.x, a.y - b.y, a.z - b.z};
}

float dot3(const V3 &a, const V3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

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

V4 lerp4(const V4 &a, const V4 &b, float t) {
    return V4{
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t,
        a.w + (b.w - a.w) * t,
    };
}

V3 lerp3(const V3 &a, const V3 &b, float t) {
    return V3{
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t,
    };
}

V2 lerp2(const V2 &a, const V2 &b, float t) {
    return V2{
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
    };
}

RGB lerpRGB(const RGB &a, const RGB &b, float t) {
    return RGB{
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
    };
}

} // namespace

Vertex transform(const Vertex &input, const Camera &camera) {
    // 世界属性（position / normal / uv / color）保持不变，只写入裁剪空间齐次坐标。
    Vertex out = input;

    // 观察坐标系：f 为视线方向（相机看向 -Z），r 向右，u 向上（右手系）。
    const V3 f = norm3(sub3(camera.target, camera.position));
    const V3 r = norm3(cross3(f, camera.up));
    const V3 u = cross3(r, f);

    const V3 rel = sub3(input.position, camera.position);
    const float xv = dot3(rel, r);
    const float yv = dot3(rel, u);
    const float zv = -dot3(rel, f);         // 观察空间 z：前方为负
    const float depth = -zv;                // 沿视轴正向深度，等于透视除法后的 w

    // 透视投影：垂直视角 vFovDeg、宽高比 aspect、近远面沿视轴距离 near / far。
    const float tanHalf = std::tan(camera.vFovDeg * kPi / 360.0f);
    const float focal = (tanHalf > 1e-6f) ? 1.0f / tanHalf : 1.0f;
    const float aspect = (camera.aspect > 1e-6f) ? camera.aspect : 1.0f;
    const float n = camera.nearPlane;
    const float fa = camera.farPlane;
    const float a = (fa + n) / (n - fa);
    const float b = 2.0f * fa * n / (n - fa);

    out.clip = V4{
        (focal / aspect) * xv,
        focal * yv,
        a * zv + b,
        depth,
    };
    return out;
}

std::vector<Tri> clipCull(const std::vector<Tri> &input) {
    // clip 空间六个裁剪面：均以“距离 >= 0”为内侧（-w <= x,y,z <= w）。
    struct Plane {
        float x, y, z, w;
    };
    const Plane planes[6] = {
        {1.0f, 0.0f, 0.0f, 1.0f},    // 左：x + w >= 0
        {-1.0f, 0.0f, 0.0f, 1.0f},   // 右：w - x >= 0
        {0.0f, 1.0f, 0.0f, 1.0f},    // 下：y + w >= 0
        {0.0f, -1.0f, 0.0f, 1.0f},   // 上：w - y >= 0
        {0.0f, 0.0f, 1.0f, 1.0f},    // 近：z + w >= 0
        {0.0f, 0.0f, -1.0f, 1.0f},   // 远：w - z >= 0
    };
    auto dist = [](const Plane &p, const Vertex &v) {
        return p.x * v.clip.x + p.y * v.clip.y + p.z * v.clip.z + p.w * v.clip.w;
    };

    // 按约定绕序剔除背面：裁剪到视景体内后 w > 0，透视除法到 NDC（y 向上），
    // 逆时针（有向面积 > 0）为正面，与场景“几何法线 = (p1-p0)×(p2-p0) 朝外”一致。
    auto frontFacing = [](const Vertex &v0, const Vertex &v1, const Vertex &v2) {
        if (std::fabs(v0.clip.w) < 1e-8f || std::fabs(v1.clip.w) < 1e-8f ||
            std::fabs(v2.clip.w) < 1e-8f) {
            return false;
        }
        const float x0 = v0.clip.x / v0.clip.w;
        const float y0 = v0.clip.y / v0.clip.w;
        const float x1 = v1.clip.x / v1.clip.w;
        const float y1 = v1.clip.y / v1.clip.w;
        const float x2 = v2.clip.x / v2.clip.w;
        const float y2 = v2.clip.y / v2.clip.w;
        const float area2 = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        return area2 > 0.0f;
    };

    std::vector<Tri> out;
    std::vector<Vertex> poly;
    std::vector<Vertex> next;
    poly.reserve(12);
    next.reserve(12);

    for (const Tri &tri : input) {
        poly.assign({tri.v[0], tri.v[1], tri.v[2]});

        // Sutherland–Hodgman：逐面裁剪，交点由 cutNear 在透视除法之前生成。
        for (const Plane &plane : planes) {
            next.clear();
            const int count = static_cast<int>(poly.size());
            for (int i = 0; i < count; ++i) {
                const Vertex &cur = poly[static_cast<std::size_t>(i)];
                const Vertex &nxt = poly[static_cast<std::size_t>((i + 1) % count)];
                const float dCur = dist(plane, cur);
                const float dNxt = dist(plane, nxt);
                const bool curIn = dCur >= -kClipEps;
                const bool nxtIn = dNxt >= -kClipEps;
                if (curIn && nxtIn) {
                    next.push_back(nxt);
                } else if (curIn && !nxtIn) {
                    const float denom = dCur - dNxt;
                    if (std::fabs(denom) > 1e-12f) {
                        next.push_back(cutNear(cur, nxt, dCur / denom));
                    }
                } else if (!curIn && nxtIn) {
                    const float denom = dCur - dNxt;
                    if (std::fabs(denom) > 1e-12f) {
                        next.push_back(cutNear(cur, nxt, dCur / denom));
                    }
                    next.push_back(nxt);
                }
            }
            poly.swap(next);
            if (poly.size() < 3) {
                break;
            }
        }
        if (poly.size() < 3) {
            continue;
        }

        // 凸多边形扇形三角化，再逐三角形做背面剔除。
        for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
            if (!frontFacing(poly[0], poly[i], poly[i + 1])) {
                continue;
            }
            Tri clipped;
            clipped.v[0] = poly[0];
            clipped.v[1] = poly[i];
            clipped.v[2] = poly[i + 1];
            clipped.object = tri.object;
            out.push_back(clipped);
        }
    }
    return out;
}

Vertex cutNear(const Vertex &a, const Vertex &b, float t) {
    // t 为裁剪空间边参数（dA + t (dB - dA) = 0）。clip 与位置同属仿射变换结果，
    // 直接用同一 t 线性插值即可得到交点世界坐标；法线、UV、颜色同步插值，
    // 下游光栅按 (属性/w, 1/w) 做透视校正时与未裁剪三角形保持一致。
    t = std::clamp(t, 0.0f, 1.0f);
    Vertex out = a;
    out.clip = lerp4(a.clip, b.clip, t);
    out.position = lerp3(a.position, b.position, t);
    out.uv = lerp2(a.uv, b.uv, t);
    out.color = lerpRGB(a.color, b.color, t);

    const V3 n = lerp3(a.normal, b.normal, t);
    const float len = std::sqrt(dot3(n, n));
    out.normal = (len > 1e-8f) ? V3{n.x / len, n.y / len, n.z / len} : a.normal;
    return out;
}

} // namespace street
