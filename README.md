# 奶家人街区（nai_street）

计算机图形学 PBL：迷你三维展厅。从南口走进一条老式街头巷子（两侧两层店铺、北端茶楼封口），
在条纹招牌旁经过，走到 S 停驻看路灯下的砖面，再沿巷子走到三座展台前依次参观 #1 奶龙、#2 奶蛋、#3 奶娃，
三座展台共用 #4 双三次 Bézier 波浪雨棚。

**当前状态：全部 21 / 21 个函数已完成并合并**。scene 3 个（`loadObj` / `canopy` / `buildScene`）、
tour 4 个（`preset` / `follow` / `drawMap` / `handleKey`）、pipeline 3 个（`transform` / `clipCull` / `cutNear`）、
raster 3 个（`recoverUV` / `sampleTexture` / `rasterize`）、trace 4 个（`nearest` / `oneBounce` / `trace` / `logRow`）
与 light 4 个（`inShadow` / `shadowMap` / `direct` / `render`）全部实现；
三件展品 OBJ（由 Naiwa Hub 社区站的 GLB 转换并减面，详见 `assets/models/NOTICE.md`）与砖面、条纹两张程序纹理已入库；
`main.cpp` 已接入 30fps 漫游推进与按键转发，`render()` 已串起光源遍、相机遍、Flat/Gouraud/Phong 着色与灯深度图预览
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
│   ├── pipeline/pipeline.cpp   变换、裁剪与背面剔除         何朗熙
│   ├── raster/raster.cpp       光栅化、消隐与纹理           胡梓悦
│   ├── tour/tour.cpp           漫游、导航与按键             陈方卓
│   ├── light/light.cpp         光照、阴影与三种着色         任颖
│   └── trace/trace.cpp         光追、一次回弹与记录         黄邵辉
├── assets/
│   ├── models/                 展品 OBJ+MTL+PPM：nailong(#1) / naidan(#2) / naiwa(#3) + NOTICE.md
│   └── textures/               线性 RGB PPM：brick.ppm(#5 砖面) / stripe.ppm(#8 条纹)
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
- 对象编号固定：#1 奶龙、#2 奶蛋、#3 奶娃、#4 雨棚、#5 砖纹地面、#6 挡板、#7 路灯、#8 条纹招牌、#9 反光墙；
  另有巷子建筑群 #10 西侧店铺、#11 东侧店铺、#12 北端茶楼、#13 坡屋顶、#14 木门木窗梁柱、#15 雨棚与灯笼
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
  - 灯视角（`shadowMap`）复用同一 `transform` / `clipCull`，深度图存 `clip.w`。

## 场景与资源（scene，胡智杰）

三件展品模型取自 Naiwa Hub 社区站（<https://naiwahub.com/zh/assets>）的角色 GLB，经 `tools/glb_to_obj.py`
转成本项目要的单材质 OBJ + MTL + PPM 并减面；来源、许可提示与转换参数见 `assets/models/NOTICE.md`。
两张场景纹理（`brick.ppm`、`stripe.ppm`）是原创程序纹理，由 `python tools/gen_textures.py` 生成。
所有 PPM 都按约定直接存**线性 RGB**（0..255 → 0..1，不做 gamma 编码）；模型为 OBJ + MTL（`Kd/Ks/Ns` + `map_Kd`）。

**场景已重新设计为「街头巷子」**：巷子净宽 x∈[-2.0, 5.2]、z∈[-5.6, 8.3]，两侧是连续的两层店铺、北端是茶楼封口；
原先凸在广场中的反光墙 #9 现在**嵌在西侧建筑一层立面里**（与相邻墙面齐平，上方是同栋楼的二层与坡屋顶），不再是独立突出的墙。

| 编号 | 文件 / 生成方式 | 展位（世界坐标，m） | 说明 |
|---|---|---|---|
| #1 奶龙 | `assets/models/nailong.obj`（Naiwa Hub `dragon.glb`，减面 2467 面） | 平移 (-0.95, 0, -3.65) | 高 2.10 m，面朝 +Z，脚底 y=0；贴图 `nailong.ppm`（512×512）；位于巷内雨棚下 |
| #2 奶蛋 | `assets/models/naidan.obj`（Naiwa Hub `egg.glb`，减面 3372 面） | 平移 (0.95, 0, -4.15) | 高 1.65 m，面朝 +Z，脚底 y=0；贴图 `naidan.ppm`（512×341）；`buildScene` 另调用 `appendUmbrella` 在蛋右侧追加一把黑色手持雨伞（232 面：8 骨波浪伞面双面 + 伞杆 + J 形把手，伞顶 2.46 m，伞面半径 0.85 m；UV 全部指向贴图右侧瞳孔的纯黑像素 (472,65)，共用奶蛋材质） |
| #3 奶娃 | `assets/models/naiwa.obj`（Naiwa Hub 奶蛙 `frog.glb`，减面 2104 面） | 平移 (3.35, 0, -3.55) | 高 1.85 m，面朝 +Z，脚底 y=0；贴图 `naiwa.ppm`（512×512）；位于巷内雨棚下 |
| #4 雨棚 | `canopy(subdivisions)` 生成 | 覆盖 x∈[-1.8,5.0]、z∈[-5.2,-2.0]，y∈[2.95,3.85] | 4×4 控制点双三次 Bézier 波浪曲面，横跨两侧建筑之间罩住三件展品；法线统一**朝下**；8 段 = 128 三角形，16 段 = 512 |
| #5 砖纹地面 | `makePlaza` | y=0，x∈[-5.2,5.2]，z∈[-5.6,8.4] | 法线 +Y；覆盖整条巷子（招牌、三件展品、雨棚投影、灯杆、两侧墙脚、S 与 C0 脚下）；UV 按每 5/3 m 平铺一格（u 0→6.24，v 0→8.4）；共享 `brick.ppm`（256×256，可平铺） |
| #6 挡板 | `makeBaffle(state.baffle)` | 板体中心 = `state.baffle`（B / B′），支撑杆底 (baffle.x, 0, baffle.z) | 轴对齐长方体：半长 (0.03, 0.45, 0.32)，即 0.06×0.9×0.64 m；板底接半径 0.02 m 细杆落地（杆在板正下方，不挡 L→P 灯光路径） |
| #7 路灯 | `makeLamp(state.light)` | 灯杆底 (L.x, 0, L.z)，灯头中心 (L.x+0.30, L.y+0.04, L.z) | 灯位 L 本身不被灯杆/灯头几何遮挡（阴影图中心深度 2.5 → 5 的预测成立） |
| #8 条纹招牌 | `makeSign` | 落地平面 x=-0.38，y∈[0,1.5]，z∈[5.4,6.6] | 法线 +X；上沿 **A(-0.38,1.5,6.6) UV(0,0) → D(-0.38,1.5,5.4) UV(1,0)**，下沿 y=0；立在巷子西侧店铺前；共享 `stripe.ppm`（180×128，9 条竖条纹，u=0.5 位于黄色条纹中央） |
| #9 反光墙 R | `makeWall(state.wallAlbedo)` | 平面 x=-2，y∈[0,3]，z∈[-2.5,1.5] | 西侧建筑一层立面的一段（与相邻店铺墙面齐平）；法线 +X；反射率 = `state.wallAlbedo`（实验三红/蓝切换）；Q(-2,1,-0.7) 在墙面上 |
| #10 西侧店铺 | `makeWestShops` | 墙体 x∈[-5.0,-2.0]：北段 z∈[-5.6,-2.5] 高 4.9；#9 上方二层 y∈[3,4.7]；南段 z∈[1.5,8.3] 高 4.4 | 立面 x=-2.0 朝 +X；#9 反光墙是这排楼一层的墙面 |
| #11 东侧店铺 | `makeEastShops` | 墙体 x∈[5.2,8.0]：北段 z∈[-5.6,-1.6] 高 4.2；中段 z∈[-1.6,2.2] 高 5.1；南段 z∈[2.2,8.3] 高 4.5 | 立面 x=5.2 朝 -X |
| #12 北端茶楼 | `makeNorthHouse` | 墙体 x∈[-2.0,5.2]，y∈[0,5.0]，z∈[-8.0,-5.6] | 立面 z=-5.6 朝 +Z，封住巷子北口；位于三件展品与雨棚后方 |
| #13 坡屋顶 | `makeAlleyRoofs` | 7 组双坡屋顶（西 3、东 3、北 1） | 深灰瓦面，带出檐 0.25–0.3 m、檐底与山墙；屋脊高 5.35–6.25 m |
| #14 木构 | `makeShopWood` | 三面立面 | 木门 7 樘、木格窗（四框 + 十字窗棂 + 窗台）、腰梁 / 檐梁与分间角柱；#9 两侧立柱把它框进同一栋楼 |
| #15 街面点缀 | `makeStreetAccents` | 三面立面 | 7 个红色遮阳雨棚、14 只红灯笼（细吊杆 + 球体，挂在腰梁下） |

实验一自测：招牌上沿 A→D 共 1.2 m，z=6.0 处 u=(6.6-6.0)/1.2=0.5，v=0，与计划书 I 点 UV=(0.5,0) 一致。

- **资源路径**：`loadObj(path, id)` 按传入路径读取 OBJ/MTL；`buildScene` 自动在 `STREET_ASSETS_DIR` 环境变量、
  `assets`、`../assets`、`../../assets`、`../../../assets` 中定位资源目录；CMake 构建后会把 `assets/` 复制到
  `street.exe` 同目录，所以双击运行、ctest（工作目录固定为仓库根）、从仓库根运行都能找到资源。
- **重新生成 / 替换资源**：
  - 两张场景纹理：`python tools/gen_textures.py`（纯标准库）。
  - 展品模型：`python tools/glb_to_obj.py <input.glb> assets/models/<name> <目标高度m> --grid <N> --max-tex 512`
    （需要 ffmpeg 解码 GLB 内嵌 JPEG/PNG；`--grid 0` 为不减面，减面档位与来源见 `assets/models/NOTICE.md`）。
  - 三件展品 OBJ 合计 7,943 面 + 黑伞 232 面，加上巷子建筑群（墙体、坡屋顶、木构、灯笼共约 5,100 面）后
    整场景 **13,321 三角形 / 15 个对象**；这是为 CPU 光追（320×240 + 一次回弹）留的预算，加细节时别失控。
- **扩展提示**：`loadObj` 支持 `v/vt/vn/f`、`f v/vt/vn`、`f v//vn`、`f v`、负索引（相对末尾）、多边形扇形三角化、
  `mtllib`/`usemtl`（取首个材质）与 `map_Kd`（仅 `.ppm`）；UV、法线索引缺失时记为 -1。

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
