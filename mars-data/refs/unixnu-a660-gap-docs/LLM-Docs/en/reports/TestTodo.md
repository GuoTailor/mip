# `sheng` NativeGPU On-Device Testing and Optimization TestTodo

> **Language**: [简体中文](../../reports/TestTodo.md) | English

- **Last Updated**: 2026-12-04
- **Target Platform**: Xiaomi Pad 6S Pro (`sheng`, SM8550-AB, Adreno 740 `0x43050a01`, 8 GiB LPDDR5X, `3048×2032 @ 120 Hz`), macOS 27.3 `26C5035r`
- **Verified Baseline (R16)**:
  - `UniXNU/NativeMetal`: `feat/a740-bringup` `b264bf8ccf73ffe14d78b48840560445136d9624` (local unpushed, zero `m2v`/`Turnip`/LLVM runtime deps, `CDHash=2fb481e522f2b3671ad80e63346309c82256c3d9`, `air-cache-v25.nmpack` `9,669` precompiled entries)
  - `UniXNU/UniXNU`: `main` `816e8d19003b18ecbe725540bd62783030330f19`
  - `UniXNU/Adreno740`: `main` `f85a890caf297b51ea38b83c46a9a0632219a6f1`
  - `UniXNU/UniXNU-sheng`: `main` `d5dc6ea1fd1ad4371317ecbd437c55bccba58e7d`
  - `UniXNU/uefi-sheng`: `sheng` `3dccc855218fff19cf23f80320f5d407f640d623`
  - Key boot args: `gpu-dcvs-min=8 outside-unused-pil=1 edge-prime-cpu=7 edge-pe-spill=1 gpu-metal=1 fb-gpu=1 fb-bgra=1 gpu-dcvs=1 gpu-addon=1 vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1 ci-mps=0`
- **Testing Boundaries**:
  - Hardware testing uses RAM `fastboot boot` and read-only TWRP log extraction only; never run `fastboot flash` or write UFS; never weaken Seatbelt.
  - Frame rate is judged by display-side `GopFramebuffer` actual presented frames (`[mfb c2]` / `CTL_FLUSH` FPS, P50/P95/P99); memory is cross-checked via `sysctl hw.memsize`, `vm_stat`, and `Adreno740` BO accounting.
  - Per-group verification for the 28 locally integrated PRs is tracked in [2PRs_TodoList.md](2PRs_TodoList.md); `NativeMetal` PR and architecture status is tracked in [../native-metal/TODO_TRACKER.md](../native-metal/TODO_TRACKER.md).

---

## 1. Boot Physical Memory Reclamation Toward ~8 GiB (Dynamic 8/12/16 GiB, Aggressive)

- **Progress status**: Completed (verified steady across R3–R16 hardware runs)
- **Verification**: Build: Pass; Unit: Pass; Hardware: Pass (multi-run `sheng` `pure-obs` / `desktop` / `interactive` regression)
- **Measured results**:
  - Pre-mission `m2v` baseline: `hw.memsize = 7,852,572,672 B` (`7,488.8 MiB` / `7.313 GiB`); FDT `/memory/reg` lists `7,888.625 MiB` out of `8,192 MiB` onboard RAM. Initial NativeGPU R1c baseline: `7,731,593,216 B` (`7,373.4 MiB` / `7.201 GiB`).
  - **R3–R16 verified steady**: `hw.memsize = 8,073,469,952 B` (**`7,699.5 MiB` / `7.519 GiB` / `8.07 GB`**, **`+341,876,736 B` (`+326.0 MiB`) vs. R1c** and **`+220,897,280 B` (`+210.7 MiB`) vs. pre-mission `m2v`**, `29` dynamic outside ranges / `1,602 MiB` adopted, `0` refused, `0` panics / `0` SError / `0` SMMU / `0` TZ faults); dynamically adapts 8/12/16 GiB from ABL FDT.
  - Wi-Fi & peripherals: `ShengUfs` multi-UPL DMA fix verified across R8c–R16 with `en0` live association and network weather refresh; Bluetooth, UFS, touch, HID, USB-CDC, audio, and display show zero functional errors.
