# 16 KiB CPU + 4 KiB GPU 混合页表与 SM8550 DPU 9.0 显示架构

> **Language**: 简体中文 | [English](../en/native-metal/HYBRID_PAGE_TABLE_AND_DPU.md)

本文档说明 `sheng`（SM8550-AB / Adreno 740）主线 `NativeMetal` 图形与显示栈采用的两项底层架构：

1. **16 KiB CPU + 4 KiB GPU SMMU（`ArmSmmu4K`）混合页表架构**（以及可选的 4 KiB CPU 页表编译配置）；
2. **SM8550 DPU 9.0 显示管线架构**（多层硬件合成、QSEED4 缩放、YUV/UBWC 4.0 直扫、GPU/DPU 双向同步与 120 Hz 节拍）。

---

## 1. 16 KiB CPU + 4 KiB GPU SMMU 混合页表架构

### 1.1 为什么采用混合页表

- **CPU 侧原生 16 KiB 页表（默认）**：SM8550-AB（Cortex-X3 / A715 / A710 / A510）硬件支持 ARMv8 16 KiB 转换粒度。macOS 与 iPadOS 的用户态虚拟内存、Mach-O 段对齐以及代码签名（Code Signature）均原生基于 **16 KiB** 页粒度。让 XNU 内核直接运行在 16 KiB 页表下，可消除 4 KiB 内核上的页表层级与 TLB 压力，同时无需为代码签名额外派生 4 KiB 哈希缓存。
- **GPU / 外设 SMMU 侧维持 4 KiB 页表**：SM8550 上 Adreno 740 GPU 与 UFS 存储所属的硬件 SMMU 使用 **4 KiB** 页粒度（48-bit 输入 VA、40-bit 输出 PA、`va_start = 0x0000000100000000`、`va_size = 0x0000ffff00000000`）。硬件 SMMU 无法直接复用 CPU 的 16 KiB 页表格式。
- **`ArmSmmu4K` 跨粒度桥接**：`UniXNU/ArmSmmu4K` 为 GPU（`Adreno740`）与存储（`ShengUfs`）独立维护 4 KiB ARMv8 stage-1 SMMU 页表。导入或映射每个 16 KiB CPU 物理页时，`ArmSmmu4K` 将其展开为 4 个连续的 4 KiB SMMU 叶表项（`4 × 4096 B`），在保持 CPU 16 KiB VM 优势的同时完整保留以下硬件约束：
  - 按上下文隔离的每进程 GPU `TTBR0` 地址空间与代次（`address_space_generation`）追踪；
  - `TTBR0` 切换观察窗口内的瞬态重试保护（避免切上下文期间误判页表故障）；
  - 与 CPU 侧 16 KiB 物理页对齐的缓存维护（`dc cvac`、WB-IS / WC / `NativeAdrenoMapFlagRequireUncached`）以及零拷贝 `IOSurface` / `newBufferWithBytesNoCopy:` 导入边界检查。

```text
[Snapdragon SM8550 CPU (XNU VM / pmap)]           [Adreno 740 GPU / UFS SMMU]
  16 KiB 转换粒度 (PAGE_SIZE = 16384)                4 KiB 转换粒度 (ArmSmmu4K)
  ├─ 原生 16 KiB 代码签名直验 (无 4K 哈希派生)         ├─ 48-bit GPU VA -> 40-bit PA
  ├─ 更低 TLB 未命中与 pmap 内存开销                  ├─ 每个 16 KiB 物理页展开为 4×4 KiB 叶表项
  └─ IOSurface / Buffer 按 16 KiB 页对齐             └─ 独立每上下文 TTBR0 + A740 UBWC 4.0 对齐
```

### 1.2 编译期页表配置对照（默认 16 KiB 混合 vs 可选 4 KiB 回退）

`sheng` 默认启用 **16 KiB CPU + 4 KiB SMMU 混合模式**，同时保留 **4 KiB CPU 页表**作为可选编译配置（用于兼容依赖 4 KiB CPU 页表的历史平台、旧启动布局或跨平台对照诊断）：

