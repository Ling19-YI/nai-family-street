#pragma once
// 奶家人街区 —— 公共类型与模块接口（include/street.hpp）
// 维护：胡智杰。接口改动须由调用方与实现方共同复核（见 README「接口变更约定」）。
//
// 统一约定（计划书 01～04 页）：
//   * 米制右手坐标系，Y 向上；东 +X，北 -Z。
//   * 颜色一律为线性 RGB，不做 gamma 编码。
//   * 深度指沿视轴的正向距离（越大越远）；Z 缓冲保存最近深度。
//   * 图像与深度图均以左上角为原点，逐行存储。
//   * 三维几何、变换、光栅、光照、光追全部由 CPU 完成；
//     OpenGL/GLUT 只负责窗口、键盘交互、二维投影与像素输出。
//
// 模块归属：
//   State / Camera      陈方卓  src/tour/tour.cpp
//   Scene / Mesh        胡智杰  src/scene/scene.cpp
//   Tri / Fragment      何朗熙 -> 胡梓悦 -> 任颖
//   Image / DepthMap    任颖、黄邵辉 -> 主程序

#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace street {

// ---------------------------------------------------------------------------
// 基础数学类型
// ---------------------------------------------------------------------------

struct V2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct V3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct V4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

struct RGB {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

// ---------------------------------------------------------------------------
// 相机与逐帧状态（陈方卓生成，场景、光照、光追按帧复制）
// ---------------------------------------------------------------------------

struct Camera {
    V3 position{0.0f, 1.5f, 8.0f};       // 世界坐标（米）
    V3 target{0.0f, 1.5f, 0.0f};         // 注视点
    V3 up{0.0f, 1.0f, 0.0f};             // 上方向
    float vFovDeg = 60.0f;               // 垂直视角（度）
    float aspect = 4.0f / 3.0f;          // 宽高比
    float nearPlane = 1.0f;              // 近平面沿视轴距离
    float farPlane = 40.0f;              // 远平面沿视轴距离
};

enum class ShadeMode {
    Flat = 0,      // 逐面
    Gouraud = 1,   // 逐顶点
    Phong = 2,     // 逐像素
};

struct State {
    Camera camera;

    // 场景可调参数（单位：米；颜色为线性 RGB）
    V3 light{3.0f, 4.0f, 0.0f};                         // #7 路灯 L
    V3 baffle{1.5f, 2.0f, 0.0f};                        // #6 挡板中心 B / B′
    RGB wallAlbedo{0.8f, 0.1f, 0.1f};                   // #9 反光墙 R 的线性反射率

    // 输出与模式
    int width = 640;                                    // 主视图宽（4:3）
    int height = 480;
    float exposure = 1.0f;
    ShadeMode shading = ShadeMode::Phong;
    bool showShadowMap = false;                         // M：显示灯深度图
    bool bounce = false;                                // T：一次漫反射回弹开关

