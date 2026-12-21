// 奶家人街区 —— 相机漫游与二维导航（04 陈方卓）
// 职责：按路线生成相机、预设实验前后快照、小地图绘制与按键处理。
#include "street.hpp"

namespace street {

State preset(int experiment, bool after) {
    // 已有基础实现：每次从默认状态（C0 水平看向 -Z、Phong、640×480）开始，避免串用上一次设置。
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
        // 0 或未知编号：默认状态（C0，水平看向 -Z）。
        break;
    }
    return s;
}

Camera follow(float t) {
    (void)t;
    // TODO(陈方卓): 入口直行段 C0 -> C1 -> S 采用共线控制点，之后接分段 Bézier 曲线；
    // 到 S 后看向 P，再绕至展台。返回该 t 处的相机（位置、target、up 等）。
    return Camera{};
}

void drawMap(Image &frame, const State &state) {
    (void)frame;
    (void)state;
    // TODO(陈方卓): 把街道边界、路线、相机位置与朝向映射到小地图（俯视图），
    // 用线段、圆、填充等二维图元叠加到 frame 右下角，超出视窗的线段先裁剪再画。
    // 同步显示当前位置、朝向和路线。H 回到 S 后标记应落在 S。
}

void handleKey(int key, State &state) {
    (void)key;
    (void)state;
    // TODO(陈方卓): 处理按键并同步相机 / 导航标记：
    //   ' '      暂停 / 继续（暂停后连续两帧位置不变）
    //   'H'/'h'  回到 S=(0,1.5,4) 并看向 P=(0,0,0)
    //   '1'..'3' 复位对应实验（state = preset(实验号, false)）
    //   Enter    切换当前实验改前 / 改后（state = preset(state.experiment, !state.after)）
    //   'F'/'f'  切换着色模式 Flat -> Gouraud -> Phong
    //   'M'/'m'  切换灯深度图显示
    //   'T'/'t'  切换一次回弹开关
}

} // namespace street
