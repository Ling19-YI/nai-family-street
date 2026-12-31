// 奶家人街区 —— 相机漫游与二维导航（04 陈方卓）
// 职责：按路线生成相机（follow）、预设实验前后快照（preset）、小地图绘制（drawMap）与按键处理（handleKey）。
//
// 模块输入输出（抽问要点）：
//   输入：路线参数 t（0..1，来自 State::tourT）、State（相机/挡板/灯/实验号）、Image 帧缓冲。
//   输出：Camera（位置 + 注视点 + 投影参数）、直接改写 frame 像素的二维叠加层、改写 State 的按键结果。
//   三维计算一律不做：这里只产生相机参数和二维图元，真正的变换/光栅在 pipeline / raster / light。
#include "street.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace street {

namespace {

// ---------------------------------------------------------------------------
// 路线常量（按街头巷子版本的三个新展位重排）
//   C0 南口 (0,1.5,8) → 直行 → S 停驻点 (0,1.5,4)，这一段与实验二共用
//   之后接三段三次 Bézier：沿巷子北上经过雨棚下的奶蛋，再拐向东侧荷塘看奶娃
// ---------------------------------------------------------------------------
const V3 kC0{0.8f, 1.6f, 17.4f};          // 起点在南岸路人行道：隔着斑马线正对茶室门口的 #1
const V3 kS{0.0f, 1.5f, 4.0f};            // 停驻点 S（实验二/三机位，保持不变）
const V3 kP{0.0f, 0.0f, 0.0f};            // 停驻时注视的砖面点 P
const V3 kEx1{-3.42f, 0.60f, 7.04f};      // #1 小奶娃：茶室门口（街口左手边）
const V3 kEx2{0.95f, 0.78f, -4.15f};      // #2 奶蛋：北侧波浪雨棚下
const V3 kEx3{8.38f, 0.80f, -6.36f};      // #3 奶娃：东侧荷塘边
const V3 kA2{4.10f, 1.5f, -0.82f};        // 书店西墙外，离橱窗前 0.5 m（书店占 x 4.71~10.57 / z -2.32~2.68）
const V3 kC2{5.60f, 1.5f, -3.10f};        // 过了书店北边界，站到雨棚东侧开阔地中央
const V3 kGoal{7.05f, 1.5f, -3.30f};      // 荷塘南岸终点（隔水正对奶娃）

// 小地图覆盖的世界范围：要装下三件展品（x -3.4~8.4，z -6.4~7.0）和整条路线
constexpr float kMapX0 = -4.6f, kMapX1 = 9.4f;      // x 向西留店铺、向东留荷塘
constexpr float kMapZ0 = -7.8f, kMapZ1 = 19.6f;     // z 向北留茶楼、向南留到马路对面（起点）

// 单段路径：line 为真时只用 p0→p3 直线，否则为三次 Bézier
struct Seg {
    V3 p0, p1, p2, p3;
    bool line = false;
};

inline V3 add(V3 a, V3 b) { return V3{a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 sub(V3 a, V3 b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 mul(V3 a, float s) { return V3{a.x * s, a.y * s, a.z * s}; }
inline float dist3(V3 a, V3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline float smoothstep(float e0, float e1, float x) {
    if (e1 <= e0) return x >= e1 ? 1.0f : 0.0f;
    const float u = clamp01((x - e0) / (e1 - e0));
    return u * u * (3.0f - 2.0f * u);          // 3u²-2u³，两端导数为 0，避免转向突跳
}

inline V3 mix3(V3 a, V3 b, float w) { return add(a, mul(sub(b, a), w)); }
inline V3 norm3(V3 a) { const float l = dist3(a, V3{0.0f, 0.0f, 0.0f}); return l > 1e-6f ? mul(a, 1.0f / l) : a; }

// 三次 Bézier 求值：B(u) = (1-u)³P0 + 3(1-u)²u P1 + 3(1-u)u² P2 + u³P3
V3 evalSeg(const Seg &s, float u) {
    if (s.line) return mix3(s.p0, s.p3, u);
    const float v = 1.0f - u;
    const float b0 = v * v * v;
    const float b1 = 3.0f * v * v * u;
    const float b2 = 3.0f * v * u * u;
    const float b3 = u * u * u;
    return V3{b0 * s.p0.x + b1 * s.p1.x + b2 * s.p2.x + b3 * s.p3.x,
              b0 * s.p0.y + b1 * s.p1.y + b2 * s.p2.y + b3 * s.p3.y,
              b0 * s.p0.z + b1 * s.p1.z + b2 * s.p2.z + b3 * s.p3.z};
}

// ---------------------------------------------------------------------------
// 弧长参数化：把全局 t 均匀映射到路程，避免 Bézier 上"走走停停"
// 每段采样 kSamples 步，记录段内累计弧长；查表时先定位段，再在段内线性反查 u。
// ---------------------------------------------------------------------------
constexpr int kSamples = 64;

struct RouteData {
    std::vector<Seg> segs;
    std::vector<std::vector<float>> local;   // local[i][k]：第 i 段第 k 个采样点的段内弧长
    std::vector<float> cum;                  // cum[i]：第 i 段起点的全程弧长
    float total = 0.0f;
};

RouteData buildRoute() {
    RouteData r;
    r.segs.push_back(Seg{kC0, kC0, kS, kS, true});                        // 入口直行段 C0 → S
    r.segs.push_back(Seg{kS, V3{1.55f, 1.5f, 2.20f}, V3{3.36f, 1.5f, 1.48f}, kA2, false});
    r.segs.push_back(Seg{kA2, V3{3.63f, 1.5f, -2.90f}, V3{4.46f, 1.5f, -3.33f}, kC2, false});
    r.segs.push_back(Seg{kC2, V3{6.00f, 1.5f, -3.30f}, V3{6.60f, 1.5f, -3.30f}, kGoal, false});

    r.cum.push_back(0.0f);
    for (const Seg &s : r.segs) {
        std::vector<float> len(kSamples + 1, 0.0f);
        V3 prev = evalSeg(s, 0.0f);
        for (int k = 1; k <= kSamples; ++k) {
            const V3 cur = evalSeg(s, static_cast<float>(k) / kSamples);
            len[k] = len[k - 1] + dist3(prev, cur);
            prev = cur;
        }
        r.total += len[kSamples];
        r.local.push_back(std::move(len));
        r.cum.push_back(r.total);
    }
    return r;
}

const RouteData &routeData() {
    static const RouteData r = buildRoute();     // 只算一次
    return r;
}

// 全程弧长 d → 段号 + 段内参数 u
void locate(const RouteData &r, float d, int &seg, float &u) {
    seg = 0;
    while (seg + 1 < static_cast<int>(r.segs.size()) && d > r.cum[seg + 1]) ++seg;
    const float sLoc = d - r.cum[seg];
    const std::vector<float> &L = r.local[seg];
    int k = 0;
    // 停在倒数第一格：终点处 sLoc 可能比最后一个采样点大一点点（浮点误差），
    // 若不设上界 k 会走到 size-1，随后 L[k+1] 就越界了。
    while (k + 2 < static_cast<int>(L.size()) && sLoc > L[k + 1]) ++k;
    const float span = L[k + 1] - L[k];
    const float frac = span > 1e-6f ? clamp01((sLoc - L[k]) / span) : 0.0f;
    u = (static_cast<float>(k) + frac) / static_cast<float>(kSamples);
}

// ---------------------------------------------------------------------------
// 二维绘图小工具（只写 Image::pixels，不依赖 GL）
// ---------------------------------------------------------------------------
struct Box { float x0, y0, x1, y1; };

void plot(Image &img, int x, int y, const RGB &c, float alpha = 1.0f) {
    if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
    RGB &dst = img.at(x, y);
    dst.r = dst.r * (1.0f - alpha) + c.r * alpha;
    dst.g = dst.g * (1.0f - alpha) + c.g * alpha;
    dst.b = dst.b * (1.0f - alpha) + c.b * alpha;
}

void fillBox(Image &img, const Box &b, const RGB &c, float alpha) {
    const int x0 = std::max(0, static_cast<int>(b.x0));
    const int x1 = std::min(img.width - 1, static_cast<int>(b.x1));
    const int y0 = std::max(0, static_cast<int>(b.y0));
    const int y1 = std::min(img.height - 1, static_cast<int>(b.y1));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) plot(img, x, y, c, alpha);
}

// Cohen–Sutherland 区域编码：位 1 左、2 右、4 下、8 上
int outCode(const Box &b, float x, float y) {
    int code = 0;
    if (x < b.x0) code |= 1;
    else if (x > b.x1) code |= 2;
    if (y < b.y0) code |= 4;
    else if (y > b.y1) code |= 8;
    return code;
}

// 线段先裁到小地图矩形内再画；完全在外的直接丢弃（对应"裁去视窗外线段"）
bool clipLine(const Box &b, float &x0, float &y0, float &x1, float &y1) {
    int c0 = outCode(b, x0, y0);
    int c1 = outCode(b, x1, y1);
    for (int guard = 0; guard < 8; ++guard) {
        if ((c0 | c1) == 0) return true;         // 全在内部
        if ((c0 & c1) != 0) return false;        // 同侧，全在外
        const int c = c0 ? c0 : c1;
        float x = 0.0f, y = 0.0f;
        if (c & 8) { y = b.y0; x = x0 + (x1 - x0) * (b.y0 - y0) / (y1 - y0); }
        else if (c & 4) { y = b.y1; x = x0 + (x1 - x0) * (b.y1 - y0) / (y1 - y0); }
        else if (c & 2) { x = b.x1; y = y0 + (y1 - y0) * (b.x1 - x0) / (x1 - x0); }
        else { x = b.x0; y = y0 + (y1 - y0) * (b.x0 - x0) / (x1 - x0); }
        if (c == c0) { x0 = x; y0 = y; c0 = outCode(b, x0, y0); }
        else { x1 = x; y1 = y; c1 = outCode(b, x1, y1); }
    }
    return true;
}

// DDA 画线（先裁剪后逐点写入），w 为线宽（像素）
void drawLine(Image &img, const Box &box, float x0, float y0, float x1, float y1,
              const RGB &c, float alpha = 1.0f, int w = 1) {
    if (!clipLine(box, x0, y0, x1, y1)) return;
    const float dx = x1 - x0, dy = y1 - y0;
    const int steps = static_cast<int>(std::max(std::fabs(dx), std::fabs(dy)));
    const int r = w > 1 ? (w - 1) / 2 : 0;
    auto stamp = [&](int px, int py) {
        for (int oy = -r; oy <= r; ++oy)
            for (int ox = -r; ox <= r; ++ox) plot(img, px + ox, py + oy, c, alpha);
    };
    if (steps == 0) { stamp(static_cast<int>(x0), static_cast<int>(y0)); return; }
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps;
        stamp(static_cast<int>(x0 + dx * t + 0.5f), static_cast<int>(y0 + dy * t + 0.5f));
    }
}

void drawCircle(Image &img, float cx, float cy, float r, const RGB &c, float alpha = 1.0f) {
    const int n = std::max(12, static_cast<int>(r * 6.0f));
    float px = cx + r, py = cy;
    for (int i = 1; i <= n; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / n;
        const float nx = cx + r * std::cos(a);
        const float ny = cy + r * std::sin(a);
        drawLine(img, Box{cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1}, px, py, nx, ny, c, alpha);
        px = nx; py = ny;
    }
}

// 世界俯视坐标 → 小地图像素坐标（北 = -Z 在图上方，东 = +X 在右）
struct MapFrame {
    Box box;
    float scaleX = 1.0f, scaleY = 1.0f, originX = 0.0f, originY = 0.0f;

    float px(float x) const { return originX + (x - kMapX0) * scaleX; }
    float py(float z) const { return originY + (z - kMapZ0) * scaleY; }
};

} // namespace

// ===========================================================================
// preset：三个实验的改前 / 改后快照（骨架自带实现，保持不动）
// ===========================================================================
State preset(int experiment, bool after) {
    // 每次从默认状态（C0 水平看向 -Z、Phong、640×480）开始，避免串用上一次设置。
    State s;
    switch (experiment) {
    case 1:
        // 实验一：几何与纹理。只移动相机：C0=(0,1.5,8) -> C1=(0,1.5,7)，保持水平朝向 -Z。
        s.experiment = 1;
        s.after = after;
        s.camera.position = after ? V3{0.0f, 1.5f, 7.0f} : V3{0.0f, 1.5f, 8.0f};
        s.camera.target = V3{0.0f, 1.5f, s.camera.position.z - 1.0f};
        break;
    case 2:
        // 实验二：相机固定在 S，只把挡板中心从 B=(1.5,2,0) 移到 B'=(2.7,2,0)。
        s.experiment = 2;
        s.after = after;
        s.camera.position = V3{0.0f, 1.5f, 4.0f};             // S
        s.camera.target = V3{0.0f, 0.0f, 0.0f};               // 看向 P
        s.baffle = after ? V3{2.7f, 2.0f, 0.0f}
                         : V3{1.5f, 2.0f, 0.0f};
        s.light = V3{3.0f, 4.0f, 0.0f};                       // L
        break;
    case 3:
        // 实验三：沿用 S、L、B'，只把西墙 #9 的线性反射率从红换成蓝；一次回弹开启。
        s.experiment = 3;
        s.after = after;
        s.camera.position = V3{0.0f, 1.5f, 4.0f};             // S
        s.camera.target = V3{0.0f, 0.0f, 0.0f};               // 看向 P
        s.baffle = V3{2.7f, 2.0f, 0.0f};                      // B'
        s.light = V3{3.0f, 4.0f, 0.0f};                       // L
        s.wallAlbedo = after ? RGB{0.1f, 0.1f, 0.8f}          // 蓝
                             : RGB{0.8f, 0.1f, 0.1f};         // 红
        s.bounce = true;
        break;
    default:
        // 0 或未知编号：默认状态（C0，水平看向 -Z）。相机跟路线起点同源，避免开局闪一下旧街口。
        s.camera.position = kC0;
        s.camera.target = V3{kC0.x, kC0.y, kC0.z - 1.0f};
        break;
    }
    return s;
}

// ===========================================================================
// follow：按路线参数 t 生成相机
// ===========================================================================
Camera follow(float t) {
    const RouteData &r = routeData();

    // 1) t 映射为全程弧长，再定位到具体段与段内参数 u
    const float d = clamp01(t) * r.total;
    int seg = 0;
    float u = 0.0f;
    locate(r, d, seg, u);

    Camera cam;
    cam.position = evalSeg(r.segs[seg], u);

    // 2) 视线方向：默认看向前方 2.2 m 处的路线点，走近某件展品时把它拉进画面中心。
    //    两件展品之间（#2 在西、#3 在东）不能做方向插值——方向会互相抵消导致视线乱转，
    //    所以按弧长分派"当前展品"，并在转角前后各留一段"只看路"的过渡，视线自然扫过去。
    const float dAhead = std::min(d + 2.2f, r.total);
    V3 lookAhead;
    if (r.total - dAhead < 0.05f) {
        // 已经贴到终点：前方采样点会和相机重合（方向退化为零向量），改用当前段弦方向
        const Seg &sg = r.segs[seg];
        lookAhead = add(cam.position, mul(norm3(sub(sg.p3, sg.p0)), 2.2f));
    } else {
        int segA = 0;
        float uA = 0.0f;
        locate(r, dAhead, segA, uA);
        lookAhead = evalSeg(r.segs[segA], uA);
    }
    V3 dirAhead = norm3(sub(lookAhead, cam.position));
    if (dist3(dirAhead, V3{0.0f, 0.0f, 0.0f}) < 0.5f) dirAhead = V3{0.0f, 0.0f, -1.0f};

    const float dCorner = r.cum[3];                          // 荷塘岸转向处的弧长
    const float dTurn = r.cum[2];                            // 离开 #2 展位的转向点 A2（雨棚东南侧）的弧长
    const float g1 = 1.0f - smoothstep(7.50f, 9.60f, d);     // 隔马路看 #1：走过斑马线进街口再交还给路
    const float g2 = 1.0f - smoothstep(dTurn - 2.30f, dTurn - 1.20f, d);      // 快出雨棚就交还给路，别半看展品半看墙
    const float g3 = smoothstep(dTurn + 0.30f, dTurn + 1.50f, d);             // 一离开雨棚就把 #3 展开
    // #2 用"距离钟形"：约 4 m 处最好看；贴到 2 m 以内就交还给路（不然贴着展台只看到鼻子）
    const float dist2 = dist3(cam.position, kEx2);
    const float a2 = clamp01(1.0f - std::fabs(dist2 - 6.2f) / 2.4f) * g2;
    // #3 同样用距离钟形：岸边约 4.2 m 最好看，太近太远都交还给路
    const float a3 = clamp01(1.0f - std::fabs(dist3(cam.position, kEx3) - 4.2f) / 3.0f) * g3;

    V3 dirEx = dirAhead;
    float wAim = 0.0f;
    if (d < dCorner) {
        // 进场段：先看 #1（茶室门口），#1 淡出后由 #2（雨棚下）接上
        if (g1 >= a2) {
            dirEx = norm3(sub(kEx1, cam.position));
            wAim = g1;
        } else {
            dirEx = norm3(sub(kEx2, cam.position));
            wAim = a2;
        }
    } else {
        // 离场段：只看荷塘边的 #3
        dirEx = norm3(sub(kEx3, cam.position));
        wAim = a3;
    }

    // 最后几米路程本身是横向靠岸，方向与"看荷塘"差 40° 以上：这段时间强制锁定 #3，
    // 否则 #3 会被挤出画面左侧，正好落在行道树和书店墙后面。
    const float wLock = smoothstep(r.total - 6.0f, r.total - 1.6f, d);
    if (wLock > 0.0f) {
        dirEx = norm3(sub(kEx3, cam.position));
        wAim = std::max(wAim, wLock);
    }

    const V3 dirFinal = norm3(mix3(dirAhead, dirEx, clamp01(wAim)));
    cam.target = add(cam.position, mul(dirFinal, 3.0f));

    // 3) 投影参数：视角与宽高比沿用统一约定（60° / 4:3），只有近平面按步行视角收小到 0.05 m。
    //    若沿用默认的 1 m 近平面，路线贴着书店橱窗走过时（净距实测 0.1~0.5 m）整块墙会被裁掉，
    //    画面看起来像从墙里穿过去。0.05 m 与 main.cpp 自由相机取的值一致（main.cpp:327）。
    cam.nearPlane = 0.05f;
    cam.up = V3{0.0f, 1.0f, 0.0f};
    return cam;
}

// ===========================================================================
// drawMap：把街道边界、路线、相机位置与朝向画到右下角小地图
// ===========================================================================
void drawMap(Image &frame, const State &state) {
    if (frame.width < 300 || frame.height < 280) return;   // 帧太小或为空（控制台降级）直接跳过

    // 小地图：按世界宽高比贴合，放右下角
    const float worldW = kMapX1 - kMapX0, worldH = kMapZ1 - kMapZ0;
    const float s = std::min(196.0f / worldW, 226.0f / worldH);
    const float cw = worldW * s, ch = worldH * s;
    const float pad = 8.0f, margin = 12.0f;
    Box content{frame.width - margin - cw, frame.height - margin - ch,
                frame.width - margin, frame.height - margin};
    Box panel{content.x0 - pad, content.y0 - pad, content.x1 + pad, content.y1 + pad};

    MapFrame mf;
    mf.box = content;
    mf.scaleX = mf.scaleY = s;
    mf.originX = content.x0;
    mf.originY = content.y0;

    const RGB border{0.85f, 0.95f, 0.88f};
    const RGB route{0.25f, 0.95f, 0.70f};
    const RGB camColor{1.00f, 0.90f, 0.25f};
    const RGB markS{1.00f, 1.00f, 1.00f};
    const RGB lampColor{1.00f, 0.75f, 0.20f};
    const RGB baffleColor{0.55f, 0.75f, 1.00f};

    // 1) 底板 + 半透明压暗，保证主画面上能看到地图
    fillBox(frame, panel, RGB{0.04f, 0.07f, 0.06f}, 0.72f);
    // 2) 砖面广场 #5（浅色区域，说明接影面位置）
    fillBox(frame, content, RGB{0.40f, 0.58f, 0.38f}, 0.30f);

    // 3) 街区边界（裁剪框就是这条边界，路线超出的部分会被裁掉）
    Box world = content;
    const float bx0 = mf.px(kMapX0), bx1 = mf.px(kMapX1);
    const float bz0 = mf.py(kMapZ0), bz1 = mf.py(kMapZ1);
    drawLine(frame, world, bx0, bz0, bx1, bz0, border, 0.95f, 2);
    drawLine(frame, world, bx1, bz0, bx1, bz1, border, 0.95f, 2);
    drawLine(frame, world, bx1, bz1, bx0, bz1, border, 0.95f, 2);
    drawLine(frame, world, bx0, bz1, bx0, bz0, border, 0.95f, 2);

    // 3.5) 建筑块：西侧店铺、北端茶楼、东侧书店，用暗灰实心块占位（不可走）
    const RGB blockColor{0.16f, 0.17f, 0.19f};
    struct Block { float x0, z0, x1, z1; };
    const Block blocks[3] = {
        {-5.05f, -5.60f, -2.00f, 3.10f},        // 西侧店铺（实验墙所在）
        {-2.10f, -6.76f, 5.20f, -5.58f},         // 北端茶楼
        { 4.60f, -2.60f, 9.80f, 4.60f}};         // 东侧书店
    for (const Block &b : blocks)
        fillBox(frame, Box{mf.px(b.x0), mf.py(b.z0), mf.px(b.x1), mf.py(b.z1)}, blockColor, 0.92f);

    // 4) 三件展品（#1 茶室门口 / #2 雨棚下 / #3 荷塘边）用三个小方块标出
    const float ex[3] = {kEx1.x, kEx2.x, kEx3.x};
    const float ez[3] = {kEx1.z, kEx2.z, kEx3.z};
    for (int i = 0; i < 3; ++i) {
        const float x = mf.px(ex[i]), y = mf.py(ez[i]);
        fillBox(frame, Box{x - 4, y - 4, x + 4, y + 4}, RGB{0.98f, 0.72f, 0.42f}, 0.95f);
    }

    // 5) 灯 L 与挡板 B：实验二要在地图上指出这两个位置
    drawCircle(frame, mf.px(state.light.x), mf.py(state.light.z), 4.0f, lampColor, 1.0f);
    const float qx = mf.px(state.baffle.x), qy = mf.py(state.baffle.z);
    fillBox(frame, Box{qx - 3, qy - 6, qx + 3, qy + 6}, baffleColor, 1.0f);

    // 6) 路线：沿 t 采样 150 段折线（虚线，每 7 段画 5 段）
    const int nRoute = 150;
    float prevX = 0.0f, prevY = 0.0f;
    for (int i = 0; i <= nRoute; ++i) {
        const Camera c = follow(static_cast<float>(i) / nRoute);
        const float x = mf.px(c.position.x), y = mf.py(c.position.z);
        if (i > 0 && (i % 7) < 5) {
            drawLine(frame, world, prevX, prevY, x, y, route, 1.0f, 2);
        }
        prevX = x; prevY = y;
    }

    // 7) S 停驻点：空心圆
    drawCircle(frame, mf.px(kS.x), mf.py(kS.z), 6.0f, markS, 1.0f);

    // 8) 相机：圆点 + 朝向短线（方向取 target - position 的水平分量）
    const float cx = mf.px(state.camera.position.x);
    const float cy = mf.py(state.camera.position.z);
    float dx = state.camera.target.x - state.camera.position.x;
    float dz = state.camera.target.z - state.camera.position.z;
    const float len = std::sqrt(dx * dx + dz * dz);
    if (len > 1e-4f) { dx /= len; dz /= len; } else { dx = 0.0f; dz = -1.0f; }
    drawLine(frame, world, cx, cy, cx + dx * 20.0f, cy + dz * 20.0f, camColor, 1.0f, 2);
    drawCircle(frame, cx, cy, 4.0f, camColor, 1.0f);
    fillBox(frame, Box{cx - 2, cy - 2, cx + 2, cy + 2}, camColor, 1.0f);
}

// ===========================================================================
// handleKey：按键 → State（main 检测到场景参数变化后会重建 Scene）
// ===========================================================================
void handleKey(int key, State &state) {
    switch (key) {
    case ' ':                                   // 暂停 / 继续：暂停后由 main 停止推进 tourT
        state.paused = !state.paused;
        break;
    case 'H':
    case 'h':                                   // 回到 S 并看向 P，同时停在这里等老师提问
        state.camera.position = kS;
        state.camera.target = kP;
        state.paused = true;
        state.tourT = routeData().cum[1] / routeData().total;   // 标记落在 S 上
        break;
    case '1':
    case '2':
    case '3':                                   // 复位到对应实验的改前态
        state = preset(key - '0', false);
        break;
    case 13:
    case 10:                                    // Enter：当前实验改前 / 改后切换
        state = preset(state.experiment, !state.after);
        break;
    case 'F':
    case 'f':                                   // 着色模式 Flat → Gouraud → Phong
        state.shading = state.shading == ShadeMode::Flat   ? ShadeMode::Gouraud
                      : state.shading == ShadeMode::Gouraud ? ShadeMode::Phong
                                                            : ShadeMode::Flat;
        break;
    case 'M':
    case 'm':                                   // 显示 / 隐藏灯深度图
        state.showShadowMap = !state.showShadowMap;
        break;
    case 'T':
    case 't':                                   // 一次漫反射回弹开关
        state.bounce = !state.bounce;
        break;
    default:
        break;
    }
}

} // namespace street
