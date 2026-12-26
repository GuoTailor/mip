# GPU Core Path Source Audit Record (2026-11-29)

> **Language**: [简体中文](../../m2v/GPU_SOURCE_AUDIT_2026-11-29.md) | English

> [!WARNING]
> **Deprecated / Legacy Reference (Not Recommended for New Ports)**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and archived for historical reference only. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all new ports and active development.

This record summarizes the pre-merge 7-repository source audit for the `sheng` GPU 120 Hz optimizations and Phase 2 fixes prior to merging into `UniXNU`, closed defect verifications, and the pixel-coordinate proof of the Chrome 158 TestUFO sparse-sampling 2:1 ratio.

## 1. Audit Scope and Final Baseline

The audit covers all changes after M4.8 through the 7-repo upstream merge (including Wave 3 `R2-1`/`R3-1`, M5–M8 fixes, the Mesa Darwin `os_misc.c` fix, Chrome 158 Dawn Metal selectors, PCQQ ANGLE sync fix, M6.5 patch `0014`, and `GopFramebuffer` unload-lock hardening):

| Repository | Merged PR | Merge Commit (`origin`) | Key Audited Changes |
| --- | --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08` | `OverSeedState`, `m52` Dawn Metal selectors, failed-CB `scheduledHandler`, M6.5 patch `0014`, iOS SDK barrier constant |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed` | Method 19 16 B/24 B ABI, `SurfaceGenTable` subrange protection, `R2-1` status page, 12 KiB stack cleanup, `vendor-id`/`device-id` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769` | 3-stage direct-scanout pipeline, `NativeScanReturn`, `NativeSnapshotPin`, `gSnapshotLock` unload lock |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c36` | M6.0 R2 `payload_disk` relocation outside low window, bottom-right status square |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040` | M6.0 R1 `0xA8000000+256 MiB` free-page reclamation |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb42` | `AGXAccelerator` binding, `[mem]` logging, 9-domain `porting.toml` entries |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d` | `3D-0` `bindfs` `vfs_devvp`, Mesa `os_misc.c`, patch `0014` registration, 4 driver gitlinks and `components.toml`/`devices.toml` alignment |

## 2. Audit Findings and Final Status

### 2.1 Closed High-Severity Findings

| # | Location | Description | Fix Commit and Verification |
| --- | --- | --- | --- |
| 1 | `GopFramebuffer/NativeLegacyDisplay.cpp` | Lockless read of `gDirectDisplay` in `native_legacy_direct_snapshot()` raced with `stop()`/`free()` during unload | `GopFramebuffer@2b9c953`: Atomic CAS init for `gSnapshotLock`, locked lookup and `snapshotLocked()` in `native_legacy_direct_snapshot()`, locked clearing of `gDirectDisplay` before `revoke` in `stop()` (preserving acyclic `gSnapshotLock -> IOWorkLoop` order); 5 C++20 `-Wall -Wextra -Werror` unit tests passed, merged in `#13` |
| 2 | `AdrenoMetal/NativeBridgeMetalFrontend.mm` | `MTLBarrierScopeRenderTargets` is marked unavailable in iOS SDK, breaking cross-SDK builds | `AdrenoMetal@8ae847d`: Replaced with `static constexpr MTLBarrierScope kRenderTargetsScope = static_cast<MTLBarrierScope>(1u << 2)` and added failed-CB `scheduledHandler` + `NBTexture` view-offset unit tests; passed `-Werror` on macOS x86_64 / macOS arm64 / iOS arm64, merged in `#78` |
| 3 | `AdrenoMetal` `texture.rs` / `submit.rs` (prior `#767`) | `OverSeedState` bypassed `SurfaceGenTable` for `read_only_imported`; `mark_uploaded_with_gpu_gen` committed before `vkQueueSubmit2` with torn dual-atomic updates | `AdrenoMetal@5d9d948`: Unified `seed` + `gpu_gen` checks under a single `Mutex<OverSeedInner>`, committing strictly after `vkQueueSubmit2` succeeds |
| 4 | `Adreno740` `NativeAdrenoABI.h` / `NativeAdrenoSubmit.cpp` (prior `#767`) | Method 19 16 B/24 B stride ABI ambiguity; `SurfaceGenTable` missed partial subrange physical aliasing | `Adreno740@4e2f2b4`: Distinguished wire layout via `HasCpuTags` with capability check; added `byte_len` and `partial_imported_alias_count_` conservative full invalidation |

