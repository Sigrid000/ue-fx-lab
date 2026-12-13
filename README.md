# UE Fx Lab

Unreal Engine **post-process / tools** mini-lab（作品集用）。

每个效果一个编号文件夹；先做文档 + HLSL + 预览图，关卡二进制按需再补。

## 效果目录

| # | 效果 | 路径 | 状态 |
|---|------|------|------|
| 01 | Chromatic Aberration（色差） | [`effects/01-chromatic-aberration`](effects/01-chromatic-aberration) | ✅ |
| 02 | Outline（描边） | `effects/02-outline` | ⏳ 下次 |
| 03 | … | | |

### 01 预览

![Chromatic aberration on a cube](effects/01-chromatic-aberration/preview-after.png)

## 约定（后面加效果照这个来）

每个 `effects/NN-name/` 建议包含：

1. `README.md` — 原理、挂点、步骤  
2. 可复现代码（`.hlsl` / 说明）  
3. `preview-after.png`（最好再有 before）  
4. **不**默认上传 OpenWorld 整张大关卡  

工具类放 `tools/`，插件骨架放 `plugins/`。

## 为什么不推引擎源码

本仓库只放自己的效果与说明。Unreal Engine 源码有许可与体积问题，不适合当作品集仓库。

## 简历可写要点（色差）

- Post Process Material + Volume（Unbound）整屏生效  
- 采样用 `PostProcessInput0`，不是 Surface 的 `SceneColor`  
- Custom HLSL：`Fetch` 像素偏移 vs UV `SceneTextureLookup`  
- 效果挂 Volume，不挂 Mesh 材质槽  

## License

学习 / 作品集用途；使用 UE 需遵守 Epic EULA。
