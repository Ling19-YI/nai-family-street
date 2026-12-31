// 奶家人街区 —— 程序入口与集成（01 胡智杰）
// 职责：窗口与帧循环、按键转发、把同一场景与状态交给渲染模块。
// OpenGL/GLUT 只做窗口、交互、二维投影与像素输出；三维计算全部在 CPU 模块内完成。
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "street.hpp"
#include "scene/lod.hpp"

#if defined(STREET_HAS_GLUT)
#define GLUT_DISABLE_ATEXIT_HACK
#include <GLUT.H>
#endif

#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using namespace street;

constexpr const char *kWindowTitle = "Nai Family Street";
constexpr const wchar_t *kWindowTitleW = L"Nai Family Street";

V3 add3(const V3 &a, const V3 &b) {
    return V3{a.x + b.x, a.y + b.y, a.z + b.z};
}

V3 sub3(const V3 &a, const V3 &b) {
    return V3{a.x - b.x, a.y - b.y, a.z - b.z};
}

V3 mul3(const V3 &a, float s) {
    return V3{a.x * s, a.y * s, a.z * s};
}

float dot3(const V3 &a, const V3 &b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

V3 cross3(const V3 &a, const V3 &b) {
    return V3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

V3 normalize3(const V3 &v, const V3 &fallback = V3{0.0f, 0.0f, -1.0f}) {
    const float len = std::sqrt(dot3(v, v));
    if (len < 1e-6f) return fallback;
    return mul3(v, 1.0f / len);
}

float clampFloat(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

enum class CameraMode {
    Route,
    Free,
};

// 轨道/飞行混合相机：左键旋转、右键平移、滚轮缩放，WASD/QE 平移视点。
struct FreeCamera {
    static constexpr float kMinDistance = 0.3f;
    static constexpr float kMaxDistance = 80.0f;

    V3 target{0.0f, 1.5f, 0.0f};
    float yaw = 0.0f;
    float pitch = 0.2f;
    float distance = 8.0f;

    bool dragging = false;
    int dragButton = 0;
    int lastX = 0;
    int lastY = 0;

    std::array<bool, 256> keyDown{};
    std::array<bool, 4> arrowDown{};  // 左、右、上、下

    struct TouchPoint {
        bool active = false;
        unsigned int id = 0;
        float x = 0.0f;
        float y = 0.0f;
    };
    std::array<TouchPoint, 2> touch{};
    float pinchDistance = 0.0f;

    void clearInput() {
        keyDown.fill(false);
        arrowDown.fill(false);
        for (TouchPoint &point : touch) point = TouchPoint{};
        pinchDistance = 0.0f;
        dragging = false;
        dragButton = 0;
    }

    V3 eye() const {
        const float cp = std::cos(pitch);
        return V3{
            target.x + distance * cp * std::cos(yaw),
            target.y + distance * std::sin(pitch),
            target.z + distance * cp * std::sin(yaw),
        };
    }

    void capture(const Camera &camera) {
        target = camera.target;
        V3 offset = sub3(camera.position, target);
        distance = clampFloat(std::sqrt(dot3(offset, offset)),
                              kMinDistance, kMaxDistance);
        yaw = std::atan2(offset.z, offset.x);
        pitch = std::asin(clampFloat(offset.y / distance, -1.0f, 1.0f));
    }

    void apply(Camera &camera) const {
        camera.position = eye();
        camera.target = target;
        camera.up = V3{0.0f, 1.0f, 0.0f};
    }

    void orbit(float dx, float dy) {
        constexpr float kRotateSpeed = 0.008f;
        yaw += dx * kRotateSpeed;
        pitch = clampFloat(pitch - dy * kRotateSpeed, -1.45f, 1.45f);
    }

    void pan(float dx, float dy) {
        const V3 e = eye();
        const V3 forward = normalize3(sub3(target, e));
        const V3 right = normalize3(cross3(forward, V3{0.0f, 1.0f, 0.0f}),
                                    V3{1.0f, 0.0f, 0.0f});
        const V3 up = cross3(right, forward);
        const float scale = distance * 0.0016f;
        target = add3(target, add3(mul3(right, -dx * scale),
                                   mul3(up, dy * scale)));
    }

    void zoom(float factor) {
        distance = clampFloat(distance * factor, kMinDistance, kMaxDistance);
    }

    void update(float dt, Camera &camera) {
        dt = clampFloat(dt, 0.0f, 0.1f);

        V3 forward = sub3(target, eye());
        forward.y = 0.0f;
        forward = normalize3(forward, V3{0.0f, 0.0f, -1.0f});
        const V3 right = normalize3(cross3(forward, V3{0.0f, 1.0f, 0.0f}),
                                    V3{1.0f, 0.0f, 0.0f});

#if defined(_WIN32)
        auto physicalKeyDown = [](int virtualKey) {
            return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
        };
        const bool moveForward = physicalKeyDown('W');
        const bool moveBack = physicalKeyDown('S');
        const bool moveRight = physicalKeyDown('D');
        const bool moveLeft = physicalKeyDown('A');
        const bool moveUp = physicalKeyDown('E');
        const bool moveDown = physicalKeyDown('Q');
        const bool turnLeft = physicalKeyDown(VK_LEFT);
        const bool turnRight = physicalKeyDown(VK_RIGHT);
        const bool lookUp = physicalKeyDown(VK_UP);
        const bool lookDown = physicalKeyDown(VK_DOWN);
        const bool zoomIn = physicalKeyDown(VK_OEM_PLUS) || physicalKeyDown(VK_ADD);
        const bool zoomOut = physicalKeyDown(VK_OEM_MINUS) || physicalKeyDown(VK_SUBTRACT);
        const bool fast = physicalKeyDown(VK_SHIFT);
#else
        const bool moveForward = keyDown['w'];
        const bool moveBack = keyDown['s'];
        const bool moveRight = keyDown['d'];
        const bool moveLeft = keyDown['a'];
        const bool moveUp = keyDown['e'];
        const bool moveDown = keyDown['q'];
        const bool turnLeft = arrowDown[0];
        const bool turnRight = arrowDown[1];
        const bool lookUp = arrowDown[2];
        const bool lookDown = arrowDown[3];
        const bool zoomIn = keyDown['='];
        const bool zoomOut = keyDown['-'];
        const bool fast = false;
#endif

        // WASD 只在水平面移动：W/S 沿朝向前进后退，A/D 向左右平移；Q/E 单独控制高度。
        V3 horizontalMove{0.0f, 0.0f, 0.0f};
        if (moveForward) horizontalMove = add3(horizontalMove, forward);
        if (moveBack) horizontalMove = sub3(horizontalMove, forward);
        if (moveRight) horizontalMove = add3(horizontalMove, right);
        if (moveLeft) horizontalMove = sub3(horizontalMove, right);

        const float horizontalLen = std::sqrt(dot3(horizontalMove, horizontalMove));
        const float speed = fast ? 8.0f : 3.2f;
        if (horizontalLen > 1e-6f) {
            target = add3(target, mul3(horizontalMove, speed * dt / horizontalLen));
        }

        float verticalMove = 0.0f;
        if (moveUp) verticalMove += 1.0f;
        if (moveDown) verticalMove -= 1.0f;
        target.y += verticalMove * speed * dt;

        constexpr float kTurnSpeed = 1.8f;
        if (turnLeft) yaw -= kTurnSpeed * dt;
        if (turnRight) yaw += kTurnSpeed * dt;
        if (lookUp) pitch = clampFloat(pitch + kTurnSpeed * dt, -1.45f, 1.45f);
        if (lookDown) pitch = clampFloat(pitch - kTurnSpeed * dt, -1.45f, 1.45f);

        if (zoomIn) zoom(std::exp(-3.0f * dt));
        if (zoomOut) zoom(std::exp(3.0f * dt));

        // 高度只做地面下限，不设置上升上限，方便自由升高俯瞰整条街。
        target.y = std::max(target.y, 0.2f);
        apply(camera);
    }
};

struct App {
    ViewerScene viewer;
    State state;
    int subdivisions = 8;               // 雨棚每个方向的段数（8 -> 128 个三角形）
    bool touring = true;                // 自动沿路线漫游（按 1/2/3 进实验后停止，按 H 回到路线）
    bool preview = false;               // 独立展位检查，不改动自动路线
    int lastMs = 0;                     // 上一帧时刻（glutGet(GLUT_ELAPSED_TIME)）

    CameraMode cameraMode = CameraMode::Route;
    bool manualHold = false;            // V 退出自由相机后停在当前视角
    FreeCamera freeCamera;

    Camera savedCamera{};
    bool savedPaused = false;
    bool savedTouring = true;
    float savedTourT = 0.0f;
};

App g_app;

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
    case '9': // 奶蛙
        s.camera = Camera{{7.6f,1.27f,-4.12f},{8.38f,1.02f,-6.36f}};
        s.light = {6.35f,3.48f,-1.41f}; s.exposure = 1.27f;
        break;
    }
    return s;
}

#if defined(STREET_HAS_GLUT)

constexpr const char *kFreeCameraTitle =
    "Nai Family Street [FREE] L-orbit R-pan wheel-zoom WASD/QE-move C-restore V-hold";
constexpr const char *kHoldCameraTitle =
    "Nai Family Street [HOLD] C-free-look H-return-route";

bool isCameraTakeoverKey(unsigned char key) {
    return key == ' ' || key == 'H' || key == 'h' ||
           key == '1' || key == '2' || key == '3' ||
           key == 13 || key == 10 ||
           (key >= '4' && key <= '9');
}

#ifdef _WIN32
void ensureInputHook(HWND preferredWindow = nullptr);
void setRawTouchEnabled(bool enabled);
#else
void ensureInputHook() {}
void setRawTouchEnabled(bool) {}
#endif

void clearCameraInput() {
    g_app.freeCamera.clearInput();
}

void enterFreeCamera() {
    const Camera originalCamera = g_app.state.camera;
    g_app.savedCamera = originalCamera;
    g_app.freeCamera.capture(originalCamera);
    g_app.savedPaused = g_app.state.paused;
    g_app.savedTouring = g_app.touring;
    g_app.savedTourT = g_app.state.tourT;

    g_app.cameraMode = CameraMode::Free;
    g_app.manualHold = false;
    g_app.state.paused = true;

    // 自由观察时允许贴近展品并拉远看全街；按 C 退出后恢复原实验/路线投影参数。
    g_app.state.camera.nearPlane = 0.05f;
    g_app.state.camera.farPlane = 200.0f;
    clearCameraInput();
#ifdef _WIN32
    ensureInputHook(GetActiveWindow());
    setRawTouchEnabled(true);
#endif

    glutSetWindowTitle(kFreeCameraTitle);
    glutPostRedisplay();
}

void restoreRouteCamera() {
    g_app.cameraMode = CameraMode::Route;
    g_app.manualHold = false;

    g_app.state.camera = g_app.savedCamera;
    g_app.state.paused = g_app.savedPaused;
    g_app.state.tourT = g_app.savedTourT;
    g_app.touring = g_app.savedTouring;
    clearCameraInput();
    setRawTouchEnabled(false);

    glutSetWindowTitle(kWindowTitle);
    glutPostRedisplay();
}

void keepCurrentCamera() {
    g_app.cameraMode = CameraMode::Route;
    g_app.manualHold = true;
    g_app.state.paused = true;
    g_app.touring = false;
    clearCameraInput();
    setRawTouchEnabled(false);

    glutSetWindowTitle(kHoldCameraTitle);
    glutPostRedisplay();
}

void drawHudLine(float x, float y, const char *text) {
    glColor3f(0.0f, 0.0f, 0.0f);
    glRasterPos2f(x + 1.0f, y - 1.0f);
    for (const char *p = text; *p != '\0'; ++p) {
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, static_cast<int>(*p));
    }

    glColor3f(1.0f, 0.92f, 0.35f);
    glRasterPos2f(x, y);
    for (const char *p = text; *p != '\0'; ++p) {
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, static_cast<int>(*p));
    }
}

