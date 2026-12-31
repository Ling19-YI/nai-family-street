# 奶家人街区（nai_street）

计算机图形学 PBL 迷你三维展厅。南侧街道设有公交车、候车亭和行道树。
三个展位分别在茶室门口、北侧雨棚下和东侧荷塘。按 **7、8、9** 逐一查看，按 **6** 回到原漫游起点。
自动路线已按新场景重排：起点在南岸马路对面（斑马线前），隔街正对茶室门口的小奶娃并带出整条街口；过斑马线进街口后经过雨棚下的奶蛋，再从东侧书店西墙外北上，在荷塘岸边看奶蛙收尾。小地图范围同步向南扩到马路一线。

**当前状态：全部 21 / 21 个函数已完成并合并**。scene 3 个（`loadObj` / `canopy` / `buildScene`）、
tour 4 个（`preset` / `follow` / `drawMap` / `handleKey`）、pipeline 3 个（`transform` / `clipCull` / `cutNear`）、
raster 3 个（`recoverUV` / `sampleTexture` / `rasterize`）、trace 4 个（`nearest` / `oneBounce` / `trace` / `logRow`）
与 light 4 个（`inShadow` / `shadowMap` / `direct` / `render`）全部实现；
三件展品 OBJ（含小奶娃重建版，详见 `assets/models/NOTICE.md`）与砖面、条纹、标牌纹理已入库；
`main.cpp` 已接入 33 ms 定时漫游推进与按键转发，`render()` 已串起光源遍、相机遍、Flat/Gouraud/Phong 着色与灯深度图预览
（按 `M` 时不再叠加小地图，避免压住深度图）。`trace()` 已能出非黑图，实验三预测由 checks 断言。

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
│   ├── scene/street.inl        街区与展台几何               胡智杰
│   ├── pipeline/pipeline.cpp   变换、裁剪与背面剔除         何朗熙
│   ├── raster/raster.cpp       光栅化、消隐与纹理           胡梓悦
│   ├── tour/tour.cpp           漫游、导航与按键             陈方卓
│   ├── light/light.cpp         光照、阴影与三种着色         任颖
│   └── trace/trace.cpp         光追、一次回弹与记录         黄邵辉
├── assets/
│   ├── models/                 展品 OBJ+MTL+PPM：little(#1) / naidan(#2) / naiwa(#3) + NOTICE.md
│   └── textures/               线性 RGB PPM：brick.ppm(#5 砖面) / stripe.ppm(#8 条纹) / signs.ppm(#15 标牌)
├── tools/
│   ├── gen_textures.py         两张程序纹理生成器（brick / stripe）
│   └── glb_to_obj.py           Naiwa Hub GLB → 单材质 OBJ/PPM + 顶点聚类减面工具
├── tests/
│   ├── checks.cpp              预设、计算算例与 scene 自测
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
git clone https://github.com/Ling19-YI/nai-family-street.git street && cd street
cmake -S . -B build -A Win32
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## 当前接口进度

| 模块 | 文件 | 负责人 | 函数 | 状态 |
|---|---|---|---|---|
| scene | `src/scene/scene.cpp` | 胡智杰 | `loadObj`（已有） `canopy`（已有） `buildScene`（已有） | 3 已有 / 0 待写 |
| pipeline | `src/pipeline/pipeline.cpp` | 何朗熙 | `transform`（已有） `clipCull`（已有） `cutNear`（已有） | 3 已有 / 0 待写 |
| raster | `src/raster/raster.cpp` | 胡梓悦 | `recoverUV`（已有） `sampleTexture`（已有） `rasterize`（已有） | 3 已有 / 0 待写 |
| tour | `src/tour/tour.cpp` | 陈方卓 | `preset`（已有） `follow`（已有） `drawMap`（已有） `handleKey`（已有） | 4 已有 / 0 待写 |
| light | `src/light/light.cpp` | 任颖 | `inShadow`（已有） `shadowMap`（已有） `direct`（已有） `render`（已有） | 4 已有 / 0 待写 |
| trace | `src/trace/trace.cpp` | 黄邵辉 | `nearest`（已有） `oneBounce`（已有） `trace`（已有） `logRow`（已有） | 4 已有 / 0 待写 |

合计 21 个函数：**21 个全部已有实现，0 待写**。
每个待写函数在源码里有 `TODO(姓名)` 注释，写明输入、输出和自测标准；
头文件 `include/street.hpp` 的注释是接口契约，单位和坐标约定以它为准。

## 统一约定

- 米制右手坐标系，Y 向上；东 +X，北 -Z。颜色一律线性 RGB；深度为沿视轴的正向距离。
- 图像 / 深度图以左上角为原点、行主序。主视图 640×480，宽高比 4:3；垂直视角 60°，近远面 1 / 40。
- 数据流：`State/Camera`（陈方卓）→ `Scene/Mesh`（胡智杰）→ `Tri/Fragment`（何朗熙 → 胡梓悦 → 任颖）→
  `Image/DepthMap`（任颖、黄邵辉 → 主程序）。
- 三维计算全部在 CPU 模块内完成；OpenGL/GLUT 只负责窗口、键盘、二维投影与像素输出。
- 对象编号固定：#1 小奶娃、#2 奶蛋、#3 奶蛙、#4 雨棚、#5 砖纹地面、#6 挡板、#7 路灯、#8 条纹招牌、#9 反光墙；
  另有巷子建筑群 #10 西侧店铺、#11 东侧店铺、#12 北端茶楼、#13 坡屋顶、#14 木门木窗梁柱、#15 街景与展台
  （墙面与木构按编号稳定，不随实验变化）。
- **pipeline → raster 的裁剪空间约定**（何朗熙实现，胡梓悦 / 任颖 / 黄邵辉对接）：
  - `transform` 写入的 `clip = (x, y, z, w)` 中，`w` 是沿视轴正向深度（米）；
    `(x/w, y/w) ∈ [-1,1]²` 为 NDC（x 向右、y 向上）；`z/w ∈ [-1,1]`（近 −1、远 +1）。
  - `clipCull` 的输入 / 输出顶点 `clip` 都是**透视除法前**的齐次坐标；输出已做六面裁剪
    （`-w ≤ x,y,z ≤ w`）与背面剔除（NDC 中逆时针为正面，与场景"几何法线 = (p1−p0)×(p2−p0) 朝外"一致）；
    `position / normal / uv / color` 仍是世界属性。
  - `rasterize` 的屏幕映射按左上原点：`sx = (ndc_x*0.5 + 0.5) * W`、`sy = (0.5 - ndc_y*0.5) * H`；
    深度量纲为 `clip.w`（正向、越大越远），片元按 `1/w` 透视校正插值后取倒数；
    UV 同样对 `uv/w`、`1/w` 插值，再用 `recoverUV` 还原。
  - 相机光栅路径按 UV 的屏幕空间导数选择 mip 层级，并在相邻层级间做三线性过滤；
    公共 `sampleTexture()` 保留为 Repeat + 最近邻基础采样，供接口算例和光追路径使用。
  - 灯视角（`shadowMap`）复用同一 `transform` / `clipCull`，深度图存 `clip.w`。

## 场景与资源（scene，胡智杰）

三件展品共 235,880 个三角形，使用 OBJ、MTL 和线性 RGB 的 PPM 贴图。小奶娃的原文件下载不完整，
身体网格、右眼和部分颜色经过重建。模型来源和转换步骤见 [模型说明](assets/models/NOTICE.md)。
模型面数较多，CPU 渲染的实际帧率会低于定时器频率。原实验记录保留在 `records/`，其中截图对应原场景。

| 编号 | 展位 | 模型 | 脚底中心（米） |
|---|---|---|---|
| #1 小奶娃 | 茶室 | `little.obj` | (-3.42, 0.010, 7.04) |
| #2 奶蛋 | 北侧雨棚 | `naidan.obj` | (0.95, 0.009, -4.15) |
| #3 奶蛙 | 荷塘 | `naiwa.obj` | (8.38, 0.022, -6.36) |

- 模型的顶点先绕 Y 轴旋转，再平移至各自展位。法线只应用旋转。奶蛋的伞杆穿过掌心，伞面和弯柄按同一根轴定位。
- #4 雨棚由 4×4 个控制点生成双三次 Bézier 曲面。按 `8` 看奶蛋展位，按 `B` 将每个方向的细分段数从默认 8 切到 16、2、4，再回到 8。三角形数为 2×段数²。非默认档位在左下角显示段数和面数。
- 漫游和定点预览复用静态网格，降低树冠、轮胎、池边石块等配景的采样密度。展品按距离切换细节。用轴对齐包围盒（AABB）检查相机和灯的视锥，只有两者都看不到的部分才跳过，保留画外投影。
- 相机静止时停止定时重绘，按键和窗口事件仍可触发刷新。实验 1～3 使用独立的完整场景、原始展品和 8 段雨棚。
- #5 的地面向东扩展时保留原实验区的三角形划分。#6 挡板、#7 路灯、#8 条纹招牌和 #9 反光墙沿用实验坐标。
- #10～#14 为建筑和木构，#15 合并街景与展台，用标牌贴图和附加的一行色块区分材质。场景仍输出 15 个对象。

实验一自测：招牌上沿 A→D 共 1.2 m，z=6.0 处 u=(6.6-6.0)/1.2=0.5，v=0，与计划书 I 点 UV=(0.5,0) 一致。

- **资源路径**：`loadObj(path, id)` 按传入路径读取 OBJ/MTL；`buildScene` 自动在 `STREET_ASSETS_DIR` 环境变量、
  `assets`、`../assets`、`../../assets`、`../../../assets` 中定位资源目录；CMake 构建后会把 `assets/` 复制到
  `street.exe` 同目录，所以双击运行、ctest（工作目录固定为仓库根）、从仓库根运行都能找到资源。
- 砖面与条纹由 `tools/gen_textures.py` 生成，标牌由 `tools/signs.ps1` 生成。已有贴图可直接使用。
- **扩展提示**：`loadObj` 支持 `v/vt/vn/f`、`f v/vt/vn`、`f v//vn`、`f v`、负索引（相对末尾）、多边形扇形三角化、
  `mtllib`/`usemtl`（取首个材质）与 `map_Kd`（仅 `.ppm`）；UV、法线索引缺失时记为 -1。

## 按键（现场演示）

| 键 | 作用 |
|---|---|
| `4` `5` | 查看南侧街景、候车亭 |
| `7` `8` `9` | 查看小奶娃、奶蛋、奶蛙 |
| `6` | 回到原自动路线起点 |
| `1` `2` `3` | 复位到实验一 / 二 / 三的改前态 |
| `Enter` | 切换当前实验的改前 / 改后态 |
| `F` | 切换着色模式 Flat → Gouraud → Phong |
| `M` | 显示 / 隐藏灯深度图 |
| `T` | 开 / 关一次漫反射回弹 |
| `空格` | 暂停 / 继续漫游 |
| `H` | 回到 S=(0,1.5,4) 并看向 P=(0,0,0) |
| `Esc` | 退出 |

**自由浏览相机**（`main.cpp`，胡梓悦）：`C` 进入 / 退出自由相机（退出恢复进入前的实验或路线视角），
`V` 退出自由相机但保持当前视角（标题栏显示 `[HOLD]`）。自由相机下：左键拖动旋转、右键 / 中键拖动平移、
滚轮缩放；`W/A/S/D` 水平移动、`Q/E` 降 / 升、`Shift` 加速、方向键转向、`+/-` 缩放；
`H` 或 `1~9` 直接退出自由相机并回到路线 / 实验；触屏支持单指旋转、双指平移与捏合缩放。

展位预览与返回键由 `main.cpp` 处理。原有实验和漫游按键仍转发给 `handleKey`（陈方卓），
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
