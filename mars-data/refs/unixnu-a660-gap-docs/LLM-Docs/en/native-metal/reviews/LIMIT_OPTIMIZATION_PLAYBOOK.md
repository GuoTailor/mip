# NativeMetal (NativeGPU) Limit 120 Hz Optimization Playbook

> **Language**: [简体中文](../../../native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md) | English
> **Author**: Independent Audit (Independent Verifier & Architecture Researcher, source-verified against `NativeMetal@f617c53`, `ios-on-switch-lmao@e3f17fb2`, and pinned Mesa `85fda3b36405` Turnip/ir3)
> **Target Baseline**: [../M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md) (zero regressions, beat `m2v + Turnip` across every metric)

---

## 1. Starting Point: What `f617c53` Already Has vs Remaining High-Impact Levers

`NativeMetal@f617c53` already includes the first foundational wave:
- **Kernel channel (`084ad53` / `f617c53`)**: Method 19 `SubmitManifest`, `P0-B1` `cpu_tag` (including closed direct-map commit window), `R2-1` read-only shared status page (including `last_suspends` sync on fault), and memory-pressure trim.
- **PM4 & flush ordering (`cf5aa5a`)**: Mesa `tu6_emit_flushes`-aligned flush ordering, hot-path heap allocation cleanup, and `1 MiB` pooled IB BOs.
- **ObjC frontend & compiler (`b994114` / `ac441c8`)**: Switch-inspired render encoder slimming and dynamic state deduplication, LOD sampler cache, A740 const-load gating, and 9 Mesa NIR frontend optimization passes.

**Once `nm01` hardware measurements arrive, decisively beating `m2v` across every metric (desktop animations, 3K blur chains, `Obs5Bench`, Chrome 158 TestUFO 120 Hz, Safari, Wired/BO memory) hinges on 5 remaining high-ROI areas below.**

---

## 2. ROI-Prioritized Optimization Backlog (Data-Driven After `nm01`)

### Tier 1: Eliminate Structural GPU Bandwidth & Tile Overhead (Largest GPU Frame-Time Gains)

| ID | Optimization | Reference | Current `f617c53` Gap | Target Gain & Verification |
| --- | --- | --- | --- | --- |
| **OPT-NM1** | **In-GMEM `[[color(0)]]` Framebuffer Fetch (or Simple Blend Demotion to HW ROP Blend)** | Mesa Turnip `tu6_emit_input_attachments` (`TILE6_2` + `GMEM_BASE`) / Switch `fetch_free.h` + `blend_kill.h` | `batch_builder.rs:1644` demotes any pass with `pass_has_self_feedback` straight to **SYSMEM** (`FLUSH_PER_OVERLAP_AND_OVERWRITE`), forcing DDR round-trips on `obs5_fetch_blend_heavy` and WindowServer Liquid Glass. | Cut `obs5_fetch_blend_heavy` to `< 2.0 ms` (`>2.5×` faster than `m2v` `5.42 ms`); lift `WS GMEM` hit rate from `m2v`'s `1.76%` to `> 60%–85%`. |
| **OPT-NM2** | **Adreno 740 Hardware VSC Visibility Stream Binning Pass** | Mesa Turnip `tu_emit_binning_pass` / `VSC_PIPE_*` + `CP_SET_VISIBILITY_OVERRIDE=0` | `gmem_a740.cpp:1946` still sets `CP_SET_VISIBILITY_OVERRIDE=1`, brute-force replaying every draw across every `3048×2032` tile; multi-window / icon / text desktop frames waste VS & empty-tile work. | Substantial GPU savings on `window_drag`, `liquid_glass_drag`, `dock_minimize_cycle`, and complex browser DOMs; bypass binning pass below a draw-count threshold so fullscreen single-quad passes (`obs5_blur_chain`) pay zero overhead. |
| **OPT-NM3** | **Broader Intra-CB Pass Fusion + Transient `DontCare` Attachment Lifetime Pruning** | Switch `TegraGM20BMetalPassFusion.h` + `attachment_lifetime.h` | `fuse_legal_intra_cb_gmem_passes` currently covers only non-feedback identical-target GMEM pairs; combined with **OPT-NM1**, fuse more Liquid Glass / shadow chains and ensure transient blur targets stay `DontCare` + UBWC4 with zero unnecessary DRAM writeback. | Beat `m2v` on `obs5_blur_chain_offscreen` (`< 2.256 ms`) and `obs5_pass_fusion_plain_1k` (`< 0.372 ms`). |
| **OPT-NM4** | **Full UBWC4 Closure & `LRZ` (Low-Resolution Z)** | Mesa Turnip `tu_lrz.cc` + `fdl6_layout` | Audit UBWC4 adoption on private textures / blur intermediate RTs / depth targets across desktop & Chrome/WebGPU; enable `GRAS_LRZ_CNTL` / `LRZ_BUFFER_BASE` for depth-tested 3D/WebGPU workloads. | Lower DDR bandwidth on `obs5_blur_chain_3k` and heavy 3D/WebGPU scenes. |

### Tier 2: Eliminate CPU Recording, ObjC++, FFI & PM4 Emission Tax (Lock 120 Hz `P99 ≤ 8.5 ms`)