void drawCameraHud() {
    if (g_app.cameraMode == CameraMode::Free) {
        drawHudLine(12.0f, static_cast<float>(g_app.state.height - 18),
                    "FREE: L/1-finger orbit | R/2-finger pan | wheel/pinch zoom");
        drawHudLine(12.0f, static_cast<float>(g_app.state.height - 34),
                    "WASD move | Q/E down/up | Shift fast | arrows/+/- backup");
        drawHudLine(12.0f, static_cast<float>(g_app.state.height - 50),
                    "C restore route | V keep view | H/1-9 exit to preset");
    } else if (g_app.manualHold) {
        drawHudLine(12.0f, static_cast<float>(g_app.state.height - 18),
                    "MANUAL VIEW PAUSED: C free look | H return to route");
    }
}

void mouseButton(int button, int state, int x, int y) {
    if (g_app.cameraMode != CameraMode::Free) return;

    if (state == GLUT_DOWN) {
        g_app.freeCamera.dragging = true;
        g_app.freeCamera.lastX = x;
        g_app.freeCamera.lastY = y;
        if (button == GLUT_LEFT_BUTTON) {
            g_app.freeCamera.dragButton = 1;
        } else if (button == GLUT_RIGHT_BUTTON || button == GLUT_MIDDLE_BUTTON) {
            g_app.freeCamera.dragButton = 2;
        }
    } else if (state == GLUT_UP) {
        g_app.freeCamera.dragging = false;
        g_app.freeCamera.dragButton = 0;
    }
    glutPostRedisplay();
}

