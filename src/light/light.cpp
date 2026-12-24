// 奶家人街区 —— 交互光照与阴影（05 任颖）
// 职责：局部光照、Flat/Gouraud/Phong 着色、灯视角深度图与逐片元阴影。
//
// 本文件当前完成：shadowMap（光源遍）与 direct（直射项）。
// render 需要 transform / clipCull / rasterize（何朗熙、胡梓悦），待第一轮管线跑通后再接入，
// 见文件末尾 TODO。
#include "street.hpp"

#include <algorithm>
#include <cmath>

namespace street {

namespace {

// ---------------------------------------------------------------------------
// 灯参数与阴影图规格（单位：米）
// ---------------------------------------------------------------------------

// 灯注视点固定为 P = (0,0,0)。阴影图中心像素因此正好对应 L→P 这条视线，
// 中心深度才能直接当实验二的判据用（改前 2.45，改后 5.00）。
const V3 kLightTarget{0.0f, 0.0f, 0.0f};

// 阴影图 320×240，与光追同档。240 行、灯视角 60° 时 1 px ≈ 0.25°，
// 在 P 处（灯距 5 m、砖面与灯视轴夹角 36.87°）折算约 0.016 m 纵深，
// 与 records/exp2「1.2 允许误差」里 ±0.03 m 的口径一致。
const int kShadowWidth = 320;
const int kShadowHeight = 240;
const float kLightVFovDeg = 60.0f;

// 近平面 5 cm：灯头、灯杆都贴着灯位，裁在本遍之外避免灯座自遮挡；
// 远平面 20 m 覆盖整个街区（最远处约 10 m）。
const float kLightNear = 0.05f;
const float kLightFar = 20.0f;

// 环境光：被遮挡时只剩这一项，P 才是「暗但仍可见」，与改后形成对比。
const float kAmbient = 0.12f;

// 点光源强度：令 E(d) = kLightPower / d²，灯距 5 m 处入射辐照度恰好为 1，
// 于是改后 P 的直射项 = albedo × (N·L)，读数和「灯空间深度 5」直接对应。
const float kLightPower = 25.0f;

const float kPi = 3.14159265358979323846f;

float dot3(const V3 &a, const V3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

V3 sub3(const V3 &a, const V3 &b) {
    return V3{a.x - b.x, a.y - b.y, a.z - b.z};
}

V3 mul3(const V3 &v, float k) {
    return V3{v.x * k, v.y * k, v.z * k};
}

V3 cross3(const V3 &a, const V3 &b) {
    return V3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

V3 normalize3(const V3 &v) {
    const float len = std::sqrt(dot3(v, v));
    if (len < 1e-8f) {
        return V3{0.0f, 1.0f, 0.0f};
    }
    return mul3(v, 1.0f / len);
}

// 灯的空间基：forward 指向 P，(right, up, forward) 构成右手系（right × up = forward）。
struct LightView {
    V3 eye;
    V3 forward;
    V3 right;
    V3 up;
    float tanHalfX = 1.0f;          // tan(半视角) × 宽高比
    float tanHalfY = 0.5773503f;    // tan(30°)
};

LightView makeLightView(const State &state) {
    LightView view;
    view.eye = state.light;
    view.forward = normalize3(sub3(kLightTarget, view.eye));

    V3 worldUp{0.0f, 1.0f, 0.0f};
    if (std::fabs(dot3(view.forward, worldUp)) > 0.999f) {
        // 灯几乎垂直向下时换一个上方向，避免叉积退化（本场景灯俯角 53°，走不到这里）
        worldUp = V3{0.0f, 0.0f, -1.0f};
    }
    view.right = normalize3(cross3(worldUp, view.forward));
    view.up = cross3(view.forward, view.right);

    view.tanHalfY = std::tan(0.5f * kLightVFovDeg * kPi / 180.0f);
    view.tanHalfX = view.tanHalfY *
                    (static_cast<float>(kShadowWidth) / static_cast<float>(kShadowHeight));
    return view;
}

// 世界坐标 -> 灯视空间：x 向屏幕右、y 向屏幕上、z = 沿灯视轴的正向深度（就是 DepthMap 存的值）。
V3 toLightSpace(const LightView &view, const V3 &world) {
    const V3 d = sub3(world, view.eye);
    return V3{dot3(d, view.right), dot3(d, view.up), dot3(d, view.forward)};
}

float cross2(float ax, float ay, float bx, float by) {
    return ax * by - ay * bx;
}

// 把一个灯视空间的三角形投影成深度：逐像素重心覆盖测试 + 透视正确（屏幕权重插 1/z）
// 的最近深度更新。双面参与、不做背面剔除，这样 #5 地砖、#9 墙面这类单层面片
// 无论法线朝哪都能挡光。
void rasterLightTriangle(const LightView &view, const V3 tri[3], DepthMap &map) {
    float sx[3];
    float sy[3];
    float invZ[3];
    for (int i = 0; i < 3; ++i) {
        if (tri[i].z <= kLightNear || tri[i].z > kLightFar) {
            return;                             // 近平面已在调用处裁过，远平面越界直接跳过
        }
        invZ[i] = 1.0f / tri[i].z;
        const float ndcX = tri[i].x * invZ[i] / view.tanHalfX;
        const float ndcY = tri[i].y * invZ[i] / view.tanHalfY;
        sx[i] = (ndcX * 0.5f + 0.5f) * static_cast<float>(kShadowWidth);
        sy[i] = (0.5f - ndcY * 0.5f) * static_cast<float>(kShadowHeight);   // 行号向下增大
    }

    const float area2 = cross2(sx[1] - sx[0], sy[1] - sy[0], sx[2] - sx[0], sy[2] - sy[0]);
    if (std::fabs(area2) < 1e-6f) {
        return;                                 // 屏幕投影退化
    }
    const float invArea = 1.0f / area2;

    const float minXf = std::min(sx[0], std::min(sx[1], sx[2]));
    const float maxXf = std::max(sx[0], std::max(sx[1], sx[2]));
    const float minYf = std::min(sy[0], std::min(sy[1], sy[2]));
    const float maxYf = std::max(sy[0], std::max(sy[1], sy[2]));

    const int xBegin = std::max(0, static_cast<int>(std::floor(minXf)));
    const int xEnd = std::min(kShadowWidth - 1, static_cast<int>(std::ceil(maxXf)));
    const int yBegin = std::max(0, static_cast<int>(std::floor(minYf)));
    const int yEnd = std::min(kShadowHeight - 1, static_cast<int>(std::ceil(maxYf)));
    if (xBegin > xEnd || yBegin > yEnd) {
        return;
    }

    for (int y = yBegin; y <= yEnd; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = xBegin; x <= xEnd; ++x) {
            const float px = static_cast<float>(x) + 0.5f;

            // 重心坐标：除以带符号面积后，内部统一为 >= 0，与三角形绕序无关
            const float l0 = cross2(sx[1] - px, sy[1] - py, sx[2] - px, sy[2] - py) * invArea;
            const float l1 = cross2(sx[2] - px, sy[2] - py, sx[0] - px, sy[0] - py) * invArea;
            const float l2 = 1.0f - l0 - l1;
            if (l0 < 0.0f || l1 < 0.0f || l2 < 0.0f) {
                continue;
            }

            // 透视校正：屏幕权重插值 1/z，取倒数即该像素沿灯视轴的正向深度
            const float invDepth = l0 * invZ[0] + l1 * invZ[1] + l2 * invZ[2];
            if (invDepth <= 0.0f) {
                continue;
            }
            const float depth = 1.0f / invDepth;

            float &slot = map.depth[static_cast<std::size_t>(y) * static_cast<std::size_t>(map.width)
                                    + static_cast<std::size_t>(x)];
            if (depth < slot) {
                slot = depth;
            }
        }
    }
}

// 近平面裁剪（灯视空间内线性插值，坐标与深度都线性）后扇形三角化，再交给光栅函数。
void clipAndRaster(const LightView &view, const V3 q[3], DepthMap &map) {
    V3 poly[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const V3 &a = q[i];
        const V3 &b = q[(i + 1) % 3];
        const bool aInside = a.z >= kLightNear;
        const bool bInside = b.z >= kLightNear;
        if (aInside && count < 4) {
            poly[count++] = a;
        }
        if (aInside != bInside && count < 4) {
            const float t = (kLightNear - a.z) / (b.z - a.z);
            poly[count++] = V3{a.x + (b.x - a.x) * t,
                               a.y + (b.y - a.y) * t,
                               kLightNear};
        }
    }
    if (count < 3) {
        return;
    }
    for (int k = 1; k + 1 < count; ++k) {
        const V3 tri[3] = {poly[0], poly[k], poly[k + 1]};
        rasterLightTriangle(view, tri, map);
    }
}

} // namespace

bool inShadow(float receiver, float closest, float bias) {
    // 已有基础实现：沿同一灯视轴比较接收深度与阴影图最近深度，正偏移抑制自遮挡。
    return receiver > closest + bias;
}

DepthMap shadowMap(const Scene &scene, const State &state) {
    DepthMap map(kShadowWidth, kShadowHeight);
    const LightView view = makeLightView(state);

    // 纯函数：每次按传入的 scene / state 重算，灯或挡板移动后自然得到新深度图。
    for (const Mesh &mesh : scene.meshes) {
        for (const auto &face : mesh.faces) {
            V3 q[3];
            bool valid = true;
            for (int i = 0; i < 3; ++i) {
                const int index = face[i].position;
                if (index < 0 || index >= static_cast<int>(mesh.positions.size())) {
                    valid = false;
                    break;
                }
                q[i] = toLightSpace(view, mesh.positions[static_cast<std::size_t>(index)]);
            }
            if (!valid) {
                continue;
            }
            clipAndRaster(view, q, map);
        }
    }
    return map;
}

RGB direct(const V3 &point, const V3 &normal, const RGB &albedo, const State &state, bool blocked) {
    // 说明：接口签名里没有视线方向（公共头不允许分支私改），所以这里只给漫反射直射项
    // 与环境光；高光要视线方向，放在 render 里逐片元叠加。光追端 oneBounce 只算一次
    // 回弹、本来也不需要高光，正好共用本函数。
    const RGB ambient{kAmbient * albedo.r, kAmbient * albedo.g, kAmbient * albedo.b};
    if (blocked) {
        return ambient;
    }

    const V3 toLight = sub3(state.light, point);
    const float dist2 = dot3(toLight, toLight);
    if (dist2 <= 1e-8f) {
        return ambient;                          // 贴着灯位，方向无意义
    }
    const float dist = std::sqrt(dist2);
    const V3 lightDir = mul3(toLight, 1.0f / dist);
    const V3 n = normalize3(normal);

    const float nDotL = std::max(0.0f, dot3(n, lightDir));
    if (nDotL <= 0.0f) {
        return ambient;                          // 背面朝灯，只有环境光
    }

    const float irradiance = kLightPower / dist2;
    const float k = nDotL * irradiance;
    return RGB{ambient.r + albedo.r * k,
               ambient.g + albedo.g * k,
               ambient.b + albedo.b * k};
}

Image render(const Scene &scene, const State &state) {
    (void)scene;
    // TODO(任颖):
    //   1) 光源遍：生成灯深度图（shadowMap）；
    //   2) 相机遍：变换 / 裁剪 / 光栅后，在片元阶段对三种着色模式都做阴影测试（inShadow），
    //      调用 direct 计算颜色并写回图像；
    //   3) state.showShadowMap 为真时输出灯深度图灰度预览。
    // 接入时注意：阴影比较的 bias 用 0.02 显式传入（不要改 inShadow 默认值 0.01，
    // tests/checks.cpp 里有 inShadow(5, 4.999) 判 false 的算例），理由见 records/exp2 1.2 节。
    return Image(state.width, state.height);
}

} // namespace street
