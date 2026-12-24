// 奶家人街区 —— CPU 光追与实验记录（06 黄邵辉）
// 职责：主射线求交、最近命中、阴影射线、一次漫反射回弹、320×240 结果图与日志。
#include "street.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <vector>

namespace street {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRayEps = 1e-4f;
constexpr float kShadowEps = 1e-3f;
constexpr int kBounceSamples = 16;

inline V3 add3(const V3 &a, const V3 &b) {
    return V3{a.x + b.x, a.y + b.y, a.z + b.z};
}

inline V3 sub3(const V3 &a, const V3 &b) {
    return V3{a.x - b.x, a.y - b.y, a.z - b.z};
}

inline V3 mul3(const V3 &a, float s) {
    return V3{a.x * s, a.y * s, a.z * s};
}

inline float dot3(const V3 &a, const V3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline V3 cross3(const V3 &a, const V3 &b) {
    return V3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

inline float length3(const V3 &v) {
    return std::sqrt(dot3(v, v));
}

inline V3 norm3(const V3 &v) {
    const float len = length3(v);
    if (len < 1e-12f) {
        return V3{0.0f, 1.0f, 0.0f};
    }
    return mul3(v, 1.0f / len);
}

struct Aabb {
    V3 lo{1e30f, 1e30f, 1e30f};
    V3 hi{-1e30f, -1e30f, -1e30f};

    void expand(const V3 &p) {
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        lo.z = std::min(lo.z, p.z);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
        hi.z = std::max(hi.z, p.z);
    }

    void expand(const Aabb &other) {
        expand(other.lo);
        expand(other.hi);
    }
};

inline bool hitAxis(float o, float d, float bmin, float bmax, float &tmin, float &tmax) {
    if (std::fabs(d) < 1e-12f) {
        return o >= bmin && o <= bmax;
    }
    const float invD = 1.0f / d;
    float t0 = (bmin - o) * invD;
    float t1 = (bmax - o) * invD;
    if (invD < 0.0f) {
        std::swap(t0, t1);
    }
    tmin = std::max(tmin, t0);
    tmax = std::min(tmax, t1);
    return tmax >= tmin;
}

inline bool hitAabb(const Aabb &b, const V3 &orig, const V3 &dir, float maxT) {
    float tmin = kRayEps;
    float tmax = maxT;
    return hitAxis(orig.x, dir.x, b.lo.x, b.hi.x, tmin, tmax) &&
           hitAxis(orig.y, dir.y, b.lo.y, b.hi.y, tmin, tmax) &&
           hitAxis(orig.z, dir.z, b.lo.z, b.hi.z, tmin, tmax);
}

// Möller–Trumbore 双面射线-三角形求交
inline bool intersectTri(const V3 &p0, const V3 &e1, const V3 &e2,
                         const V3 &orig, const V3 &dir, float maxT,
                         float &outT, float &outU, float &outV) {
    const V3 pvec = cross3(dir, e2);
    const float det = dot3(e1, pvec);
    if (std::fabs(det) < 1e-8f) {
        return false;
    }
    const float invDet = 1.0f / det;
    const V3 tvec = sub3(orig, p0);
    const float u = dot3(tvec, pvec) * invDet;
    if (u < 0.0f || u > 1.0f) {
        return false;
    }
    const V3 qvec = cross3(tvec, e1);
    const float v = dot3(dir, qvec) * invDet;
    if (v < 0.0f || u + v > 1.0f) {
        return false;
    }
    const float t = dot3(e2, qvec) * invDet;
    if (t <= kRayEps || t >= maxT) {
        return false;
    }
    outT = t;
    outU = u;
    outV = v;
    return true;
}

Hit buildHit(const Scene &scene, std::size_t meshIdx, std::size_t faceIdx,
             const V3 &orig, const V3 &dir, float t, float u, float v) {
    const Mesh &mesh = scene.meshes[meshIdx];
    const auto &face = mesh.faces[faceIdx];
    const V3 &p0 = mesh.positions[static_cast<std::size_t>(face[0].position)];
    const V3 &p1 = mesh.positions[static_cast<std::size_t>(face[1].position)];
    const V3 &p2 = mesh.positions[static_cast<std::size_t>(face[2].position)];
    const float w0 = 1.0f - u - v;

    Hit h;
    h.object = mesh.object;
    h.t = t;
    h.point = add3(orig, mul3(dir, t));

    const int n0 = face[0].normal;
    const int n1 = face[1].normal;
    const int n2 = face[2].normal;
    const int nCount = static_cast<int>(mesh.normals.size());
    V3 n;
    if (n0 >= 0 && n0 < nCount && n1 >= 0 && n1 < nCount && n2 >= 0 && n2 < nCount) {
        n = add3(add3(mul3(mesh.normals[static_cast<std::size_t>(n0)], w0),
                      mul3(mesh.normals[static_cast<std::size_t>(n1)], u)),
                 mul3(mesh.normals[static_cast<std::size_t>(n2)], v));
    } else {
        n = cross3(sub3(p1, p0), sub3(p2, p0));
    }
    n = norm3(n);
    if (dot3(n, dir) > 0.0f) {
        n = mul3(n, -1.0f);
    }
    h.normal = n;

    const int uv0 = face[0].uv;
    const int uv1 = face[1].uv;
    const int uv2 = face[2].uv;
    const int uvCount = static_cast<int>(mesh.uvs.size());
    if (uv0 >= 0 && uv0 < uvCount && uv1 >= 0 && uv1 < uvCount && uv2 >= 0 && uv2 < uvCount) {
        const V2 &t0 = mesh.uvs[static_cast<std::size_t>(uv0)];
        const V2 &t1 = mesh.uvs[static_cast<std::size_t>(uv1)];
        const V2 &t2 = mesh.uvs[static_cast<std::size_t>(uv2)];
        h.uv = V2{
            w0 * t0.x + u * t1.x + v * t2.x,
            w0 * t0.y + u * t1.y + v * t2.y,
        };
    }

    h.texColor = sampleTexture(mesh.material, h.uv);
    return h;
}

// ---------------------------------------------------------------------------
// 内部 BVH 加速结构（仅供 trace 整帧 320×240 光追提速，不改公共接口）
// ---------------------------------------------------------------------------

struct TriData {
    std::size_t meshIdx = 0;
    std::size_t faceIdx = 0;
    V3 p0;
    V3 e1;
    V3 e2;
    V3 centroid;
    Aabb box;
};

struct BvhNode {
    Aabb box;
    int left = -1;
    int right = -1;
    int start = 0;
    int count = 0;
};

struct Bvh {
    std::vector<TriData> tris;
    std::vector<BvhNode> nodes;
};

int buildBvhNode(Bvh &bvh, int start, int count) {
    const int nodeIdx = static_cast<int>(bvh.nodes.size());
    bvh.nodes.emplace_back();

    Aabb bounds;
    Aabb centroidBounds;
    for (int i = start; i < start + count; ++i) {
        bounds.expand(bvh.tris[static_cast<std::size_t>(i)].box);
        centroidBounds.expand(bvh.tris[static_cast<std::size_t>(i)].centroid);
    }
    bvh.nodes[static_cast<std::size_t>(nodeIdx)].box = bounds;

    if (count <= 8) {
        bvh.nodes[static_cast<std::size_t>(nodeIdx)].start = start;
        bvh.nodes[static_cast<std::size_t>(nodeIdx)].count = count;
        return nodeIdx;
    }

    const V3 span = sub3(centroidBounds.hi, centroidBounds.lo);
    int axis = 0;
    if (span.y > span.x && span.y >= span.z) {
        axis = 1;
    } else if (span.z > span.x && span.z >= span.y) {
        axis = 2;
    }

    auto axisVal = [axis](const V3 &v) -> float {
        return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
    };
    if (axisVal(span) < 1e-6f) {
        bvh.nodes[static_cast<std::size_t>(nodeIdx)].start = start;
        bvh.nodes[static_cast<std::size_t>(nodeIdx)].count = count;
        return nodeIdx;
    }

    const int mid = start + count / 2;
    std::nth_element(
        bvh.tris.begin() + start,
        bvh.tris.begin() + mid,
        bvh.tris.begin() + start + count,
        [axisVal](const TriData &a, const TriData &b) {
            return axisVal(a.centroid) < axisVal(b.centroid);
        });

    const int leftIdx = buildBvhNode(bvh, start, mid - start);
    const int rightIdx = buildBvhNode(bvh, mid, start + count - mid);
    bvh.nodes[static_cast<std::size_t>(nodeIdx)].left = leftIdx;
    bvh.nodes[static_cast<std::size_t>(nodeIdx)].right = rightIdx;
    return nodeIdx;
}

Bvh buildBvh(const Scene &scene) {
    Bvh bvh;
    std::size_t totalFaces = 0;
    for (const Mesh &m : scene.meshes) {
        totalFaces += m.faces.size();
    }
    bvh.tris.reserve(totalFaces);

    for (std::size_t mi = 0; mi < scene.meshes.size(); ++mi) {
        const Mesh &m = scene.meshes[mi];
        const int posCount = static_cast<int>(m.positions.size());
        for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
            const auto &f = m.faces[fi];
            if (f[0].position < 0 || f[0].position >= posCount ||
                f[1].position < 0 || f[1].position >= posCount ||
                f[2].position < 0 || f[2].position >= posCount) {
                continue;
            }
            TriData td;
            td.meshIdx = mi;
            td.faceIdx = fi;
            td.p0 = m.positions[static_cast<std::size_t>(f[0].position)];
            const V3 &p1 = m.positions[static_cast<std::size_t>(f[1].position)];
            const V3 &p2 = m.positions[static_cast<std::size_t>(f[2].position)];
            td.e1 = sub3(p1, td.p0);
            td.e2 = sub3(p2, td.p0);
            td.centroid = mul3(add3(add3(td.p0, p1), p2), 1.0f / 3.0f);
            td.box.expand(td.p0);
            td.box.expand(p1);
            td.box.expand(p2);
            bvh.tris.push_back(td);
        }
    }

    if (!bvh.tris.empty()) {
        bvh.nodes.reserve(bvh.tris.size() * 2);
        buildBvhNode(bvh, 0, static_cast<int>(bvh.tris.size()));
    }
    return bvh;
}

std::optional<Hit> bvhNearest(const Scene &scene, const Bvh &bvh, const Ray &ray) {
    if (bvh.nodes.empty()) {
        return std::nullopt;
    }
    const float dirLen = length3(ray.dir);
    if (dirLen < 1e-12f) {
        return std::nullopt;
    }
    const V3 dir = mul3(ray.dir, 1.0f / dirLen);
    const BvhNode *nodes = bvh.nodes.data();
    const TriData *tris = bvh.tris.data();

    float bestT = std::numeric_limits<float>::infinity();
    float bestU = 0.0f;
    float bestV = 0.0f;
    int bestTri = -1;

    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const BvhNode &node = nodes[stack[--sp]];
        if (!hitAabb(node.box, ray.origin, dir, bestT)) {
            continue;
        }
        if (node.count > 0) {
            for (int i = node.start; i < node.start + node.count; ++i) {
                float t = 0.0f, u = 0.0f, v = 0.0f;
                if (intersectTri(tris[i].p0, tris[i].e1, tris[i].e2,
                                 ray.origin, dir, bestT, t, u, v)) {
                    bestT = t;
                    bestU = u;
                    bestV = v;
                    bestTri = i;
                }
            }
        } else {
            if (node.left >= 0) {
                stack[sp++] = node.left;
            }
            if (node.right >= 0) {
                stack[sp++] = node.right;
            }
        }
    }

    if (bestTri < 0) {
        return std::nullopt;
    }
    const TriData &winner = tris[bestTri];
    return buildHit(scene, winner.meshIdx, winner.faceIdx,
                    ray.origin, dir, bestT, bestU, bestV);
}

bool bvhAnyHit(const Bvh &bvh, const V3 &orig, const V3 &dir, float maxDist) {
    if (bvh.nodes.empty()) {
        return false;
    }
    const BvhNode *nodes = bvh.nodes.data();
    const TriData *tris = bvh.tris.data();

    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const BvhNode &node = nodes[stack[--sp]];
        if (!hitAabb(node.box, orig, dir, maxDist)) {
            continue;
        }
        if (node.count > 0) {
            for (int i = node.start; i < node.start + node.count; ++i) {
                float t = 0.0f, u = 0.0f, v = 0.0f;
                if (intersectTri(tris[i].p0, tris[i].e1, tris[i].e2,
                                 orig, dir, maxDist, t, u, v)) {
                    return true;
                }
            }
        } else {
            if (node.left >= 0) {
                stack[sp++] = node.left;
            }
            if (node.right >= 0) {
                stack[sp++] = node.right;
            }
        }
    }
    return false;
}

