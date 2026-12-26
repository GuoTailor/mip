# 主线原生 `Metal → Adreno 740`（`NativeMetal`）架构与硬件基线

> **Language**: 简体中文 | [English](../en/native-metal/README.md)

本文档定义 `sheng` 平台当前**主线 GPU 架构** `NativeMetal`（脱离 `metal2vulkan-runtime` 与 Vulkan/Turnip 运行时的原生 `Metal → Adreno 740` 栈）、Adreno 740 硬件实测基线、**16 KiB CPU + 4 KiB GPU 混合页表与 SM8550 DPU 9.0 显示管线**概览，以及分阶段实施路线。

- **当前 `NativeMetal` 主线进度、PR 合并记录、负结果与 Phase 5 性能优化 TODO**：见 [TODO_TRACKER.md](TODO_TRACKER.md)
- **16 KiB CPU + 4 KiB SMMU（`ArmSmmu4K`）混合页表与 SM8550 DPU 9.0 架构详情**：见 [HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md)
- **历史 `m2v` 归档（已弃用，不建议新移植采用）**：回归对照指标与 120 Hz 避坑参考见 [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md)，历史 `m2v + Turnip` 指南见 [../m2v/GPU_DEVELOPMENT_GUIDE.md](../m2v/GPU_DEVELOPMENT_GUIDE.md)

## 1. Adreno 740（`sheng`）实测硬件契约与上限

数据采自 `sheng`（SM8550-AB，Adreno 740 `chip_id=0x43050a01`，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）无录制干扰隔离基线：

### 1.1 硬件与接口契约

| 项目 | 实测参数 |
| --- | --- |
| GPU 芯片与通道 | `chip_id = 0x43050a01`；`AGXAccelerator`（`open_type=0x4147`，tunnel selector `0`，magic `0x4e544e4c`），内核 ABI v2 |
| 片上 GMEM | `3,145,728 B`（`3 MiB`）`@ 0x0000000001000000` |
| UBWC 配置 | `ubwc_version = 4`，`highest_bank_bit = 16`，`ubwc_swizzle = 6`，`macrotile_mode = 1` |
| CPU / SMMU 混合页表 | CPU 默认 16 KiB 页表（`CONFIG_XNU_ARM64_16K_PAGES=y`，`CONFIG_XNU_NATIVE_CS_HASH_CACHE=n`）；GPU SMMU 维持 4 KiB 页粒度（`ArmSmmu4K`：`va_start = 0x0000000100000000`，`va_size = 0x0000ffff00000000`，`input_bits = 48`，`output_bits = 40`）；可选 4 KiB CPU 回退（`CONFIG_XNU_ARM64_16K_PAGES=n`，`CONFIG_XNU_NATIVE_CS_HASH_CACHE=y`） |
| 显示管线与扫描输出 | SM8550 DPU 9.0 + `GopFramebuffer`（`3048 × 2032 @ 120 Hz`，多层合成、QSEED4、YUV/UBWC 4.0 直扫、GPU/DPU 双向同步与 120 Hz VBLANK 锚定节拍；线性基线 `NGP_BGRX8888`，`stride = 12192`，`24,774,144 B`） |
| 线性纹理对齐 | `BGRA8 = 256 B`，`RGBA16F = 512 B`，`tex_buf_align_bgra8 = 256 B` |
| 参考 Vulkan 能力 | Turnip Vulkan `1.4.354`（176 项设备扩展，支持 NV12 / P010 双平面格式） |

### 1.2 芯片可测性能上限

| 测试项 | 实测峰值 | 结论与后续排查点 |
| --- | ---: | --- |
| `alu_fp32_fma` | `743.38 GFLOPS`（median `2.889 ms`） | 当前 OPP 算力基线 |
| `alu_fp16_fma` | `746.00 GFLOPS`（median `5.758 ms`） | FP16 未相对 FP32 翻倍，需在 Milestone 0B 排查编译器/IR3/OPP 归因 |
| SYSMEM 读 / 拷贝 / 写（32 MB） | `54.67` / `48.18` / `42.63 GB/s` | 64 MB 超出 SLC 后拷贝稳定约 `40.3 GB/s` |
| 3K `BGRA8` Private (`dontcare` / `resolve`) | `18.68` / `17.66 GPix/s` | 压缩布局与片上 GMEM 填充上限 |
| 3K `BGRA8` IOSurface Linear (`store`) | `2.78–4.22 GPix/s` | 较 Private 慢 `4.2×–6.7×` |
| 3K `RGBA16F` Private (`dontcare` / `resolve`) | `11.50` / `11.23 GPix/s` | HDR 填充上限 |
| 3K `RGBA16F` IOSurface Linear (`store`) | `1.59–2.43 GPix/s` | 较 Private 慢 `4.6×–7.1×` |