| ID | Optimization | Reference | Current `f617c53` Gap | Target Gain & Verification |
| --- | --- | --- | --- | --- |
| **OPT-NM5 (`PERF-2`)** | **Persistent Sub-Allocated PM4 Ring Arena (Zero-Copy IB Emission)** | Switch `parked_arena.cpp` + Turnip `tu_cs` sub-alloc | `cpp/pm4-a740` writes into `IbWriter`'s buffer, then Rust copies via `memcpy` into a pooled IB BO (up to 24 × 1 MiB). Sub-allocating from a persistent coherent PM4 ring BO advanced by retired fences removes both `memcpy` and IB BO proliferation. | Lower per-submit CPU time and lower `WindowServer` / idle process BO footprint. |
| **OPT-NM6 (`PERF-5`)** | **Compute & Blit Encoder Slimming + State Deduplication** | Switch `TegraGM20BMetalComputeEncoder` + `b994114` pattern | `b994114` slimmed `NMV2RenderCommandEncoder` only; `NMV2ComputeCommandEncoder` and `NMV2BlitCommandEncoder` still carry per-call locks, redundant binds, and transient tracking overhead (heavy in CoreImage/MPS/Chrome Skia compute). | Lower CPU recording cost for MPS, CoreImage, dynamic wallpaper, and blur chains. |
| **OPT-NM7** | **Zero-Alloc ObjC++ Hot Path (Encoder/CB Object Pool + `UseMemo` + `objc_layout.h`)** | Switch `object_pool.h` (`gm20bPoolInstances`), `use_memo.h` (64-entry epoch cache), `objc_layout.h` (direct ivar offsets) | Heavy 128-pass `WindowServer` frames still incur repeated `NMV2RenderCommandEncoder` / `NMV2CommandBuffer` alloc/dealloc, ARC retain/release, `NSMutableArray`/`NSMutableSet` dedup, and ~100+ `objc_msgSend` descriptor getters per pass. | Push `WindowServer` `c_mtl` well below `m2v` (`0.09–1.72 ms` -> `< 0.5 ms`) and approach zero steady-state hot-path `malloc`s per frame. |
| **OPT-NM8** | **Coarse-Grained `CommandPlan` FFI Batching + Lock-Free Submit Handoff** | `README.md` Contract 4 + Switch `handoff_queue.h` / `word_wait.h` (`UL_UNFAIR_LOCK` inheriting `CARender` RT priority) | `NMV2Blit/Compute/RenderEncoder` still issue per-operation `nm_v2_batch_*` FFI calls; also A/B inline commit vs lock-free async submit handoff for `WindowServer` `P95/P99`. | Remove FFI boundary churn and submit-thread priority decay; lift `window_fullscreen_cycle` / `dock_minimize_cycle` / `window_drag` FPS. |

### Tier 3: Shader IR3 / Cache / Memory Tightening

| ID | Optimization | Reference | Key Audit Checks | Target Gain |
| --- | --- | --- | --- | --- |
| **OPT-NM9** | **NIR/IR3 UBO Constant-RAM Promotion & FP16 Packing Audit** | Mesa `ir3_nir_analyze_ubo_ranges` / `nir_lower_mediump_vars` / `ir3_shader_nir_options` | Disassemble hot `WindowServer`/Blur/Skia shaders from `ir3_pipeline.cpp`: verify small UBOs promote to `CP_LOAD_STATE6` constant RAM (not repeated `ldc`), eliminate needless `cov.f16f32`/`cov.f32f16` round-trips, and verify FS does not accidentally drop to `IR3_SINGLE_ONLY` half-occupancy. | Unlock Adreno 740's `2.29 TFLOPS` native FP16 advantage. |
| **OPT-NM10** | **`3D-0` Cross-Process `.nmir3` System Cache Hit Rate + Idle Process BO `< 15 MiB`** | `NativeAdrenoMetalV2.mm:224` + M6.5 memory target | 1. Ensure `nm_v2_system_air_cache_dir()` checks `/System/Library/Extensions/NativeAdrenoMetal.cache/air-v3` (or `dladdr()` sibling) alongside `/Library/GPUBundles/...` under `gpu-bundle-system=1`, so Safari/`WebKit.GPU`/Chrome get 100% disk cache hits on first open.<br>2. Keep lazy `PVT_MEM`/IB/descriptor pools so idle resident Metal processes stay far below `m2v`'s `30–31 MiB` (target `< 10–15 MiB`/proc). | Eliminate cold-compile stutter and beat `m2v` on Wired/Live/Peak BO across the board. |

---

## 3. Iteration Discipline (Mandatory Hardware Regression Gate)

1. **Measure first, change cleanly**: `nm01` must produce a complete itemized comparison table against `M2V_REFERENCE_BASELINE.md`, letting real hardware bottlenecks (GPU ms vs CPU recording vs GMEM hits vs BO/Wired vs visual defects) pick the next iteration's target.
2. **P0 visual defects before or alongside micro-tuning**: If `nm01` `3048×2032` CDC captures still exhibit historical visual defects (e.g. 45° hexagonal capsules/chamfered corners, missing Finder folder icons or active Liquid Glass sidebar icons/white squares), fix root causes with **zero visual regressions**.
3. **Every build enforces all hard redlines**: `otool -L` zero Vulkan/Turnip/m2v, `0` GPU faults / panics / OODMEM / Seatbelt denials, RAM `fastboot boot` ONLY, and direct visual inspection of CDC PNGs.