- **Tasks**:
  - [x] Audit `uefi-sheng`, EFI Final MemoryMap, DT `/reserved-memory`, and `DarwinBoot`/XNU outside-table.
  - [x] R2 reclamation: dynamic FDT `LocateFirmwareFdt` HOB fix, UEFI reclaimable ranges, and ABL payload disk (`+212.1 MiB` vs. R1c → `7,585.5 MiB`).
  - [x] R3 reclamation: integrated UEFI `DBI Dump` (`15 MiB` intersected with ABL live `Free[]`, `uefi-sheng@3dccc855`) and `outside-unused-pil=1`, reaching **`7,699.5 MiB` (`7.519 GiB`)** across 29 ranges (`1,602 MiB`) with 0 faults.
  - [x] Full cross-subsystem kernel log audit and Wi-Fi multi-UPL regression fix (`UniXNU@8f64750e`, `UniXNU-sheng@7f866c9`).
  - [x] Verify Wi-Fi, peripheral health, and zero SMMU/TZ faults across R8c–R16 (extended sleep/wake soak remains for Phase 6 long-soak testing).
- **Acceptance**: `hw.memsize` approaches the hardware safety ceiling (~8 GB) with zero kernel panics, zero SMMU/TZ faults, and zero peripheral regressions.

---

## 2. Total Used Memory (3–4 GB, ≤ 4 GB, Approaching Idle macOS-VM), App Memory, and Wired Reduction

- **Progress status**: Completed (steady-state `≤ 3.4 GiB` across R10b–R16, well below the `≤ 4 GB` ceiling)
- **Verification**: Build: Pass; Unit: Pass; Hardware: Pass (`sheng` R10b / R14 / R15 / R16 full regression)
- **Measured results**:
  - **R14 `nm-desktop-r14` end**: Total Used **`3.163 GiB` (`3.40 GB`)**, `swap = 0/0`.
  - **R15 `nm-interactive-r15` post-4-MC-runs idle**: Total Used **`3,011.2 MiB` (`2.941 GiB` / `3.16 GB`)** (`app 969.5 + wired 1,491.0 + comp 550.8 MiB`), `swap = 0.00M / 0.00M`.
  - **R16 `nm-interactive-r16` post-5-MC-runs idle**: Total Used **`3,231.7 MiB` (`3.156 GiB` / `3.39 GB`)** (`app 1,203.9` [`anon 1,208.6 - purge 4.7`] `+ wired 1,513.6 + comp 514.2 MiB`; `anon + wired + comp = 3,236.5 MiB` / `3.161 GiB`), final slot `wire = 1,141–1,149 MiB` (`~1.11–1.12 GiB`), `swap = 0.00M / 0.00M`.
  - **R16 `nm-desktop-r16` (Simplified Chinese UI, `mem-desktop-end` post-Chrome + Stage Manager)**: Total Used **`3,466.1 MiB` (`3.385 GiB` / `3.63 GB`)** (`app = 1,313.9 MiB`, `wire = 1,607.6 MiB`, `comp = 544.6 MiB`), **`swap = 0/0`**; final slot `t=363s` `wire = 1,141 MiB` (`1.114 GiB`), `free = 4,428 MiB`, zero Wired rebound.
- **Tasks**:
  - [x] Collect per-scenario Wired, `App + Wired + Comp`, and all-process `root-mem-top` telemetry.
  - [x] Land R2–R11 memory trims: `GpuAddon` `-28.6 MiB` leak fix, `recommendedMaxWorkingSetSize` budget, real `setPurgeableState:`, lazy `_airCompiler`, `air_cache.cpp` `376 KiB` index + `pread()`, `_pipelineCache` hard cap, `unloadShaderCaches`, lazy `lrz_scratch_bo` / adaptive `PM4_RING`, Switch lazy COW unnest guard + `80%` clean warning + bounded idle compressor (`UniXNU@b7a9d5b5` / `3c98b9ab`), and proc-limit memory pressure purge + WS IOSurface LRU tuning (`NativeMetal@e573615` / `bf3ddde`).
  - [x] Re-verify R10b / R14 / R15 / R16 on warm `v25` cache across desktop, Chrome, Stage Manager, and Minecraft: steady Total Used **`2.941–3.385 GiB`**, final Wired **`~1.11–1.12 GiB` (`1,141–1,149 MiB`)** with zero rebound, `swap = 0`.
- **Acceptance**: Total Used Memory stays within **`3–4 GB` (`≤ 4 GB`)**, App Memory reduced with zero Wired rebound, `swap = 0`.

---

## 3. On-Device Shader Cache Compilation and Closure (Hard Gate Before Minecraft)