### 1.3 API 边界与私有 SPI 基线

- **7 组 bit-exact 黄金用例**：`function_constants_solid`、`msaa4x_depth_stencil_16vp`、`swizzle_blit_heap_indirect`、`edr_rgba16f_nocopy_linear`、`ycbcr_420v`、`ycbcr_420f`、`ycbcr_p010_x420`；`probe_tile_pipeline` 不支持。
- **高频私有 SPI**：桌面实测 145 条记录中，`spi_newLinearTexture` 142 次、`spi_requiredLinearTextureBPR` 2 次、`degraded_msaa_single_sample` 1 次。

## 2. 技术栈分工与分层架构

```text
[macOS NativeAdrenoMetal.bundle (arm64e)]      [平板端 BusyBox initramfs (Linux)]
  ObjC++ 薄前端 + RustPacBoundary.c              /init (挂载 sysfs/debugfs + 固件校验)
         │ (批量 repr(C) CommandPlan)            /bin/pm4-runner (静态 musl Rust)
         ▼                                       /opt/turnip/turnip-runner (独立对照进程)
  ┌──────────────────────────────────────────────────────────────────────┐
  │ Rust 核心计划层：资源生命周期 / 驻留 / 别名 / 同步图 / 缓存键 / 回放编排 │
  └──────────────────────────────┬───────────────────────────────────────┘
                                 │ 粗粒度 repr(C) CommandBatch (相对偏移，无裸指针)
                                 ▼
  ┌──────────────────────────────────────────────────────────────────────┐
  │ C++ A740 PM4 发射器：复用锁版本 Mesa a6xx.xml.h / adreno_pm4.xml.h /  │
  │                      fd6_pack.h + 有界分段 IbWriter                  │
  └───────────────┬───────────────────────────────────────┬──────────────┘
                  │                                       │
         XnuAdrenoBackend                         LinuxMsmBackend
    (IOKit / IOSurface / SMMU / PAC)         (/dev/dri/renderD128 ioctl)

  [独立编译层 C/C++]：Mesa AIR → SPIR-V → NIR → IR3（C ABI shim 返回原始 IR3 与反射元数据）
```

- **Rust 负责计划层与资源生命周期**：统一治理 BO/IOVA、`useResource`/`useHeap` 驻留、Heap 别名、Fence 与退休队列，一套核心通过 Trait 驱动 Linux 与 XNU 双后端。
- **C++ 负责 A740 PM4 发射器**：直接 `#include` 上游锁版本 Mesa 生成头文件（`a6xx.xml.h`、`adreno_pm4.xml.h`、`fd6_pack.h`），与 Turnip 及 `cffdump` 保持一致，避免自研位域生成器漂移；所有写入强制经过有界检查 `IbWriter`，不向 C++ 渗入计划层状态逻辑。
- **BusyBox initramfs (Linux) 作为平板微基准与回归端**：RAM 启动迅速，无桌面服务干扰；原生 `pm4-runner` 静态 musl 编译，上游 `turnip-runner` 独立进程放于 `/opt/turnip`，避免库状态交叉污染。
- **16 KiB CPU + 4 KiB GPU 混合页表与 SM8550 DPU 9.0 细节**：见 [HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md)（`sheng` 默认 `CONFIG_XNU_ARM64_16K_PAGES=y`、`CONFIG_XNU_NATIVE_CS_HASH_CACHE=n`，由 `ArmSmmu4K` 将 16 KiB 物理页展开为 4×4 KiB SMMU 叶表项；并说明可选 4 KiB CPU 编译配置与 DPU 9.0 多层/QSEED4/YUV/UBWC 4.0/双向同步/120 Hz 节拍）。
- **macOS Bundle 链接与 SPI 细节**：见 [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md)。

## 3. 七项前置工程契约

