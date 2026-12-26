# NativeMetal Legacy Pruning & Switch iPadOS Limit Architecture Spec (`nm04`)

> **Language**: [简体中文](../../../native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md) | English

- **Audited Codebase**: `NativeMetal@120c6f9` (equivalent rebased commit `0f46e9e`; covering `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm`, `NativeMetal/rust/native-metal-v2-ffi/src/lib.rs`, `NativeMetal/rust/metal-plan/src/batch_builder.rs`, `NativeMetal/cpp/pm4-a740/src/emitter.cpp`, `NativeMetal/rust/backend-xnu-adreno/src/lib.rs`)
- **Upstream References**: Switch iPadOS `brunostjohn/ios-on-switch-lmao @ f2c3ef23` (`drivers/TegraGM20BMetal/{state_segment.h,take_pool.h,render_encoder.h,object_pool.h,use_memo.h,objc_layout.h,plan/plan_fusion.cpp,TegraGM20BMetalNoCopy.mm}`) & Mesa Turnip `85fda3b36405`.

---

## 1. Six Verified Redundant Legacy Paths to Prune in `nm04`

Today, every WindowServer `MTLCommandBuffer` (~80–120 render passes, ~300 draws) crosses **4 layers of serialization, copies, and mutex locks** largely inherited from Stage-A Linux `harness-host` <-> `runner-tablet` TCP RPC and `drm/msm` bringup:

| # | Redundant Legacy Path (Exact `file:line`) | Measured Per-Frame / Per-Draw Waste | Pruning Action & Impact |
|---|---|---|---|
| **P1** | **Dead Stage-A `drm/msm` `bo_refs` / `relocs` / `fences` pipeline** (`NativeMetal/cpp/pm4-a740/src/emitter.cpp:354-L376`, `564`, `1038`, `3722-3724`) | `emitter.cpp` builds CSR `reloc_offsets`/`reloc_sorted`, O(N²) `unique_bos`, `attach_refs_for()`, and runs **3 `std::malloc` + `std::memcpy` calls** per submit, yet macOS `XnuAdreno` (`NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:5143-L5208`) reads them **`0` times** and immediately calls `free`! | Add `NM_PM4_EMIT_FLAG_NO_RELOC_TABLES` (default ON for macOS `XnuAdreno`): skip CSR reloc indexing, `unique_bos`, `attach_refs_for()`, and all 3 `malloc+memcpy` tables (keep enabled only for `linux-msm`/tests). |
| **P2** | **In-process pseudo-RPC wire serialization + CRC32 + 7× FFI `malloc/memcpy` bounce** (`NativeMetal/rust/metal-plan/src/batch_builder.rs:1530-L1540`, `NativeMetal/cpp/pm4-a740/src/emitter.cpp:3714-L3726`, `NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1509`) | `freeze_to_batch_inprocess()` still serializes every command/resource/reloc into a fresh `Vec<u8>` AND computes full-blob **CRC32** -> C++ `nm_command_batch_validate_opts()` re-scans the blob -> every GMEM pass constructs fresh heap `preamble_scratch`/`body_scratch` `IbWriter`s -> `7× malloc+memcpy` returns `NmPm4SegmentedResult` -> Rust `copy_nonoverlapping`s into an IB BO. | (1) Introduce **structured in-process view ABI** (`NmInProcessBatchView`: direct slice pointers for `commands`/`resources`/`payload`, zero `Vec<u8>` packing, zero CRC32); (2) reuse persistent per-device/TLS `preamble_scratch`/`body_scratch` in C++; (3) emit directly into **`PERF-2` Persistent PM4 Ring Arena** (§2.3), eliminating `7× malloc+memcpy` and the second IB copy. |
| **P3** | **5–10 Obj-C -> Rust FFI `Mutex` round-trips per draw** (`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:16422-L17045`, `NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:3950`) | Each `_flushDrawState` issues separate FFI calls (`bind_pipeline`, `set_fs_prefetch`, `set_viewport`, `set_blend_color`, `set_depth_bias`, `set_depth_stencil`, `set_graphics_bindless`, `set_graphics_constants`, `set_vertex_buffers`, `draw_primitives`), each locking `b.plan.lock()` (`std::sync::Mutex`) on a single-threaded CB! | Collapse into one **`nm_v2_batch_commit_draw_bundle(...)`** (dirty-bitmask packed state + draw in 1 FFI call, 1 lock); add Obj-C `UseMemo` epoch filter in front of `nm_v2_batch_use_resource`. |
| **P4** | **Per-pass Obj-C heap allocs + ~80 `objc_msgSend` descriptor reads** (`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:12291-L12340`) | Every render pass allocates `passTextures = [[NSMutableArray alloc] init]` + `[[NMV2RenderCommandEncoder alloc] init]` and runs ~80 `objc_msgSend` getter calls across 8 color + depth/stencil descriptors (~8,000 msgSends + 200 allocs per 100-pass WS frame). | (1) Replace `passTextures` with fixed stack array `id[18]` (landed in `nm04a`); (2) ~~pool `NMV2RenderCommandEncoder`/`Blit`/`Compute` Obj-C instances~~ (**REJECTED in `nm04a` review**: callers may retain an ended encoder under ARC, risking dangling-pointer/aliasing UAF; see [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)); (3) adopt Switch `objc_layout.h` runtime-introspected ivar offset reads for `MTLRenderPassDescriptorInternal` (with safe getter fallback). |
| **P5** | **`PERF-5` Compute/Blit lock churn & writable `setBytes:` standalone BO alloc** (`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:16680-L16710`) | Compute/Blit acquires `NMV2_LOCK(_cmdBuf)` & calls `nm_v2_batch_use_resource` per slot; any unreflected or writable `setBytes:` triggers a standalone `nm_v2_alloc_transient_bo_ex`. | Coalesce Compute/Blit into single-lock batch lease registration; route CB-scoped writable `setBytes:` to a dedicated 64B-isolated writable data arena slice (zero extra `BO_ALLOC`). |
| **P6** | **Full 250–400 dword PSO emission on every bind** (`NativeMetal/cpp/pm4-a740/src/emitter.cpp:528-L583`, `NativeMetal/cpp/pm4-a740/src/sysmem_3d.cpp:1667`) | Re-binding the same PSO (or only changing `cullMode`/`fillMode`) re-emits the full 250–400 dword pipeline stream; also ensure non-diagnostic builds emit zero extra debug `CP_EVENT_WRITE7`. | Near-term (`nm03`): `PassInnerState` incremental diff (emit only 2 `GRAS_SU_CNTL` regs when only cull/winding/fill changes); `nm04`: A740 native **`CP_SET_DRAW_STATE`** (§2.2). |

