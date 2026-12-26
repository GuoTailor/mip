# NativeMetal `nm02` Hardware Audit & `nm03` Limit Optimization Blueprint

> **Language**: [简体中文](../../../native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md) | English

- **Tested Build**: `nm02` (`NativeMetal@120c6f9`, equivalent rebased commit `0f46e9e`, single 360 s `bot-debug` run)
- **Baseline**: [M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md) (`m52-final` / `m50-final-unified`)
- **Redlines**: `0` GPU faults, `0` panics, `0` OODMEM, `0` Seatbelt denies, `0` `m2v`/Turnip/Vulkan/LLVM, RAM-only `fastboot boot`; exact `UEFI #9` + `Adreno740@18384cb4` + `GopFramebuffer@96c18349` alignment.

---

## 1. `nm02` Hardware Summary: Confirmed Wins vs Remaining Gaps

### Confirmed Wins (vs `nm01` and `m52-final`)
- **`obs5_blur_chain_3k_window`**: `119.34 fps` (`0%` dup, `inline=3,822/3,822`), **`fw50 = 2.03 ms`** (**-45%** vs `nm01`'s `3.71 ms`, **-41%** faster than `m52`'s `3.43 ms`); `obs5_blur_chain_3k_bordered` hit `117.39 fps` (`fw50 = 2.78 ms` vs `m52` `3.18 ms`).
- **`obs5_pass_fusion_plain_1k`**: `0.24 ms` P50 (**-31%** faster than `m52` `0.35 ms`); `obs5_fetch_blend_heavy` `4.62 ms` (beats `m52` `5.17 ms`).
- **Memory & BO footprint crushes `m52`**: Wired `1.20–1.62 GiB` (`0/0` swap), GPU BO Live/Peak/Idle = `179 / 322 / 2 MiB` (vs `m52` `830 / 1,584 MiB`).
- **Dual-ring preemption + IB2**: `1,907` clean preemption switches (`56 µs`, `3×` `nm01`); 1 known A740 idle-ring `ring 1 -> ring 0` switch timeout recovery (`fence=9065`, `rptr==wptr==0x1030`, `restarts=1, failed=0`).
- **CDC `3048×2032` visual audit**: `offwindow_t335s.png` & `offwindow_t350s.png` are spotless (desktop, widgets, Liquid Glass Dock, 18 icons); `offwindow_t090s.png` reproduced **12 blank System Settings SF-symbol squircles** (see §2.1).

### Root-Cause Gaps Behind Desktop Animation Choppiness (`nm02` vs `m52-final`)

| Metric / Scene | `m52-final` (`m2v`) | `nm02` (`120c6f9`) | Delta | Verified Root Cause |
|---|---:|---:|---:|---|
| `control_center` `fw50` | `5.75 ms` | **`12.19 ms`** | **2.12× slower** | Per-draw `[[color(0)]]` barrier forces entire pass to SYSMEM + CCU flush/WFI |
| `dock_minimize_cycle` fps / `fw50` | `17.08 fps` / `2.98 ms` | **`11.77 fps` / `4.92 ms`** | `-31%` fps / `+65%` fw | Same + `e1 fb=41` (vs `0`) + `BO_ALLOC` churn |
| `window_max_restore_tile` fps / `fw50` | `10.68 fps` / `4.75 ms` | **`7.26 fps` / `6.78 ms`** | `-32%` fps / `+43%` fw | Same + `e1 fb=53` (vs `0`) |
| `window_fullscreen_cycle` fps | `20.93 fps` | **`17.33 fps`** | `-17%` | Same + `e1 fb=24` (vs `0`) |
| Unique `[gpu slow]` (`>8ms` / `>16ms`) | `97` / `12` | **`264` / `20`** | **2.7× more** | WS SYSMEM fallback + no HW VSC binning |
| `[gpu slow]` IB1 size (`p50` / `max`) | `45` / `152 KiB` | **`264` / `709 KiB`** | **5.9× larger** | SYSMEM bypasses IB2 + full pipeline state re-emitted per bind |
| `[obs3 ws]` `inc[5](trunc)` / `am` / `mc` | `0` / `0` / `63` | **`2,177` / `392` / `185`** | Severe regression | `newBufferWithBytesNoCopy:` lacks page dedup; 64+ tiny `impw` BOs overflow 40 slots |
| `[mfb e1] fb` (global fallback) | **`1`** (`0.01%`) | **`1,185`** (`12.7%`) | **1,185×** | **1:1 causal link** with `trunc` (`Adreno740` incomplete manifest forces E1 fallback) |
| `[obs3 ws]` `ckib` / `[submit us] publish` | `447 MiB` / `0.017 ms` | **`5.87 GiB` / `0.055 ms`** | **13× bytes / 3.2× us** | `2,177` whole-table cleans from `trunc` + `sskip=0` |
| `[bo memory]` `BO_ALLOC` / `<=64K` live | `975` / `324` | **`8,229` / `985`** | **8.4×** | `newBufferWithLength:` & small textures lack slab sub-allocator (`1.79 s` `BO_MAP+FREE`) |

