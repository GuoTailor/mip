# `m2v` Measured Reference Baseline (For NativeGPU Benchmarking)

> **Language**: [简体中文](../../native-metal/M2V_REFERENCE_BASELINE.md) | English

This document consolidates measured metrics from the merged upstream `m2v + Turnip + Adreno740 + GopFramebuffer` stack on `sheng` (Xiaomi Pad 6S Pro, 8 GiB LPDDR5X, SM8550-AB, Adreno 740 `FD740`, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`) as a performance, memory, stability, and compatibility reference baseline for advancing native `Metal → Adreno 740` (`NativeMetal`).

## 1. Measurement Methodology, Status Boundaries, and Reference Commits

### 1.1 Measurement Methodology
- **Boot method**: Exclusively RAM `fastboot boot`; no flashing or erasing UFS.
- **Observation isolation**: Performance regressions run in pure lightweight observation mode (heavy tracing disabled); all visual checks use native `3048×2032` CDC serial frames captured outside timed windows.
- **Clock and frame-rate definition**: GPU frequency is pinned at `680 MHz` via `gpu-dcvs-min=8`; frame rate counts distinct-content frames confirmed by display-side `GopFramebuffer` `CTL_FLUSH` (`P1DISP01` / `[direct obs]`), reported alongside `P50 / P95 / P99` frame intervals.

### 1.2 Data Status Boundaries
- **Verified on real hardware**: All M1–M5.2, M5 (System Settings icons), M6.0–M6.4 (physical & Wired memory), M7 (Flutter / Safari / Chrome 158 / Krita 5), and M8 (`Macintosh` dynamic wallpaper) measurements below come from `sheng` hardware runs (`m49` / `m50` / `m52`).
- **Merged upstream, pending post-merge full-package hardware re-test**: Three post-`m52` increments (PCQQ ANGLE failed-CB `scheduledHandler` fix, M6.5 compact descriptor pool & 4 MiB slabs, and `GopFramebuffer` `gSnapshotLock`) have passed cross-SDK compilation and unit tests only and have not yet been re-tested on a post-merge full-package image.

### 1.3 Merged Upstream Reference Baseline (`origin`)

| Repository | PR | Merge Commit |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

---

## 2. Display-Side Frame Rates and Offscreen Composition Benchmarks

### 2.1 Windowed and Desktop Animation Scenarios (`GopFramebuffer` `P1DISP01`)

Convergence range from Phase 1 baseline to `m49` / `m50-final` / `m52-final` hardware runs:

| Scenario | Phase 1 Baseline | `m2v` Converged Hardware Result (Distinct FPS / Frame Interval) | Notes and Target Comparison |
| --- | --- | --- | --- |
| `obs5_blur_chain_3k_window` (`3048×2032` fullscreen blur) | Stalled at `fid=6` (C2 deadlock) | `119.44–119.66 fps` (`0%` dup, `P50 8.31–8.32` / `P95 8.51` / `P99 8.56 ms`); `m52-final` `114.96 fps` (`P99 9.06 ms`) | `NativeMetal` should sustain solid 120 Hz with `P99 ≤ 9 ms` |
| `obs5_blur_chain_3k_bordered` (`3048×2032` bordered blur) | Stalled at `fid=3` (C2 deadlock) | `118.65–118.79 fps` (`P50 8.33–8.34` / `P95 8.49` / `P99 8.51–8.80 ms`); `m52-final` `113.64 fps` (`0%` dup) | Checks whether windowed composition adds extra VSYNC latency |
| `window_fullscreen_cycle` | `19.28 fps` / `P50 16.61 ms` | `20.93–21.29 fps`, best `P50 8.65 ms` (single-VSYNC 120 Hz) | Includes OS animation pauses; focus on `P50` and `P95` |
| `dock_minimize_cycle` | `13.36 fps` (`P95 232.2 ms`) | `17.08–21.69 fps` (`P50 25.02–33.34` / `P95 100.1–117.9 ms`) | Genie mesh warp and thumbnail compositing |
| `window_max_restore_tile` | `8.96 fps` (`P50 41.58 ms`) | `10.68–11.22 fps` (best `P50 25.73` / `P95 237.6 ms`) | Rapid window resizing and texture recreation stress |
| `window_drag` (3× Finder drag) | `5.72–6.34 fps` (`P50 33.4 ms`) | `11.64–12.23 fps` (`~25` raw fps, `P50 33.5–41.5` / `P95 50.0 ms`) | Solid-color regions reduce sparse-sampled distinct FPS; inspect raw flips together |
| `liquid_glass_drag` | `3.38` dist / `55.4` raw fps | `6.77` dist / `61.2` raw fps (best `P50 16.86 ms`) | High-frequency translucent blur dragging |

### 2.2 Offscreen Composition Microbenchmarks (`Obs5Bench`)

| Scenario | Measured Latency (`P50 / P95 / P99`) | Pixel Correctness Baseline |
| --- | --- | --- |
| `obs5_pass_fusion_plain_1k` (`1024×1024` 4-pass) | `0.372–0.374 / 0.377–0.380 / 0.380–0.383 ms` | PASS (`0` wrong pixels) |
| `obs5_fetch_blend_heavy` (`1280×720` × 64 draws) | `5.424–5.467 / 5.800–5.944 / 5.890–5.961 ms` | PASS (`0` wrong pixels, tolerance 0) |
| `obs5_blur_chain_offscreen` (`3048×2032` 7-pass × 60) | `2.256–2.260 / 2.269–2.350 / 2.583–4.159 ms` | PASS (CPU ref tolerance `3/255`, `0` wrong pixels) |
| `obs5_pass_fusion_matrix` (8 combos `64×64`) | - | PASS (`0` wrong pixels) |
| `obs5_optc_boundary_sentinel` / `obs5_optc_rt_sentinel` | - | PASS (`0` wrong pixels, `0/12,416` canary corruptions, `0` faults) |
| `obs5_fetch_blend_order` | - | Pre-existing baseline diff `68,869–93,445 px` (single-draw self-overlap) |

### 2.3 Display Direct-Scanout Zero-Copy Baseline (`GopFramebuffer`)
- **Direct scanout**: `VIG0+VIG1` IOVA zero-copy direct scanout `100.0%` (`directToBoot = 0`, `half_swaps = 0`, `latch_timeouts = 0`, `latch_canceled = 0`, `[mfb scan] ovl = 0`).
- **Zero-frame queuing latency ratio (`[mfb lag] bin0`)**: `64.69%–72.21%` during standard 360 s regression; **`91.77%`** during Chrome 158 `testufo.com` 120 Hz window.

---

## 3. Browser and Real-World App Rendering Baseline (M5 / M7 / M8)

| App / Scenario | `m2v` Hardware Result | Key Takeaways for `NativeMetal` |
| --- | --- | --- |
| **Chrome 158 (default `SkiaGraphite` + Dawn Metal)** | `testufo.com` HUD `120 fps / 120 Hz READY*`; 32.276 s `[direct obs]` **`118.01 fps`** (`3,809` direct flips, `mean 8.46 ms`, `98.7% <= 12.5 ms`, `bin0 = 91.77%`); `cn.bing.com` CJK/Latin clear | Dawn Metal queries `MTLDevice` identity fields and a set of Metal selectors; omissions previously caused `GetVendorIdFromVendors` failures, transparent text, and blank TestUFO |
| **Safari 27.3 (`cn.bing.com` + `testufo.com`)** | `0` Seatbelt denials, `0` `OODMEM`; `safari_scroll_multiwindow` **`42.55 fps`** (`P50 24.99` / `P95 25.71 ms`); `safari_drag_and_scroll` **`21.76 fps`**; `safari_drag_120hz` `67.7` raw fps; after 60 Hz unlock, `testufo.com` HUD `95–96 fps` (measured `52.27–59.85 fps`, `0%` dup) | Must verify sandbox path and WebKit 60 Hz preference (see §6); `NativeMetal` under `/Library/GPUBundles` remains subject to `WebKit.GPUProcess.sb` |
| **Flutter (`LocalSend` 1.19.0 Impeller Metal)** | UI and spinner animations render cleanly, no black screen or artifacts, `0` Metal errors | Modern Flutter 3.x directly follows `NSScreen.maximumFramesPerSecond = 120` |
| **Krita 5.3.5 (Qt5 `GLMetal`)** | `canvasState=OPENGL_SUCCESS`, color canvas and panels render properly | Validates OpenGL-on-Metal compatibility path |
| **Krita 6.0.5 beta (Qt 6.11.3)** | UI renders, canvas remains transparent/undrawn | Platform boundary: blocked by closed-source `AppleMetalOpenGLRenderer` `GLCoreIR` SPI, not a driver-specific defect |
| **System Settings Icons (M5)** | `0` `System Policy: find` denials; 4 sets of `3048×2032` CDC captures show 14+ complete icon foregrounds | Separate OS permission / icon-cache failures from GPU rendering bugs when investigating missing icons |
| **`Macintosh` Dynamic Wallpaper (M8)** | After `NativeSnapshotPin`, 4 hardware 60 fps CDC captures show zero black bands, zero tearing, `ovl=0` | `GopFramebuffer` must be synced to latest `main`, otherwise CDC snapshots during dynamic scanout show race-induced black bands |
| **PCQQ (Electron 40 / ANGLE Metal)** | Merged failed-CB `scheduledHandler → completedHandler` callback ordering fix (pending full-package hardware re-test) | ANGLE Metal relies on `scheduledHandler` to advance `mScheduledSerial`; dropping `scheduledHandler` on failed/rejected CBs triggers a 50 s `EGL_ClientWaitSyncKHR` deadlock |

---

## 4. CPU Recording, Kernel Channel, and GMEM Telemetry Baseline

### 4.1 `WindowServer` CPU Time Breakdown (`m2v-cpu-prof=1`)

Measured per-submit `WindowServer` CPU composition across workload buckets (unit: `ms/submit`):

| Bucket | Submits | Avg Pass/sub | `c_wall` | `c_mtl` (ObjC Bridge) | `non-Metal` (OS Host CPU) | `c_mtl` Share | `m2v` | `Turnip` | `tu_sub` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `p1_8` | 5,539 | 1.9 | `0.74` | `0.09` | `0.65` | `12.5%` | `0.05` | `0.20` | `0.110` |
| `p9_50` | 2,384 | 27.7 | `2.84` | `0.49` | `2.35` | `17.3%` | `0.30` | `0.67` | `0.180` |
| `p51_110` | 2,057 | 72.8 | `7.91` | `0.97` | `6.94` | `12.3%` | `0.51` | `0.90` | `0.115` |
| `p111_plus` | 256 | 124.9 | `14.50` | `1.72` | `12.79` | `11.8%` | `0.88` | `1.51` | `0.092` |
| `OBS5 p1_8` | 5,187 | 6.9 | `0.34` | `0.23` | `0.11` | `67.5%` | `0.05` | `0.17` | `0.091` |

> **Calibration takeaway for `NativeMetal`**: On heavy desktop frames (`p51_110` / `p111_plus`), ~`88%` of client wall-clock time is spent inside `QuartzCore` / `SkyLight` itself. Removing `m2v + Turnip` primarily eliminates `0.25–2.39 ms/sub` of translation and Vulkan command-recording tax, cross-layer object overhead, and Vulkan-semantic GMEM fallbacks.

### 4.2 Kernel Submit, Status Page, Shadow Copies, and GMEM Telemetry

| Subsystem Metric | Phase 1 Baseline | `m2v` Final Hardware Result | Notes |
| --- | --- | --- | --- |
| Kernel `publish` latency (`OPT-A1` + `P0-B1`) | `1.056 ms/sub` (`45.77 GiB` `impw` `dc cvac`) | **`0.013–0.019 ms/sub`** (skipped `23.45–31.52 GiB` / 6 min; `[obs3 ws]` `100%`) | `NativeMetal` sharing `Adreno740` should preserve complete Method 19 access manifests and coherent imports |
| Shared status page (`R2-1`) | `GetStatus (8)` `49,684` calls; `WaitFence` `40,922` timeouts | **`GetStatus (8)` `28–34` calls** (total `7–11 µs` / 18k–47k submits); `WaitFence` timeouts down `97.9%–99.3%` | Eliminates user→kernel status polling traps |
| Shadow copies (`IC3`) | `ImageMemory` `5.48 GB` + `RenderReach` `589.4 MB` | **`ImageMemory = 0 B`**, **`RenderReach = 0 B`** | Avoid hidden copies on unaligned textures or render targets |
| `WindowServer` GMEM hits (`TU1.gmem`) | `0` multi-draw GMEM (`92.6%` static feedback) | `6,445` passes (`1.76%`), `0%` static feedback | `m2v` remains limited by cross-API render-pass splits; `NativeMetal` should treat this as a floor and substantially exceed it |
| 28.6-min interactive soak (`m50-manual`) | - | `33,695` submits, `20,807` direct flips, `0` GPU faults, `0` panics, `0` `OODMEM`, `0` Seatbelt denials | 1 early hang recovered cleanly (`restarts=1`, `failed=0`) |

---

## 5. 8 GiB Device Memory and GPU BO Footprint Baseline (M6.0–M6.5)

### 5.1 System Physical RAM and `vm_stat` Staged Snapshots

- **Visible physical RAM (`sysctl hw.memsize`)**: `7,728,316,416 B` (`7,370.3 MiB` / `7.198 GiB`, `+182 MiB` over baseline); kernel `[mem]` logged `max=7370MiB actual=7370MiB sane=7191MiB`.

| Stage | Wired | Active | Inactive | Free | Compressed | Swap In / Out |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `mem-startup` (~24 s post-boot) | `1,758.1 MiB` (`1.72 GiB`) | `2,800.0 MiB` | `1,636.9 MiB` | `1,173.3 MiB` | `0.0 MiB` | `0 / 0` |
| `mem-pre-gui` (desktop steady state) | `2,178.6 MiB` (`2.13 GiB`) | `2,496.6 MiB` | `2,442.6 MiB` | `106.1 MiB` | `144.4 MiB` | `0 / 0` |
| `mem-teardown` (post-regression) | `2,391.0–2,446.4 MiB` (`2.33–2.39 GiB`) | `1,719.3 MiB` | `1,665.1 MiB` | `992.7–1,139.1 MiB` | `453.1 MiB` | `0 / 0` |
| 28.6-min multi-app soak (Chrome/Safari/Krita/Flutter/dynamic wallpaper) | `2.08 → 2.67 GiB` | - | - | - | - | `0 / 0` |

*(Note: Pre-optimization system Wired was `4.11 GiB`; M6.2–M6.4 lowered it by `42%–58%`.)*

### 5.2 Kernel GPU `[bo memory]` Footprint Baseline

| Metric | Before | M6.2–M6.4 Measured | Notes |
| --- | ---: | ---: | --- |
| Live GPU System BOs | `1,704 MiB` | **`737–830 MiB`** | Down `51%–57%` |
| Full-Run Median (180 slots) | `1,800 MiB` | **`775–868 MiB`** | `0` allocation denials |
| Peak GPU System BOs | `2,634 MiB` | **`1,052–1,584 MiB`** | Down `40%–60%` |
| `WindowServer` BOs (Live / Peak) | `292 / 665 MiB` | **`193 / 569 MiB`** | - |
| Idle Resident Metal Processes (Dock/Finder/MenuBar, etc.) | `78–79 MiB`/proc | **`30–31 MiB`/proc** | M6.5 expected to save ~`22 MiB`/proc more (pending hardware re-test); without giant Vulkan bindless descriptor pools, `NativeMetal` should stay well below `30 MiB`/proc |

---

## 6. Reusable System and 120 Hz Pitfall Checklist for NativeGPU

These findings were empirically verified during `m2v` development and can be reused directly when tuning `NativeMetal` and 120 Hz lock-in (e.g., debugging `TestUFO` `SYNC FAILURE`):

1. **Sync to latest upstream `UniXNU/*` display and kernel baseline**: `GopFramebuffer@96c18349` and `Adreno740@18384cb4` already include fixed `120 Hz` (`vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1`), the 3-stage direct-scanout pipeline, `R2-1` status page, `P0-B1`, and `NativeSnapshotPin`. Testing `NativeMetal` on older branches misses these timing and snapshot fixes.
2. **Safari 27.3 caps at 60 Hz by default and wipes unversioned experimental flags on launch**:
   - Safari reads its sandbox container plist (`~/Library/Containers/com.apple.Safari/Data/Library/Preferences/com.apple.Safari.plist`), not unsandboxed `~/Library/Preferences/`.
   - Both `SafariVersionForExperimentalFeatures` (matching `Safari.app`'s `CFBundleShortVersionString`) and `WebKitExperimentalPreferPageRenderingUpdatesNear60FPSEnabled = false` must be written, followed by restarting `cfprefsd`; omitting the version causes Safari to reset the flag and drop back to 60 Hz.
3. **Non-Safari `WKWebView` cannot be unlocked globally**: `WKWebView` reads preferences per `pageGroupID` and ignores global `defaults write -g`.
4. **Power and energy-saver throttling**: Verify `pmset -g | grep lowpowermode` is `0` and disable Chrome Energy Saver, otherwise the OS or browser intentionally throttles `rAF` to 60 Hz / 30 Hz.
5. **Sandbox bundle load path (`3D-0`)**: macOS 27.3 `com.apple.WebKit.GPUProcess.sb` blocks mapping executables under `/Library/GPUBundles/`; deploy via the system-permitted path without bypassing or weakening Seatbelt.
6. **`sampleSurfaceDigest` sparse-sampling aliasing**: On multi-track `testufo.com`, if `GopFramebuffer`'s 24-point sparse digest misses the 120 fps top track (`y=[1066,1227]`) and lands on the 60 fps middle track (`y=[1258,1419]`), true `118+ fps` direct scanout is reported as ~`59.9 fps` sparse distinct FPS. Always cross-check `[direct obs]` confirmed flip intervals, `[mfb lag] bin0`, and page HUD when validating 120 Hz.

## Related Documents
- [README.md](README.md) (Measured Adreno 740 ceilings and `NativeMetal` 3-tier 120 Hz acceptance criteria)
- [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md)
- [../m2v/M2V_GPU_REPORT_2026-11-29.md](../m2v/M2V_GPU_REPORT_2026-11-29.md)
- [../m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](../m2v/GPU_ARCHITECTURE_AND_ROADMAP.md)
- [../m2v/GPU_SOURCE_AUDIT_2026-11-29.md](../m2v/GPU_SOURCE_AUDIT_2026-11-29.md)
