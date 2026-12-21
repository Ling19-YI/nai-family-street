# 奶家人街区（nai_street）

计算机图形学 PBL：迷你三维展厅。从南口条纹招牌出发，沿步行街走到广场，在 S 停驻看路灯下的砖面，
再绕过西侧橱窗依次参观 #1 奶龙、#2 奶蛋、#3 奶娃，三座展台共用 #4 双三次 Bézier 波浪雨棚。

**当前状态：工程骨架**。“工程骨架可编译，预设算例和接口链接检查已通过。4 个函数已有基础实现，
17 个为待实现接口。模型、纹理、交互渲染和实测证据仍需开发。”

## 目录结构

```
street/                         仓库根目录
├── CMakeLists.txt              构建主程序与两项测试（胡智杰维护）
├── README.md                   编译、运行、分支与实验约定
├── .gitignore
├── include/
│   └── street.hpp              公共类型与 21 个函数声明（胡智杰维护）
├── src/
│   ├── main.cpp                程序入口与集成               胡智杰
│   ├── scene/scene.cpp         场景与资源                   胡智杰
│   ├── pipeline/pipeline.cpp   变换、裁剪与背面剔除         何朗熙
│   ├── raster/raster.cpp       光栅化、消隐与纹理           胡梓悦
│   ├── tour/tour.cpp           漫游、导航与按键             陈方卓
│   ├── light/light.cpp         光照、阴影与三种着色         任颖
│   └── trace/trace.cpp         光追、一次回弹与记录         黄邵辉
├── assets/
│   ├── models/                 待放入奶龙、奶蛋、奶娃 OBJ（当前仅占位文件）
│   └── textures/               待放入砖面与条纹纹理（当前仅占位文件）
├── tests/
│   ├── checks.cpp              预设与计算算例
│   └── interfaces.cpp          检查 21 个函数能否全部链接
└── records/
    ├── exp1/report.md          何朗熙主笔，胡梓悦复核
    ├── exp2/report.md          任颖主笔，陈方卓复核
    └── exp3/report.md          黄邵辉主笔，胡智杰复核
```

## 构建与运行

要求：CMake ≥ 3.20、支持 C++17 的编译器。本机为 Visual Studio 2026（`D:\VS`，工具集 v145）；
课程 GLUT 包在 `D:\编程实践环境\OpenGL`（**只有 32 位库**，所以 Windows 上必须按 **Win32** 平台配置才能出窗口）。

```bash
cmake -S . -B build -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

- `-A Win32` 不能省：本机默认生成器是 Visual Studio 18 2026（x64），CMakeLists 在 64 位目标下会自动跳过
  32 位 GLUT，`street.exe` 编译成**控制台降级入口**（仍跑一遍 CPU 渲染链路并打印帧尺寸，两项测试照常通过）。
- 本机 `cmake` 不在 PATH 时，用 `D:\VS\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`
  代替上面的 `cmake`（`ctest.exe` 同目录）。
- Visual Studio 多配置生成器下，程序在 `build\Debug\street.exe`（32 位，依赖同目录的 `GLUT.DLL` / `GLUT32.DLL`）；
  单配置生成器在 `build\street`。
- 构建后 `GLUT.DLL`、`GLUT32.DLL` 会自动复制到 exe 同目录；**不要**把 `OPENGL.DLL` / `GLU.DLL` 拷过去。
- 换机器没有课程 GLUT 包时：`cmake -S . -B build -A Win32 -DSTREET_GLUT_ROOT=<路径>`；
  完全没有 GLUT 时传 `-DSTREET_GLUT_ROOT=`，程序编译为控制台降级入口。
- 源码统一 UTF-8（MSVC 编译选项已加 `/utf-8`），不要转成 GBK / UTF-16。

验收命令（复核人重新克隆后独立执行）：

```bash
git clone <仓库地址> street && cd street
cmake -S . -B build -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## 当前接口进度

| 模块 | 文件 | 负责人 | 函数 | 状态 |
|---|---|---|---|---|
| scene | `src/scene/scene.cpp` | 胡智杰 | `loadObj` `canopy` `buildScene` | 待写 |
| pipeline | `src/pipeline/pipeline.cpp` | 何朗熙 | `transform` `clipCull` `cutNear` | 待写 |
| raster | `src/raster/raster.cpp` | 胡梓悦 | `recoverUV`（已有） `sampleTexture` `rasterize` | 1 已有 / 2 待写 |
| tour | `src/tour/tour.cpp` | 陈方卓 | `preset`（已有） `follow` `drawMap` `handleKey` | 1 已有 / 3 待写 |
| light | `src/light/light.cpp` | 任颖 | `inShadow`（已有） `shadowMap` `direct` `render` | 1 已有 / 3 待写 |
| trace | `src/trace/trace.cpp` | 黄邵辉 | `nearest` `oneBounce` `trace` `logRow`（已有） | 1 已有 / 3 待写 |

合计 21 个函数：已有 4 个，待写 17 个。每个待写函数在源码里有 `TODO(姓名)` 注释，写明输入、输出和自测标准；
头文件 `include/street.hpp` 的注释是接口契约，单位和坐标约定以它为准。

## 统一约定

