# `sheng` GPU Optimization and Targeted Fixes Report (2026-11-29)

> **Language**: [简体中文](../../m2v/M2V_GPU_REPORT_2026-11-29.md) | English

> [!WARNING]
> **Deprecated / Legacy Reference (Not Recommended for New Ports)**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and archived for historical reference only. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all new ports and active development.

This report summarizes on-device verification results for `m2v + Turnip + Adreno740 + GopFramebuffer` optimizations (M1–M5.2) and Phase 2 targeted fixes (M5–M8) on `sheng` (Xiaomi Pad 6S Pro, 8 GiB LPDDR5X, SM8550-AB, Adreno 740 `FD740`, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`), together with post-`m52` code increments and the 7-repo upstream merge status.

## 1. Verification Scope and Status Boundaries

- **Fully verified on real hardware**: M1–M5.2, M5 (System Settings icons), M6.0–M6.4 (physical memory reclamation and Wired reduction), M7 (Flutter / Safari / Chrome 158 / Krita 5), and M8 (`Macintosh` dynamic wallpaper), measured on the pure-observation regression image (`pure-obs`, `autoreset=360`, SHA-256 `18abb471efd81430cc139eefcae5a4b973f94c0d3d2f17d5ae9385da96672f90`) and interactive verification image (SHA-256 `a8276ea02c9b3a5de38fbc02afeeeada0303572c225ddb68007d413c85ba2dc6`). All tests ran via RAM `fastboot boot` without flashing UFS.
- **Merged upstream, pending next full-package hardware regression**: Post-`m52` increments cover the PCQQ ANGLE failed-CB `scheduledHandler` fix (`AdrenoMetal@e14b5d0` / `8ae847d`), M6.5 compact descriptor pool and 4 MiB slabs (patch `0014`, `SEMANTICS_VERSION = 2303`), and `GopFramebuffer@2b9c953` `gSnapshotLock` hardening. These passed 3-SDK compilation, Rust/ObjC++/C++20 unit tests, and `porting-record` CI, and await post-merge full-image hardware regression.

## 2. Baseline vs. Final On-Device Results

Metrics below come from Phase 1 baseline and `m50-final` / `m52-manual` / `m52-final` hardware runs; all frame rates reflect `GopFramebuffer` `P1DISP01` / `[direct obs]` display-confirmed flips:

| Item | Phase 1 Baseline | `m50` / `m52` Measured Result | Delta / Status |
| --- | --- | --- | --- |
| `3048×2032` Fullscreen 3K Blur (`P1DISP01`) | Stalled at `fid=6` (C2 deadlock) | `119.44–119.66 fps` (`0%` dup, P50 `8.31` / P95 `8.51` / P99 `8.56 ms`; `m52-final` `114.96 fps`, P99 `9.06 ms`) | Deadlock cleared, 120 Hz achieved |
| `3048×2032` Bordered 3K Blur (`P1DISP01`) | Stalled at `fid=3` (C2 deadlock) | `118.65–118.79 fps` (P50 `8.33` / P95 `8.49` / P99 `8.51–8.80 ms`; `m52-final` `113.64 fps`, `0%` dup) | Deadlock cleared, near 120 Hz |
| Chrome 158 (default flags `SkiaGraphite` + Dawn Metal) | Dawn validation failures, transparent text, TestUFO blank screen | `testufo.com` HUD `120 fps / 120 Hz READY*`; `[direct obs]` `118.01 fps` (`mean 8.46 ms`, `98.7% <= 12.5 ms`, `bin0 = 91.77%`); `cn.bing.com` CJK/Latin clear | Pass |
| Safari 27.3 (`cn.bing.com` + `testufo.com`) | Seatbelt denial (`3D-0`) + `WebKit.GPU` `OODMEM` | `0` Seatbelt denials, `0` `OODMEM`; `safari_scroll_multiwindow` `1.14 → 42.55 fps` (`37.3×`); after 60 Hz unlock, TestUFO HUD `95–96 fps` (measured `52.27–59.85 fps`, `0%` dup) | Pass |
| Desktop Animations (`P1DISP01`) | `dock_minimize` `13.36 fps`, `max_restore` `8.96 fps`, `fullscreen` P50 `16.61 ms` | `dock_minimize` `21.69 fps` (`+62.4%`), `max_restore` `11.22 fps` (`+25.2%`), `fullscreen` `21.26 fps` / P50 `8.65 ms`, `window_drag` `12.14–12.23 fps` (P95 `49.99 ms`) | Improved |
| WindowServer `TU1.gmem` | `0` multi-draw GMEM (`92.6%` static feedback) | `6,445` passes (`1.76%`, `12.5×` over `m49-full`), `0%` static feedback | Enabled |
| `IC3` Shadow Copies (`ImageMemory` + `RenderReach`) | `ImageMemory` `5.48 GB` + `RenderReach` `589.4 MB` | `ImageMemory = 0 B`, `RenderReach = 0 B`; `obs5_optc_{rt,boundary}_sentinel` 0 faults | `-100%` |
| Kernel `publish` & Cache Maint (`OPT-A1` + `P0-B1`) | `publish = 1.056 ms/sub`, `45.77 GiB` `impw` `dc cvac` | `publish = 0.013–0.019 ms/sub`, skipping `23.45–31.5 GiB` `impw` per 6 min (`[obs3 ws]` `100%`) | ~`1/80` latency |
| `R2-1` Shared Status Page | `GetStatus (8)` `49,684` calls, `WaitFence (6)` `40,922` timeouts | `GetStatus (8) = 28–34` calls (total `7–11 µs` / `18k–47k` submits), `WaitFence` timeouts down `97.9%–99.3%` | `-99.94%` status traps |
| Display Direct-Scanout Zero-Copy | Fallback paths present | `VIG0+VIG1` direct scanout `100%` (`directToBoot=0`, `half=0`, `timeouts=0`, `[mfb scan] ovl=0`) | Pass |
| M5 System Settings Icons | Missing foregrounds (`find` DataVault denial) | `0` `find` denials; 4 sets of `3048×2032` CDC captures show 14+ complete icon foregrounds | Pass |
| M6.0 Physical RAM (`sysctl hw.memsize`) | `7.02 GiB` | `7,728,316,416 B` (`7,370.3 MiB` / `7.198 GiB`), `0` SError | `+182 MiB` |
| M6.2–M6.4 Wired Memory (`vm_stat` + `[bo memory]`) | System Wired `4.11 GiB`; GPU BO live `1,704` / peak `2,634 MiB` | System Wired `1.72–2.39 GiB` (`0` swap); GPU BO live `737–830` / peak `1,052–1,584 MiB`; idle process `78 → 30 MiB` | Wired down `42%–58%` |
| M7.1 Flutter (`LocalSend` 1.19.0 Impeller) | Suspected black screen | UI and animation render cleanly, no black screen or corruption | Pass |
| M7.3 Krita (5.3.5 vs 6.0.5) | Unverified | Krita 5.3.5 (Qt5 `OPENGL_SUCCESS`) canvas normal; Krita 6.0.5 beta (Qt 6.11.3) hits closed-source `AppleMetalOpenGLRenderer` SPI boundary | Krita 5 Pass; Krita 6 limited |
| M8 `Macintosh` Dynamic Wallpaper | Initial CDC black-band race | After `NativeSnapshotPin`, 4 consecutive 60 fps hardware CDC frames show zero black bands, zero tearing, `ovl=0` | Pass |

## 3. Regression Summary (Pure-Observation Regression & Chrome TestUFO)

- **Pure-observation regression**: Ran `361 s` with `180` slots, `0` errors, `0` panics, `0` SErrors, `0` GPU faults, `0` display timeouts, `0` `OODMEM`, `0` `NativeAdreno`/`find` denials, and all automated checks passing; two out-of-window `3048×2032` CDC captures at `t=335 s` and `t=350 s` confirm a clean desktop with no leftover windows.
  - Memory: Kernel `[mem]` logged `max=7370MiB actual=7370MiB sane=7191MiB`, `wire=2321MiB`, `free=967MiB`; `vm_stat` ranged from `1,780.6 MiB` (startup) to `2,446.4 MiB` (teardown, `0` swap); GPU BO live `830 MiB`, peak `1,584 MiB`.
  - GPU & Display: `[obs3 ws]` `10,936/10,936` (`100%`), `sskip = 16,710 / 23.45 GiB`, `publish = 0.018 ms/sub`; direct scanout `paths = [8,294, 0, 0, 0, 0]`, `[mfb scan] chk=8,257 hand=8,257 ovl=0`; preemption succeeded `9,169/9,170` times with 1 tail idle-ring switch timeout recovered cleanly (`failed=0`, `faults=0`).
- **Chrome 158 `testufo.com` (`m52-manual`)**: Over `32.276 s`, `[direct obs]` logged `3,809` zero-copy direct flips (`118.01 fps`, `paths=[3808,0,0,0,0]`, `bin0=91.77%`). The `59.92 fps` reading from the 24-point sparse digest is geometric aliasing caused by sample points missing the 120 fps top track (`y=[1066,1227]`) and hitting the 60 fps middle track (`y=1270`); full proof in [GPU_SOURCE_AUDIT_2026-11-29.md](GPU_SOURCE_AUDIT_2026-11-29.md).

## 4. Post-`m52` Increments and 7-Repo Upstream Merge Record

### 4.1 Increments and Build Checks

- **PCQQ (Electron 40 / ANGLE Metal) sync fix (`AdrenoMetal@e14b5d0`, `8ae847d`)**: Ensures failed or rejected command buffers invoke callbacks in `scheduledHandler → completedHandler` order in `NativeBridgeMetalFrontend.mm`, completes async dispatch for late handlers and `NBTexture.parentRelativeLevel`/`parentRelativeSlice`, and replaces `API_UNAVAILABLE(ios)` `MTLBarrierScopeRenderTargets` with `static constexpr MTLBarrierScope kRenderTargetsScope = (1u << 2)`. Passed `-Wall -Wextra -Werror` across macOS x86_64, macOS arm64, and iOS arm64 SDKs plus `dawn_metal_selectors_host` (`missing=0`), `m48_wave1_host`, and `surface_use_cmdbuf_host` (`WindowServer`).
- **M6.5 compact descriptor pool and 4 MiB slabs (`AdrenoMetal@e14b5d0` patch `0014`, `UniXNU@9f9aa483`)**: Reduced `TEXTURES` (`65,536 → 16,384`), `LEVEL_ELEMENTS` (`65,536 → 4,096`), `SAMPLERS` (`4,000 → 2,000`), `SAMPLER_VARIANTS` (`4,000 → 2,000`), `ALLOCATION_LEN` / `REGION_LEN` (`16 → 4 MiB`), and `reserve_low_water_bytes` (`4 → 1 MiB`), bumping `SEMANTICS_VERSION` to `2303`. Passed `build-adreno-metal-bridge.py --target macos27 --check-only` and `metal2vulkan-runtime` `cargo test --lib` (224 tests passed).
- **Unload-lock hardening and porting record**: `GopFramebuffer@2b9c953` landed `gSnapshotLock` (5 C++20 `-Werror` unit tests passed); `UniXNU-sheng@8a1951b` added 9 domain entries to `porting.toml` and passed `porting-record` CI.

### 4.2 Upstream Merge Summary

| Upstream Repository | PR | Merge Commit (`origin`) |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | [#78](https://github.com/UniXNU/AdrenoMetal/pull/78) | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | [#32](https://github.com/UniXNU/Adreno740/pull/32) | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | [#13](https://github.com/UniXNU/GopFramebuffer/pull/13) | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | [#7](https://github.com/UniXNU/DarwinBoot/pull/7) | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | [#9](https://github.com/UniXNU/uefi-sheng/pull/9) | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | [#159](https://github.com/UniXNU/UniXNU-sheng/pull/159) | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | [#332](https://github.com/UniXNU/UniXNU/pull/332) | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

## 5. Known Limitations and References

- `obs5_fetch_blend_order` carries a pre-existing single-draw self-overlap baseline diff (`68,869–93,445 px`) with zero regression in this cycle.
- Occasional single idle-ring `[gpu switch timeout]` recovers safely without faults, and `R2-1` is unaffected after the `#806` fix.
- Krita 6.0.5 beta (Qt 6.11.3) is constrained by closed-source `AppleMetalOpenGLRenderer` `GLCoreIR` SPI; Krita 5.3.5 stable works cleanly.
- Post-`m52` increments (PCQQ hardware GPU rendering, M6.5 on-device Wired savings, and `GopFramebuffer@96c18349` CDC snapshot lock) await verification on `sheng` with the next full-package build.
- Related docs: [GPU_DEVELOPMENT_GUIDE.md](GPU_DEVELOPMENT_GUIDE.md) · [GPU_BOOT_ARGS_REFERENCE.md](GPU_BOOT_ARGS_REFERENCE.md) · [GPU_SOURCE_AUDIT_2026-11-29.md](GPU_SOURCE_AUDIT_2026-11-29.md) · [TODO_TRACKER.md](TODO_TRACKER.md)