bool isLightBlocked(const Scene &scene, const Bvh *bvhPtr,
                    const V3 &point, const V3 &normal, const V3 &lightPos) {
    const V3 toLight = sub3(lightPos, point);
    const float dist = length3(toLight);
    if (dist <= 1e-5f) {
        return false;
    }
    const V3 dir = mul3(toLight, 1.0f / dist);
    if (dot3(normal, dir) <= 0.0f) {
        return true;
    }
    const V3 origin = add3(point, mul3(normal, kShadowEps));
    const float maxDist = dist - kShadowEps;
    if (maxDist <= kRayEps) {
        return false;
    }
    if (bvhPtr != nullptr) {
        return bvhAnyHit(*bvhPtr, origin, dir, maxDist);
    }
    const std::optional<Hit> occ = nearest(scene, Ray{origin, dir});
    return occ.has_value() && occ->t < maxDist;
}

float radicalInverse2(int bits) {
    unsigned int b = static_cast<unsigned int>(bits);
    b = (b << 16u) | (b >> 16u);
    b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u);
    b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
    b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u);
    b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u);
    return static_cast<float>(b) * 2.3283064365386963e-10f;
}

RGB oneBounceImpl(const Scene &scene, const Bvh *bvhPtr,
                  const State &state, const Hit &hit) {
    const V3 N = norm3(hit.normal);
    const V3 helper = (std::fabs(N.y) < 0.99f) ? V3{0.0f, 1.0f, 0.0f}
                                               : V3{0.0f, 0.0f, 1.0f};
    const V3 T = norm3(cross3(N, helper));
    const V3 B = cross3(N, T);
    const V3 origin = add3(hit.point, mul3(N, kShadowEps));

    RGB sum{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < kBounceSamples; ++i) {
        // 固定 Hammersley 序列 + 余弦加权半球采样（保证对照实验采样方向一致）
        const float u1 = (static_cast<float>(i) + 0.5f) / static_cast<float>(kBounceSamples);
        const float u2 = radicalInverse2(i);
        const float r = std::sqrt(u1);
        const float phi = 2.0f * kPi * u2;
        const float lx = r * std::cos(phi);
        const float ly = r * std::sin(phi);
        const float lz = std::sqrt(std::max(0.0f, 1.0f - u1));

        const V3 sampleDir = norm3(add3(add3(mul3(T, lx), mul3(B, ly)), mul3(N, lz)));
        const Ray secRay{origin, sampleDir};
        const std::optional<Hit> hit2 = bvhPtr != nullptr ? bvhNearest(scene, *bvhPtr, secRay)
                                                          : nearest(scene, secRay);
        if (!hit2.has_value()) {
            continue;
        }
        const bool blocked2 = isLightBlocked(scene, bvhPtr, hit2->point, hit2->normal, state.light);
        if (blocked2) {
            continue;
        }
        // 二次命中处只算直射，避免无限递归
        const RGB L2 = direct(hit2->point, hit2->normal, hit2->texColor, state, false);
        sum.r += L2.r;
        sum.g += L2.g;
        sum.b += L2.b;
    }

    const float invN = 1.0f / static_cast<float>(kBounceSamples);
    return RGB{
        hit.texColor.r * sum.r * invN,
        hit.texColor.g * sum.g * invN,
        hit.texColor.b * sum.b * invN,
    };
}

} // namespace

