// 奶家人街区 —— CPU 光追与实验记录（06 黄邵辉）
// 职责：主射线求交、最近命中、阴影射线、一次漫反射回弹、320×240 结果图与日志。
#include "street.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>

namespace street {

std::optional<Hit> nearest(const Scene &scene, const Ray &ray) {
    (void)scene;
    (void)ray;
    // TODO(黄邵辉): 遍历场景三角形做射线求交，返回最小有效正 t 的命中（对象、交点、法线、UV、纹理色）；
    // 无命中返回 std::nullopt。
    return std::nullopt;
}

RGB oneBounce(const Scene &scene, const State &state, const Hit &hit) {
    (void)scene;
    (void)state;
    (void)hit;
    // TODO(黄邵辉): 从初次命中点沿固定半球采样方向发射射线，在二次命中处只算直射（复用任颖 direct），
    // 累计一次漫反射回弹贡献。实验三：L -> 墙 Q=(-2,1,-0.7) -> P -> S，墙红/蓝只改变间接光。
    return RGB{0.0f, 0.0f, 0.0f};
}

Image trace(const Scene &scene, const State &state) {
    (void)scene;
    // TODO(黄邵辉): 读取停驻帧（相机 S、挡板 B'）生成 320×240 图像：
    // state.bounce 关闭时输出直射图；开启时加入 oneBounce 的一次回弹贡献。
    return Image(320, 240);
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
