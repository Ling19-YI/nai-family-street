// 奶家人街区 —— 程序入口与集成（01 胡智杰）
// 职责：窗口与帧循环、按键转发、把同一场景与状态交给渲染模块。
// OpenGL/GLUT 只做窗口、交互、二维投影与像素输出；三维计算全部在 CPU 模块内完成。
#include "street.hpp"

#if defined(STREET_HAS_GLUT)
#define GLUT_DISABLE_ATEXIT_HACK
#include <GLUT.H>
#endif

#include <cstdio>
#include <cstdlib>

namespace {

using namespace street;

struct App {
    Scene scene;
    State state;
    int subdivisions = 8;               // 雨棚每个方向的段数（8 -> 128 个三角形）
    bool touring = true;                // 自动沿路线漫游（按 1/2/3 进实验后停止，按 H 回到路线）
    bool preview = false;               // 独立展位检查，不改动自动路线
    int lastMs = 0;                     // 上一帧时刻（glutGet(GLUT_ELAPSED_TIME)）
};

App g_app;

void refreshScene() {
    g_app.scene = buildScene(g_app.state, g_app.subdivisions);
}

bool sceneInputsChanged(const State &a, const State &b) {
    return a.experiment != b.experiment || a.after != b.after ||
           a.baffle.x != b.baffle.x || a.baffle.y != b.baffle.y || a.baffle.z != b.baffle.z ||
           a.light.x != b.light.x || a.light.y != b.light.y || a.light.z != b.light.z ||
           a.wallAlbedo.r != b.wallAlbedo.r || a.wallAlbedo.g != b.wallAlbedo.g ||
           a.wallAlbedo.b != b.wallAlbedo.b;
}

// 仅用于检查场景装配。沿用原有 State、单点光和 render，独立于实验快照与 follow。
State sceneView(int key) {
    State s = preset(0, false);
    s.paused = true;
    switch (key) {
    case '4': // 南侧街景
        s.camera = Camera{{-.95f,2.32f,20.65f},{-.35f,1.76f,6}};
        s.light = {3.1f,7.6f,16.2f}; s.exposure = 2.87f;
        break;
    case '5': // 候车亭
        s.camera = Camera{{.12f,1.55f,13.15f},{4.48f,1.43f,6.63f}};
        s.light = {2.2f,5.2f,12.9f}; s.exposure = 1.85f;
        break;
    case '7': // 小奶娃
        s.camera = Camera{{-1.86f,1.34f,9.27f},{-3.40f,1.005f,7.08f}};
        s.light = {-.36f,3.4f,11.1f}; s.exposure = 1.18f;
        break;
    case '8': // 奶蛋和伞
        s.camera = Camera{{1.36f,1.38f,-1.22f},{1.19f,1.23f,-4.15f}};
        s.light = {2.65f,2.86f,.85f}; s.exposure = 1.09f;
        break;
    case '9': // 奶娃
        s.camera = Camera{{7.6f,1.27f,-4.12f},{8.38f,1.02f,-6.36f}};
        s.light = {6.35f,3.48f,-1.41f}; s.exposure = 1.27f;
        break;
    }
    return s;
}

#if defined(STREET_HAS_GLUT)

// 漫游推进：约 24 秒走完全程（入口直行 -> S -> 绕西侧 -> 东侧终点）。
// 暂停（空格）或按 1/2/3 进入实验时相机保持不动；H 由 handleKey 放回 S 并看向 P（暂停态），
// 再按空格继续沿路线走。
void advanceTour(int /*value*/) {
    const int now = glutGet(GLUT_ELAPSED_TIME);
    int dt = now - g_app.lastMs;
    g_app.lastMs = now;
    if (dt < 0) {
        dt = 0;
    }
    if (dt > 100) {
        dt = 100;                       // 掉帧时夹紧，避免相机瞬移
    }
    if (g_app.touring && !g_app.state.paused) {
        const float kDurationMs = 24000.0f;
        float t = g_app.state.tourT + static_cast<float>(dt) / kDurationMs;
        if (t > 1.0f) {
            t = 1.0f;
        }
        g_app.state.tourT = t;
        g_app.state.camera = follow(t); // follow 返回的投影参数即统一约定（60° / 4:3 / 1 / 40）
    }
    glutPostRedisplay();
    glutTimerFunc(33, advanceTour, 0);
}

void display() {
    // 每帧：CPU 渲染三维场景为图像，再叠加二维导航小地图，最后整幅像素输出。
    Image frame = render(g_app.scene, g_app.state);
    if (!g_app.preview && !g_app.state.showShadowMap) {
        drawMap(frame, g_app.state);    // M 灯深度图预览时不叠小地图，避免压住深度图
    }

    const int winW = g_app.state.width;
    const int winH = g_app.state.height;

    glViewport(0, 0, winW, winH);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, static_cast<double>(winW), 0.0, static_cast<double>(winH), -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (frame.width > 0 && frame.height > 0 && !frame.pixels.empty()) {
        // 图像左上角为原点：从窗口左上角逐行向下输出（y 方向像素缩放取 -1）。
        glRasterPos2i(0, winH - 1);
        glPixelZoom(1.0f, -1.0f);
        glDrawPixels(frame.width, frame.height, GL_RGB, GL_FLOAT, frame.pixels.data());
        glPixelZoom(1.0f, 1.0f);
    }
    glutSwapBuffers();
}

void keyboard(unsigned char key, int /*x*/, int /*y*/) {
    if (key == 27) {                    // Esc 退出
        std::exit(0);
    }
    const State before = g_app.state;
    if (key >= '4' && key <= '9') {
        g_app.preview = key != '6';
        g_app.state = g_app.preview ? sceneView(key) : preset(0, false);
        g_app.touring = !g_app.preview;
    } else {
        // 退出定点预览时先复位灯位、曝光等，避免带入队友的路线和实验。
        if (g_app.preview && (key == ' ' || key == 'H' || key == 'h' ||
                              key == 13 || key == 10 || (key >= '1' && key <= '3'))) {
            g_app.preview = false;
            g_app.state = preset(0, false);
            g_app.state.paused = (key == ' ');
            g_app.touring = true;
        }
        handleKey(static_cast<int>(key), g_app.state);
    }
    if (key == '1' || key == '2' || key == '3') {
        g_app.touring = false;          // 进入实验模式：相机由 preset 固定，不再自动漫游
    } else if (key == 'H' || key == 'h') {
        g_app.touring = true;           // 回到漫游路线上的 S（handleKey 已置 paused 并看向 P）
    }
    if (sceneInputsChanged(before, g_app.state)) {
        refreshScene();                 // 挡板、灯、墙色或实验切换后按新快照放置 #5～#9
    }
    glutPostRedisplay();
}

#endif

} // namespace

int main(int argc, char **argv) {
    g_app.state = preset(0, false);     // 默认状态：C0，水平看向 -Z
    refreshScene();

#if defined(STREET_HAS_GLUT)
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(g_app.state.width, g_app.state.height);
    glutInitWindowPosition(100, 100);
    glutCreateWindow("Nai Family Street");
    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);
    g_app.lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(33, advanceTour, 0);  // 约 30 fps 推进漫游并重绘
    glutMainLoop();
#else
    (void)argc;
    (void)argv;
    // 未找到课程 GLUT 包时的控制台降级入口：仍执行一次 CPU 渲染链路，便于无 GUI 环境自检。
    Image frame = render(g_app.scene, g_app.state);
    if (!g_app.state.showShadowMap) {
        drawMap(frame, g_app.state);
    }
    std::printf("street: console build (GLUT not found). frame %dx%d, %u meshes\n",
                frame.width, frame.height, static_cast<unsigned>(g_app.scene.meshes.size()));
#endif
    return 0;
}