void mouseMotion(int x, int y) {
    if (g_app.cameraMode != CameraMode::Free || !g_app.freeCamera.dragging) return;

    const int dx = x - g_app.freeCamera.lastX;
    const int dy = y - g_app.freeCamera.lastY;
    g_app.freeCamera.lastX = x;
    g_app.freeCamera.lastY = y;

    if (g_app.freeCamera.dragButton == 1) {
        g_app.freeCamera.orbit(static_cast<float>(dx), static_cast<float>(dy));
    } else if (g_app.freeCamera.dragButton == 2) {
        g_app.freeCamera.pan(static_cast<float>(dx), static_cast<float>(dy));
    }
    g_app.freeCamera.apply(g_app.state.camera);
    glutPostRedisplay();
}

#ifdef _WIN32
WNDPROC g_previousWndProc = nullptr;
HWND g_inputHookedWnd = nullptr;

int findTouchPoint(unsigned int id) {
    for (int i = 0; i < 2; ++i) {
        const auto &point = g_app.freeCamera.touch[i];
        if (point.active && point.id == id) return i;
    }
    return -1;
}

int allocTouchPoint() {
    for (int i = 0; i < 2; ++i) {
        if (!g_app.freeCamera.touch[i].active) return i;
    }
    return -1;
}

float touchDistance(float x0, float y0, float x1, float y1) {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    return std::sqrt(dx * dx + dy * dy);
}

