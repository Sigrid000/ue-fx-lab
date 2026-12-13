# Chromatic Aberration（色差）

全屏后处理：红/蓝通道水平错位采样，绿色保持原位。

## 挂点

- **Post Process Material**（本效果）
- 应用到场景：关卡里的 **Post Process Volume**（建议 Unbound）
- **不要**把该材质拖到 Cube/角色的材质槽

## 关键注意

| 正确 | 错误 |
|------|------|
| SceneTexture Id = `PostProcessInput0` | `SceneColor`（PP Domain 下会编译失败） |
| 效果挂 Volume | 挂到单个 Actor 网格材质 |

## 实现 A：Custom HLSL（推荐，作品集主路径）

见同目录 [`ChromaticAberration_Custom.hlsl`](ChromaticAberration_Custom.hlsl)。

材质图最少节点：

1. `ScalarParameter` → `Intensity`
2. `SceneTexture`（PostProcessInput0）→ Color
3. `Custom`（Float3）→ Emissive Color

`Intensity` 含义取决于代码版本：

- **Fetch 版**：单位是**像素**，常用 `3`～`10`
- **Lookup/UV 版**：单位是 **UV**，常用 `0.005`～`0.05`

## 实现 B：纯材质节点

`TexCoord ± Append(Intensity,0)` → 三个 SceneTexture → Mask R/G/B → Append → Emissive。  
与 Custom 版等价，适合不写 HLSL 时对照。

## 预览

请将截图放到仓库：

`docs/previews/chromatic-aberration-before.png`  
`docs/previews/chromatic-aberration-after.png`

（编辑器里开关 Volume 各截一张即可。）

## 本地练习工程备注

若在 `TP_BlankBP` 里练习：关卡文件在 Content 根目录，名为 `ChromaticAberration`（类型是 **Level/Map**，不是 Material）。  
材质 `M_PP_ChromaticAberration` 需在材质编辑器里 **Save** 到 `/Game/`，不要只停在 Autosave。
