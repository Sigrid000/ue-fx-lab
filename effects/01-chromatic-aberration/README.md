# 01 · 色差（Chromatic Aberration）

全屏后处理：红/蓝通道左右错位，绿色保持原位。

## 预览

![after](preview-after.png)

## 怎么做

1. 新建材质，`Material Domain = Post Process`
2. `SceneTexture` 选 **PostProcessInput0**（不要选 SceneColor）
3. 用 Custom 节点，代码见 [`ChromaticAberration_Custom.hlsl`](ChromaticAberration_Custom.hlsl)
4. Custom 输出接到 **Emissive Color**
5. 关卡里放 **Post Process Volume**，勾选 Unbound，把材质挂进 Post Process Materials

`Intensity`：当前 Fetch 版单位是**像素**，大约 `3`～`10`。

## 关于关卡文件

本目录**暂不上传** `.umap`。  
本地练习关卡在工程 `TP_BlankBP/Content/ChromaticAberration`，由 Open World 模板另存，会带大量 `__ExternalActors__`，不适合直接放进作品集。  
以后若补关卡，会改用 **Empty 小演示关卡** 再上传。
