# 02 · Froxel 体积雾（Scene View Extension）

用 **Scene View Extension + Compute Shader** 简化复现 UE 体积雾主路：  
`Fill 介质 → LightScattering（方向光 × HG）→ Integrate → Compose`。

目标是讲清 froxel / 消光 / 相位 / 积分合成，而不是 1:1 复刻引擎内置 Volumetric Fog。

## 预览

![after](preview-after.png)

近处格子清楚、远处溶进雾色 —— 视线积分让透射 `T` 随距离衰减。

## 怎么跑

1. 把 [`VolumetricFogSVE`](VolumetricFogSVE) 整夹复制到你的工程 `Plugins/`
2. 重新生成工程文件并编译（插件 `LoadingPhase = PostConfigInit`）
3. 启用插件后启动编辑器；SVE 在 `OnPostEngineInit` 注册
4. 打开任意关卡，视口应能看到 froxel 雾合成到 SceneColor

密度 / 灯光等写在 `VolumetricFogSceneViewExtension.cpp`（可按画面再调）。

## 管线对应

| 步骤 | Pass | 输出 |
|------|------|------|
| 1 | 分配 froxel 3D + Fog 2D | `FroxelVolume` / `LightVolume` / `FogTexture` |
| 2 | Fill：高度雾消光 + Albedo×σt | VBuffer rgba |
| 3 | Light：`LightColor * HG(g) * σs` | LightVolume |
| 4a | Integrate：近→远累加雾色与 `T` | FogTexture |
| 4b | Compose：`Fog + Scene * T`，再 Copy 回 SceneColor | 最终画面 |

默认网格约 `160×90×32`（教学用写死；UE 本体按分辨率 / `GridPixelSize` 自适应，Z 常到 128）。

## 和 UE 体积雾的主要差别

- **有：** froxel、介质、单方向光 × HG、积分合成  
- **暂无：** 多光源、阴影光柱、时间 reprojection、非线性 froxel 深度、Exponential Height Fog 编辑器集成  

## 关于关卡文件

本目录**不上传** `.umap`。本地用任意空关卡 / 练习工程即可验证插件。