| 配置项 | `sheng` 默认模式：16 KiB CPU + 4 KiB SMMU 混合 | 可选回退模式：4 KiB CPU + 4 KiB SMMU |
| --- | --- | --- |
| `CONFIG_XNU_ARM64_16K_PAGES` | `y`（默认） | `n` |
| `CONFIG_XNU_NATIVE_CS_HASH_CACHE` | `n`（默认） | `y` |
| CPU 内核页粒度 | `16 KiB`（原生匹配 Darwin VM 与代码签名） | `4 KiB`（需从已验证 16 KiB 签名块派生 4 KiB 哈希缓存） |
| GPU / 存储 SMMU 粒度 | `4 KiB`（由 `UniXNU/ArmSmmu4K` 桥接 16 KiB 物理页） | `4 KiB`（由 `UniXNU/ArmSmmu4K` 1:1 映射 4 KiB 物理页） |
| 代码签名校验路径 | 直接按 16 KiB 页校验 `dyld` shared cache 与 Mach-O 签名 | 通过 `native-4k-signature-hash-cache` 派生并缓存 4 KiB 页哈希 |
| 适用场景 | `sheng` 主线 `NativeMetal` 交付与日常/120 Hz 性能基线 | 需要 4 KiB CPU 页表的平台兼容、启动布局对照与故障隔离 |

### 1.3 驱动与内存契约要点

1. **Host 页导入与去重**：`NativeMetal` 用户态 `newBufferWithBytesNoCopy:` 与 `IOSurface` 导入以 CPU 页边界为基准合并导入根，跨 16 KiB 页的局部读写仍遵守 `Adreno740` 脏缓存范围维护规则。
2. **纹理与线性行步幅对齐**：CPU 页粒度升级到 16 KiB 不改变 Adreno 740 的像素行步幅约束（线性纹理 `BGRA8 = 256 B`、`RGBA16F = 512 B`，CoreImage / IconFoundation `IOSurface` 对齐查询返回 `16 B` 并在 `< 64 B` 步幅时走 64 B shadow 路径）。
3. **跨页边界安全**：`ArmSmmu4K` 映射、解映射与权限变更必须对同一 16 KiB 物理页下的全部 4 个 4 KiB SMMU 子项原子一致，禁止留下部分映射或孤立 TLB 条目。

---

## 2. SM8550 DPU 9.0 显示管线架构

`sheng` 配备 `3048 × 2032 @ 120 Hz` 面板，由 SM8550 DPU 9.0（Display Processing Unit 9.0）驱动，`UniXNU/GopFramebuffer` 负责与 XNU / `WindowServer`（`MobileFramebuffer` / `NativeLegacyDisplay`）衔接。

### 2.1 多层硬件合成（Multi-Layer Composition）

- DPU 9.0 提供多路源表面处理管线（**SSPP**：ViG 管线支持 YUV/缩放，DMA 管线支持 RGB/光标/平面层）、图层混合器（**LM**）、显示后处理（**DSPP**）与时序接口（**INTF / DSI**）。
- 多层硬件合成允许把壁纸、应用主表面、视频播放层、系统叠层与光标直接分配给独立 SSPP，在扫描输出阶段由 LM 实时混合，避免每帧都由 `WindowServer` 用 GPU 重绘整屏 `3048 × 2032` 线性缓冲。
- 在全屏无遮挡直扫路径（`dpu-scanout=2`）下，硬件管线直接取读 8-bit `BGRA`（线性或单平面压缩）表面；若遇到 DPU 管线无法直接取读的半浮点 `RGBA16F`（EDR/VM）表面，则交由 GPU 客户端转换至扫描缓冲（`fb-gpu=1`），无 GPU 客户端时退回 CPU 转换（`fb-half=2` 读取已编码半浮点值）。

### 2.2 QSEED4 硬件缩放

- SM8550 DPU 9.0 的 ViG 管线集成 **QSEED4**（Qualcomm Scaling and Enhancement Engine v4）多相/方向自适应硬件缩放器。
- 对非面板原生分辨率的渲染目标（例如 `1524 × 1016` 游戏全屏直扫、1080p/4K 视频播放层）直接在显示输出阶段由 QSEED4 完成高质量放大或缩小，省去一次额外的 3K GPU 全屏后处理 pass 及其外存读写带宽。

### 2.3 YUV 与 UBWC 4.0 直扫