1. **Linux 与 XNU 后端隔离**：计划层仅操作 `ResourceToken`、`GpuAddress(va, address_space_generation)`、`FenceToken(backend_kind, ctx_id, generation)` 与 `VisibilityContract`。两后端各自实现 `allocate/import/map`、`make_gpu_visible`、`make_cpu_visible`、`submit`、`wait`、`retire` 六个原语，并各自核准 GMEM/UBWC 可行性。
2. **零裸指针版本化 `CommandBatch` ABI**：批次头包含 `magic | abi_major | abi_minor | total_bytes | header_bytes | feature_bits | backend_kind | address_space_generation | batch_id | command_count | resource_count | reloc_count | fence_count | checksum`。内部表全部使用相对偏移量，C++ 侧只读消费，不拥有资源所有权。
3. **`IbWriter` 主动合法分段**：写入前检查最坏包长与 BO/提交上限，在合法可切点分段并恢复跨 IB 寄存器状态与 barrier，禁止在 render pass 内无条件切段；不可切分时返回 `UnsplittablePass`。全部单测开启 ASan/UBSan 并与 `cffdump` 对拍。
4. **ObjC++ 编码与 Lease 退休**：编码阶段仅写入当前 encoder 的不可变 `CommandPlan`，不逐 draw 调 Rust FFI；`commit` 绑定 `ResourceLease` 与 `FenceToken`；由 GPU 完成事件驱动统一 `retire`，支持提交失败、GPU reset 与 WindowServer 重启后的批次废弃。Rust 侧统一 `catch_unwind`，禁止 panic 越过 FFI。
5. **RPC 帧协议与故障隔离**：USB Gadget 优先 `CDC-ECM/NCM` 并保留串口通道；固定帧头带长度与 `crc32`；单 session 实施 BO/字节/并发配额，断线自动回收。触发 fault/hang 时立即标记 session 为 `poisoned`，先落盘故障快照再执行 GPU reset 与重建干净 context。
6. **启动自检与 `devcoredump` 采集**：`/init` 校验 `chip_id=0x43050a01`、SQE/GMU/zap 固件与 `devfreq` OPP；故障时统一采集 `/sys/class/devcoredump`、`/sys/kernel/debug/dri/*`、`dmesg` 与 fault 寄存器。
7. **分类测试统计**：结果严格分为 `pass`、`pixel_mismatch`、`sync_mismatch`、`missing`、`unsupported`、`fault`、`hang` 七类，未执行、跳过或降级不计入 `pass`。

## 4. 分阶段实施路线与 120 Hz 验收标准

### 4.1 实施里程碑

- **Milestone 0A（GMEM 根因定性）**：在 Linux `turnip-runner` 上对比显式 Vulkan、还原 m2v 状态与自动/强制 GMEM/SYSMEM；强制 GMEM 仅用于诊断对照，未经证明不进默认路径。
- **Milestone 0B（FP16 吞吐定性）**：结合 `devfreq` OPP、IR3 反汇编与独立指令级微基准，定位 FP16 未翻倍根因；仅当证实编译链为主因时才立项 `AIR → NIR → IR3`。
- **Phase 1（分层硬件回放闭环）**：搭建 BusyBox + `pm4-runner` + 隔离 `turnip-runner`；实现 Tier 1（7 组 bit-exact）、Tier 2（`.rd` 区分 `rd_decode_pass` / `shader_binding_complete` / `resource_binding_complete` / `pixel_replay_available`）、Tier 3（`metal_trace` 缺外部纹理标 `requires_fixture`）。
- **Phase 2（核心契约与 Compute/Blit 双端接入）**：冻结 4 份 schema，完成 Compute/Blit 原生路径并在 Linux 通过后立即接入 XNU 并行验证（禁止静默回退旧后端）。
- **Phase 3（3D 管线 8 级逐层替换）**：依次推进 `Sysmem 3D` → `GMEM Binning & Resolve` → `UBWC` → `IOSurface 与显示扫描同步` → `MSAA 4x / YCbCr / EDR` → `Indirect / Swizzle / Heap Aliasing` → `多队列 Fence/Event` → `WindowServer 连续桌面场景`。
- **Phase 4（离线预编译与完整缓存）**：缓存键覆盖 `device/chip`、`compiler_rev`、`shader_abi`、`function_constants`、`attachment_formats`、`sample_count`、`linked_functions`、`resource_layout`、`specialization` 与 `driver_feature_bits`。
- **Phase 5（120 Hz 计数器驱动优化）**：按「消冗余 resolve/cache maint → 修 GMEM 成本模型 → 打通 UBWC 闭环 → 合法 Pass Fusion → 降 CPU 提交税 → Tile/FP16/IR3 微调」推进，每步输出 9 维对比报表。
- **Phase 6（macOS 端到端终验）**：覆盖 Safari/Chromium/Electron（ANGLE/Dawn Metal）、WebGL/WebGPU、H.264/HEVC/P010 YCbCr 视频、8 小时待机与 2 小时混压长稳、100 次 GPU reset 注入后继续工作验证，以及热稳态四段功耗/频点统计。