void beginTwoFingerGestureIfReady() {
    const auto &p0 = g_app.freeCamera.touch[0];
    const auto &p1 = g_app.freeCamera.touch[1];
    if (p0.active && p1.active) {
        g_app.freeCamera.pinchDistance = touchDistance(p0.x, p0.y, p1.x, p1.y);
    }
}

// 用一个接触点的新坐标更新轨道相机：单指旋转，双指平移并捏合缩放。
void updateTouchPointMotion(int slot, float newX, float newY) {
    auto &current = g_app.freeCamera.touch[slot];

    int activeCount = 0;
    int otherSlot = -1;
    for (int i = 0; i < 2; ++i) {
        if (g_app.freeCamera.touch[i].active) {
            ++activeCount;
            if (i != slot) otherSlot = i;
        }
    }

    if (activeCount == 1) {
        g_app.freeCamera.orbit(newX - current.x, newY - current.y);
    } else if (activeCount >= 2 && otherSlot >= 0) {
        const auto &other = g_app.freeCamera.touch[otherSlot];
        const float oldMidX = (current.x + other.x) * 0.5f;
        const float oldMidY = (current.y + other.y) * 0.5f;
        const float oldDistance =
            touchDistance(current.x, current.y, other.x, other.y);

        const float newMidX = (newX + other.x) * 0.5f;
        const float newMidY = (newY + other.y) * 0.5f;
        const float newDistance =
            touchDistance(newX, newY, other.x, other.y);

        g_app.freeCamera.pan(newMidX - oldMidX, newMidY - oldMidY);
        if (oldDistance > 1.0f && newDistance > 1.0f) {
            g_app.freeCamera.zoom(oldDistance / newDistance);
        }
        g_app.freeCamera.pinchDistance = newDistance;
    }

    current.x = newX;
    current.y = newY;
    g_app.freeCamera.apply(g_app.state.camera);
    glutPostRedisplay();
}