- **YUV 双平面硬件取读**：ViG SSPP 直接取读 `NV12`（8-bit 4:2:0）与 `P010`（10-bit 4:2:0 HDR）双平面视频表面并完成硬件色域转换（CSC），避免视频播放器先用 GPU 转为 3K `BGRA8`/`RGBA16F` 再交给显示端。
- **UBWC 4.0 端到端压缩闭环**：DPU 9.0 原生支持与 Adreno 740 一致的 **UBWC 4.0** 压缩布局（`ubwc_version = 4`、`highest_bank_bit = 16`、`ubwc_swizzle = 6`、`macrotile_mode = 1`）。
  - Adreno 740 实测表明，3K `BGRA8` 线性 `IOSurface` 写入带宽仅 `2.78–4.22 GPix/s`，而 Private/压缩路径达 `17.66–18.68 GPix/s`（快 `4.2×–6.7×`）；3K `RGBA16F` 差距达 `4.6×–7.1×`。
  - 打通 GPU 渲染到 DPU 9.0 扫描输出的 UBWC 4.0 直扫闭环，可大幅降低 DDR 带宽与整机热耗，是维持 3K 120 Hz 与高负载桌面流畅度的关键硬件杠杆。

### 2.4 GPU / DPU 双向同步

为保证零撕裂、零过早回收（use-after-retire）与最小端到端延迟，GPU（`Adreno740` / `NativeMetal`）与 DPU 9.0（`GopFramebuffer`）通过双向同步闭环衔接：

1. **生产者同步（GPU → DPU Acquire Fence）**：
   - 每次直扫 swap 记录首个有效的 GPU 完成 fence 快照；
   - 驱动查询忙或暂不可用时以 `200 µs` 间隔重试；达到 `250 ms` 记录慢等待告警，期间面板保持上一有效帧不黑屏，直到目标 fence 完成或显示框架取消本次 swap（取消时立即清理挂起的 fence 定时器与快照）；
   - 当直扫 swap 进入生产者 fence 等待时，可向板级 GPU DCVS 发送需求提示，避免 GPU 过早降频拉长尾帧。
2. **消费者同步（DPU → GPU Release / Retire Fence）**：
   - DPU 9.0 硬件 VBLANK 与帧提交确认（`CTL_FLUSH` latch 完成）触发显示端退休信号；
   - 仅当新帧已在硬件上锁存扫描且旧帧不再被 SSPP 读取后，旧表面对应的 BO / `IOSurface` 才释放回 GPU 内存池或允许生产者重绘，彻底隔离写后读与扫出中覆写风险。

### 2.5 120 Hz 节拍架构（Pacing）

`sheng` 面板固定工作在 `120 Hz`（标称周期 `8.333 ms`）。`GopFramebuffer` 通过硬件 VBLANK 锚定的双阶段锁存与定时呈现机制维持稳定节拍：

- **双阶段锁存调度（`NativeLatchSchedule.h`）**：
  - **Stage 1（粗唤醒）**：以最近一次硬件确认的 VBLANK 时间戳 `vsyncPllAnchor` 为相位基准，在下一个刷新沿前按 `leadAbs` 提前唤醒，避免持续高频轮询消耗 CPU；
  - **Stage 2（精细确认）**：在 VBLANK 窗口内短轮询确认真实硬件刷新沿，锁存成功后更新 `vsyncPllAnchor`（`AnchorLocked`）；若 Stage 1 唤醒越过 VBLANK（`CoarseOvershoot`），立即清空 `vsyncPllAnchor = 0` 实现单帧自愈。
- **定时呈现相位判定（`NativeTimedPresent.h`）**：
  - 区分普通下一帧 `vsync` 时间戳（允许 `1 period + wake jitter <= P/16`）与显式延后呈现时间戳，防止相位偏移把 120 Hz 动画错误锁死在 60 Hz（`16.67 ms`）。
- **端到端观测**：开启 `gpu-trace=1` 可在内核 GPU 环形缓冲中联合记录显示到达、`fence_start`、`surf_ready`、硬件 `CTL_FLUSH` latch 时间戳及 `P1E10001` 影子树 fence 遥测（含 `>= 8 ms` 漏翻计数），与 `NativeMetal` 性能回归直接对齐。

---

## 3. 相关文档

- 主线 `NativeMetal` 架构与硬件基线：[README.md](README.md)
- `sheng` 120 FPS 与 ACK 融合路线：[SHENG_120FPS_ROADMAP.md](SHENG_120FPS_ROADMAP.md)
- `NativeMetal` 进度跟踪：[TODO_TRACKER.md](TODO_TRACKER.md)
- 共享内核启动参数与环境变量参考：[../m2v/GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md)
