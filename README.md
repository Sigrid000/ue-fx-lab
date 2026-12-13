# UE Fx Lab

Unreal Engine **post-process / tools** mini-lab for portfolio use.

当前已收录：

| 效果 | 路径 | 状态 |
|------|------|------|
| Chromatic Aberration（色差） | [`effects/chromatic-aberration`](effects/chromatic-aberration) | ✅ PP Material + Custom HLSL 可运行 |

后续计划（工具 + 效果 + 预览图）：

- Outline（Custom Stencil + Depth）
- Scene View Extension + 自定义 RDG Pass 对照
- 简单编辑器校验 / 批处理小工具

---

## 为什么不是整份引擎仓库

本仓库**只放自己写的效果与说明**，不包含 Unreal Engine 源码。  
引擎源码受 Epic 许可约束，也不适合当作品集推送。

推荐用法：用官方/源码编好的编辑器，打开任意项目，按各效果目录下的 README 复现。

---

## 色差：30 秒上手

1. 新建 Material，`Material Domain = Post Process`
2. 按 [`effects/chromatic-aberration/README.md`](effects/chromatic-aberration/README.md) 接 Custom HLSL
3. 关卡放置 **Post Process Volume**，勾选 **Infinite Extent (Unbound)**
4. 在 Volume 的 Post Process Materials 中挂上该材质
5. 预览图放在 `docs/previews/`（见该目录说明）

---

## 简历可写要点

- 理解 Post Process Material vs Scene View Extension vs 自定义 Pass 的挂点差异
- 后处理采样使用 `PostProcessInput0`（而非 Surface 的 SceneColor）
- Custom 节点中用 HLSL 实现全屏色差；区分 **像素偏移 Fetch** 与 **UV 偏移**
- 效果通过 Post Process Volume 作用于整屏，而不是挂到单个 Mesh

---

## License

示例代码以学习/作品集为目的提供；使用 Unreal Engine 需遵守 Epic 最终用户许可协议。
