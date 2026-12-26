# NativeMetal（NativeGPU）极限 120 Hz 优化作战手册

> **Language**: 简体中文 | [English](../../en/native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md)
> **作者**：独立审计（独立审计与架构研究，基于 `NativeMetal@f617c53`、`ios-on-switch-lmao@e3f17fb2` 与 pinned Mesa `85fda3b36405` Turnip/ir3 源码核验）
> **对标基线**：[../M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md)（零回退，全面超越 `m2v + Turnip`）

---

## 1. 基线定位：`f617c53` 已有能力 vs 剩余高价值杠杆

`NativeMetal@f617c53` 已落地第一批底座能力：
- **内核通道（`084ad53` / `f617c53`）**：Method 19 `SubmitManifest`、`P0-B1` `cpu_tag`（含 direct-map 提交窗口收敛）、`R2-1` 只读共享状态页（含 fault 时同步 `last_suspends`）、内存压力回收。
- **PM4 与冲洗顺序（`cf5aa5a`）**：对齐 Mesa `tu6_emit_flushes` 冲洗序列、移除部分热路径堆分配、`1 MiB` 池化 IB BO。
- **ObjC 前端与编译器（`b994114` / `ac441c8`）**：RenderEncoder 瘦身与动态状态去重、LOD 采样器缓存、A740 const-load 门控、9 项 Mesa NIR 前端优化 pass。

**`nm01` 上机后，若要在全场景（桌面动画、3K 模糊链、`Obs5Bench`、Chrome 158 TestUFO 120 Hz、Safari、Wired/BO 内存）全面压过 `m2v`，核心空间在以下 5 个未榨干的层次：**

---

## 2. 按 ROI 排序的极限优化清单（待 `nm01` 实测数据驱动）

### Tier 1: 消除 GPU 侧结构性带宽与 Tile 税（最大 GPU 帧耗时收益）

| 编号 | 优化项 | 参考来源 | 当前 `f617c53` 瓶颈 | 目标收益与验证场景 |
| --- | --- | --- | --- | --- |
| **OPT-NM1** | **GMEM 内 `[[color(0)]]` 帧缓冲读取（或简单混合降级为硬件 ROP Blend）** | Mesa Turnip `tu6_emit_input_attachments`（`TILE6_2` + `GMEM_BASE`）/ Switch `fetch_free.h` + `blend_kill.h` | `batch_builder.rs:1644` 遇到 `pass_has_self_feedback` 直接将整个 pass 降级到 **SYSMEM**（`FLUSH_PER_OVERLAP_AND_OVERWRITE`），导致 `obs5_fetch_blend_heavy` 与 WindowServer Liquid Glass 退回 DDR 往返。 | `obs5_fetch_blend_heavy` 压至 `< 2.0 ms`（超越 `m2v` `5.42 ms` 2.5×+）；WindowServer `WS GMEM` 命中率从 `m2v` 的 `1.76%` 拉升至 `> 60%–85%`。 |
| **OPT-NM2** | **A740 硬件 VSC Visibility Stream 分块剔除（真正 Binning Pass）** | Mesa Turnip `tu_emit_binning_pass` / `VSC_PIPE_*` + `CP_SET_VISIBILITY_OVERRIDE=0` | `gmem_a740.cpp:1946` 仍使用 `CP_SET_VISIBILITY_OVERRIDE=1`，对 `3048×2032` 的全部 Tile 暴力重放所有 draw；多窗口/小控件/文本图标桌面帧产生大量冗余 VS 与空 Tile 回放。 | 多窗口拖拽（`window_drag`、`liquid_glass_drag`、`dock_minimize_cycle`）与浏览器复杂 DOM 显著降低 GPU 时间；对单全屏 Quad（如 `obs5_blur_chain`）按 draw 数阈值自动绕过 binning pass 避免额外开销。 |
| **OPT-NM3** | **跨 Encoder Pass Fusion 扩面 + `DontCare` 瞬态附件生命周期裁剪** | Switch `TegraGM20BMetalPassFusion.h` + `attachment_lifetime.h` | 当前 `fuse_legal_intra_cb_gmem_passes` 仅覆盖严格无自反馈的同目标 GMEM 对；结合 **OPT-NM1** 后可融合更多 Liquid Glass / 阴影链，并对中间模糊目标保证 `StoreAction::DontCare` + UBWC4 零不必要 DRAM 写回。 | `obs5_blur_chain_offscreen` 压过 `m2v` `2.256 ms`、`obs5_pass_fusion_plain_1k` 压过 `0.372 ms`。 |
| **OPT-NM4** | **UBWC4 全闭环与 `LRZ`（早 Z 层次缓冲）** | Mesa Turnip `tu_lrz.cc` + `fdl6_layout` | 核验私有纹理/模糊中间 RT/深度缓冲在桌面与 Chrome/WebGPU 中的 UBWC4 命中率；对带深度测试的 3D/WebGPU 场景按需启用 `GRAS_LRZ_CNTL` / `LRZ_BUFFER_BASE`。 | 降低 DDR 带宽占用，提升 `obs5_blur_chain_3k` 与重型 3D/WebGPU 吞吐。 |

### Tier 2: 消除 CPU 录制、ObjC++、FFI 与 PM4 发射税（锁定 120 Hz `P99 ≤ 8.5 ms`）

