# 01 · Chromatic Aberration（色差）

全屏后处理：红/蓝通道水平错位采样，绿色保持原位。

## 预览

![after](preview-after.png)

## 挂点

- **Post Process Material**
- 应用到场景：**Post Process Volume**（勾选 Infinite Extent / Unbound）
- **不要**把该材质拖到 Cube 的材质槽

## 关键注意

| 正确 | 错误 |
|------|------|
| SceneTexture Id = `PostProcessInput0` | `SceneColor`（PP Domain 会编译失败） |
| 挂 Volume | 挂到单个 Mesh |

## Custom HLSL

见 [`ChromaticAberration_Custom.hlsl`](ChromaticAberration_Custom.hlsl)。

材质图最少节点：

1. `ScalarParameter` → `Intensity`
2. `SceneTexture`（PostProcessInput0）→ Color → Custom.`SceneColor`
3. Custom（Output **Float3**）→ **Emissive Color**

强度单位：

- **Fetch 版**（当前默认）：像素，常用 `3`～`10`
- **UV Lookup 版**（文件内注释）：UV，常用 `0.005`～`0.05`

## 本地工程

练习可用 `TP_BlankBP` 关卡 `ChromaticAberration`。  
材质请 Save 到 `/Game/`，不要只留 Autosave。  
后续若上传演示关卡，请用 **Empty Level** 小展台，不要整份 OpenWorld。