    // 实验与漫游
    int experiment = 0;                                 // 0 默认；1 几何与纹理；2 可见性与阴影；3 回弹
    bool after = false;                                 // false 改前 / true 改后
    bool paused = false;                                // 空格
    float tourT = 0.0f;                                 // 路线参数
};

// ---------------------------------------------------------------------------
// 资源、网格与场景（胡智杰生成，交给何朗熙、黄邵辉）
// ---------------------------------------------------------------------------

struct Texture {
    int width = 0;
    int height = 0;
    std::vector<RGB> pixels;            // 线性 RGB，行主序，左上角为原点
};

struct Material {
    RGB albedo{0.8f, 0.8f, 0.8f};       // 无贴图时为漫反射色，有贴图时为乘色
    RGB specular{0.2f, 0.2f, 0.2f};
    float shininess = 32.0f;
    std::shared_ptr<const Texture> texture;             // 砖面或条纹贴图，可为空
};

struct Corner {
    int position = 0;                   // 位置索引
    int uv = -1;                        // UV 索引，-1 表示无
    int normal = -1;                    // 法线索引，-1 表示无
};

struct Mesh {
    int object = 0;                     // 对象编号 #1～#9
    std::string name;                   // 便于日志辨认，如 "nailed-egg"
    std::vector<V3> positions;          // 世界坐标
    std::vector<V2> uvs;
    std::vector<V3> normals;
    // 三角面：每个角点分别保留位置、UV、法线索引；
    // 同一位置在不同面可使用不同 UV。
    std::vector<std::array<Corner, 3>> faces;
    Material material;
};

struct Scene {
    std::vector<Mesh> meshes;                           // #1～#9
    std::vector<std::shared_ptr<const Texture>> textures; // 砖面、条纹两张
};

// ---------------------------------------------------------------------------
// 变换与裁剪输出（何朗熙）、光栅片元（胡梓悦）、图像（任颖 / 黄邵辉）
// ---------------------------------------------------------------------------

struct Vertex {
    // 世界属性（变换前后保持不变，供插值）
    V3 position;
    V3 normal{0.0f, 1.0f, 0.0f};
    V2 uv;
    RGB color{1.0f, 1.0f, 1.0f};
    // 裁剪空间齐次坐标，w 存于 clip.w（透视除法之前）
    V4 clip{0.0f, 0.0f, 0.0f, 0.0f};
};

struct Tri {
    Vertex v[3];
    int object = 0;
};

struct Fragment {
    int x = 0;                          // 像素列（左上原点）
    int y = 0;                          // 像素行
    float depth = 0.0f;                 // 沿视轴正向深度（> 0）
    int object = 0;                     // 所属对象编号
    V3 position;                        // 世界位置
    V3 normal{0.0f, 1.0f, 0.0f};        // 世界法线（已归一化）
    V2 uv;
    RGB texColor;                       // 线性纹理色
};

struct Image {
    int width = 0;
    int height = 0;
    std::vector<RGB> pixels;            // 行主序，左上角为原点

    Image() = default;
    Image(int w, int h)
        : width(w), height(h),
          pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {}

    RGB &at(int x, int y) {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width)
                      + static_cast<std::size_t>(x)];
    }
    const RGB &at(int x, int y) const {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width)
                      + static_cast<std::size_t>(x)];
    }
};

struct DepthMap {
    int width = 0;
    int height = 0;
    std::vector<float> depth;           // 沿视轴正向深度；空像素为 +inf

    DepthMap() = default;
    DepthMap(int w, int h)
        : width(w), height(h),
          depth(static_cast<std::size_t>(w) * static_cast<std::size_t>(h),
                std::numeric_limits<float>::infinity()) {}
};

// ---------------------------------------------------------------------------
// 光追类型（黄邵辉）
// ---------------------------------------------------------------------------

struct Ray {
    V3 origin;
    V3 dir;                             // 指向场景；求交时按单位方向处理
};

struct Hit {
    int object = 0;
    float t = 0.0f;                     // 沿射线方向的距离
    V3 point;                           // 交点（世界坐标）
    V3 normal{0.0f, 1.0f, 0.0f};        // 交点法线（世界坐标，已归一化）
    V2 uv;
    RGB texColor;                       // 交点纹理反射率
};

// 实验记录行：logRow 追加写入 CSV（首行写表头）
struct LogRow {
    int experiment = 0;
    std::string state;                  // 如 "before" / "after"
    int object = 0;
    V3 sample;                          // 采样位置 / 像素对应世界点
    std::string key;                    // 记录字段名，如 "depth" / "uv"
    double value = 0.0;                 // 关键数值
};

// ===========================================================================
// 模块接口（共 21 个；已有基础实现 4 个，待实现 17 个）
// ===========================================================================

// ------------------------------ scene（胡智杰） ------------------------------

// 读取 OBJ，返回指定编号的 Mesh（位置、UV、法线索引与面角点；同一位置可配不同 UV）。
Mesh loadObj(const std::string &path, int id);

// 采样 #4 双三次 Bézier 雨棚；每个方向 subdivisions 段，相邻四点拆成两个三角形，
// 保持法线朝向一致。自测：8 段 -> 128 个三角形，16 段 -> 512 个三角形。
Mesh canopy(int subdivisions);

// 按状态快照装入 #1 奶龙 / #2 奶蛋 / #3 奶娃 OBJ、#4 雨棚、两张纹理，
// 并按快照放置 #5 砖纹广场 / #6 挡板 / #7 路灯 / #8 条纹招牌 / #9 反光墙。
// 复位后对象编号不变。
Scene buildScene(const State &state, int subdivisions);