// 新版 Windows Pointer 栈：部分触屏/高精度触控设备会发送 WM_POINTER*。
bool handlePointerMessage(HWND hwnd, UINT message, WPARAM wParam) {
    if (g_app.cameraMode != CameraMode::Free) return false;

    const UINT pointerId = GET_POINTERID_WPARAM(wParam);
    POINTER_INPUT_TYPE pointerType = PT_POINTER;
    if (!GetPointerType(pointerId, &pointerType) || pointerType != PT_TOUCH) {
        return false;
    }

    if (message == WM_POINTERDOWN) {
        POINTER_INFO info{};
        if (!GetPointerInfo(pointerId, &info)) return false;

        const int slot = allocTouchPoint();
        if (slot < 0) return false;

        POINT clientPoint = info.ptPixelLocation;
        ScreenToClient(hwnd, &clientPoint);
        auto &point = g_app.freeCamera.touch[slot];
        point.active = true;
        point.id = pointerId;
        point.x = static_cast<float>(clientPoint.x);
        point.y = static_cast<float>(clientPoint.y);
        beginTwoFingerGestureIfReady();
        return true;
    }

    if (message == WM_POINTERUPDATE) {
        const int slot = findTouchPoint(pointerId);
        if (slot < 0) return false;

        POINTER_INFO info{};
        if (!GetPointerInfo(pointerId, &info)) return false;

        POINT clientPoint = info.ptPixelLocation;
        ScreenToClient(hwnd, &clientPoint);
        updateTouchPointMotion(
            slot,
            static_cast<float>(clientPoint.x),
            static_cast<float>(clientPoint.y));
        return true;
    }

    if (message == WM_POINTERUP || message == WM_POINTERCAPTURECHANGED) {
        const int slot = findTouchPoint(pointerId);
        if (slot >= 0) g_app.freeCamera.touch[slot] = FreeCamera::TouchPoint{};
        g_app.freeCamera.pinchDistance = 0.0f;
        return true;
    }

    return false;
}

// Windows 7 传统多点触控栈：必须先 RegisterTouchWindow，才能收到 WM_TOUCH。
bool handleTouchMessage(HWND hwnd, WPARAM wParam, LPARAM lParam) {
    if (g_app.cameraMode != CameraMode::Free) return false;

    const UINT inputCount = LOWORD(wParam);
    if (inputCount == 0) return false;

    std::vector<TOUCHINPUT> inputs(inputCount);
    const BOOL ok = GetTouchInputInfo(
        reinterpret_cast<HTOUCHINPUT>(lParam),
        inputCount,
        inputs.data(),
        static_cast<int>(sizeof(TOUCHINPUT)));
    if (!ok) return false;

    for (const TOUCHINPUT &input : inputs) {
        POINT clientPoint{
            TOUCH_COORD_TO_PIXEL(input.x),
            TOUCH_COORD_TO_PIXEL(input.y),
        };
        ScreenToClient(hwnd, &clientPoint);
        const float x = static_cast<float>(clientPoint.x);
        const float y = static_cast<float>(clientPoint.y);

        if (input.dwFlags & TOUCHEVENTF_DOWN) {
            int slot = findTouchPoint(input.dwID);
            if (slot < 0) slot = allocTouchPoint();
            if (slot >= 0) {
                auto &point = g_app.freeCamera.touch[slot];
                point.active = true;
                point.id = input.dwID;
                point.x = x;
                point.y = y;
                beginTwoFingerGestureIfReady();
            }
        } else if (input.dwFlags & TOUCHEVENTF_MOVE) {
            const int slot = findTouchPoint(input.dwID);
            if (slot >= 0) updateTouchPointMotion(slot, x, y);
        }

        if (input.dwFlags & TOUCHEVENTF_UP) {
            const int slot = findTouchPoint(input.dwID);
            if (slot >= 0) g_app.freeCamera.touch[slot] = FreeCamera::TouchPoint{};
            g_app.freeCamera.pinchDistance = 0.0f;
        }
    }

    CloseTouchInputHandle(reinterpret_cast<HTOUCHINPUT>(lParam));
    return true;
}