### 4.2 120 Hz 三档验收门槛

| 档位 | 覆盖负载 | 目标指标 |
| --- | --- | --- |
| A 档 | 120 Hz 桌面、窗口拖动、常规网页 | `avg ≥ 118 FPS`，`p50/p95 ≤ 8.33 ms`，`p99 ≤ 12.5 ms`，`1% low ≥ 100 FPS`，deadline miss `≤ 0.5%` |
| B 档 | Liquid Glass / `backdrop-filter` / 多窗口与视频合成 | `avg ≥ 110 FPS`，`p95 ≤ 10 ms`，`p99 ≤ 16.67 ms`，`1% low ≥ 85 FPS`，无连续 ≥ 2 帧撕裂 |
| C 档 | 重型 3D / WebGPU | 60 Hz 稳 `60 FPS`，120 Hz 如实报告可持续帧率与瓶颈 |
| 内存与稳定性 | 2 小时混压、100 次应用开关与 GPU reset | 空闲 10 min `wired ≤ +128 MiB`；100 次开关 `≤ +256 MiB`；2 小时后可回收池回基线 `±10%`；reset 后旧 `in-flight` 归零 |

## 5. `bot-debug` 实机点亮与 `nm01–nm04a` 阶段进度（2026-11-30 快照）

> 当前最新进度（含 `NativeMetal#61`–`#64`、`Adreno740#33`–`#34` 及 2026-12-04 `sheng` 8 GiB R1–R16 实机验收）见 [TODO_TRACKER.md](TODO_TRACKER.md) 与 [../reports/TestTodo.md](../reports/TestTodo.md)。

- 进度状态：已完成 `nm01–nm04a` 四轮实机迭代，PR `#1`–`#18` 合入（`e27eb32`）及变基后的 `nm01–nm04a`（`9cc52ae`）与测试工具路径清理（`87877ed`）均已推送至 `UniXNU/NativeMetal` `feat/a740-bringup`（`nm04b` VSC 分箱预留为下一阶段）
- 验证结果：构建：通过；单测：通过（Schema / C++ ASan+UBSan / Mesa `cffdump` E2E / Rust 82/82 / macOS ObjC++ ASan+UBSan）；实机：通过（基于 `846c4ae0` 完成 360 s 自动化 `Obs5Bench` / `P1DISP01` / 3K CDC 视觉核验；Chrome/Safari/Flutter/Krita/System Settings 图标手工交互复验待执行）
- 适用基线：`NativeMetal` `feat/a740-bringup` 实测 `846c4ae0906b6d231c616dd7b6409ef47c123917`（合并 PR `#1`–`#18` 后变基推送等价树提交 `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b`，另附测试路径清理 `87877edc491c869bff5288178ee4d6609bce562b`；零 `m2v`/Turnip/Vulkan/`libLLVM` 依赖）、`sheng`（macOS 27.3 `26C5035r`，`3048×2032 @ 120 Hz`）、`gpu-bundle-system=1 gpu-dcvs-min=8 vsync=120 vsync-fixed=1`
- 结果：`nm04a` 修复 `obs5_pass_fusion_matrix`（`wrong=0`），`obs5_fetch_blend_heavy` 达 `2.474/2.497/2.502 ms`（P99 快于 `m2v` `2.35×`），`obs5_blur_chain_3k_window` 稳 `119.36 fps`，`window_fullscreen_cycle`（`22.61 fps`，P95 `-48%`）、`liquid_glass_drag`（`35.98 fps`，`5.3×`）与 `safari_drag_and_scroll`（`28.70 fps`，`+32%`）全面超越 `m2v`，Wired 内存低 `829 MiB`、BO 峰值低 `3.7×`、0 故障/0 Seatbelt 拒绝；仅余 3 项桌面交互场景待 `nm04b`（`OPT-NM2` VSC 分箱）收敛。
- 依据：完整阶段数据、代码审查闭环与 CDC 视频录制工具用法见 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)；逐轮深度评审与优化规格见 [reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md](reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md)、[reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md](reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md)、[reviews/NM03_AUDIT_AND_NM04_PLAN.md](reviews/NM03_AUDIT_AND_NM04_PLAN.md)、[reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md) 与 [reviews/NM04A_FINAL_AUDIT.md](reviews/NM04A_FINAL_AUDIT.md)。