// ----------------------------- pipeline（何朗熙） -----------------------------

// 将世界空间顶点变换到裁剪空间（视图 + 透视投影），保留世界属性，写入 clip 与 clip.w。
Vertex transform(const Vertex &input, const Camera &camera);

// 对三角形做六面视景体裁剪与背面剔除（按约定绕序），返回可见三角形列表。
std::vector<Tri> clipCull(const std::vector<Tri> &input);

// 在透视除法之前，按边参数 t（0..1）同步插值位置、法线、UV 与颜色，
// 生成近平面交点等裁剪新顶点。
Vertex cutNear(const Vertex &a, const Vertex &b, float t);

// ------------------------------ raster（胡梓悦） -----------------------------

// 已有实现：用插值后的 UV/w 除以 1/w，恢复透视正确的采样坐标；分母无效时返回 (0,0)。
V2 recoverUV(const V2 &uvOverW, float invW);

// 按材质读取砖面或条纹图，约定 UV 原点与边界处理，输出线性纹理色；
// 贴图为空时返回材质固有色。
RGB sampleTexture(const Material &mat, const V2 &uv);

// 筛选覆盖像素、更新最近深度 Z 缓冲，输出可见片元及其世界属性。
std::vector<Fragment> rasterize(const std::vector<Tri> &tris, const Scene &scene, DepthMap &z);

// ------------------------------- tour（陈方卓） ------------------------------

// 已有实现：按实验编号（1～3）生成改前 / 改后快照，每次从默认状态开始。
//   实验一：C0=(0,1.5,8) -> C1=(0,1.5,7)，保持水平朝向 -Z；
//   实验二：固定 S=(0,1.5,4) 看向 P=(0,0,0)，挡板 B=(1.5,2,0) -> B'=(2.7,2,0)；
//   实验三：沿用 S、L、B'，反光墙反射率红 (0.8,0.1,0.1) -> 蓝 (0.1,0.1,0.8)，回弹开启。
State preset(int experiment, bool after);

// 按路线参数 t 生成相机：入口直行段 C0 -> C1 -> S 共线，到 S 后看向 P，再绕至展台。
Camera follow(float t);

// 把街道边界、路线与相机位置映射到二维小地图并叠加到 frame，裁去视窗外线段。
void drawMap(Image &frame, const State &state);

// 处理按键：空格暂停/继续、H 回到 S 并看向 P、数字键 1～3 复位实验、
// Enter 切换前后态、F 切着色模式、M 切灯深度图、T 切回弹。
void handleKey(int key, State &state);

// ------------------------------ light（任颖） ------------------------------

// 已有实现：比较同一灯空间内的接收深度与最近深度，接收深度超出 bias 判为遮挡。
bool inShadow(float receiver, float closest, float bias = 0.01f);

// 从灯看向 P=(0,0,0) 生成深度图（灯或物体移动后重算），可供灰度预览。
DepthMap shadowMap(const Scene &scene, const State &state);

// 依据法线、材质与遮挡结果计算该灯的直射贡献，供光栅渲染与光追共用。
RGB direct(const V3 &point, const V3 &normal, const RGB &albedo, const State &state, bool blocked);

// 组织光源与相机两遍绘制，三种着色模式均接入逐片元阴影测试，返回图像。
Image render(const Scene &scene, const State &state);

// ------------------------------ trace（黄邵辉） ------------------------------

// 返回最小有效正 t 对应的最近命中（对象、交点、法线与属性）；无命中返回空值。
std::optional<Hit> nearest(const Scene &scene, const Ray &ray);

// 固定半球采样方向，在二次命中处只算直射，累计一次漫反射回弹贡献。
RGB oneBounce(const Scene &scene, const State &state, const Hit &hit);

// 读取停驻帧生成 320×240 图像：分别输出直射图与开启一次回弹的图。
Image trace(const Scene &scene, const State &state);

// 已有实现：向指定路径追加一行实验记录（CSV，首行自动写表头）。
void logRow(const std::string &path, const LogRow &row);

} // namespace street
