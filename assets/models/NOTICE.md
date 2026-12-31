# 展品模型来源与转换

| 展位 | 文件名 | Naiwa Hub 角色 | 三角面 | 展示高度 |
|---|---|---|---:|---:|
| 01 茶室 · 小奶娃 | `little.obj` | [小奶蛙 Little Naiwa](https://naiwahub.com/zh/assets?character=little) | 137,658 | 1.53 m |
| 02 雨棚 · 奶蛋 | `naidan.obj` | [奶蛋 NaiDan](https://naiwahub.com/zh/assets?character=egg) | 35,628 | 1.65 m |
| 03 荷塘 · 奶蛙 | `naiwa.obj` | [奶蛙 Naiwa](https://naiwahub.com/zh/assets?character=frog) | 62,594 | 1.85 m |

三份模型合计 235,880 个三角面，未做顶点聚类。展签沿用本作业的“小奶娃”和“奶蛙”写法。实验编号 #1、#2、#3 保持原顺序。三个模型的脚底均位于局部坐标 y=0，朝向 +Z。

## 漫游模型精度

交互程序按相机到每个展品脚底上方 0.85 m 的距离独立切换三角面。靠近时在 6.5 m 和 3.2 m 切换到中景、原始模型，远离时在超过 3.5 m 和 7 m 后切换回中景、远景，避免在分界附近来回跳动。实验 1～3 始终使用原始模型。黑伞等程序化配件保持原精度。

| 模型本体 | 近景 | 中景 | 远景 |
|---|---:|---:|---:|
| little | 137658 | 14000 | 3199 |
| naidan | 35628 | 6500 | 1500 |
| naiwa | 62594 | 9600 | 2400 |

同名 .lod 文件通过原 OBJ 的三角面角点编号引用原始位置、UV 和法线。替换 OBJ 后必须同步重新生成对应 .lod，或移除旧 .lod 使用原始网格。生成工具会保留最低点并把纹理坐标、法线计入简化误差。运行程序不需要 Node.js。在工程根目录使用以下命令离线处理已准备好的模型，首次安装依赖需要联网。

```powershell
npm install --prefix build/lod-tools meshoptimizer@0.24.0
node tools/build_lod.cjs ./build/lod-tools/node_modules/meshoptimizer
```

## 第一站的实际处理

原始下载中途断开。本版用 little.glb 前 2,113,536 字节中的 59,087 个身体顶点及其法线，通过 Delaunay 四面体和有向法线重新确定 118,170 个身体三角形。检查确认无闲置顶点，每条边有两个方向相反的邻面。原始三角形连法可能不同。嘴与左眼使用已下载的原始网格。右眼按模型头部记录的包围盒由左眼镜像拟合，身体缺失的 21,282 个颜色样本由镜像邻点插值。全身共 68,910 个顶点。以上是重建版，未把相同面数视为与源文件完全一致的证据。

用相同版本的完整 GLB 在工程根目录运行 `python tools/restore_little.py little.glb assets/models/little` 可复现本版，离线转换需要 NumPy、SciPy、Numba 和 xatlas 0.0.11。脚本对文件前缀进行校验，只读取本次收到的数据。

## 使用完整源文件转换

在工程根目录使用 Python 3 运行以下命令，将输入文件换成对应 GLB 的本机路径。程序运行时直接加载 OBJ、MTL 和已有贴图。

```text
python tools/little_to_obj.py little.glb assets/models/little
python tools/glb_to_obj.py egg.glb assets/models/naidan 1.65 --grid 0 --max-tex 512
python tools/glb_to_obj.py frog.glb assets/models/naiwa 1.85 --grid 0 --max-tex 512
```

小奶娃来自 2026-12-24 选定的 [little.glb](https://naiwahub.com/brand/character-asset-files/df32646042342bf50e1e9f851acb813a35f9ce709ef014425b80214cc2d39a38/little.glb)。完整文件转换脚本按模型节点合并微笑的嘴、双眼与身体四个部件，保留各自的相对位置和法线。颜色取自 GLB 的 COLOR_0 与材质基色。两条转换路径都会调用 `tools/bake_little.py`，通过 xatlas 展开身体，给两只眼睛各留一块独立的圆形 UV 区域。按三角形重心坐标将颜色烘焙到一张 1536 × 1024 的线性 RGB 贴图中。按课程原版采样约定，UV 的 v = 0 位于图像顶部。

## 使用贴图版

将 `little.obj`、`little.mtl` 和 `little.ppm` 放在同一目录，场景中用 `loadObj` 读取 `little.obj`。OBJ 的 v 记录只有三个空间坐标，三角面按位置、UV、法线分别索引。MTL 的 `map_Kd` 以相对路径读取 P6 格式的 PPM。运行时不依赖 GLB、Python 或顶点色扩展。

奶蛋和奶蛙沿用 2026-12-22 下载的模型。转换工具使用 ffmpeg 解码贴图，最长边为 512 像素。奶蛙的配色从 emissiveTexture 读取。奶蛋的手臂、手掌、伞布、伞杆、伞骨和弯柄在 `src/scene/street.inl` 生成并随展位共同定位。

## 使用范围

[Naiwa Hub](https://naiwahub.com/zh/assets) 为社区整理站。原角色和素材权利归各自权利人，下载不代表已获商用或改编授权。本工程用于非商业课程展示。另作使用时请核对[站点条款](https://naiwahub.com/zh/terms)和原作者的说明。