---

## 2. Switch iPadOS × Mesa Turnip `nm04` Limit Architecture (ROI-Ordered)

### Pillar 1 (Biggest GPU Frame-Time Win): `OPT-NM2` (A740 Hardware VSC Visibility Stream Binning)
- **Gap**: Even after `OPT-NM1` (`nm03`) brings `[[color(0)]]` into GMEM + IB2, `emitter.cpp` still hardcodes `CP_SET_VISIBILITY_OVERRIDE = 1` (zero HW binning), forcing all 16–48 tiles of `3048×2032` to replay 100% of every WindowServer draw!
- **Mesa Turnip `85fda3b36405` Design**:
  - Allocate 1 persistent device-scoped VSC BO set (`prim_strm` + `draw_strm` + `vsc_size_buf`, using `tu_cmd_buffer.cc:2758` `update_vsc_pipe` math; ~1–2 MiB for 32 pipes at `3048×2032`).
  - Gate binning strictly on **`total_tiles > 1 && draw_count >= N` (e.g., `>= 8`)**:
    1. Emit `FD_VSC_BINNING_START` -> `CP_SET_MARKER(RM6_BIN_VISIBILITY)` -> replay IB2 with binning VS (`RB_RENDER_CNTL.BINNING_PASS=1`) -> `FD_VSC_BINNING_END`.
    2. In render tiles, set `CP_SET_VISIBILITY_OVERRIDE = 0` + `CP_SET_BIN_DATA5` / `CP_SET_BIN_DATA5_OFFSET` per tile so hardware culls off-tile windows/primitives automatically!
    3. Keep small passes (`draw_count < 8` or `total_tiles == 1`) at `CP_SET_VISIBILITY_OVERRIDE = 1`.
  - **Verification Gates**: Verify `VSC_OVERFLOW` fallback, Level-1 preemption compatibility at `CP_SET_MARKER` boundaries, and isolated A/B telemetry on `window_drag`, `control_center`, `dock_minimize_cycle`, and `window_max_restore_tile`.

### Pillar 2 (IB1 Shrink × CPU Emit Win): Switch `state_segment.h` -> A740 Native `CP_SET_DRAW_STATE`
- **Switch Pattern** (`drivers/TegraGM20BMetal/state_segment.h:1-67`): Pre-compile each PSO's immutable register stream ONCE at PSO creation into a deduplicated, append-only GPU-resident `StateSegmentHeap`; binding writes only a tiny pointer instead of copying hundreds of dwords per draw.
- **A740 Native Mapping**: Adreno 740 **`CP_SET_DRAW_STATE` (SDS)** is the hardware equivalent (and works directly with VSC binning so culled tiles never even fetch the state block!):
  - Pre-emit immutable `SP_VS/PS_*`, `VPC_*`, `VFD_*`, `RB_MRT_*` blocks once at `NMV2RenderPipelineState` creation into a 16B-aligned append-only 64 KiB `StateSegment` BO.
  - Per-bind cost in IB1/IB2 drops from **~350 dwords -> 3 dwords (`-99%`!)**; dynamic `cullMode`/`frontFacingCw`/`fillMode` emits only `GRAS_SU_CNTL`.