// 若 WM_TOUCH 注册失败，仍直接解释系统手势，避免兼容层把拖动转成滚轮缩放。
bool handleGestureMessage(HWND hwnd, LPARAM lParam) {
    if (g_app.cameraMode != CameraMode::Free) return false;

    GESTUREINFO gesture{};
    gesture.cbSize = sizeof(GESTUREINFO);
    if (!GetGestureInfo(reinterpret_cast<HGESTUREINFO>(lParam), &gesture)) {
        return false;
    }

    POINT clientPoint{gesture.ptsLocation.x, gesture.ptsLocation.y};
    ScreenToClient(hwnd, &clientPoint);
    const float x = static_cast<float>(clientPoint.x);
    const float y = static_cast<float>(clientPoint.y);

    if (gesture.dwID == GID_PAN) {
        auto &panPoint = g_app.freeCamera.touch[0];
        if ((gesture.dwFlags & GF_BEGIN) || !panPoint.active) {
            g_app.freeCamera.clearInput();
            panPoint.active = true;
            panPoint.id = 0;
            panPoint.x = x;
            panPoint.y = y;
        } else {
            g_app.freeCamera.orbit(x - panPoint.x, y - panPoint.y);
            panPoint.x = x;
            panPoint.y = y;
            g_app.freeCamera.apply(g_app.state.camera);
            glutPostRedisplay();
        }
        return true;
    }

    if (gesture.dwID == GID_ZOOM) {
        const float distance = static_cast<float>(gesture.ullArguments);
        if ((gesture.dwFlags & GF_BEGIN) ||
            g_app.freeCamera.pinchDistance <= 1.0f) {
            g_app.freeCamera.pinchDistance = distance;
        } else if (distance > 1.0f) {
            g_app.freeCamera.zoom(g_app.freeCamera.pinchDistance / distance);
            g_app.freeCamera.pinchDistance = distance;
            g_app.freeCamera.apply(g_app.state.camera);
            glutPostRedisplay();
        }
        return true;
    }

    return false;
}

LRESULT CALLBACK freeCameraWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
#ifdef _WIN32
    const bool isToggleKeyDown =
        message == WM_KEYDOWN || message == WM_IME_KEYDOWN;

    if (isToggleKeyDown && (wParam == 'C' || wParam == 'V')) {
        // bit 30=1 表示长按自动重复；一次物理按下只切换一次。
        const bool autoRepeat = (lParam & (1LL << 30)) != 0;
        if (!autoRepeat) {
            if (wParam == 'C') {
                if (g_app.cameraMode == CameraMode::Free) restoreRouteCamera();
                else enterFreeCamera();
            } else {
                if (g_app.cameraMode == CameraMode::Free) keepCurrentCamera();
                else enterFreeCamera();
            }
        }
        return 0;
    }

    // C/V 已在 WM_KEYDOWN 处理；吞掉 TranslateMessage 随后产生的字符消息，避免 GLUT 再切换一次。
    if (message == WM_CHAR &&
        (wParam == 'c' || wParam == 'C' || wParam == 'v' || wParam == 'V')) {
        return 0;
    }