---

## 2. File:Line Root Causes & `nm03` Blueprint

### P0-1: System Settings 12 Blank SF-Symbol Icons (Verify BOTH NativeMetal + Upstream PR Pairing)
1. **NativeMetal root cause (exact match to upstream `AdrenoMetal PR #74` `e0d8c3c`)**:
   - `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17671-L17672` currently returns **`32`** for `iosurfaceReadOnlyTextureAlignmentBytes` and `iosurfaceTextureAlignmentBytes`.
   - CoreImage `CIMetalTextureCreateFromPaddedIOSurface` / IconFoundation align SF-Symbol IOSurface rows to **16 bytes** (e.g., `72×52` `bpr=288`, `36×26`/`38×38` `bpr=160`, and the 12 blank icons with `bpr % 32 == 16`), so answering `32` silently drops those white foreground glyphs.
   - **Fix**: Change both selectors to return **`16`** (keep non-IOSurface linear alignment at `64`). Static review of `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:1023`, `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:18518`, and shadow upload/writeback (`L3694`) shows any `<64B` stride routes through the 64B shadow path; **add unit tests for 16/32/64B stride, non-zero offset, unpadded tail row, bi-planar, and CPU/GPU alternating writes**.
2. **Upstream `UniXNU` M5 icon-cache PR pairing (`57accbdc` + `dee11203`)**:
   - `UniXNU` `scripts/build-boot-runtime.py:271-315` (`clear_stale_icon_caches`) hashes `/System/Library/Extensions/NativeAdrenoMetal.bundle/Contents/Resources/gpu-build.json` (silently `exit 0` if missing!) and `icon_cache_job()` runs only when `manual-session=1`.
   - **Checklist**: (a) Verify `nm03` stamps a fresh `NativeAdrenoMetal.bundle/Contents/Resources/gpu-build.json` with the `nm03` commit SHA; (b) on persistent `/Data` in automated `bot-debug`, clear stale `iconservices` stores left by `nm01`/`nm02` (or trigger `clear_stale_icon_caches`) so `offwindow_t090s.png` validates freshly rendered `nm03` icons.

