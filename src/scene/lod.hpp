#pragma once
#include "street.hpp"
#include <array>
#include <vector>

namespace street {
// Owned by the interactive viewer. A fresh buildScene always returns full detail.
class ExhibitLod {
    using Faces = std::vector<std::array<Corner, 3>>;
    struct Levels {
        std::array<Faces, 3> faces;
        int active = 0;
        bool ready = false;
    };
    std::array<Levels, 3> models{};
public:
    // Call once after replacing the entire scene, before update().
    void reset(const Scene& full);
    void update(Scene& scene, const State& state);
};

// 两个独立缓存，实验快照始终使用原始面表。
class ViewerScene {
    using Faces = std::vector<std::array<Corner, 3>>;
    struct Slot {
        Scene scene;
        State previous;
        int subdivisions = 0;
        std::array<size_t,2> lampStarts{};
    } tour, experiment;
    struct Bounds { V3 center, radius; };
    struct Batch {
        Faces source;
        std::vector<Bounds> boxes;
    };
    ExhibitLod lod;
    std::array<Bounds,3> exhibits{};
    std::array<Faces,3> hidden;
    std::array<Batch,6> background; // #10～15
    void indexBackground(size_t i);
public:
    const Scene& prepare(const State& state, int subdivisions, bool cull = true);
};
}