#endif

    if (g_app.cameraMode == CameraMode::Free) {
        if (message == WM_MOUSEWHEEL || message == WM_POINTERWHEEL) {
            const short wheelDelta = static_cast<short>(HIWORD(wParam));
            if (wheelDelta != 0) {
                const float factor =
                    std::pow(1.1f, -static_cast<float>(wheelDelta) / WHEEL_DELTA);
                g_app.freeCamera.zoom(factor);
                g_app.freeCamera.apply(g_app.state.camera);
                glutPostRedisplay();
            }
            return 0;
        }

        if (message == WM_POINTERDOWN || message == WM_POINTERUPDATE ||
            message == WM_POINTERUP || message == WM_POINTERCAPTURECHANGED) {
            if (handlePointerMessage(hwnd, message, wParam)) return 0;
        }

        if (message == WM_TOUCH) {
            if (handleTouchMessage(hwnd, wParam, lParam)) return 0;
        }

        if (message == WM_GESTURE) {
            if (handleGestureMessage(hwnd, lParam)) {
                CloseGestureInfoHandle(reinterpret_cast<HGESTUREINFO>(lParam));
                return 0;
            }
        }
    }

    return CallWindowProcW(g_previousWndProc, hwnd, message, wParam, lParam);
}

void ensureInputHook(HWND preferredWindow) {
    HWND hwnd = IsWindow(preferredWindow) ? preferredWindow : nullptr;
    if (hwnd == nullptr) hwnd = GetForegroundWindow();
    if (!IsWindow(hwnd)) hwnd = FindWindowW(kWindowTitleW, nullptr);
    if (!IsWindow(hwnd) || hwnd == g_inputHookedWnd) return;

    const LONG_PTR previous = SetWindowLongPtrW(
        hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&freeCameraWndProc));
    if (previous != 0) {
        g_previousWndProc = reinterpret_cast<WNDPROC>(previous);
        g_inputHookedWnd = hwnd;
    }
}

void setRawTouchEnabled(bool enabled) {
    if (!IsWindow(g_inputHookedWnd)) return;

    if (enabled) {
        RegisterTouchWindow(g_inputHookedWnd, TWF_WANTPALM);
    } else {
        UnregisterTouchWindow(g_inputHookedWnd);
    }
    g_app.freeCamera.clearInput();
}

void installMouseWheelHook() {
    ensureInputHook(FindWindowW(kWindowTitleW, nullptr));
}
#else
void ensureInputHook() {}
void setRawTouchEnabled(bool) {}
void installMouseWheelHook() {}
#endif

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
    if (g_app.cameraMode == CameraMode::Free) {
        const Camera previous = g_app.state.camera;
        g_app.freeCamera.update(static_cast<float>(dt) / 1000.0f, g_app.state.camera);
        auto changed = [](V3 a,V3 b){return a.x!=b.x || a.y!=b.y || a.z!=b.z;};
        if (changed(previous.position,g_app.state.camera.position) ||
            changed(previous.target,g_app.state.camera.target)) glutPostRedisplay();
    } else if (g_app.touring && !g_app.state.paused && dt>0 && g_app.state.tourT<1.f) {
        const float kDurationMs = 24000.0f;
        float t = g_app.state.tourT + static_cast<float>(dt) / kDurationMs;
        if (t > 1.0f) {
            t = 1.0f;
        }
        g_app.state.tourT = t;
        g_app.state.camera = follow(t); // follow 返回的投影参数即统一约定（60° / 4:3 / 1 / 40）
        glutPostRedisplay();
    }
    glutTimerFunc(33, advanceTour, 0);
}

void display() {
    // 每帧：CPU 渲染三维场景为图像，再叠加二维导航小地图，最后整幅像素输出。
    const Scene& scene = g_app.viewer.prepare(g_app.state, g_app.subdivisions);
    Image frame = render(scene, g_app.state);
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

    drawCameraHud();
    if (g_app.subdivisions != 8 && !g_app.state.experiment && !g_app.state.showShadowMap) {
        char text[80];
        const int n = g_app.subdivisions;
        std::snprintf(text,sizeof(text),"B  Bezier canopy   %d x %d   %d triangles",n,n,2*n*n);
        drawHudLine(12.f,14.f,text);
    }
    glutSwapBuffers();
}

