// 奶家人街区 —— 场景与资源（01 胡智杰）
// 职责：OBJ 读取、#4 双三次 Bézier 雨棚采样、按状态快照装配 #1～#9 与两张纹理。
#include "street.hpp"

namespace street {

Mesh loadObj(const std::string &path, int id) {
    (void)path;
    Mesh mesh;
    mesh.object = id;
    // TODO(胡智杰): 解析 OBJ 的 v / vt / vn / f，保留位置、UV、法线索引与面角点。
    // 同一位置在不同面可使用不同 UV，所以每个角点分别保存三类索引（Corner）。
    return mesh;
}

Mesh canopy(int subdivisions) {
    (void)subdivisions;
    Mesh mesh;
    mesh.object = 4;                       // #4 Bézier 自由曲面雨棚
    mesh.name = "canopy";
    // TODO(胡智杰): 对 #4 双三次 Bézier 曲面按 subdivisions 段/方向采样；
    // 相邻四点拆成两个三角形并保持法线朝向一致。
    // 自测：subdivisions=8 -> faces.size()=128；subdivisions=16 -> faces.size()=512。
    return mesh;
}

Scene buildScene(const State &state, int subdivisions) {
    (void)state;
    (void)subdivisions;
    Scene scene;
    // TODO(胡智杰):
    //   1) 装入 #1 奶龙、#2 奶蛋、#3 奶娃 OBJ（assets/models/）；
    //   2) 装入 #4 雨棚 canopy(subdivisions)；
    //   3) 装入砖面与条纹两张纹理（assets/textures/），#5 砖纹广场、#8 条纹招牌引用它们；
    //   4) 按 state 快照放置 #5 广场、#6 挡板（中心 state.baffle）、#7 路灯（state.light）、
    //      #8 招牌、#9 反光墙（反射率 state.wallAlbedo）；
    //   5) 复位后对象编号 #1～#9 保持不变。
    return scene;
}

} // namespace street
