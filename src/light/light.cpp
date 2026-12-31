// 奶家人街区 —— 交互光照与阴影（05 任颖）
// 职责：局部光照、Flat/Gouraud/Phong 着色、灯视角深度图与逐片元阴影。
//
// 本文件当前完成：shadowMap（光源遍）、direct（单灯直射项，供实验二与光追复用）、
// 以及 render 的着色模型——半球环境光 + 街灯点光 + 3×3 PCF 软阴影 + ACES 压缩。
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

V3 add3(const V3 &a, const V3 &b) {
    return V3{a.x + b.x, a.y + b.y, a.z + b.z};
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
// 画面上方到地平线的天色，只影响背景（#5 地砖铺满下方视野）。
const RGB kSkyTop{0.42f, 0.55f, 0.72f};
const RGB kSkyBottom{0.78f, 0.80f, 0.82f};

// 阴影比较的基础偏置：改后态中心深度 4.9910 与接收深度 5 只差 0.009，
// 默认 0.01 贴着边过，这里显式放大到 0.02（板厚折算 0.05，不会漏判改前遮挡）。
// 实际使用的偏置还会加上斜率相关项，见 shadowVisibility() 里的 slopeBias。
const float kShadowBias = 0.02f;

// 斜率相关偏置的上限：掠射角下 tan 会冲到几十，封顶防止投影脱离物体（漏光）。
const float kMaxShadowBias = 0.10f;

// 阴影图灰度预览的深度映射区间（米）：越近越亮，空像素全黑。
const float kPreviewNear = 0.5f;
const float kPreviewFar = 6.0f;

// ---------------------------------------------------------------------------
// 重做后的着色模型：半球环境光（天光 + 地面反弹）+ 街灯点光 + 3×3 PCF + ACES 压缩
// ---------------------------------------------------------------------------

// 环境项拆上下两半：朝上的面吃天光、朝下的面吃地面反弹，被遮挡时不再是"一块黑"
const RGB kAmbientSky{0.50f, 0.58f, 0.70f};
const RGB kAmbientGround{0.34f, 0.31f, 0.29f};
const float kAmbientScale = 0.40f;

// MTL 里的 Ks 直接乘能量会过曝，统一压到 0.2 以内再参与高光
const float kSpecularLimit = 0.20f;

RGB addRGB(const RGB &a, const RGB &b) {
    return RGB{a.r + b.r, a.g + b.g, a.b + b.b};
}

RGB mulRGB(const RGB &c, float k) {
    return RGB{c.r * k, c.g * k, c.b * k};
}

RGB mixRGB(const RGB &a, const RGB &b, float t) {
    return RGB{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

float clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// ACES 拟合曲线：把线性高光压进 0–1，近处不再整片饱和、远处也不会直接死黑
float toneMap(float x) {
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    const float v = (x * (a * x + b)) / (x * (c * x + d) + e);
    return clamp01(v);
}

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

namespace {

// 把场景装成三角形送给 pipeline：缺法线的角点用面法线补；Flat 模式再把三个角点的法线
// 统一改成面法线，让 rasterize 的插值退化成常量——这样不需要它额外回传面号。
std::vector<Tri> buildTriangles(const Scene &scene, const Camera &camera, ShadeMode mode) {
    std::vector<Tri> tris;
    for (const Mesh &mesh : scene.meshes) {
        for (const auto &face : mesh.faces) {
            Tri tri;
            tri.object = mesh.object;

            V3 pos[3];
            bool valid = true;
            for (int i = 0; i < 3; ++i) {
                const int index = face[i].position;
                if (index < 0 || index >= static_cast<int>(mesh.positions.size())) {
                    valid = false;
                    break;
                }
                pos[i] = mesh.positions[static_cast<std::size_t>(index)];
            }
            if (!valid) {
                continue;
            }

            V3 faceNormal = normalize3(cross3(sub3(pos[1], pos[0]), sub3(pos[2], pos[0])));
            V3 normalSum{0.0f, 0.0f, 0.0f};
            for (int i = 0; i < 3; ++i) {
                Vertex &v = tri.v[i];
                v.position = pos[i];
                const int ni = face[i].normal;
                v.normal = (ni >= 0 && ni < static_cast<int>(mesh.normals.size()))
                               ? mesh.normals[static_cast<std::size_t>(ni)]
                               : faceNormal;
                const int ui = face[i].uv;
                v.uv = (ui >= 0 && ui < static_cast<int>(mesh.uvs.size()))
                           ? mesh.uvs[static_cast<std::size_t>(ui)]
                           : V2{};
                v.color = RGB{1.0f, 1.0f, 1.0f};
                normalSum = add3(normalSum, v.normal);
            }

            // 顶点法线整体与几何法线反向时翻一下，避免 Flat 用错朝向
            if (dot3(faceNormal, normalSum) < 0.0f) {
                faceNormal = mul3(faceNormal, -1.0f);
            }
            if (mode == ShadeMode::Flat) {
                for (int i = 0; i < 3; ++i) {
                    tri.v[i].normal = faceNormal;
                }
            }

            for (int i = 0; i < 3; ++i) {
                tri.v[i] = transform(tri.v[i], camera);
            }
            tris.push_back(tri);
        }
    }
    return tris;
}

// 片元世界位置 -> 阴影图像素，做一次遮挡比较；落在灯视锥外则不参与遮挡判定。
// （单点比较的版本已被下面的 3×3 PCF 取代，这里只保留 3×3 的实现。）

// 3×3 PCF：返回可见度 1（全亮）～0（全遮挡）。bias 随入射角放大，斜面上不再出条纹。
float shadowVisibility(const LightView &view, const DepthMap &map, const V3 &world,
                       const V3 &n, const V3 &lightDir) {
    const V3 d = sub3(world, view.eye);
    const float z = dot3(d, view.forward);
    if (z <= kLightNear || z > kLightFar) {
        return 1.0f;                       // 灯视锥外不参与遮挡判定
    }
    const float ndcX = dot3(d, view.right) / (z * view.tanHalfX);
    const float ndcY = dot3(d, view.up) / (z * view.tanHalfY);
    if (ndcX < -1.0f || ndcX > 1.0f || ndcY < -1.0f || ndcY > 1.0f) {
        return 1.0f;
    }
    const float fx = (ndcX * 0.5f + 0.5f) * static_cast<float>(map.width) - 0.5f;
    const float fy = (0.5f - ndcY * 0.5f) * static_cast<float>(map.height) - 0.5f;
    const int cx = static_cast<int>(fx);
    const int cy = static_cast<int>(fy);

    const float nDotL = std::max(0.0f, dot3(n, lightDir));

    // 斜率相关偏置：一个 shadow texel 在世界里的横向尺寸 × tan(入射角)，
    // 就是相邻 texel 之间沿灯视轴的深度跨度；PCF 取 3×3，半径按 2 texel 算。
    // 墙面这类接近掠射的表面，一行的深度跨度可达几厘米，固定偏置会把它判成自遮挡，
    // 表现为横向条纹（阴影痤疮）。这里按真实斜率放大，并封顶避免掠射角下漏光太多。
    const float cosT = std::max(nDotL, 0.05f);
    const float tanT = std::sqrt(std::max(0.0f, 1.0f - cosT * cosT)) / cosT;
    const float texelSpan = 2.0f * z * view.tanHalfY / static_cast<float>(map.height);
    const float slopeBias = 2.0f * tanT * texelSpan;
    const float bias = std::min(kShadowBias + slopeBias, kMaxShadowBias);

    int occluded = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int px = std::clamp(cx + dx, 0, map.width - 1);
            const int py = std::clamp(cy + dy, 0, map.height - 1);
            const float closest = map.depth[static_cast<std::size_t>(py) *
                                                static_cast<std::size_t>(map.width) +
                                            static_cast<std::size_t>(px)];
            if (inShadow(z, closest, bias)) {
                ++occluded;
            }
        }
    }
    return 1.0f - static_cast<float>(occluded) / 9.0f;
}

// 逐片元着色：半球环境光 + 街灯直射（乘 PCF 可见度），Phong 档再叠 Blinn 高光。
RGB shadeSurface(const V3 &point, const V3 &normal, const RGB &albedo, const State &state,
                 bool phong, const Material *mat, float visibility) {
    const V3 n = normalize3(normal);

    // 半球环境光：法线朝上吃天光，朝下吃地面反弹，中间平滑过渡
    const float w = 0.5f + 0.5f * n.y;
    const RGB ambientColor = mixRGB(kAmbientGround, kAmbientSky, clamp01(w));
    const RGB tint = mulRGB(albedo, kAmbientScale);
    RGB color{tint.r * ambientColor.r, tint.g * ambientColor.g, tint.b * ambientColor.b};

    const V3 toLight = sub3(state.light, point);
    const float dist2 = dot3(toLight, toLight);
    if (dist2 <= 1e-8f || visibility <= 0.0f) {
        return color;
    }
    const V3 l = mul3(toLight, 1.0f / std::sqrt(dist2));
    const float nDotL = std::max(0.0f, dot3(n, l));
    if (nDotL <= 0.0f) {
        return color;                      // 背面朝灯，只剩环境光
    }

    const float irradiance = kLightPower / dist2;
    const float energy = nDotL * irradiance * visibility;
    color = addRGB(color, mulRGB(albedo, energy));

    if (phong) {
        const V3 toEye = normalize3(sub3(state.camera.position, point));
        const V3 half = normalize3(add3(l, toEye));
        const RGB specular = mat ? mat->specular : RGB{0.2f, 0.2f, 0.2f};
        const float shininess = mat ? std::max(8.0f, mat->shininess) : 32.0f;
        const float specFactor = std::pow(std::max(0.0f, dot3(n, half)), shininess);
        const RGB ks{std::min(specular.r, kSpecularLimit),
                     std::min(specular.g, kSpecularLimit),
                     std::min(specular.b, kSpecularLimit)};
        color = addRGB(color, mulRGB(ks, specFactor * irradiance * visibility));
    }
    return color;
}

// 实验三的一次回弹（T 键）：把 #9 西侧反光墙当成一块面光源做二次照明近似。
// 光追侧由 oneBounce 用 16 条半球采样给出精确值；光栅侧逐片元打不动射线，
// 这里用"墙的平均辐亮度 × 面积 × 两个余弦 / 距离平方"的解析式，
// 红/蓝墙对照时通道方向与 oneBounce 一致（红墙偏红、蓝墙偏蓝）。
struct WallBounce {
    static constexpr int kMaxSamples = 12;
    bool valid = false;
    int count = 0;
    V3 normal{1.0f, 0.0f, 0.0f};
    float areaShare = 0.0f;                  // 每个采样点代表的面积（A / count）
    V3 point[kMaxSamples];
    RGB radiance[kMaxSamples];               // 各采样点的出射辐亮度（已除以 π）
};

WallBounce buildWallBounce(const Scene &scene, const State &state) {
    WallBounce wall;
    for (const Mesh &mesh : scene.meshes) {
        if (mesh.object != 9 || mesh.faces.empty()) {
            continue;
        }
        // 面积与面积加权法线
        V3 normalSum{0.0f, 0.0f, 0.0f};
        float area = 0.0f;
        for (const auto &face : mesh.faces) {
            const V3 &a = mesh.positions[face[0].position];
            const V3 &b = mesh.positions[face[1].position];
            const V3 &c = mesh.positions[face[2].position];
            const V3 n = cross3(sub3(b, a), sub3(c, a));
            const float triArea = 0.5f * std::sqrt(dot3(n, n));
            if (triArea <= 0.0f) {
                continue;
            }
            normalSum = add3(normalSum, mul3(normalize3(n), triArea));
            area += triArea;
        }
        if (area <= 1e-6f) {
            continue;
        }
        wall.valid = true;
        wall.normal = dot3(normalSum, normalSum) > 1e-12f ? normalize3(normalSum)
                                                           : V3{1.0f, 0.0f, 0.0f};

        // 采样点：在墙的平面里铺 3×3 网格（取格心），每个点代表 A/9 的面积。
        // 只用顶点会在墙角和贴地处取到最暗的点，整面回弹会被低估。
        const V3 n = wall.normal;
        const V3 helper = (std::fabs(n.y) < 0.9f) ? V3{0.0f, 1.0f, 0.0f} : V3{1.0f, 0.0f, 0.0f};
        const V3 u = normalize3(cross3(n, helper));
        const V3 v = cross3(n, u);
        const V3 origin = mesh.positions[mesh.faces.front()[0].position];
        float uMin = 1e30f, uMax = -1e30f, vMin = 1e30f, vMax = -1e30f;
        for (const auto &face : mesh.faces) {
            for (const Corner &corner : face) {
                const V3 rel = sub3(mesh.positions[corner.position], origin);
                const float du = dot3(rel, u);
                const float dv = dot3(rel, v);
                uMin = std::min(uMin, du);
                uMax = std::max(uMax, du);
                vMin = std::min(vMin, dv);
                vMax = std::max(vMax, dv);
            }
        }
        constexpr int kGrid = 3;
        wall.count = 0;
        for (int iy = 0; iy < kGrid; ++iy) {
            for (int ix = 0; ix < kGrid; ++ix) {
                const float fu = uMin + (static_cast<float>(ix) + 0.5f) / kGrid * (uMax - uMin);
                const float fv = vMin + (static_cast<float>(iy) + 0.5f) / kGrid * (vMax - vMin);
                const V3 p = add3(add3(origin, mul3(u, fu)), mul3(v, fv));
                wall.point[wall.count] = p;

                const V3 toLight = sub3(state.light, p);
                const float dist2 = dot3(toLight, toLight);
                RGB radiance{0.0f, 0.0f, 0.0f};
                if (dist2 > 1e-8f) {
                    const V3 l = mul3(toLight, 1.0f / std::sqrt(dist2));
                    const float cosW = std::max(0.0f, dot3(wall.normal, l));
                    radiance =
                        mulRGB(mesh.material.albedo, (kLightPower / dist2) * cosW / 3.14159265f);
                }
                wall.radiance[wall.count] = radiance;
                ++wall.count;
            }
        }
        wall.areaShare = area / static_cast<float>(wall.count);
        break;
    }
    return wall;
}

// 单个片元收到的回弹：把每个采样点当成一小块面元，累加 L·A_i·cosθ面·cosθ墙 / d²，再乘自身 albedo。
RGB wallBounceAt(const WallBounce &wall, const V3 &point, const V3 &normal,
                 const RGB &albedo) {
    if (!wall.valid || wall.count <= 0) {
        return RGB{0.0f, 0.0f, 0.0f};
    }
    float sumR = 0.0f;
    float sumG = 0.0f;
    float sumB = 0.0f;
    for (int i = 0; i < wall.count; ++i) {
        const V3 d = sub3(wall.point[i], point);
        const float dist2 = dot3(d, d);
        if (dist2 <= 1e-6f) {
            continue;
        }
        const V3 l = mul3(d, 1.0f / std::sqrt(dist2));
        const float cosSurface = std::max(0.0f, dot3(normal, l));
        const float cosWall = std::max(0.0f, dot3(wall.normal, mul3(l, -1.0f)));
        if (cosSurface <= 0.0f || cosWall <= 0.0f) {
            continue;
        }
        const float formFactor = wall.areaShare * cosSurface * cosWall / dist2;
        sumR += wall.radiance[i].r * formFactor;
        sumG += wall.radiance[i].g * formFactor;
        sumB += wall.radiance[i].b * formFactor;
    }
    return RGB{sumR * albedo.r, sumG * albedo.g, sumB * albedo.b};
}

} // namespace

Image render(const Scene &scene, const State &state) {
    Image frame(state.width, state.height);
    if (frame.width <= 0 || frame.height <= 0) {
        return frame;
    }

    // 光源遍：灯深度图（灯或挡板移动后自然重算）
    const DepthMap shadow = shadowMap(scene, state);
    const LightView lightView = makeLightView(state);

    // M 键：整幅输出灯深度图灰度预览，越近越亮，空像素全黑
    if (state.showShadowMap) {
        for (int y = 0; y < frame.height; ++y) {
            const int sy = std::clamp(y * shadow.height / frame.height, 0, shadow.height - 1);
            for (int x = 0; x < frame.width; ++x) {
                const int sx = std::clamp(x * shadow.width / frame.width, 0, shadow.width - 1);
                const float d = shadow.depth[static_cast<std::size_t>(sy) *
                                                 static_cast<std::size_t>(shadow.width) +
                                             static_cast<std::size_t>(sx)];
                float gray = 0.0f;
                if (std::isfinite(d)) {
                    gray = clamp01(1.0f - (d - kPreviewNear) / (kPreviewFar - kPreviewNear));
                }
                frame.at(x, y) = RGB{gray, gray, gray};
            }
        }
        return frame;
    }

    // 背景：上蓝下灰的天色，地平线以下会被 #5 地砖盖住
    for (int y = 0; y < frame.height; ++y) {
        const float t = static_cast<float>(y) / static_cast<float>(frame.height - 1);
        const RGB sky = addRGB(mulRGB(kSkyTop, 1.0f - t), mulRGB(kSkyBottom, t));
        for (int x = 0; x < frame.width; ++x) {
            frame.at(x, y) = sky;
        }
    }

    // 材质表（#1～#9 实验对象 + #10～#15 巷子建筑），高光参数从这里的 specular / shininess 取
    constexpr int kMaxObjectId = 32;
    std::array<const Material *, kMaxObjectId> materials{};
    for (const Mesh &mesh : scene.meshes) {
        if (mesh.object >= 1 && mesh.object < kMaxObjectId && materials[mesh.object] == nullptr) {
            materials[mesh.object] = &mesh.material;
        }
    }

    // 相机遍：变换 -> 六面裁剪 + 背面剔除 -> 光栅化 / Z 缓冲
    const std::vector<Tri> tris = buildTriangles(scene, state.camera, state.shading);
    const std::vector<Tri> visible = clipCull(tris);
    DepthMap zbuf(frame.width, frame.height);
    const std::vector<Fragment> fragments = rasterize(visible, scene, zbuf);

    // T 键打开时，先把 #9 反光墙折算成一块等效面光源（每帧一次，逐片元只做解析式）
    const WallBounce wall = state.bounce ? buildWallBounce(scene, state) : WallBounce{};

    // 逐片元着色：半球环境光 + 街灯直射，遮挡用 3×3 PCF 得到 0～1 的可见度而不是布尔开关
    for (const Fragment &f : fragments) {
        if (f.x < 0 || f.x >= frame.width || f.y < 0 || f.y >= frame.height) {
            continue;
        }

        const V3 normal = (state.shading == ShadeMode::Flat) ? f.normal : normalize3(f.normal);
        const V3 toLight = sub3(state.light, f.position);
        const float dist2 = dot3(toLight, toLight);
        const V3 lightDir = (dist2 > 1e-8f) ? mul3(toLight, 1.0f / std::sqrt(dist2))
                                            : V3{0.0f, 1.0f, 0.0f};

        // 先判朝向：背对灯的面只剩环境光，省掉 9 次阴影图采样（整场景约一半片元）
        float visibility = 0.0f;
        if (dot3(normal, lightDir) > 0.0f) {
            visibility = shadowVisibility(lightView, shadow, f.position, normal, lightDir);
        }

        const Material *mat =
            (f.object >= 1 && f.object < kMaxObjectId) ? materials[f.object] : nullptr;
        RGB color = shadeSurface(f.position, normal, f.texColor, state,
                                 state.shading == ShadeMode::Phong, mat, visibility);

        // T 键的一次回弹：墙面反射的间接光按片元自身 albedo 记账，红墙偏红、蓝墙偏蓝
        if (wall.valid) {
            color = addRGB(color, wallBounceAt(wall, f.position, normal, f.texColor));
        }

        // 曝光在前、ACES 压缩在后：先按曝光拉到目标亮度，再压高光，最后才截断
        color = mulRGB(color, state.exposure);
        frame.at(f.x, f.y) = RGB{toneMap(color.r), toneMap(color.g), toneMap(color.b)};
    }

    return frame;
}

} // namespace street




