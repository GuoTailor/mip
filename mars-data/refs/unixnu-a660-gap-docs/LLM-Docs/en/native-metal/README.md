# Mainline Native `Metal → Adreno 740` (`NativeMetal`) Architecture and Hardware Baseline

> **Language**: [简体中文](../../native-metal/README.md) | English

This document defines the **active mainline GPU architecture** `NativeMetal` on `sheng` (native `Metal → Adreno 740`, independent of `metal2vulkan-runtime` and Vulkan/Turnip), measured Adreno 740 hardware baselines, an overview of the **16 KiB CPU + 4 KiB GPU hybrid page table and SM8550 DPU 9.0 display pipeline**, and the phased implementation roadmap.

- **Current `NativeMetal` progress, PR merge log, negative results, and Phase 5 optimization TODOs**: See [TODO_TRACKER.md](TODO_TRACKER.md)
- **16 KiB CPU + 4 KiB SMMU (`ArmSmmu4K`) hybrid page table and SM8550 DPU 9.0 architecture**: See [HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md)
- **Legacy `m2v` archive (deprecated, not recommended for new ports)**: See [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md) for historical `m2v` regression benchmarks and 120 Hz pitfalls, and [../m2v/GPU_DEVELOPMENT_GUIDE.md](../m2v/GPU_DEVELOPMENT_GUIDE.md) for archived `m2v + Turnip` notes

## 1. Measured Adreno 740 (`sheng`) Hardware Contract and Ceilings

