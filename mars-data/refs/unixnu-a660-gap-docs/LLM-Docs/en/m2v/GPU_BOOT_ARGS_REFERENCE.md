# `sheng` GPU and Display Boot-Args Reference

> **Language**: [简体中文](../../m2v/GPU_BOOT_ARGS_REFERENCE.md) | English

> [!WARNING]
> **Deprecated Stack (`m2v`) / Shared Reference**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and not recommended for new ports. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all active development. Shared kernel boot-args and `NativeMetal` process environment variables remain documented below.

This document lists kernel boot arguments exposed by `AdrenoMetal`, `Adreno740`, `GopFramebuffer`, `DarwinBoot`, and `UniXNU-sheng` (CPU/GPU DVFS, thermal policy, and XNU scheduler patches), together with process-level environment variables for `UniXNU/NativeMetal`. Each entry lists its upstream default, local default, and verified rollback setting (not limited to `=0`).

> [!NOTE]
> Status legend:
> - Unlabeled: active arguments merged in `UniXNU/*:main`.
> - **`[Pending upstream]`**: present on the integration branch (`CrossDarwin/*` `integrate/prs-2026-12-01` or linked upstream Draft PRs) and not yet merged into `UniXNU/*:main`.
> - **`[Hardware-verified locally / Pending upstream]`**: entries implemented and hardware-verified in the Minecraft R1–R12 series, now merged into `UniXNU/*:main` via `Adreno740#37`, `UniXNU-sheng#171/#177`, `NativeMetal#69/#70`, and `UniXNU#351` (final merged SHAs in [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md) §1).
> - **`[Proposed / Not yet implemented]`**: roadmap design proposals with no runtime parser yet.

## 1. Passing Arguments

Pass space-separated kernel flags via `boot-args`; kernel boot-args take effect on the **next boot**. Userspace environment variables are passed per process and cached at subsystem initialization or first use. Historical `m2v` multi-arg syntax example (not the Minecraft R12 configuration):

```text
gpu-dcvs-min=8 m2v-inline=0 tu-autotune=0
```

See [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md) for the exact kernel boot-args used in R12 hardware testing.

## 2. `AdrenoMetal` / `metal2vulkan` / Turnip Arguments

Parsed by `AdrenoMetal/NativeAdrenoMetalPlugin.mm` and translated into environment variables:

| Boot-Arg | Default | Environment Variable | Effect |
| --- | --- | --- | --- |
| `m2v-dyn-fb=0` | Enabled | `METAL2VULKAN_DYN_FEEDBACK_LOOP=0` | Disable dynamic feedback loop and fall back to static feedback bits |
| `m2v-ds-prune=0` | Enabled `[Pending upstream]` | `NATIVE_METAL_DS_PRUNE=0` | `[Pending upstream]` ([AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / integration branch) Disable separate depth/stencil redundant transfer pruning |
| `m2v-ds-continue=0` | Enabled `[Pending upstream]` | `NATIVE_METAL_DS_CONTINUE=0` | `[Pending upstream]` ([AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / integration branch) Disable separate depth/stencil continuation optimization |
| `m2v-ds-shared=1` / `=0` | Disabled `[Pending upstream]` | `NATIVE_METAL_DS_SHARED=1` / `0` | `[Pending upstream]` ([AdrenoMetal#82](https://github.com/UniXNU/AdrenoMetal/pull/82) / integration branch) Opt-in shared depth/stencil storage (also honors `NativeAdrenoMetal.ds-shared` / `NativeAdrenoMetal.ds-shared-disabled` markers; explicit disable wins over enable) |
| `m2v-ds-native=1` | Disabled `[Pending upstream]` | `NATIVE_METAL_DS_NATIVE=1` | `[Pending upstream]` ([UniXNU#338](https://github.com/UniXNU/UniXNU/pull/338) / integration branch) Experimental toggle: request the versioned native split D/S runtime path only (also honors `NativeAdrenoMetal.ds-native` marker); does not enable the unregistered Mesa compiler patch |
| `m2v-ds-feedback=1` | Disabled `[Pending upstream]` | `NATIVE_METAL_DS_FEEDBACK=1` | `[Pending upstream]` ([AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / integration branch) Opt-in native depth/stencil feedback comparison path (also honors `NativeAdrenoMetal.ds-feedback` marker) |
| `m2v-fe-dedup=0` | Enabled | `METAL2VULKAN_FE_DEDUP=0` | Disable frontend/runtime render-state deduplication |
| `m2v-pass-fusion=0` | Enabled | Unset `METAL2VULKAN_PASS_FUSION` | Disable safe adjacent render-encoder fusion within the same CB |
| `m2v-fb-inpass=0` | Enabled | Unset `METAL2VULKAN_FB_INPASS` | Disable in-pass `BY_REGION` feedback barrier and lazy pass start |
| `m2v-surface-use-cmdbuf=0` | Enabled | `METAL2VULKAN_SURFACE_USE_CMDBUF=0` | Revert render-server IOSurface use-count to texture lifetime (for C2 isolation) |
| `m2v-inline=0` / `m2v-inline-encode=0` | Enabled | Unset `METAL2VULKAN_INLINE_ENCODE` | Disable caller-thread inline encoding and restore dedicated encoder thread |
| `m2v-lazy-staging=0` | Enabled | Unset `METAL2VULKAN_LAZY_STAGING` | Disable lazy staging-memory allocation |
| `m2v-trim-reserves=0` | Enabled | Unset `METAL2VULKAN_TRIM_RESERVES` | Disable idle reserve / `PlaceBlock` memory trimming |
| `m2v-reserve-idle-ms=N` | Unset (runtime default; integration `[Pending upstream]` sets `2000`) | `METAL2VULKAN_RESERVE_IDLE_MS=N` | Set idle reserve trim timeout in milliseconds |
| `m2v-reserve-low-water-mb=N` | Unset (runtime default) | `METAL2VULKAN_RESERVE_LOW_WATER_MB=N` | Override reserve trim low-water mark in MiB |
| `m2v-purge-age-ms=N` | Unset `[Pending upstream]` | `NATIVE_METAL_PURGE_AGE_MS=N` | `[Pending upstream]` Override purgeable resource aging threshold in milliseconds |
| `m2v-import-idle-ms=N` | Unset `[Pending upstream]` | `NATIVE_METAL_IMPORT_IDLE_MS=N` | `[Pending upstream]` Override idle timeout for external import trim in milliseconds |
| `m2v-dontcare-store=0` | Enabled | `METAL2VULKAN_DONTCARE_STORE=0` | Disable `DONT_CARE` final-store elision |
| `m2v-over-directional=0` | Enabled | `METAL2VULKAN_OVER_DIRECTIONAL=0` | Disable directional copy skip on `Over` shadow textures |
| `m2v-over-seed-skip=0` | Enabled | `METAL2VULKAN_OVER_SEED_SKIP=0` | Disable `IOSurfaceGetSeed` + `SurfaceGenTable` upload skip |
| `m2v-mac-family=0` | Enabled | `METAL2VULKAN_MAC_FAMILY=0` | Disable Mac GPU family capability advertisement |
| `m2v-wait-sched-surface=0` | Enabled | `METAL2VULKAN_WAIT_SCHED_SURFACE=0` | Disable surface submission wait-for-scheduled sync |
| `m2v-msaa=1` | Disabled | `NATIVE_METAL_SINGLE_SAMPLE=0` | Enable multisampling (single-sample by default) |
| `m2v-honest-samples=1` | Disabled | `METAL2VULKAN_HONEST_SAMPLES=1` | Report only actually supported sample counts |
| `tu-bo-cache-trim=0` | Enabled | Unset `TU_DARWIN_BO_CACHE_IDLE_TRIM` | Disable Turnip large-BO dedup caching and idle eviction |
| `tu-bo-cache-tight=0` | Enabled `[Pending upstream]` | Adjust `TU_DARWIN_BO_CACHE_MAX_MB` and `TU_DARWIN_BO_CACHE_MAX_BO_MB` defaults | `[Pending upstream]` Revert tightened Turnip BO cache defaults on the integration branch (compositor `WindowServer`/`backboardd` `24/8 MiB`, other processes `4/2 MiB` back to upstream `48/16` and `16/8 MiB`; explicit numeric overrides win) |
| `tu-bo-cache-max-mb=N` | Unset (upstream `48`/`16`; integration `[Pending upstream]` compositor `24` / other `4`) | `TU_DARWIN_BO_CACHE_MAX_MB=N` | Explicitly override total Turnip BO cache cap in MiB (wins over `tu-bo-cache-tight`) |
| `tu-bo-cache-max-bo-mb=N` | Unset (upstream `16`/`8`; integration `[Pending upstream]` compositor `8` / other `2`) | `TU_DARWIN_BO_CACHE_MAX_BO_MB=N` | Explicitly override per-BO Turnip cache cap in MiB (wins over `tu-bo-cache-tight`) |
| `tu-linear-exact-h=0` | Enabled | `TU_EXPLICIT_LINEAR_EXACT_HEIGHT=0` | Disable exact-height layout for sampled linear textures (`OPT-C`) |
| `tu-rt-h=0` / `tu-linear-exact-h-rt=0` | Enabled | Unset `TU_EXPLICIT_LINEAR_EXACT_HEIGHT_RT` | Disable exact-height layout for `COLOR_ATTACHMENT` linear targets |
| `tu-autotune=0..4` | `profiled` | `TU_AUTOTUNE_ALGO` / `TU_AUTOTUNE_FLAGS` | `0` reverts to `bandwidth`; `2` = `profiled+tune_small`; `3` = `bandwidth+big_gmem`; `4` = `prefer_gmem` |
| `tu-cb=0` | Enabled | `tu_allow_concurrent_binning=false` | Disable A7xx concurrent binning |
| `tu-fbc=0` | Enabled | `tu_enable_fast_border_color_for_undefined_formats=false` | Disable hardware fast border color |
| `m2v-cmd-batch=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_CMD_BATCH=1` | `[Pending upstream]` N1 experimental toggle: enable frontend POD render command batching and semantic dedup (currently held pending A/B) |
| `m2v-single-consumer=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_SINGLE_CONSUMER=1` | `[Pending upstream]` N1 experimental toggle: enable single-consumer direct encode and inline submit |
| `m2v-async-pso=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_ASYNC_PSO=1` | `[Pending upstream]` G1 experimental toggle: enable bounded-concurrency async pipeline state compilation |
| `m2v-caps-strict=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_CAPS_STRICT=1` | `[Pending upstream]` G1 experimental toggle: enforce strict single-sample capability consistency |
| `m2v-pass-fusion-v2=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_PASS_FUSION_V2=1` | `[Pending upstream]` N2 experimental toggle: enable extended intra-batch pass fusion |
| `m2v-desc-opt=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_DESC_OPT=1` | `[Pending upstream]` N2 experimental toggle: enable Vulkan binding and push-constant optimizations |
| `tu-gmem-qual=1` | Disabled `[Pending upstream]` | `TU_DARWIN_GMEM_QUAL=1` | `[Pending upstream]` N2 experimental toggle: enable GMEM profiling qualification on large 2–4 draw passes (preserving `no_linear_height4_pad` guard) |
| `m2v-block-reuse=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_BLOCK_REUSE=1` | `[Pending upstream]` N3 experimental toggle: enable fence-retired `m2v` memory block reuse |
| `m2v-block-reuse-cap-mb=N` | Compositor `32` / other `12` `[Pending upstream]` | `METAL2VULKAN_BLOCK_REUSE_CAP_MB=N` | `[Pending upstream]` Set `m2v` block reuse cap in MiB (compositor = `WindowServer`/`backboardd`) |
| `m2v-upload-ring=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_UPLOAD_RING=1` | `[Pending upstream]` N3 experimental toggle: enable persistent per-CB upload ring |
| `m2v-upload-ring-kb=N` | Compositor `2048` / other `512` `[Pending upstream]` | `METAL2VULKAN_UPLOAD_RING_KB=N` | `[Pending upstream]` Set persistent per-CB upload ring size in KiB (compositor = `WindowServer`/`backboardd`) |
| `m2v-import-reuse=1` | Disabled `[Pending upstream]` | `TU_DARWIN_IMPORT_REUSE=1` (plus `TU_DARWIN_IMPORT_CACHE_*`) | `[Pending upstream]` N3 experimental toggle: enable Turnip external import BO/VA reuse (compares 17-member identity struct including `version`/`reserved`; compositor cap `48/8 MiB`, other `16/4 MiB`) |
| `m2v-pressure-poll=1` | Disabled `[Pending upstream]` | `METAL2VULKAN_PRESSURE_POLL=1` | `[Pending upstream]` N3 experimental toggle: enable low-free-RAM polling fallback for cache trimming |
| `tu-lazy-cache=1` | Disabled `[Pending upstream]` | `TU_DARWIN_LAZY_CACHE=1` | `[Pending upstream]` Turnip experimental toggle: defer imported shader cache uploads until first use |
| `tu-prime-raw=1` | Disabled `[Pending upstream]` | `TU_DARWIN_PRIME_ARCHIVE=1` | `[Pending upstream]` macOS `ShaderCacheWorker`-only experimental toggle: archive compiled Turnip shader objects during priming |
| `m2v-native-2d=1` | Disabled `[Pending upstream]` | `TU_DARWIN_NATIVE_2D=1` | `[Pending upstream]` N4.1 experimental toggle: enable Turnip co-located 2D BGRA8 native executor and per-queue submission arbiter |

## 3. `Adreno740` Kernel Driver Arguments

| Boot-Arg | Default | Effect |
| --- | --- | --- |
| `gpu-maint-scoped=0` | `1` (enabled) | Disable manifest-scoped cache maintenance (fall back to full table) |
| `gpu-maint-all=1` | `0` (disabled) | Force full-table cache maintenance, also disabling `gpu-maint-scoped` and `gpu-impw-seed-skip` |
| `gpu-impw-seed-skip=0..2` | Upstream `1`; R12 local `2` `[Hardware-verified locally / Pending upstream]` | Control submit-time CPU cache-clean skip policy for imported surfaces (requires matching `cpu_tag` and page-range coverage; `WorkComplete` `dc civac` is never skipped): `1` restores RO-only skip, `0` disables completely, `2` extends to eligible write entries (invalid local values fall back to `2`; parsed in `NativeAdrenoVm.cpp`) |
| `gpu-import-coherent-exp=0..3` | `0` (disabled) `[Pending upstream]` | `[Pending upstream]` N3 experimental toggle (integration branch): `1` shadow audit only, `2` guarded `WorkSubmit` clean skip on single-owner non-scanout writes with non-coherent PTEs preserved, `3` requested WB-IS entry (keeps writable imports non-coherent and retains guarded mode-2 maintenance until cross-VM and display ownership revocation is implemented; `[walk]` page-table cleans stay enabled) |
| `gpu-import-rw-coherent=0\|1` | Absent upstream; R12 local `1` `[Hardware-verified locally / Pending upstream]` | `[Hardware-verified locally / Pending upstream]` Allow non-compositor clients to opt into WB-IS RW coherent imports (non-zero normalized to `1`; per-object eligibility still checked, excluding compositor scanout and `ownerUncached`; `0` disables on next boot; parsed in `NativeAdrenoUserClient.cpp`) |
| `gpu-preempt-min-slice-us=N` | Absent upstream; R12 local `1200` (`0..4000`) `[Hardware-verified locally / Pending upstream]` | `[Hardware-verified locally / Pending upstream]` Minimum Ring 1 execution slice in µs (capped at `4000`; applied only when Ring 0 has no pending work; `0` restores immediate Ring 0 preemption on next boot; parsed in `NativeAdrenoSubmit.cpp`) |
| `gpu-status-page=0` | Enabled | Disable read-only shared fence/status page (fall back to `GetStatus` traps) |
| `gpu-fence-wake=0` | Enabled | Disable hardware-IRQ-driven fence wakeup |
| `gpu-pool=0` | `1` (enabled) | Disable kernel memory-pool reuse |

> Note: `gpu-dcvs-min` is parsed in `UniXNU-sheng/package/GpuPowerProbe.cpp` and is documented in §5.

## 4. `GopFramebuffer`, `DarwinBoot`, and Memory Arguments

| Boot-Arg | Default | Effect |
| --- | --- | --- |
| `vsync=N` | `60` (board may set `120`) | Set panel refresh rate in Hz (valid range `1..240`) |
| `gop-vsync-pll=0` | `1` (enabled) | Disable VSync PLL lock |
| `gop-latch-2stage=0` | `1` (enabled) | Disable 2-stage PLL `latchTimer` |
| `gop-timed-present=1` | `0` (disabled) | Enable timestamped presentation |
| `legacy-swap-time=0` | `1` (enabled) | Disable `kLegacySwapInfoTime` reporting |
| `legacy-frame-info=0` | `1` (enabled) | Disable `FrameInfo` callback reporting |
| `early-retire=0` | `1` (enabled) | Disable early-retire path |
| `ca-triple-buffer=1` | Board default (`UniXNU-sheng/board.toml`) | Enable CoreAnimation `CAMetalLayer` triple-buffering to avoid 3-frame display-queue stalls at 120 Hz (see [GPU_ARCHITECTURE_AND_ROADMAP.md](GPU_ARCHITECTURE_AND_ROADMAP.md) and [../reports/TestTodo.md](../reports/TestTodo.md)) |
| `ca-free-wakeup=1` | Board default (`UniXNU-sheng/board.toml`) | Wake CoreAnimation submit waiters promptly when a free buffer returns (see [GPU_ARCHITECTURE_AND_ROADMAP.md](GPU_ARCHITECTURE_AND_ROADMAP.md) and [../reports/TestTodo.md](../reports/TestTodo.md)) |
| `edge-prime-cpu=N` | Upstream `-1` (disabled; historical R16 passed `7`); R12 local `7` `[Hardware-verified locally / Pending upstream]` | Pin Edge/high-priority prime core (`UniXNU-sheng/patches/xnu-12377/sheng-edge-prime-cpu.patch`; R12 local default `7` enables CPU 7 render lease and `WindowServer` isolation; `-1` disables on next boot) |
| `edge-gpu-render-boost=0\|1` | Absent upstream; R12 local `1` `[Hardware-verified locally / Pending upstream]` | `[Hardware-verified locally / Pending upstream]` Enable `TH_BUCKET_SHARE_FG` interactivity floor and Prime reservation for active GPU render threads (`0` disables; `sheng-edge-prime-cpu.patch`) |
| `edge-ep-bg-keep=0\|1` | Absent upstream; R12 local `1` `[Hardware-verified locally / Pending upstream]` | `[Hardware-verified locally / Pending upstream]` Keep `UT`/`BG` threads on A510 during active GPU rendering (`0` disables; `sheng-edge-prime-cpu.patch`) |
| `edge-gold-spill-e=0\|1` | Absent upstream; R12 local `1` `[Hardware-verified locally / Pending upstream]` | `[Hardware-verified locally / Pending upstream]` Allow ordinary `role==0` overflow onto A510 when WFI derecommendation is active and Gold saturates (`0` disables; `sheng-edge-prime-cpu.patch`) |
| `edge-pe-spill=1` | `0` (disabled) | Enable Edge P/E cluster spill scheduling (`UniXNU-sheng/patches/xnu-12377/zzzzzzzzzzz-sheng-edge-matrix.patch`, see [../reports/TestTodo.md](../reports/TestTodo.md)) |
| `payload-disk-outside=0` | Enabled | Prevent `DarwinBoot` from relocating `DARWIN_INPUT_PAYLOAD_DISK` outside the low window |
| `outside-bs=0` | Enabled `[Pending upstream]` | `[Pending upstream]` Prevent `DarwinBoot` from reclaiming outside `BsCode`/`BsData`/`Loader` ranges |
| `outside-splash-tail=0` | Enabled `[Pending upstream]` | `[Pending upstream]` Prevent `DarwinBoot` from reclaiming splash tail memory past the active framebuffer guard |
| `outside-unused-pil=1` | `0` (disabled) `[Pending upstream]` | `[Pending upstream]` Experimental toggle: allow `DarwinBoot` to reclaim unused non-macOS PIL ranges (preserving `/reserved-memory` and `/memreserve/`; hardware-verified on `sheng` R3–R16, see [../reports/TestTodo.md](../reports/TestTodo.md) §1) |
| `ramblock-seed-prune=0` | Enabled `[Pending upstream]` | `[Pending upstream]` Prevent `RamBlock` from pruning shadowed Data seed pages after direct persistent overlay attach |
| `wifi-dma-mib=N` | `96` (`48..128`) `[Pending upstream]` | `[Pending upstream]` Tune WCN7850 Wi-Fi DMA window size (upstream default `128`; `128` restores previous default) |
| `diag-keep-staging=1` | `0` (disabled) `[Pending upstream]` | `[Pending upstream]` Keep ~`48–50 MiB` diagnostic export staging buffers after completion (released by default on success on the integration branch) |

## 5. `UniXNU-sheng` CPU / GPU DVFS and Thermal Arguments (`[Hardware-verified locally / Pending upstream]`)

In `GpuPowerProbe.cpp` (`kGpuMHz[9]` on SM8550-AB), valid OPP levels `1..8` map to **`220, 295, 348, 401, 475, 550, 615, 680 MHz`** (index `0` is table entry `0` and is not a valid floor for `gpu-dcvs-min` or `gpu-dcvs-active-min`).

| Boot-Arg | Upstream `origin/main` | R12 Local Default (Range) | Single-Switch Rollback / Disable | Parse Site | Purpose |
| --- | --- | --- | --- | --- | --- |
| `gpu-dcvs-min=N` | Source default `3` (board/test may pass `8`) | `3` (`1..8`, `348 MHz`) | Pass explicit level (e.g., `8` for `680 MHz`) | `package/GpuPowerProbe.cpp` | Set minimum GPU OPP index (subject to thermal ceiling) |
| `gpu-dcvs-active-min=N` | Absent (hardcoded `max(floor, 6)`) | `3` (`1..8`, effective `max(floor, activeMin)`) | `6` (`550 MHz`, matches legacy hardcoded active level) | `package/GpuPowerProbe.cpp` | Set active GPU DCVS minimum level |
| `gpu-dcvs-display-top=0\|1` | Absent (conditional top vote active) | `0` (disabled) | `1` (restores conditional display top vote) | `package/GpuPowerProbe.cpp` | When `1`, votes `680 MHz` if `sumBusy/sumNs >= 3%` and `dispAgeNs <= 250 ms` |
| `gpu-dcvs-thermal=0\|1` | Absent | `1` (enabled) | `0` (disables progressive curve and `TRAPPING` level-4 cap; `SLEEPING` level-1 cap stays enforced) | `package/GpuPowerProbe.cpp` | Enable GPU thermal ceiling (`88/92/96 °C` with `2 °C` hyst → levels 7/6/4 + `TRAPPING` → 4), applied strictly after floor/touch/wake |
| `gpu-dcvs-span=N` | `1` | `3` (`1..8` sampling windows, nominal 16 ms each) | `1` | `package/GpuPowerProbe.cpp` | Window span used in multi-window load estimation and both up/down stepping |
| `cpufreq-thermal-legacy=0\|1` | Absent (legacy policy only) | `0` (disabled) | `1` (selects legacy `over_any` 75%/50% path and disables new domain/parking logic; local default `cpufreq-boost-max-c` remains `95`) | `package/CpuFreqProbe.cpp` | Enable legacy CPU thermal branch (restores `7 °C` `boostResumeC` delta) |
| `cpufreq-e-shed=0\|1` | Absent | `1` (enabled) | `0` | `package/CpuFreqProbe.cpp` | Enable E-first thermal shedding and `d0` efficiency-knee framing caps (`1344/1017.6/902.4 MHz`) when `(framing \|\| gold_shed) && d2_busy_pm >= 500` |
| `cpufreq-prime-frame-pct=N` | Absent (shared `framePct=60`) | `100` (`0..100`) | `60` | `package/CpuFreqProbe.cpp` | Non-turbo frame floor percentage for Prime X3 (`d2`) during active framing |
| `cpufreq-d1-lmh-cap=N` | Absent | Omitted default `2323200 kHz` (explicit non-zero clamped `2188..2803` MHz and stored as `MHz×1000+999`) | `0` (disables cooperative `d1` cap) | `package/CpuFreqProbe.cpp` | Cooperative multi-Gold / `d2`-clipped `d1` cap (`2323.2 / 2188.8 / 2054.4 MHz`) when `d2_busy_pm >= 500` |
| `edge-gold-lmh-shed=0..3` | Absent | `1` (`>3` clamped to `3`) | `0` (disabled; always returns `0xFFu`) | `package/CpuFreqProbe.cpp`, `ThermalPolicy.h` | Derecommends Gold cores when ready, framing, `d2_busy_pm >= 500`, and `(d2_clipped \|\| d1_hot_cores >= 3)`: `1`=fixed `0xBFu` (`cpu6`), `2`=fixed `0x9Fu` (`cpu5–6`), `3`=adaptive `0xBFu↔0x9Fu`; `pressure_level >= 3` restores `0xFFu` immediately |
| `cpufreq-d2-shed-turbo=0\|1` | Absent | `0` (disabled) | `0` (disables opt-in experiment) | `package/CpuFreqProbe.cpp` | Opt-in `d2` `3187.2 MHz` turbo attempt when derecommended and unclipped |

> [!NOTE]
> Even when `gpu-dcvs-display-top=1`, `gpu-dcvs-active-min=6`, and `gpu-dcvs-span=1` are set together, R12 `GpuPowerProbe.cpp` still differs from upstream in ramp constants (`32 ms` vs legacy `50 ms` busy threshold, `115%` vs `110%` headroom, `85%` vs `80%` step-down ratio). Per-switch overrides support single-variable isolation on one binary; strict upstream comparisons require the upstream build.

## 6. `UniXNU/NativeMetal` Process Environment Variables (`[Hardware-verified locally / Pending upstream]`)

| Environment Variable | Default Behavior | Rollback / Override Parsing | Caching & Timing | Parse Site | Purpose |
| --- | --- | --- | --- | --- | --- |
| `NM_V2_COHERENT_CLIENT_IOSURFACE` | Enabled for non-compositor processes | `0` / `false` / `FALSE` / `off` / `OFF` (trimmed) disables | `OnceLock` cached on first check | `rust/backend-xnu-adreno/src/lib.rs` | Allows non-compositor external IOSurfaces to request WB-IS RW coherent imports (forced off for `WindowServer`/`backboardd`) |
| `NM_V2_SKIP_WC_IMPORT_MAINT` | Enabled | `0` / `false` / `FALSE` / `off` / `OFF` (trimmed) disables | `OnceLock` cached on first check | `rust/backend-xnu-adreno/src/lib.rs` | Probes kernel-verified `NativeAdrenoMapFlagRequireUncached` WC/NC imports to skip redundant submit-side `dc cvac` |
| `NM_V2_GL_ASYNC_COMMIT` | Disabled (inline eligible GL CBs) | First char `'1'` restores async GL offload | Static local cached on first call | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | Inlines eligible OpenGL command buffers (CBs with waits/segments/shadow work still fall back to `_submitQueue`) |
| `NM_V2_GCD_COMPLETION` | Disabled (non-RT branch creates dedicated executor) | First char `'1'` skips dedicated non-RT executor and uses GCD `_completionQueue` | Read in non-RT queue init branch (does not affect RT executor path) | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | Controls completion callback dispatch on non-RT queues |
| `NM_V2_ZERO_FULL_DESC_SLICE` | Disabled (selective zeroing) | Unset, empty, or first char `'0'` is false; any other non-empty first char is true (e.g., `'1'`; note `"false"` also evaluates true) | Static local cached on first call | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | Restores full descriptor-slice zeroing on every pass |

## 7. Observation and Diagnostic Arguments

Disabled by default; use only for profiling or fault reproduction:

| Boot-Arg | Effect |
| --- | --- |
| `phase1-obs=1` | Enable lightweight observation rings (`GopFramebuffer` and `AdrenoMetal`) |
| `phase1-stamps=1` | Collect short-duration GPU timestamps alongside `phase1-obs=1` |
| `phase1-sh=1` | Capture cold-start shader compilation corpus alongside `phase1-obs=1` |
| `phase1-im-detail=1` | Log `IC3` shadow-copy details for copies `>256 KiB` |
| `m2v-cpu-prof=1` | Enable single-frame CPU recording breakdown profiling |
| `diag=1` | Enable full-stack diagnostic telemetry and export (adds overhead; do not use for formal FPS benchmarks) |
| `gpu-trace=1` | Enable GPU tracing and set `SHENG_GPU_TRACE` (adds overhead; do not use for formal FPS benchmarks) |

## 8. Remaining Proposed Switches for the Sustained 120 FPS Roadmap (`[Proposed / Not yet implemented]`)

The 15 unimplemented roadmap switch proposals targeting sustained `≥118 FPS` and native 3K `≥90 FPS` are tracked in [SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md#13-ack--qti-mechanism-fusion-and-proposed-switch-matrix) §1.3 and will be added to this reference once implemented and queued for integration testing.