- **Progress status**: Completed (`195/195` + Pass 2 `256/256` + R10b–R16 cross-reboot `v25` `+0` reuse verified)
- **Verification**: Build: Pass; Unit: Pass; Hardware: Pass (`sheng` R9m full precompile gate + R10b / R14 / R16 cross-reboot regression)
- **Measured results**:
  - **Host `v25` corpus precompile**: `air-cache-v25.nmpack` bundles **`9,669` `.nmir3` entries** (`48.16 MiB`), `Crashes = 0`; stage-aware `ir3_spill` matrix limits (`NativeMetal@3634eb1`) allow graphics uber-shaders and `MXI.framework` to specialize cleanly without memory blowup or timeouts.
  - **`sheng` on-device `195/195` hard gate (R9m `nm-shader-precompile.json`)**:
    - `libraries_done = 195 / 195`, `crashed_paths = []` (`0` crashes / `0` timeouts), `pass1_elapsed_s = 1571.24 s`, `functions_compiled = 18,512 / 37,354`.
    - Pass 2 `NATIVE_METAL_AIR_CACHE_ONLY=1`: `pass2_ok = 256 / 256`, `pass2_fail = 0`, `pass2_timed_out = false`, elapsed `2,897.7 ms` (`100%` disk cache hits).
    - Persistent on-device cache populated **`62,200 → 62,428` `v25` `.nmir3` files** (`~519 MiB`).
  - **Cross-reboot & locale-switch reuse (R14 & R16 `nm-desktop-r16`)**: `startup writable_air_v3 = 62,428 → desktop-end = 62,428` (**`0` net `.nmir3` file-count growth**, preserved across `en-US → zh-Hans-CN` locale switch), `0` GPU hangs / `0` faults, `0` `msgbuf` kernel GPU errors, and `0` `WindowServer`/`Chrome` fatal `nmv2-err` (`100%` disk hit rate is scoped to cache-only Pass 2 `NATIVE_METAL_AIR_CACHE_ONLY=1` `256/256` above).
- **Tasks**:
  - [x] Complete `26C5035r` `v25` host corpus precompile (`9,669` packed entries, `0` crashes) and fix `MPSMatrix` / `MPSNDArray` / `MXI.framework`.
  - [x] Clear the on-device **`195/195` (`0` crashes, `0` timeouts) + Pass 2 `256/256` `100%` disk reuse** hard gate on `sheng`.
  - [x] Verify cross-reboot reuse (`writable_air_v3 = 62,428 → 62,428`, `0` net `.nmir3` file-count growth) across R10b / R14 / R16 including UI locale switch.
- **Acceptance**: Full `195/195` ShaderCache compiles and passes cleanly on `sheng`, Pass 2 achieves `100%` disk reuse, cross-reboot reuse verified (`0` net `.nmir3` file-count growth), zero driver compilation errors.

---

## 4. Global 120 Hz, All-Scenario System Animations, and Chrome Liquid-Glass (≥ m2v Baseline)

- **Progress status**: Completed (Chrome steady at `~50 FPS`, beating `m2v` by `+14%`; Simplified Chinese desktop UI verified on hardware)
- **Verification**: Build: Pass; Unit: Pass; Hardware: Pass (`sheng` R6–R16 full regression including final `nm-desktop-r16`)
- **Measured results**:
  - **`Obs5Bench 9/9 PASS`** (`7shapes_exact_tol_0`); `obs5_blur_chain_3k_window` **`119.50 FPS`** (`P50 = 8.344 ms`); `[mfb lag] bin0` `81.67%` (`97.5–99.0%` display IRQ).
  - **Chrome 158/159 Liquid-Glass (well above `m2v` `43.80 FPS` best)**:
    - R14 `nm-desktop-r14`: `chrome_complex_scroll = 50.01 FPS`, `chrome_complex_warm = 359 ms`, `0` `exit(34)`, `0` hangs/faults.
    - **R16 `nm-desktop-r16` (final Simplified Chinese desktop run)**: **`chrome_complex_scroll = 49.97 FPS` (span `50.28 FPS`)**, `200/203` distinct frames (**`1.48%` dup, all-time low**), `P50 = 16.767 ms`, `drops = 0`, pixel check `PASS` (**`+6.17 FPS / +14.1%`** over `m2v` `43.80 FPS`); **`0` `exit(34)`**, `0` Chrome GPU crashes.
  - **Stage Manager & Driver Health (R16 `nm-desktop-r16`)**:
    - Stage Manager `7/8 PASS` (Finder `stage_switch_4 = 39.35`, `stage_switch_6 = 46.57`, `stage_switch_8 = 41.10 FPS`, `P50 = 16.55–16.69 ms`; `stage_switch_2` reported transient `outVisible=1` recovering cleanly to `inVisible=1 outVisible=0` at `+0.5s`, zero visual corruption).
    - **`Method 21 (SubmitNative)`**: `5,744` calls, `0` failures, **`175 us/submit`** average (all-time fastest, `-18.6%` vs. R14 `215 us/submit`); `sskip = 14,081 BOs / 29.7 GiB`.
    - **`[gpu recovery]`**: `hangs=0, restarts=0, failed=0, faults_ended=0`; **`[gpu preempt]`**: `2,138 / 2,138` (`100.0%`, `0` faults / `0` rescues); `[mfb c2]` `col=1985/1985 dsi=1985/1985 err=0x0`; `msgbuf` `panic/SError/OODMEM/gpu_seatbelt_deny` and `WindowServer`/`Chrome` fatal `nmv2-err` all `0` (excluding pre-existing benign `MTLBinaryArchive`/`replayd` `imgBlk` oslog entries).
  - **Simplified Chinese Desktop UI (R16)**: System and user defaults switched to `zh-Hans-CN` / `zh_CN`; live R16 desktop capture visually confirmed clean Chinese rendering across menu bar, Finder, Calendar/Weather/Photos widgets, and Dock.