void keyboard(unsigned char key, int /*x*/, int /*y*/) {
    if (key == 27) {                    // Esc 退出
        std::exit(0);
    }

    if (g_app.cameraMode == CameraMode::Free) {
        if (key == 'c' || key == 'C') {
            restoreRouteCamera();
            return;
        }
        if (key == 'v' || key == 'V') {
            keepCurrentCamera();
            return;
        }

        if (isCameraTakeoverKey(key) || (key >= '4' && key <= '9')) {
            restoreRouteCamera();
        } else {
            const unsigned char movementKey =
                static_cast<unsigned char>(std::tolower(key));
            if (movementKey == 'w' || movementKey == 'a' ||
                movementKey == 's' || movementKey == 'd' ||
                movementKey == 'q' || movementKey == 'e') {
                // 移动键由 advanceTour 每帧通过 GetAsyncKeyState 查询，这里不转发给实验快捷键。
                return;
            }
        }
    } else if (key == 'c' || key == 'C' || key == 'v' || key == 'V') {
        // 正常 Win32 窗口过程会先过滤自动重复；这里仅保留无窗口子类时的兜底入口。
        enterFreeCamera();
        return;
    }

    if (key == 'b' || key == 'B') {
        if (!g_app.state.experiment && !g_app.state.showShadowMap) {
            g_app.subdivisions = g_app.subdivisions == 16 ? 2 : g_app.subdivisions * 2;
            glutPostRedisplay();
        }
        return;
    }
    if (key >= '4' && key <= '9') {
        g_app.preview = key != '6';
        g_app.manualHold = false;
        g_app.state = g_app.preview ? sceneView(key) : preset(0, false);
        g_app.touring = !g_app.preview;
    } else {
        // 退出定点预览时先复位灯位、曝光等，避免带入队友的路线和实验。
        if (g_app.preview && (key == ' ' || key == 'H' || key == 'h' ||
                              key == 13 || key == 10 || (key >= '1' && key <= '3'))) {
            g_app.preview = false;
            g_app.manualHold = false;
            g_app.state = preset(0, false);
            g_app.state.paused = (key == ' ');
            g_app.touring = true;
        }
        handleKey(static_cast<int>(key), g_app.state);
    }
    if (key == '1' || key == '2' || key == '3') {
        g_app.touring = false;          // 进入实验模式：相机由 preset 固定，不再自动漫游
        g_app.manualHold = false;
    } else if (key == 'H' || key == 'h') {
        g_app.touring = true;           // 回到漫游路线上的 S（handleKey 已置 paused 并看向 P）
        g_app.manualHold = false;
    }
    glutPostRedisplay();
}

#endif

} // namespace

int main(int argc, char **argv) {
    g_app.state = preset(0, false);     // 默认状态：C0，水平看向 -Z


#if defined(STREET_HAS_GLUT)
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(g_app.state.width, g_app.state.height);
    glutInitWindowPosition(100, 100);
    glutCreateWindow(kWindowTitle);
    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);
    glutMouseFunc(mouseButton);
    glutMotionFunc(mouseMotion);
    installMouseWheelHook();
    g_app.lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(33, advanceTour, 0);  // 轮询输入，只在画面变化时请求重绘
    glutMainLoop();
#else
    (void)argc;
    (void)argv;
    // 未找到课程 GLUT 包时的控制台降级入口：仍执行一次 CPU 渲染链路，便于无 GUI 环境自检。
    const Scene& scene = g_app.viewer.prepare(g_app.state, g_app.subdivisions);
    Image frame = render(scene, g_app.state);
    if (!g_app.state.showShadowMap) {
        drawMap(frame, g_app.state);
    }
    std::printf("street: console build (GLUT not found). frame %dx%d, %u meshes\n",
                frame.width, frame.height, static_cast<unsigned>(scene.meshes.size()));
#endif
    return 0;
}