- 米制右手坐标系，Y 向上；东 +X，北 -Z。颜色一律线性 RGB；深度为沿视轴的正向距离。
- 图像 / 深度图以左上角为原点、行主序。主视图 640×480，宽高比 4:3；垂直视角 60°，近远面 1 / 40。
- 数据流：`State/Camera`（陈方卓）→ `Scene/Mesh`（胡智杰）→ `Tri/Fragment`（何朗熙 → 胡梓悦 → 任颖）→
  `Image/DepthMap`（任颖、黄邵辉 → 主程序）。
- 三维计算全部在 CPU 模块内完成；OpenGL/GLUT 只负责窗口、键盘、二维投影与像素输出。
- 对象编号固定：#1 奶龙、#2 奶蛋、#3 奶娃、#4 雨棚、#5 砖纹广场、#6 挡板、#7 路灯、#8 条纹招牌、#9 反光墙。

## 按键（现场演示）

| 键 | 作用 |
|---|---|
| `1` `2` `3` | 复位到实验一 / 二 / 三的改前态 |
| `Enter` | 切换当前实验的改前 / 改后态 |
| `F` | 切换着色模式 Flat → Gouraud → Phong |
| `M` | 显示 / 隐藏灯深度图 |
| `T` | 开 / 关一次漫反射回弹 |
| `空格` | 暂停 / 继续漫游 |
| `H` | 回到 S=(0,1.5,4) 并看向 P=(0,0,0) |
| `Esc` | 退出 |

按键统一由 `handleKey`（陈方卓）处理；`main.cpp` 监听后转发并调用 `glutPostRedisplay`，
挡板 / 灯 / 墙色或实验变化时重新 `buildScene`。

## 三个实验

| 实验 | 内容 | 主笔 / 复核 | 关键预测（运行前） |
|---|---|---|---|
| ① 几何与纹理 | 相机 C0=(0,1.5,8) → C1=(0,1.5,7) 看 #8 招牌上沿，记录 A、D、I 的位置和 UV | 何朗熙 / 胡梓悦；胡智杰对接 | A 被近平面裁掉；I 在 Z=6、t=0.5、UV=(0.5,0)；透视校正后交点处条纹连续 |
| ② 可见性与阴影 | 固定 S=(0,1.5,4)、L=(3,4,0)，挡板 B=(1.5,2,0) → B′=(2.7,2,0) | 任颖 / 陈方卓；胡梓悦对接 | P 始终可见，相机深度约 4.27；灯深度 5；阴影图中心 2.5 → 5；P 由暗转亮 |
| ③ 一次漫反射回弹 | 沿用 S、L、B′，反光墙 #9 反射率红 (0.8,0.1,0.1) → 蓝 (0.1,0.1,0.8) | 黄邵辉 / 胡智杰；任颖对接 | P 直射不变；间接光红减蓝增；追迹 L → Q=(-2,1,-0.7) → P → S |

每项实验按 `records/expN/report.md` 模板：先写输入和预测，再存同范围截图、对象与像素坐标、关键日志和实测值；
若不符，定位首个偏差量并注明文件、函数、行号和修改内容，复跑后附新结果。日志用 `logRow` 追加为 CSV。

## 分支与协作

- `main` 只由胡智杰合并；组员从最新 `main` 建分支开发：
  `feat/scene`（胡智杰）、`feat/pipeline`（何朗熙）、`feat/raster`（胡梓悦）、
  `feat/tour`（陈方卓）、`feat/light`（任颖）、`feat/trace`（黄邵辉）。
- 标准流程（以 pipeline 为例）：

  ```bash
  git switch main && git pull --ff-only
  git switch -c feat/pipeline
  cmake -S . -B build -A Win32 && cmake --build build --config Debug
  ctest --test-dir build -C Debug --output-on-failure
  git add src/pipeline tests
  git commit -m "完成近平面裁剪并验证交点属性"
  git push -u origin feat/pipeline
  ```

- 合并请求写明：修改文件、复跑步骤、预期与实测结果。联调人复跑通过后由胡智杰合并，
  之后大家同步最新 `main` 再继续。
- **接口变更约定**：改 `include/street.hpp` 前，先在群里约定字段名、单位和样例，改动由调用方与实现方共同复核；
  不允许某个分支私自改公共头。
- 提交前确认作者身份正确（`git var GIT_AUTHOR_IDENT`）。

### 联调顺序

| 阶段 | 负责人与任务 | 进入下一阶段的条件 |
|---|---|---|
| 开题前 | 全组核对草图、对象编号与分工；胡智杰确认公共接口，三位主笔补齐预测 | 提交计划书；每人能指出自己负责的文件、输入和输出 |
| 第一轮 场景与管线 | 胡智杰给出占位几何；何朗熙、胡梓悦跑通招牌；陈方卓接入口路线 | 能沿 C0 → C1 行进，采集交点与纹理数据，复跑实验一 |
| 第二轮 交互与阴影 | 任颖接入灯深度图；陈方卓接入挡板控制；胡智杰换入三件展品和雨棚 | 在 S 切换三种着色，确认 P 的可见性与阴影变化，复跑实验二 |
| 第三轮 光追与交付 | 黄邵辉读取同一帧；各主笔归档；复核人重新克隆仓库独立编译运行 | 复跑实验三；三份记录与图片、日志、运行说明对应同一提交 |

## 验收自查

- 小组程序 30 分、验证与复现 20 分：提交含负责人标注的源码、资源、编译运行说明和三份记录，由非作者复跑。
- 个人小考 20 分、抽问 30 分：每人独立解释本模块的输入输出、排查错因，验收前练习关闭 AI 重写关键函数。