- **Tasks**:
  - [x] Land dual-parent `origin/2077` merge plus safe `UniXNU-caihong` and Switch iPadOS optimizations (`Adreno740` O(pages) physical-page alias preflight `b63099b`, batched cache maintenance `544a097`, `GopFramebuffer` `RelbufInfo`, `sched_clutch` UI-critical TG).
  - [x] Fix Chrome 158/159 `exit(34)` and push liquid-glass scroll to steady **`50.0 FPS`** (`+14%` over `m2v` `43.80 FPS`).
  - [x] Close `Obs5Bench 9/9 PASS` and complete R14 / R16 Simplified Chinese desktop verification (`0` GPU hangs / `0` `WebKit.GPU` hangs / `0` Seatbelt denials).
- **Acceptance**: Chrome stays hardware-accelerated and beats the `m2v` liquid-glass baseline; all-scenario animations run with zero GPU hangs / zero visual regressions and converge toward 120 Hz.

---

## 5. Minecraft Historical Acceptance (NativeGPU R11–R16, HMCL Offline Launch, Target 90–120 FPS)

- **Progress status**: Completed NativeGPU R11–R16 optimization loop (sky-pitch 120 Hz pipeline ceiling verified at `110–115 FPS` with `0` jobs `> 16 ms` across `17,810` GPU jobs; as of R16, dense-forest apples-to-apples `renderDistance=8` scaled `2.65×–3.0×` vs. R11c to R16 `1524×1016` `79–83 FPS` [R15 `80.0–83.5 FPS`, `84` peak] and R15 Native 3K `50.0–51.0 FPS` [`54.5 FPS` peak], without reaching the `90–120 FPS` dense-forest target in that series; see follow-up note below)
- **Verification**: Build: Pass; Unit: Pass (`cargo test --workspace` `103/103`, `pm4_a740_test` ASan/UBSan, `run_objc_tests.py` `-Werror` all green); Hardware: Pass (`sheng` NativeGPU R11–R16 multi-run `nm-interactive` benchmarks with visual screenshot verification)
- **Key Engineering Milestones (NativeGPU R11 → R16)**:
  - **OpenGL-over-Metal Bringup (R11)**: `UniXNU-sheng@d5dc6ea` (`IOGLBundleName = AppleMetalOpenGLRenderer` on `AGXAccelerator`), `Adreno740@f85a890` (`IOAccelSurface` / `IOSurfaceSendRight` GL Drawable Broker), `NativeMetal@add7149` / `3d25737` / `43b7461` (`IOSurfaceIsInUse` deadlock fix, GLCoreIR/GLIR → AIR compilation, Y-flip/empty viewport and pluginData sizing compatibility).
  - **CPU/GPU Hot-Path Optimization (NativeGPU R12 → R16)**:
    - `6de1a88`: GL drawable GMEM/WC tuning, reflected bindless dirtying, transient pooling.
    - `c229e9e`: Compute bindless optimization, async GL commit, batch retire, Managed NoCopy `cpu_tag`.
    - `02bc486`: Per-commit allocation removal, pure indexed draw batching, leaf-locked `didModifyRange:` fast path.
    - `7ad5167` (R15): Userspace unmodified Managed NoCopy `make_gpu_visible` dcache-clean skip (**`sskip` `96.3%` skip rate**), 64B bindless descriptor slices, single-lock compute bundle commit, per-CB adaptive local sub-bump arenas, and queue condvar waiter tracking.
    - `b264bf8` (R16): Restored GMEM CSR `reloc_offsets` via TLS scratch (eliminated R15 early-boot single fence hang), range-scoped `didModifyRange:` `dc cvac` (`make_gpu_visible_range`), `HazardTracker` `HeapRange` O(1) read-after-read + 2-slot MRU cache, zero-copy borrowed PM4 TLS emit, and zero-alloc lease-ancestor / GMEM TLS buffers.