std::optional<Hit> nearest(const Scene &scene, const Ray &ray) {
    const float dirLen = length3(ray.dir);
    if (dirLen < 1e-12f) {
        return std::nullopt;
    }
    const V3 dir = mul3(ray.dir, 1.0f / dirLen);

    float bestT = std::numeric_limits<float>::infinity();
    float bestU = 0.0f;
    float bestV = 0.0f;
    std::size_t bestMesh = 0;
    std::size_t bestFace = 0;
    bool found = false;

    for (std::size_t mi = 0; mi < scene.meshes.size(); ++mi) {
        const Mesh &mesh = scene.meshes[mi];
        if (mesh.faces.empty() || mesh.positions.empty()) {
            continue;
        }
        Aabb box;
        for (const V3 &p : mesh.positions) {
            box.expand(p);
        }
        if (!hitAabb(box, ray.origin, dir, bestT)) {
            continue;
        }

        const int posCount = static_cast<int>(mesh.positions.size());
        for (std::size_t fi = 0; fi < mesh.faces.size(); ++fi) {
            const auto &face = mesh.faces[fi];
            if (face[0].position < 0 || face[0].position >= posCount ||
                face[1].position < 0 || face[1].position >= posCount ||
                face[2].position < 0 || face[2].position >= posCount) {
                continue;
            }
            const V3 &p0 = mesh.positions[static_cast<std::size_t>(face[0].position)];
            const V3 &p1 = mesh.positions[static_cast<std::size_t>(face[1].position)];
            const V3 &p2 = mesh.positions[static_cast<std::size_t>(face[2].position)];
            float t = 0.0f, u = 0.0f, v = 0.0f;
            if (intersectTri(p0, sub3(p1, p0), sub3(p2, p0),
                             ray.origin, dir, bestT, t, u, v)) {
                bestT = t;
                bestU = u;
                bestV = v;
                bestMesh = mi;
                bestFace = fi;
                found = true;
            }
        }
    }

    if (!found) {
        return std::nullopt;
    }
    return buildHit(scene, bestMesh, bestFace, ray.origin, dir, bestT, bestU, bestV);
}

