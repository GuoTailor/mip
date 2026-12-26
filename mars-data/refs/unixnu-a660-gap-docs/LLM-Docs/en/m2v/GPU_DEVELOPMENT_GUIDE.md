# `sheng` GPU Development, Review, and Troubleshooting Guide

> **Language**: [简体中文](../../m2v/GPU_DEVELOPMENT_GUIDE.md) | English

> [!WARNING]
> **Deprecated / Legacy Reference (Not Recommended for New Ports)**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and archived for historical reference only. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all new ports and active development.

This guide covers graphics and display-stack development on `sheng` (Xiaomi Pad 6S Pro, SM8550-AB, Adreno 740 `FD740`, 8 GiB LPDDR5X, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`) across `AdrenoMetal → metal2vulkan → Turnip/IR3 → Adreno740 → GopFramebuffer`, including performance analysis, second-pass source review focus areas, build verification, and common fault diagnosis.

## 1. Upstream Baseline

Current development builds on the following merged upstream commits:

| Repository | Upstream PR | Merge Commit |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

## 2. Performance Analysis and Memory Governance Principles

### 2.1 Use Display-Side Frame Delivery as Primary Metric

- Panel VSync period is `8.33 ms` (120 Hz); maximum safe SM8550-AB GPU frequency is `680 MHz` (`gpu-dcvs-min=8`).
- Measure frame rate from `GopFramebuffer` `P1DISP01` / `[direct obs]` display-confirmed flips, tracking full-window FPS, P50/P95/P99, duplicate-frame ratio, and `[mfb lag] bin0`. Web or client self-reported FPS serves only as secondary reference.
- Profile exclusive CPU vs. GPU time before optimizing (e.g., `m2v-cpu-prof=1` and `c_mtl`). In multi-window translucent blur scenes, WindowServer heavy-frame CPU time reaches `2–5×` GPU `fence_wait`, where `NativeAdrenoMetal` accounts for `11.8%–12.3%`, `m2v + Turnip` accounts for `1.41–2.39 ms`, and the remainder sits in `QuartzCore` and `SkyLight`.

### 2.2 Memory Governance on 8 GiB Unified Memory

- **Boot-layer reclamation (M6.0)**: `uefi-sheng` reclaims free pages within `0xA8000000+256 MiB`, and `DarwinBoot` moves `DARWIN_INPUT_PAYLOAD_DISK` outside the low window, raising `sysctl hw.memsize` from `7.02 GiB` to `7.198 GiB`.
- **Runtime and driver reclamation (M6.2–M6.4)**: Enabling `m2v-lazy-staging=1`, `m2v-trim-reserves=1`, and `tu-bo-cache-trim=1` caps duplicate Turnip caching for `>4 MiB` BOs and trims idle pools, reducing system-wide Wired memory from `4.11 GiB` to `1.72–2.39 GiB` (`0` swap).
- **Per-process fixed-overhead reduction (M6.5, patch `0014`)**: Tightens `metal2vulkan` bindless descriptor arrays to `TEXTURES=16,384`, `LEVEL_ELEMENTS=4,096`, `SAMPLERS=2,000`, `SAMPLER_VARIANTS=2,000` (bumping `SEMANTICS_VERSION` to `2303`), and lowers `ALLOCATION_LEN` / `REGION_LEN` to `4 MiB` and `reserve_low_water_bytes` to `1 MiB`. Theoretical per-process descriptor pool footprint drops from ~`28 MiB` to ~`6 MiB`; on-device savings await post-merge full-package verification.

<a id="sheng-boot-memory"></a>

#### Boot memory reclamation on sheng (2026-12-01)

On macOS 27.3 (26C5035r), `sysctl -n hw.memsize` returned **7,852,572,672 bytes (7.313 GiB)** both at startup and after a two-hour shader test on the same boot. An earlier device observation reported **8 GB** in Activity Monitor under Memory → Physical Memory. The corresponding boot package and raw reading are unavailable for comparison.

Of the installed 8192 MiB, the recovery device tree lists 7888.625 MiB in `/memory/reg`. About 254.06 MiB overlaps enabled fixed reservations. Comparing the remaining low-bank ranges with the macOS boot handoff leaves about 145.74 MiB to examine.

| Priority | Region | Candidate size | Check before reclaiming pages |
|---|---|---:|---|
| 1 | Two legacy UEFI kernel reservation ranges | 74.54 MiB | The initrd on the measured boot lay outside both ranges. Read DarwinBoot’s `darwinboot-loader-inputs` to check the boot image and initrd extents and their handoff state. |
| 2 | UEFI DXE heap | 56.10 MiB | Check the final EFI memory map and exclude pages still referenced by runtime services, devices or boot payloads. |

If both candidates can be released in full, the gain is at most **130.64 MiB**, bringing this baseline to about **7.441 GiB**. The estimate excludes the 15 MiB firmware dump region, runtime data, the ADSP buffer and a sub-page remainder.

Test one range at a time using temporary boots with matching configurations. Multiply the number of pages newly adopted by XNU by the page size and compare the result with the change in `hw.memsize`. Record Physical Memory in Activity Monitor and verify sleep and wake. Measure wired usage separately.

### 2.3 Measurement Validation and Falsification

- **Ring-buffer wraparound checks**: Align fixed-size ring logs such as `phase1.ws.corr.bin` with scenario start/end timestamps; when runs exceed ring capacity, export a boundary snapshot at scenario completion.
- **Sparse-sampling geometry checks**: `GopFramebuffer::sampleSurfaceDigest()` uses a fixed 24-point FNV-1a digest. If animated regions miss those sample points, false duplicate frames appear; cross-check pixel coordinates against `[direct obs]` actual flip intervals.
- **CDC serial capture timing**: Reading a full-screen framebuffer over USB CDC takes ~`25 ms` and must happen outside timed windows so FPS statistics remain unskewed. Horizontal scan bands during fast motion reflect normal serial readout timing; diagonal black bands or tearing indicate `NativeSnapshotPin` / `gSnapshotLock` issues.

## 3. Second-Pass Source Review Focus Areas

Changes touching the GPU, kernel, drivers, runtime, or cross-process ABI require an independent second-pass source review before merge, checking concurrency, memory ordering, ARM64 cache coherency, lifetimes, refcounts, and wire ABIs. Below are 10 defect classes caught and fixed during this cycle:

| Category | Location | Issue and Impact | Resolution |
| --- | --- | --- | --- |
| Register naming | PM4 `.rd` verification script | Reused A6xx `SP_*_OBJ_START`, parsing 0 shader VAs on A740 | Switched to A740 `SP_*_BASE` (decoded 204 VAs) |
| Observation window alignment | `phase1.ws.corr.bin` (4,096 slots) | Long runs wrapped the buffer into idle desktop time, misrepresenting drag-scene ratios | Exported boundary snapshot at scenario end before computing gate intersections |
| Error-path state desync | `metal2vulkan-runtime/src/render_encoder.rs` | `feedback_loop_needed()` updated cache before `write_ring?`; state not cleared after DGC; modified public `Features`/`Capabilities` structs | Moved update after `write_ring?`; reset to `None` after DGC; preserved public structs |
| Front-buffer scanout protection | `GopFramebuffer/NativeLegacyDisplay.cpp` | Calling `retireSwap()` early under `directOn` allowed producers to overwrite the actively scanned front buffer | Replaced with 3-stage direct-scanout pipeline and `NativeScanReturn` separating scanout from reclamation |
| Cross-process GPU write sync | `AdrenoMetal` `0009`/`0010` (`texture.rs`) | `OverSeedState::check_uploaded` skipped `SurfaceGenTable` for `read_only_imported`; cross-process GPU writes did not bump `IOSurfaceGetSeed()`, freezing frame 1 | Removed `read_only_imported` bypass; required both `seed` and non-zero `gpu_gen` to match (`AdrenoMetal@5d9d948`) |
| Premature watermark & atomic tearing | `AdrenoMetal` `submit.rs`, `texture.rs` | Marked uploaded before `vkQueueSubmit2`, and stored `uploaded_seed` / `uploaded_gpu_gen` in separate atomics causing torn reads | Unified under single `Mutex<OverSeedInner>`, committing strictly after `vkQueueSubmit2` succeeds (`AdrenoMetal@5d9d948`) |
| IOKit wire ABI stride | `Adreno740/NativeAdrenoABI.h`, `tu_knl_darwin.cc` | Method 19 kept `4,080 B` size while changing entry stride from `60×16 B` to `40×24 B`, risking silent misalignment across versions | Distinguished 16 B vs. 24 B layout explicitly via `NativeAdrenoManifestFlagHasCpuTags` and capability validation (`Adreno740@4e2f2b4`) |
| Physical subrange aliasing | `Adreno740/NativeAdrenoSubmit.cpp` | `SurfaceGenTable` matched only `{first_pa, mid_pa, last_pa}`, potentially missing partial physical subrange import writes | Added `byte_len` matching and conservative full invalidation when partial overlapping imports exist (`Adreno740@4e2f2b4`) |
| Lockless unload race | `GopFramebuffer/NativeLegacyDisplay.cpp` | Lockless reads of `gDirectDisplay` in `native_legacy_direct_snapshot()` raced with `stop()`/`free()` (UAF risk) | Initialized `gSnapshotLock` via atomic CAS, locked around clearing `gDirectDisplay` before `revoke` in `stop()`, keeping acyclic `gSnapshotLock -> IOWorkLoop` order (`GopFramebuffer@2b9c953`) |
| iOS SDK availability | `AdrenoMetal/NativeBridgeMetalFrontend.mm` | `MTLBarrierScopeRenderTargets` is `API_UNAVAILABLE(ios)`, breaking iOS SDK builds | Used `static constexpr MTLBarrierScope kRenderTargetsScope = static_cast<MTLBarrierScope>(1u << 2)` (`AdrenoMetal@8ae847d`) |

## 4. Build, Cross-Platform Checks, and Multi-Repo Release Steps

### 4.1 Mandatory Build and Unit-Test Checks

1. **Bridge and patch verification**:
   ```sh
   python3 scripts/build-adreno-metal-bridge.py --target macos27 --check-only
   ```
2. **Rust runtime unit tests**: Run `cargo test --lib` in `metal2vulkan-runtime` to confirm memory-pool, staging, and reserve-trim tests pass.
3. **Three-SDK ObjC++ compile check**: After editing `NativeBridgeMetalFrontend.mm`, compile with `-Wall -Wextra -Werror` across macOS x86_64, macOS arm64, and iOS arm64 SDKs.
4. **Host unit tests**:
   - Run `dawn_metal_selectors_host`, `m48_wave1_host`, and `surface_use_cmdbuf_host` (`surface_use_cmdbuf_host` checks process name `WindowServer`, so name the output binary `WindowServer`).
   - ObjC blocks cannot capture `std::atomic<T>` directly because copy construction is deleted; capture raw pointers instead.
   - Use Apple `/usr/bin/clang` when running `DarwinBoot/Test/test-loader-inputs.py`.
   - When modifying `porting.toml` domains in `UniXNU-sheng`, run `scripts/porting-record.py check`.

### 4.2 Multi-Repo Merge Order

1. Merge component and boot repositories first: `AdrenoMetal`, `Adreno740`, `GopFramebuffer`, `DarwinBoot`, `uefi-sheng`.
2. Merge device repository `UniXNU-sheng` (verify `porting-record` CI passes).
3. Update the 4 driver gitlinks, `components.toml`, and `devices.toml` in `UniXNU` to the merged `origin/main` commits, then merge the main `UniXNU` PR.

### 4.3 On-Device Verification Safety Boundaries

- **Never flash UFS**: Use only RAM `fastboot boot` and read-only TWRP `dd` log pulls on `sheng`; never run `fastboot flash` or erase UFS partitions.
- **Same-binary A/B testing**: Every default-on feature retains a `=0` fallback boot-arg; compare by toggling arguments on the exact same image.
- **Clean state between runs**: Clear stale windows and `Saved Application State` before automated runs so `data-persist=2` leftovers do not skew frame rates.

## 5. Common Fault Quick Reference

| Symptom | Root Cause | Diagnostic Evidence | Fix |
| --- | --- | --- | --- |
| `CAMetalLayer` app stalls after 3–6 frames | `GopFramebuffer` did not write `kLegacySwapInfoTime (0x108)`, and `surface_use` lifetime mismatched | `[mfb c2]` `sfi`/`sm`/`dsi`/`presented_time_nonzero` | `GopFramebuffer` FrameInfo + `m2v-surface-use-cmdbuf=1` |
| Safari or sandboxed process lacks GPU acceleration or hits `VK_ERROR_OUT_OF_DEVICE_MEMORY` | `bindfs` lacked `vfs_devvp`, triggering Seatbelt denial; Mesa `os_misc.c` used `sysconf` on Apple and misreported RAM | Sandbox denial logs, `OODMEM` count | XNU `BINDM_INHERIT_DEVVP` + Mesa `os_misc.c` fix |
| Chrome 158 (Skia Graphite / Dawn Metal) blank screen or transparent text | `NativeAdrenoGpu` lacked `vendor-id`/`device-id`; frontend lacked 10-arg blit `options:` and related selectors | Chrome stderr Dawn logs, `dawn_metal_selectors_host` | `Adreno740@a79222d` + `AdrenoMetal@364b42f` |
| Electron / ANGLE Metal (e.g., PCQQ) black screen, `GpuWatchdog` falls back to software after 50 s | Failed command buffers dropped `_scheduledHandlers`, blocking `EGL_ClientWaitSyncKHR` on `mScheduledSerial` | Electron GPU process logs, `dawn_metal_selectors_host` | `AdrenoMetal@e14b5d0` + `8ae847d` |
| System Wired memory exceeds `4 GiB`, causing stutter or OOM | `payload_disk` occupied low window; Turnip duplicate BO cache; `m2v` 16 MiB slabs and 28 MiB/process descriptor pools | `sysctl hw.memsize`, `vm_stat`, `[bo memory]` | `uefi-sheng#9` + `DarwinBoot#7` + `AdrenoMetal` M6.2–M6.5 (`0014`) |
| Diagonal black band in CDC capture during 60 fps animation | `NativeLegacyDisplay::snapshot()` read VRAM without pinning the slot, racing with swap reclamation | `[mfb scan] ovl` and raw CDC image | `NativeSnapshotPin` (`fd3079e`) + `gSnapshotLock` (`2b9c953`) |
| TestUFO HUD shows 120 fps, but kernel `sampleSurfaceDigest` reports 60 fps | 24-point sparse sampling missed the 120 fps top track and hit the 60 fps middle track | Consecutive-frame diff Y-ranges vs. `sampleSurfaceDigest` coordinates | Use `[direct obs]` flip intervals, `bin0`, and pixel-coordinate checks |

## Uke compositor worker scheduling policy

| Item | Result |
| --- | --- |
| Status | Merged: `UniXNU/AdrenoMetal#84` (`bfb49d4e`), `UniXNU/UniXNU#346` (with pin alignment `13774047`), and `UniXNU/LLM-Docs#7` |
| Platform | Xiaomi Pad 7 / SM7675 / Adreno 732, iPadOS 27.0.1 24A446; `sheng` (Xiaomi Pad 6S Pro 12 GiB), macOS 27.3 `26C5035r` |
| Problem | The encoder adopts CoreAnimation scheduling and runs mainly at priority 54. QoS-only runtime workers remain mainly at 37; an earlier baseline's submit/completion workers were mainly at 31 |
| Change | Install the worker-start callback before ready notification; request interactive QoS; propagate the encoder's adopted Mach time-constraint or fixed policy to runtime workers. The Darwin fence watcher inherits requester QoS and relative priority |
| Thread rights | At most four process-lifetime rights; support late registration, failed application retry, dead-worker replacement and duplicate-right release |
| Validation | Targeted worker and watcher tests and iOS27 bridge checking on the standalone upstream export; smooth app switching confirmed on production port image `d453fd276e7c`; `sheng` macOS 27.3 `spindump` A/B confirmed `m2v-reaper`/`m2v-blocks`/`m2v-submit`/`m2v-complete` moved from `31` to `79`, `darwin_fence_watcher` moved from `31` to `37`, and 8-thread Interactive burst contention remained stutter-free |
| Hardware scope | iPadOS production port uses m2v `28b527f39`; `sheng` macOS 27.3 A/B tested the upstream baseline (`87a869f7` plus existing patch series) |

The additive C entry `nmb_device_open_with_worker_start` preserves the original entry's behavior. Its process-lifetime callback must be thread-safe, return promptly and avoid calling back into the device. Ordinary clients and compiler/cache helpers retain their policies.

## Related pull requests

- AdrenoMetal implementation: https://github.com/UniXNU/AdrenoMetal/pull/84 (merged in `bfb49d4e`)
- UniXNU build and Turnip integration: https://github.com/UniXNU/UniXNU/pull/346 (merged, AdrenoMetal pin aligned in `13774047`)
- LLM-Docs evidence and progress: https://github.com/UniXNU/LLM-Docs/pull/7 (merged in `0d896a03`)
