# Perf（Fog 工程用法）

工程内性能分析插件：用引擎 Trace 录 `.utrace`，在编辑器面板里看帧时/卡顿，并和基线对比。

入口：**Tools → Perf**

---

## 正确用法（按顺序）

### 1. 录一局「好的」当基线素材

1. 打开面板，点 **Start Capture**
2. 在关卡里正常操作一会儿（例如只开轻量雾）
3. 点 **Stop Capture**

录制文件在：

`Fog/Saved/Profiling/PerfCapture_时间戳.utrace`

文件名带时间戳，一般不会和旧文件撞名。

### 2. 先 Analyze（最容易漏）

1. 点 **Analyze .utrace**
2. 选刚才录的那份文件
3. 等面板出现帧时（Average / P50 / P95…）、hitch、热点摘要

**没有这一步，后面 Set Baseline / Compare / Export 都会失败。**

### 3. Set Baseline

点 **Set Baseline**：把**当前这份分析结果**存成「好版本」。

若提示 `No report available to use as a baseline`，说明还没成功 Analyze。

### 4. 再录一局「可疑 / 加重」的

1. 再 **Start Capture** → 加重效果或复现卡顿 → **Stop Capture**
2. 再 **Analyze .utrace**，选**新**录的那份（会覆盖「当前报告」）



### 5. Compare

点 **Compare**：用「当前报告」对比「基线」。

需要两边都有：

- 基线：步骤 3
- 当前：步骤 4 的 Analyze



### 6. 可选：Export JSON

点 **Export JSON**，导出当前报告。

---



## 按钮分别干什么


| 按钮              | 作用                                       |
| --------------- | ---------------------------------------- |
| Start Capture   | 引擎内开始 `Trace.File`，写入 `Saved/Profiling/` |
| Stop Capture    | `Trace.Stop`，结束录制                        |
| Analyze .utrace | 读文件 → 算出报告（必须先做）                         |
| Set Baseline    | 把当前报告存成基线                                |
| Compare         | 当前报告 vs 基线                               |
| Export JSON     | 导出当前报告                                   |


---

