// Included by scene.cpp inside namespace street.
namespace {
constexpr size_t batchSize = 48;

struct BoxBuilder {
    V3 lo, hi;
    explicit BoxBuilder(V3 p) : lo(p), hi(p) {}
    void include(V3 p) {
        lo = {std::min(lo.x,p.x), std::min(lo.y,p.y), std::min(lo.z,p.z)};
        hi = {std::max(hi.x,p.x), std::max(hi.y,p.y), std::max(hi.z,p.z)};
    }
    V3 center() const { return mul3(add3(lo,hi), .5f); }
    V3 radius() const { return mul3(sub3(hi,lo), .5f); }
};

struct ViewVolume {
    V3 eye;
    std::array<V3,6> normals;
    float nearZ, farZ;
    explicit ViewVolume(const Camera& c)
        : eye(c.position), nearZ(c.nearPlane), farZ(c.farPlane) {
        V3 f = norm3(sub3(c.target,eye)), r = norm3(cross3(f,c.up)), u = cross3(r,f);
        float y = std::tan(c.vFovDeg * kPi / 360.f);
        V3 xAxis = mul3(f,y*c.aspect), yAxis = mul3(f,y);
        normals = {f,mul3(f,-1),add3(xAxis,r),sub3(xAxis,r),add3(yAxis,u),sub3(yAxis,u)};
    }
    bool intersects(V3 center, V3 radius) const {
        const V3 p = sub3(center,eye);
        for (size_t i=0; i<normals.size(); ++i) {
            V3 n = normals[i];
            float extent = dot3({std::fabs(n.x),std::fabs(n.y),std::fabs(n.z)},radius);
            float threshold = i==0 ? nearZ : i==1 ? -farZ : 0.f;
            if (dot3(p,n) + extent < threshold - .001f) return false;
        }
        return true;
    }
};

bool moved(V3 a, V3 b) { return a.x!=b.x || a.y!=b.y || a.z!=b.z; }
}

void ViewerScene::indexBackground(size_t i) {
    const auto& points = tour.scene.meshes[9+i].positions;
    auto& batch = background[i];
    const auto& faces = batch.source;
    batch.boxes.clear();
    for (size_t j=0; j<faces.size(); j+=batchSize) {
        BoxBuilder box(points[faces[j][0].position]);
        for (size_t k=j; k<std::min(j+batchSize,faces.size()); ++k)
            for (auto c : faces[k]) box.include(points[c.position]);
        batch.boxes.push_back({box.center(),box.radius()});
    }
}

const Scene& ViewerScene::prepare(const State& s, int subdivisions, bool cull) {
    const bool interactive = s.experiment==0;
    Slot& slot = interactive ? tour : experiment;
    if (!interactive) subdivisions = 8;
    auto& meshes = slot.scene.meshes;
    const State& old = slot.previous;
    if (meshes.empty()) {
        slot.scene = assembleScene(s,subdivisions,interactive,slot.lampStarts);
        if (interactive) {
            lod.reset(slot.scene);
            for (size_t i=0; i<exhibits.size(); ++i) {
                const auto& points = meshes[i].positions;
                if (points.empty()) continue;
                BoxBuilder box(points.front());
                for (auto p : points) box.include(p);
                exhibits[i] = {box.center(),box.radius()};
            }
            for (size_t i=0; i<background.size(); ++i) {
                background[i].source = meshes[9+i].faces;
                indexBackground(i);
            }
        }
    } else {
        if (subdivisions!=slot.subdivisions) meshes[3] = canopy(subdivisions);
        if (moved(old.baffle,s.baffle)) meshes[5] = makeBaffle(s.baffle);
        if (moved(old.light,s.light)) {
            meshes[6] = makeLamp(s.light);
            Mesh details[2];
            lampDetails(details[0],details[1],s.light);
            for (size_t i=0; i<2; ++i) {
                const auto& p = details[i].positions;
                std::copy(p.begin(),p.end(),meshes[14].positions.begin()+slot.lampStarts[i]);
            }
            if (interactive) indexBackground(5);
        }
        RGB a=old.wallAlbedo, b=s.wallAlbedo;
        if (a.r!=b.r || a.g!=b.g || a.b!=b.b) meshes[8] = makeWall(b);
    }
    slot.previous = s;
    slot.subdivisions = subdivisions;
    if (!interactive) return slot.scene;

    // 先还原上帧隐藏的面，再让 LOD 切换原始、中、远三套索引。
    for (size_t i=0; i<hidden.size(); ++i)
        if (!hidden[i].empty()) meshes[i].faces.swap(hidden[i]);
    lod.update(slot.scene,s);

    // 同一份面表还用于生成阴影。灯视锥与 light.cpp 对齐，略放宽边界。
    Camera lamp;
    lamp.position = s.light;
    lamp.target = {};
    if (std::fabs(norm3(s.light).y)>.999f) lamp.up = {0,0,-1};
    lamp.vFovDeg = 62.f;
    lamp.aspect = 4.f/3.f;
    lamp.nearPlane = 0.f;
    lamp.farPlane = 21.f;
    ViewVolume camera(s.camera), light(lamp);
    auto keep = [&](const Bounds& box) {
        return !cull || s.showShadowMap || camera.intersects(box.center,box.radius)
               || light.intersects(box.center,box.radius);
    };
    for (size_t i=0; i<hidden.size(); ++i)
        if (!keep(exhibits[i])) meshes[i].faces.swap(hidden[i]);
    // 保留原面顺序、顶点索引和材质。#4～9 包括反光墙，始终参与计算。
    for (size_t i=0; i<background.size(); ++i) {
        const auto& batch = background[i];
        auto& dest = meshes[9+i].faces;
        dest.clear();
        size_t start = 0;
        for (const auto& box : batch.boxes) {
            size_t end = std::min(start+batchSize,batch.source.size());
            if (keep(box)) dest.insert(dest.end(),batch.source.begin()+start,batch.source.begin()+end);
            start = end;
        }
    }
    return slot.scene;
}
