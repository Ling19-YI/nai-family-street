# 展品模型来源与说明（NOTICE）

`nailong.*` / `naidan.*` / `naiwa.*` 三组文件（OBJ + MTL + PPM）由 Naiwa Hub 社区站的 GLB 转换而来：

| 对象编号 | 文件前缀 | 来源角色（站内名） | 原 GLB |
|---|---|---|---|
| #1 奶龙 | `nailong` | 奶龙 Nailong（客串角色） | `dragon.glb` (55,016 三角面) |
| #2 奶蛋 | `naidan` | 奶蛋 NaiDan | `egg.glb` (35,628 三角面) |
| #3 奶娃 | `naiwa` | 奶蛙 Naiwa（作业中作「奶娃」） | `frog.glb` (62,594 三角面) |

- 来源页面：<https://naiwahub.com/zh/assets>（站点为**非官方社区整理站**，使用条款见 <https://naiwahub.com/zh/terms>）
- 下载日期：2026-12-22
- 转换工具：`tools/glb_to_obj.py`（纯标准库 + ffmpeg 解贴图）
  - 原始 GLB 三角面过多，CPU 光追实验（320×240）跑不动，因此用顶点聚类减面到千级三角形
    （保留角点 UV/法线，贴图基本不跑位）：`--grid 24`（奶龙 2467 面）/ `--grid 22`（奶蛋 3372 面）/ `--grid 26`（奶娃 2104 面）。
  - 贴图从 GLB 内嵌 JPEG/PNG 解码、缩到最长边 512 后写成 PPM（原站 GLB 为单材质，奶蛙配色在其
    emissive 贴图里，转换脚本已回退读取 emissiveTexture）。
  - 每个模型统一缩放：奶龙 2.10 m、奶蛋 1.65 m、奶娃 1.85 m；脚底 y=0、XZ 居中、面朝 +Z。
- **权利说明**：Naiwa Hub 声明其不拥有原角色/作品权利，收录与可下载不代表取得商用、改编等授权；
  素材权利归各权利人。本仓库中的这三份模型仅用于课程 PBL 作业的非商业展示，并在此注明来源；
  如权利人提出异议会立即移除，换成原创占位模型。
- 被替换的原创占位模型生成脚本已移除（纹理仍由 `tools/gen_textures.py` 生成）。