RGB oneBounce(const Scene &scene, const State &state, const Hit &hit) {
    return oneBounceImpl(scene, nullptr, state, hit);
}

Image trace(const Scene &scene, const State &state) {
    constexpr int kWidth = 320;
    constexpr int kHeight = 240;
    Image img(kWidth, kHeight);
    const Bvh bvh = buildBvh(scene);

    const Camera &cam = state.camera;
    const V3 forward = norm3(sub3(cam.target, cam.position));
    const V3 right = norm3(cross3(forward, cam.up));
    const V3 camUp = cross3(right, forward);
    const float halfH = std::tan(0.5f * cam.vFovDeg * kPi / 180.0f);
    const float halfW = halfH * cam.aspect;

    for (int y = 0; y < kHeight; ++y) {
        const float ndcY = 1.0f - (static_cast<float>(y) + 0.5f) / static_cast<float>(kHeight) * 2.0f;
        for (int x = 0; x < kWidth; ++x) {
            const float ndcX = (static_cast<float>(x) + 0.5f) / static_cast<float>(kWidth) * 2.0f - 1.0f;
            const V3 rayDir = norm3(add3(add3(forward, mul3(right, ndcX * halfW)),
                                         mul3(camUp, ndcY * halfH)));
            const std::optional<Hit> hit = bvhNearest(scene, bvh, Ray{cam.position, rayDir});
            if (!hit.has_value()) {
                continue;
            }
            const bool blocked = isLightBlocked(scene, &bvh, hit->point, hit->normal, state.light);
            RGB color = direct(hit->point, hit->normal, hit->texColor, state, blocked);
            if (state.bounce) {
                const RGB indirect = oneBounceImpl(scene, &bvh, state, *hit);
                color.r += indirect.r;
                color.g += indirect.g;
                color.b += indirect.b;
            }
            img.at(x, y) = color;
        }
    }
    return img;
}

void logRow(const std::string &path, const LogRow &row) {
    // 已有基础实现：向指定路径追加一行 CSV；文件不存在或为空时先写表头。
    std::error_code ec;
    const bool fresh = !std::filesystem::exists(path, ec) ||
                       std::filesystem::file_size(path, ec) == 0;
    std::ofstream out(path, std::ios::app);
    if (!out) {
        return;
    }
    if (fresh) {
        out << "experiment,state,object,x,y,z,key,value\n";
    }
    out << row.experiment << ','
        << row.state << ','
        << row.object << ','
        << std::setprecision(6) << row.sample.x << ','
        << row.sample.y << ','
        << row.sample.z << ','
        << row.key << ','
        << row.value << '\n';
}

} // namespace street