### P0-2: Eliminate `trunc=2,177` / `e1 fb=1,185` / `am=392` / `publish 0.055 ms`
- **Timeline proof**: In `slots.txt`, at `t=344s` WS `imp175 = 23 BOs (79.7 MiB)` with `trunc/+fb = 0`; at `t=346s` it jumps to `87 BOs (80.6 MiB)` (**`+64` BOs = only `+836 KiB` ≈ `13 KiB/BO`**), immediately spiking `trunc` and `e1 fb` 1:1 (`+85 / +85`); at `t=352s` it returns to `25 BOs` and `trunc`/`fb` stop (`+0`).
- **Code**: `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17995-L18045` (`newBufferWithBytesNoCopy:` imports every call as a fresh RW `3u` BO -> `am=392` same-page aliases), `NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:5018`, `NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1226`.
- **Fix & Safety Rules**:
  1. Add lightweight per-source (`noCopy` vs `IOSurface`) import attribution to confirm all `+64` tiny BOs.
  2. Implement **page-range refcounted import-root reuse** for `newBufferWithBytesNoCopy:` keyed by verified backing identity (`vm_object_id` + full page range + perms + AS gen), creating lightweight views per buffer while preserving per-buffer `deallocator` and GPU fence lifetimes.
  3. **NEVER** omit `impw` BOs from the manifest just because `!entry.is_write` (CPU->GPU clean is still required before GPU read).
  4. **NEVER** trust `mach_vm_region` current prot alone for coherent RO (writable alias / remap / COW hazard).
  5. **NEVER** silently drop entries >40 while claiming `COMPLETE` (keep incomplete + whole-table fallback intact).

### P0-3: Cut `BO_ALLOC=8,229` (`<=64K: 985 live`) -> `<1,500`
- Confirmed: Per-CB transient data/descriptor arenas (`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:7302`, `10924`) are **already pooled**; the `8.4×` churn is from `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17964` and small transient textures.
- **Fix (Switch iPadOS / `NativeMetalBufferArena` pattern)**:
  - Add a bounded **slab sub-allocator** for normal `<=64 KiB` owned buffers (grouped by storage/cache mode, returning offset+len views).
  - Recycle a slice **strictly after BOTH Obj-C release AND last-use GPU fence completion** (0-trap status page retire); preserve `contents`, sync, heap/alias, and error-rollback semantics.
  - Pool fully idle slabs with a tight cap; drain on memory pressure, device fault, or AS gen bump. Keep large textures and no-copy imports independent. Target: `BO_ALLOC < 1,500`, live BO `< 300 MiB`.

### P0-4: Unlock 120 Hz Desktop Animation Smoothness (`control_center 12.19 ms`, WS IB1 `264–709 KiB`)
- **Root Cause**: `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17014` emits `nm_v2_batch_barrier` before every `[[color(0)]]` draw -> `NativeMetal/rust/metal-plan/src/batch_builder.rs:2071-L2104` + `NativeMetal/cpp/pm4-a740/src/emitter.cpp:1709` downgrade every FB-fetch pass (`obs5_fetch_blend_*`: `0` GMEM / `45` SYSMEM, plus Control Center, Dock, Liquid Glass, zoom) to **SYSMEM**, bypassing IB2 (`emitter.cpp:1186`) and inserting per-draw `CCU_FLUSH + WFI + UCHE_INVALIDATE`; `emitter.cpp:528` also emits full pipeline state on every bind.
- **Staged Sequence**:
  1. **Phase A (immediate in `nm03`)**: Add lightweight pass-mode / fallback-reason / IB1 packet-class counters; add Switch-inspired safe cross-draw/encoder state & descriptor dedup (`UseMemo` epoch lease dedup, skip redundant `emit_render_pipeline_state` / dynamic state).
  2. **Phase B (`nm03`/`nm04` main GPU win: `OPT-NM1` GMEM `[[color(0)]]`)**: Keep FB-fetch passes in **GMEM + IB2** via `TILE6_2` + `GMEM_BASE` input-attachment reads (Turnip `tu6_emit_input_attachments`), keeping non-FB barriers & UAV sync intact; pixel-gate on `obs5_fetch_blend_order/heavy` first.
  3. **Phase C (`nm04`/`nm05`: `OPT-NM2` A740 HW VSC Binning)**: Isolated A/B once GMEM FB-fetch is pixel-clean, validating VSC capacity, overflow, preemption, and small-draw overhead.

### P0-5: `nm02` P2 Hardenings (Fold into `nm03`)
1. `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:9970`: Close late-shadow-root registration window on inline `[cb commit]`.
2. `NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1315`: Reject overlapping IB1/IB2 patch offsets (`|a - b| < 4`) before patching.