### Pillar 3 (`PERF-2` + Zero-Copy Direct Emit): Persistent Coherent PM4 Ring Arena
- **Switch Pattern** (`take_pool.h` + `36cc3ba0`): Emit directly into a persistent GPU-mapped command ring, advancing tail via 0-trap status page fences, passing only `(bo_handle, iova_offset, bytes)` to submit.
- **NativeMetal Adaptation**:
  - Keep `freeze_to_batch()` + CRC32 strictly for Stage-A Linux `harness-host` / offline schema tests.
  - Route macOS `XnuAdreno` through **Structured View -> Persistent 4–8 MiB Coherent PM4 Ring Arena** (containing IB1 + 64B-aligned IB2 tail + `OPT-NM1` descriptor tail), deleting wire `Vec<u8>` serialization, CRC32, `nm_command_batch_validate_opts` re-scan, `7× malloc+memcpy`, and `backend-xnu-adreno` IB BO copy in one sweep.

### Pillar 4 (Frontend CPU Tightening): Stack `passTextures` + `objc_layout.h` + Draw Bundle FFI + Extended `PassFusion`
- **~~`object_pool.h` / `TakePool` Obj-C encoder pooling~~ (REJECTED in `nm04a`)**: This historical draft proposed pooling `NMV2RenderCommandEncoder` / `Blit` / `Compute` Objective-C instances, which was subsequently rejected during `nm04a` review because callers may retain an ended encoder under ARC (dangling-pointer/aliasing UAF; see [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)). Only the stack-allocated `passTextures[18]` replacement for `NSMutableArray` was adopted.
- **`objc_layout.h`**: Runtime-introspect `MTLRenderPassDescriptorInternal` / attachment ivar offsets once via `ivar_getOffset` + type-encoding guard (fallback to standard getters on unknown subclasses), cutting ~8,000 `objc_msgSend` calls per WS frame.
- **`nm_v2_batch_commit_draw_bundle` + `UseMemo`**: Single FFI + single lock per draw; `UseMemo` suppresses duplicate `nm_v2_batch_use_resource` calls.
- **`TegraGM20BMetalPassFusion.h` + `DontCare` Store Elimination**: Fuse adjacent GMEM passes across read-only state/constant updates when targets match and no write hazard intervenes, and elide dead DDR `BLIT_EVENT_STORE` when subsequent passes `LoadAction::Clear` or attachments are transient `DontCare`.

---

## 3. Recommended Execution Sequence & Acceptance Bar

| Milestone | Scope | Hard Acceptance Bar (vs `m52-final`) |
|---|---|---|
| **`nm03` (iteration ended; targets below not all met; see [NM03_AUDIT_AND_NM04_PLAN.md](NM03_AUDIT_AND_NM04_PLAN.md))** | `NM02` audit P0-1..P0-5 (16B icons + `initLimits`, 16K noCopy dedup, 256K slab, Phase A state diff + **`OPT-NM1` GMEM `[[color(0)]]`**) | Target: 14+ System Settings icons 100% crisp; `trunc=0`, `e1 fb<=1`, `am=0`, `BO_ALLOC<1,500`, `control_center fw50 <= 5.5 ms`, `obs5_fetch_blend_* wrong=0`, 0 faults (measured `trunc=1,262`, `e1 fb=539`, `obs5_pass_fusion_matrix wrong=500`; icons pending manual check) |
| **`nm04` (this spec)** | **Pruning P1–P5** (kill `drm/msm` reloc tables, `PERF-2` PM4 ring, Draw Bundle FFI, stack `passTextures[18]`, `PERF-5`; Obj-C encoder pooling rejected) + **`CP_SET_DRAW_STATE` (`StateSegment`)** + **`OPT-NM2` A740 HW VSC Binning** (split into `nm04a` pruning+PM4 ring+SDS / `nm04b` VSC isolated A/B) | Every desktop scene (`window_drag`, `dock_minimize_cycle`, `window_max_restore_tile`, `window_fullscreen_cycle`, `control_center`, `safari_*`) **matches or beats `m52-final`**, WS IB1 `p50 < 40 KiB`, `[gpu slow] < 80`, Wired `< 1.7 GiB`, BO Live `< 250 MiB` |
| **`nm05` (full-app bar)** | Extended `PassFusion` + `DontCare` elision + manual interactive verification (Chrome 158 TestUFO 120 Hz + Bing, Safari, Flutter LocalSend, Krita 5, Settings icons, `Macintosh` dynamic wallpaper, live drag & traffic-light zoom) | **Zero visual regressions + 100% metrics meeting or beating `M2V_REFERENCE_BASELINE.md`** |