- **Measured Comparison (`sheng`, macOS 27.3 `26C5035r`, display-side `GopFramebuffer` `[mfb c2]` FPS, all screenshots visually verified clean, `0` `java nmv2-err`, `swap = 0.00M`)**:

  | Scenario & Profile | Camera Angle (Visually Verified) | R11c Baseline | R15 (`7ad5167`) | R16 (`b264bf8`) | GPU Latency / Stability |
  | --- | --- | --- | --- | --- | --- |
  | Fabric+Sodium+Lithium `1524×1016` Retina (`renderDistance=8`, G1GC + Foreground QoS) | Dense forest apples-to-apples | ~28 FPS | **80.0–83.5 FPS** (84 peak, even with `Cortex-X3` throttled to 2.34 GHz) | **79.0–83.0 FPS** (`Cortex-X3` 2.957 GHz; partial horizon `96.0 FPS`) | `99.1–99.3% < 8 ms`, `0 > 100 ms`, `sskip 96.3%` (`+95.65 GiB`), `0` hangs / `0` faults across boot + all 3 `1524×1016` runs (`48,647` jobs) |
  | Fabric+Sodium+Lithium `1524×1016` (120 Hz pipeline ceiling) | Sky-pitch angle (explicitly distinguished from dense-forest target) | N/A | N/A | **110.0–115.0 FPS** (`688.2 sub/s`) | `17,810` GPU jobs with **`0 > 16 ms`**, `99.3% < 8 ms` (GPU job latency metric), `0` hangs / `0` faults |
  | Fabric+Sodium+Lithium Native 3K (`3048×1706`) | R15: dense forest; R16: sky-pitch | 19.14 FPS | **50.0–51.0 FPS** (**54.5 FPS** peak, `2.65×`, dense forest) | 60.0–62.0 FPS (sky-pitch, `th = 555`) | `0 > 100 ms`, `0` faults (R16 Run 4 `3k-qos` `slot 173 t=348s` hit 1 late preempt switch timeout recovery `fence=51319`, `guilty=0, failed=0`; `16,220/16,221` preempts overall) |
  | Vanilla `1.21.4` Native 3K (`3048×1706`) | Dense forest apples-to-apples | ~11–12 FPS | **22.0–24.0 FPS** (`2.0×`) | **22.0 FPS** flat plateau | `0 > 100 ms`, `0` hangs / `0` faults |

- **Bottleneck Note & Follow-Up Progress**:
  - In symbolicated R15 sampling, roughly half of main-thread samples fell in JIT-generated game code or JVM execution paths, while the GPU and NativeMetal pipeline measured `110–115 FPS` under sky-pitch (`0` jobs `> 16 ms` across `17,810` GPU jobs). Subsequent Minecraft R1–R12 iterations verified per-domain thermal control, Prime X3 placement, CLPC WFI core derecommendation, and cache/submission optimizations on hardware; see [SHENG_MC120_OPTIMIZATION_REPORT.md](SHENG_MC120_OPTIMIZATION_REPORT.md) for measured results and [../native-metal/SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md) for remaining proposals toward sustained `≥118 FPS` and native 3K `≥90 FPS`.
- **Tasks**:
  - [x] Stage and verify macOS ARM64 **HMCL**, Zulu 21 FX, offline `Minecraft 1.21.4` dual profiles (Vanilla / Fabric+Sodium+Lithium), and automated benchmark harness.
  - [x] Land and host-verify `AppleMetalOpenGLRenderer` compatibility, Drawable Broker, and NativeGPU R11–R16 end-to-end performance optimizations.
  - [x] After clearing the `195/195` ShaderCache gate, complete R11c → R16 dual-profile on-device testing, screenshot inspection, and memory/stability sign-off on `sheng` (R16-0 eliminated the early-boot hang with `0` hangs / `0` faults across boot + all 3 `1524×1016` runs / `48,647` jobs; R16 Run 4 `3k-qos` `slot 173 t=348s` saw 1 late preempt switch timeout recovered cleanly `guilty=0, failed=0`).
- **Round Acceptance Outcome**: Offline HMCL launch ran stably in-world with visually clean rendering, zero crashes / SMMU faults, `110–115 FPS` (`0 > 16 ms` across `17,810` GPU jobs) on the sky-pitch 120 Hz pipeline ceiling, R16 `1524×1016` `79–83 FPS` (R15 `80.0–83.5 FPS`, `84` peak), and R15 Native 3K `50.0–51.0 FPS` avg (`54.5 FPS` peak) in dense forest (`renderDistance=8`).