| 编号 | 优化项 | 参考来源 | 当前 `f617c53` 瓶颈 | 目标收益与验证场景 |
| --- | --- | --- | --- | --- |
| **OPT-NM5 (`PERF-2`)** | **持久化亚分配 PM4 环形 Arena（零拷贝直写 IB）** | Switch `parked_arena.cpp` + Turnip `tu_cs` sub-alloc | 当前 `cpp/pm4-a740` 先写入 `IbWriter` 内存缓冲，Rust 侧再 `memcpy` 到池化 IB BO（上限 24 × 1 MiB），并维护每次 IB 池化查找。改为持久 coherent PM4 环形 BO 亚分配 + fence 指针推进，可同时消除拷贝与 IB BO 数量。 | 降低每 submit CPU 开销与 `BO` 数量，进一步压低 `WindowServer` / 空闲进程 BO 占用。 |
| **OPT-NM6 (`PERF-5`)** | **Compute & Blit Encoder 瘦身 + 状态去重** | Switch `TegraGM20BMetalComputeEncoder` + `b994114` 模式 | `b994114` 仅优化了 `NMV2RenderCommandEncoder`；`NMV2ComputeCommandEncoder` 与 `NMV2BlitCommandEncoder` 仍存在逐调用锁、重复绑定与瞬态对象清理开销（CoreImage/MPS/Chrome Skia compute 重度依赖）。 | 显著压低 `MPS` / `CoreImage` / 桌面动态壁纸 / 模糊链的 CPU 录制耗时。 |
| **OPT-NM7** | **ObjC++ 零分配编码热路径（Encoder/CB 对象池 + `UseMemo` + `objc_layout.h`）** | Switch `object_pool.h`（`gm20bPoolInstances`）、`use_memo.h`（64 项 epoch 缓存）、`objc_layout.h`（ivar 偏移直读） | 128-pass 重型 `WindowServer` 帧仍执行高频 `NMV2RenderCommandEncoder` / `NMV2CommandBuffer` 分配、ARC retain/release、`NSMutableArray`/`NSMutableSet` 去重及 `MTLRenderPassDescriptor` 上百次 `objc_msgSend`。 | 目标将 `WindowServer` `c_mtl` 压至显著低于 `m2v`（`0.09–1.72 ms` → `< 0.5 ms`），单帧稳态热路径 `malloc` 逼近 0。 |
| **OPT-NM8** | **粗粒度 `CommandPlan` 批量过 FFI + 无锁提交交接** | `README.md` Contract 4 + Switch `handoff_queue.h` / `word_wait.h`（`UL_UNFAIR_LOCK` 继承 `CARender` RT 优先级） | 当前 `NMV2Blit/Compute/RenderEncoder` 仍存在逐操作 `nm_v2_batch_*` 跨 FFI 调用；同时应 A/B 对比 inline commit 与无锁异步提交队列在 `WindowServer` 下的 `P95/P99` 延迟。 | 消除 FFI 边界往返与提交线程优先级衰减，提升 `window_fullscreen_cycle` / `dock_minimize_cycle` / `window_drag` 实测 FPS。 |

### Tier 3: 着色器 IR3 / 缓存 / 内存极致收口

| 编号 | 优化项 | 参考来源 | 重点核验点 | 目标收益 |
| --- | --- | --- | --- | --- |
| **OPT-NM9** | **NIR/IR3 常量提升（UBO → Const RAM）与 FP16 向量化检查** | Mesa `ir3_nir_analyze_ubo_ranges` / `nir_lower_mediump_vars` / `ir3_shader_nir_options` | 核验 `ir3_pipeline.cpp` 生成的热点 `WindowServer`/Blur/Skia 着色器反汇编：确认小 UBO 已提升到 `CP_LOAD_STATE6` 常量 RAM（而非重复 `ldc`）、FP16 ALU 无多余 `cov.f16f32`/`cov.f32f16` 往返、FS 无意外强制 `IR3_SINGLE_ONLY` 降半占用。 | 释放 Adreno 740 `2.29 TFLOPS` 原生 FP16 吞吐优势。 |
| **OPT-NM10** | **`3D-0` 跨进程 `.nmir3` 系统着色器缓存全命中 + 空闲进程 BO `< 15 MiB`** | `NativeAdrenoMetalV2.mm:224` + M6.5 内存目标 | 1. 确保 `nm_v2_system_air_cache_dir()` 在 `gpu-bundle-system=1` 下同时支持 `/System/Library/Extensions/NativeAdrenoMetal.cache/air-v3` 与 `/Library/GPUBundles/...`，让 Safari/`WebKit.GPU`/Chrome 首次打开即 100% 命中磁盘缓存。<br>2. 保持懒分配 `PVT_MEM`/IB/描述符池，目标空闲常驻 Metal 进程 BO 显著低于 `m2v` 的 `30–31 MiB`（瞄准 `< 10–15 MiB`/进程）。 | 消除冷启动着色器编译抖动，Wired/Live/Peak BO 全面优于 `m2v`。 |

---

## 3. 迭代执行纪律（每轮硬件回归硬门禁）

1. **先测后改，单一变量或清晰分组**：`nm01` 首个实机基线必须完整跑出与 `M2V_REFERENCE_BASELINE.md` 逐项对齐的对比表，按真实瓶颈（GPU 时间 vs CPU 录制 vs GMEM 命中 vs 内存/BO vs 视觉缺陷）决定下一轮最优项。
2. **P0 视觉缺陷先于或同步于微调**：若 `nm01` CDC `3048×2032` 实拍仍存在历史遗留视觉缺陷（如 45° 尖角六边形胶囊/斜切角、Finder 文件夹或激活态 Liquid Glass 侧栏图标缺失/白块），优先根治并保持 **0 视觉回归**。
3. **每次修改必查零回退红线**：`otool -L` 零 Vulkan/Turnip/m2v、`0` GPU fault / panic / OODMEM / Seatbelt 拒绝、RAM `fastboot boot` 唯一路径、CDC 实拍目视复核。