### 2.2 Verified Non-Blocking Boundaries

- **Method 19 cross-version compatibility**: The updated kernel cleanly distinguishes M4.7 (16 B) and M4.9+ (16 B / 24 B) layouts via `HasCpuTags`; all released and merged builds package kernel, Turnip, and Metal together.
- **`computeCommandEncoderWithDescriptor:` / `blitCommandEncoderWithDescriptor:`**: `sampleBufferAttachments` is currently unhandled. Verified in `AdrenoMetal` `NativeBridgeMetalFrontend.mm` and `NativeMetalCapabilities.rs` that `counterSets` and `supportsCounterSampling:` return `nil` / `NO`, matching the API contract.
- **Other clean-checked modules**: M6.0 memory reclamation, `3D-0` `bindfs`, `Adreno740` stack footprint and `R2-1` shared status page, Mesa `os_misc.c` Darwin `#ifdef`, `GopFramebuffer` `kDirectSlots=4` invariant and `NativeScanReturn::peekRetired()`, and all 6 default-enabled feature `=0` fallback toggles.

## 3. Chrome 158 TestUFO Sparse-Sampling 2:1 Geometry Proof

During `m52-manual` on `testufo.com`, Chrome 158 achieved `118.01 fps` on `[direct obs]` (`3,809` frames / `32.276 s`, `mean 8.46 ms`, `98.7% <= 12.5 ms`, `bin0 = 91.77%`), while kernel `sampleSurfaceDigest()` reported `59.92 fps` (`1,934/3,809`).

Comparing two consecutive `3048×2032` raw CDC frames against `NativeLegacyDisplay.cpp:201-236` sample coordinates (4×4 grid `y ∈ {254, 762, 1270, 1778}`, center line + 4 center points `y = 1016`, top-left marker `y = 128`):

| Screen Region | Animated Pixel Y-Range | Sample Y-Row Inside Range | Changed Points (2-Frame Diff) | Refresh Cadence |
| --- | --- | --- | --- | --- |
| Track 1 (120 fps top track) | `y = [1066, 1227]` | None (center line `1016` is `50 px` above) | `0 / 12` | Every VSYNC |
| Track 2 (60 fps middle track) | `y = [1258, 1419]` | `y = 1270` (`r = 2`, all 4 columns) | `4 / 4` | Every 2 VSYNCs |
| Track 3 (30 fps bottom track) | `y = [1450, 1611]` | None | `0` | Every 4 VSYNCs |
| Bottom HUD | `y = [1753, 1871]` | `y = 1778` (`r = 3`) | `2 / 4` | ~1 Hz |

The two-frame diff confirms Track 1 (120 fps top track) misses all 24 sample points, whereas Track 2 (60 fps middle track) updates 4 points at `y = 1270`; across the full window, `3,809` direct flips vs. `1,934` digest changes form an exact ~2:1 sparse-digest aliasing ratio (`3,809 / 1,934 ≈ 1.969`).

## 4. Related Documents

- Consolidated Report: [M2V_GPU_REPORT_2026-11-29.md](M2V_GPU_REPORT_2026-11-29.md)
- Development Guide: [GPU_DEVELOPMENT_GUIDE.md](GPU_DEVELOPMENT_GUIDE.md)
- Boot-Args Reference: [GPU_BOOT_ARGS_REFERENCE.md](GPU_BOOT_ARGS_REFERENCE.md)