Data collected on `sheng` (SM8550-AB, Adreno 740 `chip_id=0x43050a01`, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`) under an isolated baseline without capture interference:

### 1.1 Hardware and Interface Contract

| Item | Measured Parameters |
| --- | --- |
| GPU chip & channel | `chip_id = 0x43050a01`; `AGXAccelerator` (`open_type=0x4147`, tunnel selector `0`, magic `0x4e544e4c`), kernel ABI v2 |
| On-chip GMEM | `3,145,728 B` (`3 MiB`) `@ 0x0000000001000000` |
| UBWC config | `ubwc_version = 4`, `highest_bank_bit = 16`, `ubwc_swizzle = 6`, `macrotile_mode = 1` |
| CPU / SMMU hybrid page tables | Default 16 KiB CPU pages (`CONFIG_XNU_ARM64_16K_PAGES=y`, `CONFIG_XNU_NATIVE_CS_HASH_CACHE=n`) paired with 4 KiB GPU SMMU (`ArmSmmu4K`: `va_start = 0x0000000100000000`, `va_size = 0x0000ffff00000000`, `input_bits = 48`, `output_bits = 40`); optional 4 KiB CPU fallback (`CONFIG_XNU_ARM64_16K_PAGES=n`, `CONFIG_XNU_NATIVE_CS_HASH_CACHE=y`) |
| Display pipeline & scanout | SM8550 DPU 9.0 + `GopFramebuffer` (`3048 × 2032 @ 120 Hz`, multi-layer composition, QSEED4, YUV/UBWC 4.0 direct scanout, bidirectional GPU/DPU sync, and 120 Hz VBLANK-anchored pacing; linear baseline `NGP_BGRX8888`, `stride = 12192`, `24,774,144 B`) |
| Linear texture alignment | `BGRA8 = 256 B`, `RGBA16F = 512 B`, `tex_buf_align_bgra8 = 256 B` |
| Reference Vulkan capability | Turnip Vulkan `1.4.354` (176 device extensions, supports NV12 / P010 bi-planar formats) |

### 1.2 Measurable Silicon Performance Ceilings

| Benchmark | Measured Peak | Conclusion and Follow-Up |
| --- | ---: | --- |
| `alu_fp32_fma` | `743.38 GFLOPS` (median `2.889 ms`) | Current OPP compute baseline |
| `alu_fp16_fma` | `746.00 GFLOPS` (median `5.758 ms`) | FP16 did not double FP32; investigate compiler/IR3/OPP attribution in Milestone 0B |
| SYSMEM Read / Copy / Write (32 MB) | `54.67` / `48.18` / `42.63 GB/s` | Beyond SLC at 64 MB, copy stabilizes around `40.3 GB/s` |
| 3K `BGRA8` Private (`dontcare` / `resolve`) | `18.68` / `17.66 GPix/s` | Compressed layout and on-chip GMEM fill ceiling |
| 3K `BGRA8` IOSurface Linear (`store`) | `2.78–4.22 GPix/s` | `4.2×–6.7×` slower than Private |
| 3K `RGBA16F` Private (`dontcare` / `resolve`) | `11.50` / `11.23 GPix/s` | HDR fill ceiling |
| 3K `RGBA16F` IOSurface Linear (`store`) | `1.59–2.43 GPix/s` | `4.6×–7.1×` slower than Private |

### 1.3 API Boundaries and Private SPI Baseline

- **7 bit-exact golden tests**: `function_constants_solid`, `msaa4x_depth_stencil_16vp`, `swizzle_blit_heap_indirect`, `edr_rgba16f_nocopy_linear`, `ycbcr_420v`, `ycbcr_420f`, `ycbcr_p010_x420`; `probe_tile_pipeline` is unsupported.
- **High-frequency private SPI**: Out of 145 desktop observations, `spi_newLinearTexture` occurred 142 times, `spi_requiredLinearTextureBPR` 2 times, and `degraded_msaa_single_sample` 1 time.

## 2. Technology Stack Split and Layered Architecture

```text
[macOS NativeAdrenoMetal.bundle (arm64e)]      [Tablet BusyBox initramfs (Linux)]
  Thin ObjC++ Frontend + RustPacBoundary.c       /init (mount sysfs/debugfs + firmware check)
         │ (batched repr(C) CommandPlan)         /bin/pm4-runner (static musl Rust)
         ▼                                       /opt/turnip/turnip-runner (isolated reference)
  ┌──────────────────────────────────────────────────────────────────────┐
  │ Rust Core Planner: Resource lifecycle / residency / aliasing /       │
  │                    sync graph / cache keys / replay orchestration    │
  └──────────────────────────────┬───────────────────────────────────────┘
                                 │ Coarse-grained repr(C) CommandBatch (relative offsets, no raw ptrs)
                                 ▼
  ┌──────────────────────────────────────────────────────────────────────┐
  │ C++ A740 PM4 Emitter: Pinned upstream Mesa a6xx.xml.h /              │
  │                       adreno_pm4.xml.h / fd6_pack.h + bounded IbWriter│
  └───────────────┬───────────────────────────────────────┬──────────────┘
                  │                                       │
         XnuAdrenoBackend                         LinuxMsmBackend
    (IOKit / IOSurface / SMMU / PAC)         (/dev/dri/renderD128 ioctl)

  [Isolated Compiler Layer C/C++]: Mesa AIR → SPIR-V → NIR → IR3 (C ABI shim returning raw IR3 + reflection)
```

- **Rust owns planning and resource lifecycles**: Unified management of BO/IOVA, `useResource`/`useHeap` residency, heap aliasing, fences, and retirement queues; one core drives both Linux and XNU backends via traits.
- **C++ owns the A740 PM4 emitter**: Directly `#include`s pinned upstream Mesa generated headers (`a6xx.xml.h`, `adreno_pm4.xml.h`, `fd6_pack.h`) to stay aligned with Turnip and `cffdump` without custom bitfield drift; all writes go through a bounds-checked `IbWriter`, with no planner state leaking into C++.
- **BusyBox initramfs (Linux) as tablet microbenchmark & regression target**: Fast RAM boot free of desktop interference; native `pm4-runner` is statically linked with musl, while reference `turnip-runner` runs as a separate process under `/opt/turnip` to prevent library state cross-contamination.
- **16 KiB CPU + 4 KiB GPU hybrid page table and SM8550 DPU 9.0 details**: See [HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md) (default `sheng` profile `CONFIG_XNU_ARM64_16K_PAGES=y` and `CONFIG_XNU_NATIVE_CS_HASH_CACHE=n` bridged by `ArmSmmu4K` into 4×4 KiB SMMU leaves, optional 4 KiB CPU compile profile, and DPU 9.0 multi-layer/QSEED4/YUV/UBWC 4.0/bidirectional sync/120 Hz pacing).
- **macOS Bundle linking & SPI details**: See [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md).

## 3. Seven Upfront Engineering Contracts

1. **Linux vs. XNU backend isolation**: The planner operates only on `ResourceToken`, `GpuAddress(va, address_space_generation)`, `FenceToken(backend_kind, ctx_id, generation)`, and `VisibilityContract`. Each backend implements six primitives (`allocate/import/map`, `make_gpu_visible`, `make_cpu_visible`, `submit`, `wait`, `retire`) and independently validates GMEM/UBWC eligibility.
2. **Pointer-free versioned `CommandBatch` ABI**: Batch header holds `magic | abi_major | abi_minor | total_bytes | header_bytes | feature_bits | backend_kind | address_space_generation | batch_id | command_count | resource_count | reloc_count | fence_count | checksum`. All internal tables use relative offsets; C++ consumes batches read-only and owns no resources.
3. **Proactive legal segmentation in `IbWriter`**: Checks worst-case packet length and BO/submission limits before emitting, splits only at legal cut points with cross-IB register restore and barriers, never splits unconditionally mid-render-pass, and returns `UnsplittablePass` when unsplittable. All unit tests run with ASan/UBSan and verify against `cffdump`.
4. **ObjC++ encoding and lease retirement**: Encoding writes only to the current encoder's immutable `CommandPlan` without per-draw Rust FFI calls; `commit` binds a `ResourceLease` and `FenceToken`; GPU completion events drive unified `retire`, handling submission failures, GPU resets, and WindowServer restarts. Rust wraps FFI entrypoints in `catch_unwind` so panics never cross FFI.
5. **RPC framing and fault isolation**: Prefer USB Gadget `CDC-ECM/NCM` while keeping a serial fallback; fixed headers carry length and `crc32`; per-session BO/byte/concurrency quotas reclaim automatically on disconnect. Any fault or hang immediately marks the session `poisoned`, dumps a fault snapshot first, and then resets the GPU and rebuilds a clean context.
6. **Boot self-check and `devcoredump` capture**: `/init` verifies `chip_id=0x43050a01`, SQE/GMU/zap firmware, and `devfreq` OPP; on fault, capture `/sys/class/devcoredump`, `/sys/kernel/debug/dri/*`, `dmesg`, and fault registers uniformly.
7. **Strict test-result taxonomy**: Classify every outcome into `pass`, `pixel_mismatch`, `sync_mismatch`, `missing`, `unsupported`, `fault`, or `hang`; unrun, skipped, or degraded cases never count as `pass`.

## 4. Phased Implementation Roadmap and 120 Hz Acceptance Criteria

### 4.1 Implementation Milestones

- **Milestone 0A (GMEM root-cause attribution)**: Compare explicit Vulkan, reconstructed `m2v` state, and auto vs. forced GMEM/SYSMEM on Linux `turnip-runner`; forced GMEM is diagnostic-only and never enters the default path without proof.
- **Milestone 0B (FP16 throughput attribution)**: Combine `devfreq` OPP, IR3 disassembly, and standalone instruction-level microbenchmarks to isolate why FP16 did not double FP32; launch direct `AIR → NIR → IR3` only if the compiler chain is proven primary.
- **Phase 1 (Tiered hardware replay loop)**: Stand up BusyBox + `pm4-runner` + isolated `turnip-runner`; support Tier 1 (7 bit-exact golden tests), Tier 2 (`.rd` distinguishing `rd_decode_pass` / `shader_binding_complete` / `resource_binding_complete` / `pixel_replay_available`), and Tier 3 (`metal_trace` flagging missing external textures as `requires_fixture`).
- **Phase 2 (Core contracts & dual-backend Compute/Blit)**: Freeze the 4 schemas, land native Compute/Blit on Linux, and bring up XNU parallel verification immediately once Linux passes (no silent fallback to legacy backends).
- **Phase 3 (8-level incremental 3D pipeline replacement)**: Progress sequentially through `Sysmem 3D` → `GMEM Binning & Resolve` → `UBWC` → `IOSurface & Display Scanout Sync` → `MSAA 4x / YCbCr / EDR` → `Indirect / Swizzle / Heap Aliasing` → `Multi-Queue Fence/Event` → `Continuous WindowServer Desktop`.
- **Phase 4 (Offline precompilation & full caching)**: Cache keys cover `device/chip`, `compiler_rev`, `shader_abi`, `function_constants`, `attachment_formats`, `sample_count`, `linked_functions`, `resource_layout`, `specialization`, and `driver_feature_bits`.
- **Phase 5 (Counter-driven 120 Hz optimization)**: Execute in order ("eliminate redundant resolves/cache maint → fix GMEM cost model → complete UBWC loop → legal pass fusion → cut CPU submission tax → tile/FP16/IR3 micro-tuning"), emitting a 9-dimension comparison report at each step.
- **Phase 6 (End-to-end macOS final sign-off)**: Cover Safari/Chromium/Electron (ANGLE/Dawn Metal), WebGL/WebGPU, H.264/HEVC/P010 YCbCr video, 8-hour idle + 2-hour mixed soak stability, 100 injected GPU resets with clean continuation, and 4-phase thermal steady-state power/frequency telemetry.

### 4.2 Three-Tier 120 Hz Acceptance Thresholds

| Tier | Covered Workload | Target Metrics |
| --- | --- | --- |
| Tier A | 120 Hz desktop, window dragging, standard web pages | `avg ≥ 118 FPS`, `p50/p95 ≤ 8.33 ms`, `p99 ≤ 12.5 ms`, `1% low ≥ 100 FPS`, deadline miss `≤ 0.5%` |
| Tier B | Liquid Glass / `backdrop-filter` / multi-window & video composition | `avg ≥ 110 FPS`, `p95 ≤ 10 ms`, `p99 ≤ 16.67 ms`, `1% low ≥ 85 FPS`, no ≥ 2 consecutive torn frames |
| Tier C | Heavy 3D / WebGPU | Solid `60 FPS` at 60 Hz; report actual sustainable frame rate and bottlenecks honestly at 120 Hz |
| Memory & Stability | 2-hour mixed soak, 100 app launch/close cycles, GPU resets | After 10 min idle `wired ≤ +128 MiB`; after 100 cycles `≤ +256 MiB`; reclaimable pools return within `±10%` after 2 h; stale `in-flight` count returns to zero after reset |

## 5. `bot-debug` Hardware Bringup and `nm01–nm04a` Progress (2026-11-30 Snapshot)

> For current status (including `NativeMetal#61`–`#64`, `Adreno740#33`–`#34`, and the 2026-12-04 `sheng` 8 GiB R1–R16 hardware acceptance), see [TODO_TRACKER.md](TODO_TRACKER.md) and [../reports/TestTodo.md](../reports/TestTodo.md).

- Progress status: Completed `nm01–nm04a` hardware iterations; PRs `#1`–`#18` merge (`e27eb32`), rebased `nm01–nm04a` (`9cc52ae`), and offline test-path cleanup (`87877ed`) are pushed to `UniXNU/NativeMetal` `feat/a740-bringup` (`nm04b` VSC binning deferred to the next phase)
- Verification results: Build: Passed; Unit tests: Passed (Schema / C++ ASan+UBSan / Mesa `cffdump` E2E / Rust 82/82 / macOS ObjC++ ASan+UBSan); Hardware: Passed on `846c4ae0` for 360 s automated `Obs5Bench` / `P1DISP01` / 3K CDC visual inspection (manual interactive verification for Chrome/Safari/Flutter/Krita/System Settings icons pending)
- Baseline: `NativeMetal` `feat/a740-bringup` hardware-tested `846c4ae0906b6d231c616dd7b6409ef47c123917` (bit-for-bit tree-identical rebased push `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b` onto merged PRs `#1`–`#18`, plus offline test-path cleanup `87877edc491c869bff5288178ee4d6609bce562b`; zero `m2v`/Turnip/Vulkan/`libLLVM` dependencies), `sheng` (macOS 27.3 `26C5035r`, `3048×2032 @ 120 Hz`), `gpu-bundle-system=1 gpu-dcvs-min=8 vsync=120 vsync-fixed=1`
- Results: `nm04a` fixed `obs5_pass_fusion_matrix` (`wrong=0`), achieved `2.474/2.497/2.502 ms` on `obs5_fetch_blend_heavy` (`2.35×` faster P99 than `m2v`), held `119.36 fps` on `obs5_blur_chain_3k_window`, beat `m2v` on `window_fullscreen_cycle` (`22.61 fps`, P95 `-48%`), `liquid_glass_drag` (`35.98 fps`, `5.3×`), and `safari_drag_and_scroll` (`28.70 fps`, `+32%`), reduced Wired memory by `829 MiB` and peak BO memory by `3.7×` with 0 faults and 0 Seatbelt denies; 3 desktop interaction scenes remain for `nm04b` (`OPT-NM2` VSC binning).
- Evidence: See [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md) for full milestone numbers, code-review closure, and CDC video recording usage; see [reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md](reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md), [reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md](reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md), [reviews/NM03_AUDIT_AND_NM04_PLAN.md](reviews/NM03_AUDIT_AND_NM04_PLAN.md), [reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md), and [reviews/NM04A_FINAL_AUDIT.md](reviews/NM04A_FINAL_AUDIT.md) for per-milestone review notes and optimization specs.
