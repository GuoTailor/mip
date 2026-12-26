# Sustained 120 FPS Minecraft & ACK Mechanism Fusion Roadmap for `sheng`

> **Language**: [简体中文](../../native-metal/SHENG_120FPS_ROADMAP.md) | English

- **Progress status**: Partial mechanisms implemented and hardware-verified locally in Minecraft R1–R12 (pending upstream); the 15 proposed switches below and the §4.3 standalone renderer prototype remain **`[Proposed / Not yet implemented]`**
- **Verification results**:
  - **Implemented subset (Minecraft R1–R12, Hardware-verified locally / Pending upstream)**: Build: Pass; Unit Tests: Pass; Hardware: Pass (R12 measured `1524×1016` dynamic `5.6 m/s` 32 s averages `96.19 / 95.72 FPS`, 16 s settled plateaus `101.62 / 102.81 FPS`, peaks `115.5 / 112.0 FPS`; static `3048×2032` avg `59.80 FPS` / `61.5` peak; see [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md)).
  - **Remaining 15 proposals & §5 long-term gates**: Build: Not Verified; Unit Tests: Not Verified; Hardware: Not Verified (`≥118 FPS` sustained, native 3K `≥90 FPS`, `≥20 min` steady state, and 3 randomized AB/BA pairs remain pending qualification).
- **Evidence type**: Historical NativeGPU R15/R16 on-device baselines + fixed upstream `main` source review + local Minecraft R1–R12 hardware findings + remaining architecture proposals (measured results separated from unimplemented designs)
- **Applicable baseline**: Xiaomi Pad 6S Pro (`sheng`, SM8550-AB: `3×A510` + `4×A715/A710` + `1×Cortex-X3`, Adreno 740 `0x43050a01`, 8 GiB LPDDR5X, `3048×2032 @ 120 Hz`), macOS 27.3 `26C5035r` / XNU 12377
  - **Historical on-device baseline (NativeGPU R15/R16)**: Full image and run records in [TestTodo.md](../reports/TestTodo.md) (`UniXNU/NativeMetal` `b264bf8ccf73ffe14d78b48840560445136d9624`, `UniXNU/UniXNU` `816e8d19003b18ecbe725540bd62783030330f19`, `UniXNU/UniXNU-sheng` `d5dc6ea1fd1ad4371317ecbd437c55bccba58e7d`, `UniXNU/Adreno740` `f85a890caf297b51ea38b83c46a9a0632219a6f1`)
  - **Fixed upstream source baseline (`origin/main`)**:
    - `UniXNU/NativeMetal`: `f884d7ea60213e366d6b3da4d3427ac151b41ad2`
    - `UniXNU/UniXNU-sheng`: `1dea4c6533b7d178e31292dac2dd1970ceebf487`
    - `UniXNU/UniXNU`: `f383c9fad229bee0e9b2161fd05c6eaf78bc858e`
    - `UniXNU/Adreno740`: `a8a41de8c65c903887083ad7e02ef2b69ab8cbde`
- **Underlying page table and display foundation**: Mainline `sheng` defaults to the **16 KiB CPU + 4 KiB GPU SMMU (`ArmSmmu4K`) hybrid page table** (`CONFIG_XNU_ARM64_16K_PAGES=y`, `CONFIG_XNU_NATIVE_CS_HASH_CACHE=n`; optional 4 KiB CPU fallback `CONFIG_XNU_ARM64_16K_PAGES=n` + `CONFIG_XNU_NATIVE_CS_HASH_CACHE=y`) paired with the **SM8550 DPU 9.0** display pipeline (multi-layer composition, QSEED4 scaling, YUV/UBWC 4.0 direct scanout, bidirectional GPU/DPU sync, and 120 Hz VBLANK-anchored pacing); see [HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md).
- **Switch and status policy**: All 15 switches in §1.3 are **`[Proposed / Not yet implemented]`** (proposed default off; no runtime parsers exist yet; §4.3 is a standalone prototype not counted among the 15). The 17 kernel boot-args and 5 `NativeMetal` environment variables already implemented and verified in R1–R12 are maintained in [GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md); historical R1–R16 measurements live in [TestTodo.md](../reports/TestTodo.md).

---

## 1. Baselines, Source Bottlenecks, and Frame Budget

### 1.1 Historical R15/R16 Budget and Per-Frame Gaps

- **Dense forest `renderDistance=8` (Fabric+Sodium+Lithium)**:
  - `1524×1016`: Historical R16 measured `79–83 FPS`, and R15 reported `80.0–83.5 FPS` (`84` peak); from that baseline, sustaining 120 FPS (`8.33 ms/frame`) required saving roughly **`3.7–4.3 ms/frame`**.
  - Historical native 3K window `3048×1706`: R15 dense forest measured `50.0–51.0 FPS` (`54.5 FPS` peak); from `50 FPS` (`20.0 ms/frame`), reaching `90 FPS` (`11.11 ms`) required saving **`8.89 ms`**, and `120 FPS` required **`11.67 ms`** (subsequent R1–R12 static `3048×2032` reached `59.80 avg / 61.5 peak`; render sizes differ, so future 3K qualification must fix the target window size).
  - R16 Fabric 3K `60–62 FPS` was captured under **sky-pitch**, and Vanilla 3K dense forest held `22 FPS`; always record render size and panel size separately.
  - The `1524×1016` sky-pitch result of `110–115 FPS` (`0` jobs `> 16 ms` and `99.3% < 8 ms` across `17,810` GPU jobs) bounds observed pipeline throughput; single GPU job latency does not substitute for full-frame GPU time or display latch cadence.

### 1.2 Limitations in the R16 Image and Audited Upstream Commits

1. **Dual software/hardware thermal throttling (upstream `UniXNU-sheng/package/CpuFreqProbe.cpp`)**:
   - Separate requested votes from delivered clocks: at R16 `1524-qos2` mid-run, `d0/d1/d2` voted `2016 / 1401.6 / 1478.4 MHz` and delivered `2016 / 1401.6 / 1708.8 MHz` (`d1/d2` cut to 50% by `thermalCapPercent()` while `d0` still burned thermal headroom at `2.016 GHz`); at `1524-qos` mid-run, `d1/d2` voted full `2803.2 / 2956.8 MHz` while firmware LMh capped delivery to `2188.8 / 2476.8 MHz`.
   - Upstream `thermalCapPercent()` caps domains to 75% on `over_any != 0` per valid domain reading, ramps `75% → 50%` across `90–95 °C`, and clamps to 50% at `≥ 95 °C`; `boost_active` was recorded as `0` across R16 runs (historical policy included `85 °C / 78 °C` thresholds and an `over_any` gate, without logging per-tick rejection reasons; in local code `cpufreq-boost` still defaults off, with threshold `95 °C` and non-legacy resume default `92 °C` when enabled). Note that X3 nominal-to-turbo (`2.957 → 3.187 GHz`) is only a `7.8%` clock gain and cannot close a `3.7–4.3 ms` gap on its own.
2. **Dual GPU frequency floors and coupled submit counting (upstream `GpuPowerProbe.cpp` / `CpuFreqProbe.cpp`)**:
   - Upstream `GpuPowerProbe.cpp` forces `kGpuTop = 8 (680 MHz)` whenever `dispAgeNs <= 250 ms` and `sumBusy / sumNs >= 3%` (`displayBound`), and hardcodes active floor `max(floor, 6)` (`550 MHz`; effective `8 = 680 MHz` when R16 passed `gpu-dcvs-min=8`), spending SoC thermal budget during CPU-bound workloads.
   - On `UniXNU-sheng:main`, `CpuFreqProbe.cpp` `gpuSubmitCount()` indexes `native_adreno_method_stats[5][0] + [19][0]` directly (declared `[20][4]`), coupling to array layout and preventing safe coverage of pending Method 21 (`NativeAdrenoMethodSubmitManifestFlex`).
3. **2-Cluster scheduling and `edge-pe-spill=1` saturation mismatch (upstream `zzyf-sheng-amp.patch` / `zzzzzzzzzzz-sheng-edge-matrix.patch` / `sheng-edge-prime-cpu.patch`)**:
   - Upstream XNU places `4×Gold` and `1×Prime (CPU 7)` inside a single `PSET_AMP_P`; legacy `edge-prime-cpu=7` only biases `sched_pick_idle_cpu()` when CPU 7 is idle, providing no protection against Server/JIT/background threads occupying CPU 7 under 8-core saturation.
   - `edge-pe-spill=1` enables global `P -> E` `weighted_spill`, spilling foreground/render threads onto slow A510 cores and driving `d0` to `2.016 GHz` under overload. `arm64-ui-critical-tg-ageout.patch` does not cover OpenGL/GLFW game render threads.
4. **JVM dual-thread saturation and graphics submission/cache hot spots (`NativeMetal` / `Adreno740`)**:
   - In the R16 `1524-qos2` 5 s sample, `com.apple.main-thread` (Render) was `87.5%` active, `Java: Server thread` was `99.1%` active (41 ticks behind), and `C1/C2` totaled `43.7%`. Label future symbolicated samples by run ID and PID, charging JIT-generated game code separately from compiler-thread CPU time.
   - An R16 steady-state sample recorded `221 / (221 + 102) = 68.4%` of MC passes **by count** taking `SYSMEM`. Source review of upstream `UniXNU/NativeMetal` (`f884d7ea`) identifies candidate demotion paths (`cpp/pm4-a740/src/emitter.cpp:2121–2139`, `a740_high_tile_color_early` for `total_tiles > 4` with persistent color attachments, and `cpp/pm4-a740/src/gmem_a740.cpp:630–652`, requiring `NM_LAYOUT_TILED_6_3` for `D32S8`/`S8`) whose exact runtime shares and aggregate GPU millisecond costs remain to be quantified per pass under `a740-pass-cost=1`.
   - R16 full-boot telemetry logged `10,212` preemption switches across `6,130` frames (the `1.67 × 100–222 µs` figure is an estimate only, not directly recoverable per-frame time), which must be analyzed separately from the single `6.1 ms` timeout / `1.3 s` recovery tail in Run 4 3K. Under historical Vanilla 3K, submit `publish` surged to `~1.37 ms/submit`.

> **Locally verified R1–R12 progress**: Per-domain thermal curves, `d0`/`d1` efficiency-knee caps, decoupled `native_adreno_submit_count()` accounting, configurable GPU DCVS active floor/display-top/thermal ceilings, Prime X3 reservation with CLPC WFI `0xBFu` derecommendation, `1.2 ms` Ring 1 min slice, and WB-IS + `NativeAdrenoMapFlagRequireUncached` import maintenance optimizations have been implemented and verified locally across R1–R12 (see [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md)). Sections §1.3–§4 below cover the remaining 15 unimplemented incremental proposals plus the §4.3 standalone prototype stacked on top of R12.

### 1.3 ACK / QTI Mechanism Fusion and Proposed Switch Matrix

| Phase | Proposed Switch (all **`[Proposed / Not yet implemented]`**, proposed default off) | ACK / QTI Mechanism Reference | Target Repo & Code Site | Quantitative Promotion Gate |
| --- | --- | --- | --- | --- |
| P0 | `frame-trace=1` | ftrace / perfetto cross-queue frame correlation | `UniXNU-sheng`, `Adreno740`, `GopFramebuffer` | Reported drop rate; full CPU/wait/GPU/latch join |
| P0 | `frame-submit-v2=1` | Versioned cross-driver submit snapshot | `Adreno740`, `CpuFreqProbe.cpp` | Covers Methods 5/19/21 with zero OOB/wrap errors |
| P0 | `gpu-frame-dcvs=1` | KGSL `msm_adreno_tz` deadline-aware DCVS | `GpuPowerProbe.cpp` | `≥25%` less GPU top-OPP residency when CPU-bound; zero extra desktop misses |
| P0 | `soc-frame-budget=1` | Linux `power_allocator` reference (PI controller in this proposal) + Energy Model | `ThermalProbe`, `ThermalLevel`, `CpuFreqProbe`, `GpuPowerProbe` | Shorter thermally steady critical path within junction/skin/battery limits |
| P0 | `lmh-feedback=1` | `qcom-cpufreq-hw` LMh feedback + `thermal_pressure` | `CpuFreqProbe.cpp`, `ThermalProbe.cpp` | Freeze integrator, step back votes, export reduced capacity on sustained LMh |
| P0 | `prime-pulse=1` | QTI gated single-core short-pulse boost | `CpuFreqProbe.cpp` | Initial `≤10%` duty; retain only on measured frame-time gain without LMh penalty |
| P0 | `edge-frame-role=1` | WALT `pipeline`/`colocation` + `uclamp` semantics | `UniXNU` (`sched_clutch`/`sched_edge`), `UniXNU-sheng` | `≥25%` lower role-specific runnable P95, 20 TPS, starvation-free switching |
| P0 | `idle-comp-frame=1` | Frame-slack-aware proactive reclaim throttling | `UniXNU` (`vm_pageout.c`) | Lower compressor contention while preserving jetsam/urgent reclaim |
| P1 | `fabric-frame-vote=1` | QTI `memlat` / `bw_hwmon` multi-tier bandwidth arbiter | `CpuFreqProbe.cpp` | Net win in L3×DDR two-factor test; zero shared TCS2 timeout regressions |
| P1 | `a740-pass-cost=1` | Hardware cost-model GMEM/SYSMEM selection | `NativeMetal` (`emitter.cpp`, `gmem_a740.cpp`) | `≥15%` lower 3K GPU critical-chain P95, pixel-clean, `Obs5Bench 9/9` |
| P1 | `gpu-submit-pack=1` | Command submission packing preserving logical CBs | `NativeMetal`, `Adreno740` | `≥30%` fewer physical submissions with no input-to-display P95 increase |
| P1 | `gpu-import-range=1` | Range-coalesced dirty cache maintenance | `Adreno740` (`NativeAdrenoPublish.cpp`, `NativeAdrenoSubmit.cpp`) | Halved historical Vanilla `publish` P95; zero diffs under cross-process IOSurface stress |
| P1 | `gpu-ring-budget=1` | KGSL ring burst budgeting and switch moderation | `Adreno740` (`NativeAdrenoPreempt.cpp`) | `≥25%` fewer switches/frame, unchanged WS P99 and A/V, passing recovery drill |
| P2 | `edge-three-pset=1` | ACK EAS 3-cluster capacity model & thermal pressure | `zzyf-sheng-amp`, `edge-matrix`, `sheng-edge-prime-cpu` | `≥15%` further thermally steady Render runnable P95 drop over 2-pset |
| P2 | `display-direct-lease=1` | SurfaceFlinger HWC fullscreen direct scanout lease | `GopFramebuffer`, `WindowServer` negotiation path | `≥1 ms` lower P95 input-to-photon; tear/leak-free transitions |

---

## 2. P0 · Frame-Level Instrumentation & Thermal Headroom Proposals (Target: 1524 Forest ≥118 FPS Sustained)

### 2.1 End-to-End Frame Correlation (`frame-trace=1`)

- Record fixed per-CPU ring events for `frame/present ID`, thread `runnable → running` latency, CB/queue/fence, `publish` sub-phases, GPU start/end, `WindowServer` composition, and actual `GopFramebuffer` latch timestamps.
- Join queues by fence ID, calibrate clocks across domains, report dropped-event counts, and separate CPU self-time, wait time, and inter-frame overlap.
- Compute submissions/frame strictly within matched PID and window (record `submissions/frame` as Not Recorded when game-only same-window counts are absent; never mix `WindowServer` counts).
- Attribute preemption switches by PID and ring, separating ordinary switch estimates from timeout/recovery tails.

### 2.2 Versioned Submit Snapshot & Deadline-Driven GPU DCVS (`frame-submit-v2=1`, `gpu-frame-dcvs=1`)

- **`frame-submit-v2=1`**: Build on R12's `native_adreno_submit_count()` with a length- and version-tagged cross-driver snapshot covering Methods 5, 19, and (once merged) 21; evaluate using submit rate only to wake sampling rather than holding fixed frequency floors.
- **`gpu-frame-dcvs=1`**: Build on R12's configurable `gpu-dcvs-display-top=0`, `gpu-dcvs-active-min=3`, and GPU thermal ceilings by adding fence slack, predicted GPU duration, and queue-backlog deadline selection in `GpuPowerProbe.cpp`; drop one step after four slack frames, raise immediately on backlog or deadline miss. Respect and log explicit user floors subject to thermal caps.

### 2.3 Unified Domain Power Allocator (`soc-frame-budget=1`, Linux `power_allocator` Reference + Energy Model)

- Have `ThermalProbe` / `ThermalLevel` publish timestamped sensor readings, trip flags, thermal slopes, and validity bits.
- Build on R12's per-domain curves and `d0`/`d1` efficiency-knee caps by assigning `d0/d1/d2/GPU/L3/DDR` policy votes to one owning workloop to avoid competing governors exhausting the shared power envelope.
- Every `100 ms`, run a saturated PI controller (with anti-windup and bounded upward slew) against calibrated steady board power and the tightest margin among junction, skin, and battery limits.
- Fit incremental mW by OPP, active cores, and utilization (calibrating shared rails jointly; use battery current only for fixed-brightness, fixed-charging whole-device comparisons). Allocate per-frame OPP increments by critical-path µs saved per incremental mW while reserving minimum service for Server ticks, audio, display, and reclaim; run uncalibrated models in shadow mode first.
- **E-core efficiency knee and priority inversion**: Calibrate the `d0 (A510)` efficiency knee on legal LUT steps. Favor `d2 (X3)` then `d1 (Gold)` when MC Render is queued and GPU has slack; reverse for GPU-saturated native 3K frames.
- **Hardware safety invariants**: Any new controller must preserve R12's per-domain limits, PR #171 pressure tiers (`TRAPPING`/`SLEEPING`), emergency protections, `BootWatchdogPolicy`, TSENS hard trips, PMIC/battery protection, and firmware LMh unchanged. Stale/invalid sensors, abnormal thermal slope, board battery/skin threshold crossings, or sustained LMh revoke votes and fall back safely. Test exclusively via RAM `fastboot boot`; never flash UFS.

### 2.4 LMh Soft-Landing Loop & Gated X3 Pulse Turbo (`lmh-feedback=1`, `prime-pulse=1`)

- **`lmh-feedback=1`**: Extend R12's `REG_DOMAIN_STATE` polling and `d0`/`d1` clip trimming with sustained throttle duration accounting, PI integrator freezing, and scheduler-visible capacity feedback. Enable `dcvsh-irq` (SPI 30/31/19) only after verifying `sheng` DT routing, trigger type, clear semantics, and wake restoration; keep the ISR minimal (record event only), process backoff/rearm in deferred work, and fall back to polling on storms.
- **`prime-pulse=1`**: Pulse for one frame only after existing `boostAdmitted()` passes, `d2` exposes a qualified turbo OPP, and Render risks missing its deadline (initial duty `≤10%`). Revoke immediately on LMh, thermal warning, or lack of measured gain; log all admission rejections and actual turbo residency.

### 2.5 Dual-Pset Causal Role Leases & Server Deadline Protection (`edge-frame-role=1`, WALT `pipeline` + `uclamp` Reference)

- Build on R12's Render/`WindowServer` placement isolation and `0xBFu` core derecommendation while retaining the two E/P psets during P0 to contain kernel risk.
- Future prototypes should issue short-lived thread leases on the intersection of trusted foreground window ownership, repeated presents, and causal blocked/wakeup chains (tracking stable task/thread identity, role, deadline, and expiry), revoking on backgrounding, exit, or two inactive frames. Attribute GL submission proxies and `WindowServer` separately; **never elevate the entire JVM by matching the `java` process name**.
- **Future prototype role contract**: Prefer CPU 7 (X3) for Render and displace lower-priority occupants to Gold (CPU 3–6) under saturation via priority/AST rescheduling. Prefer Gold for Server, temporarily lifting its service floor near the `50 ms` tick deadline. Route JIT, concurrent GC, and compression to spare Gold/E capacity. Preserve STW progress, lock-holder priority inheritance, audio RT, and `WindowServer` deadlines; allow escape under thermal throttling or excessive wait, cap migrations/frame, and avoid unbounded permanent core pinning.

### 2.6 Memory Reclaim Throttling & JVM / Game Stack (`idle-comp-frame=1`)

- **`idle-comp-frame=1`**: `340k–1.42M pages × 4 KiB` represents cumulative compression traffic; correlate compression/decompression rates, footprints, paging, and compressor on-CPU time first. Limit only **proactive idle compression** in `vm_pageout` by frame slack, rechecking pressure between batches; immediately restore normal reclaim and Gold eligibility at `free/min`, low compressor space, or reclaim backlog, preserving jetsam, urgent reclaim, and system paging.
- **Controlled JVM baseline**: Fix G1GC, arm64 JDK build, and world save with pregenerated chunks; measure cold start and post-C2 warm steady state separately. Sweep `-Xmx` against live set and native/`WindowServer` headroom, test `-XX:CICompilerCount=2` versus default while tracking compile queues, and report GC pause P99, MSPT, throughput, RSS, and swap. Evaluate generational ZGC / Shenandoah independently only if supported by the installed arm64 JDK (concurrent GC also consumes Gold cycles); do not enable synthetic NUMA on unified memory.
- **One-by-one Minecraft Mod A/B**: On fixed `Sodium + Lithium`, add individually: `ImmediatelyFast` (batches/JNI share), `EntityCulling` (visible entities and CPU culling cost), and `FerriteCore` (live set), checking `1.21.4`/Fabric compatibility and pixel accuracy each time. Test `C2ME` with capped workers only when chunk generation blocks Server; test compatible `ModernFix` patches independently. Report reduced `simulationDistance` or dynamic resolution as separate experience profiles, never mixed into fixed-quality qualification.

---

## 3. P1 · Native 3K (90–120 FPS) and Desktop Tail Latency

### 3.1 Multi-Tier L3/DDR Arbitration & Read-Only PMU Validation (`fabric-frame-vote=1`, QTI `memlat` / `bw_hwmon` Reference)

- Consolidate CPU, GPU, display scanout, and auxiliary sustained/burst bandwidth requests behind a single BCM arbiter in `CpuFreqProbe.cpp`, preserving scanout floors.
- Calibrate legal intermediate tiers between `0 / 34.4 / 68.8 GB/s` from measured DDR/LLCC bytes and stall sensitivity to OPP. Encode `MC0`/`SH0` from `cmd-db` units, field widths, VCD, and commit groups; toggle `ACV` only at platform-defined thresholds. Sweep `L3` LUT independently with fast-up/slow-down stepping and run an `L3 × DDR` two-factor comparison.
- Retain shared TCS 2, `AppsSmmuLock`, and `memBcmTcsComplete` polling; **never enable `RSC_DRV_IRQ_ENABLE` bit 2**. On timeout, restore the last confirmed safe vote and stop the experiment.
- **Read-only PMU qualification first**: Verify events and counter widths per `MIDR`/`PMCEID`, reserve through the existing PMU owner, and account for multiplex enabled time, wrap, core migration, and idle. Combine `L2D_CACHE_REFILL` and `MEM_ACCESS` with `instructions`/`cycles` and supported stalls as intensity proxies (prefetch, writebacks, shared-cache hits, and GPU/DMA invalidate direct DRAM-byte equivalence). Validate against on-chip LLC/DDR counters and controlled bandwidth steps before enabling a `memlat`-style voter; revert on conflicts or low confidence.

### 3.2 GPU-Millisecond-Driven GMEM vs. SYSMEM Selection (`a740-pass-cost=1`)

- R16's `68.4%` measures pass count only; blindly forcing high-tile passes without VSC into GMEM can increase vertex replay and tile load/store cost.
- At the final decision point in `UniXNU/NativeMetal/cpp/pm4-a740/src/emitter.cpp`, log the demotion reason (including `a740_high_tile_color_early` and `gmem_a740.cpp` `D32S8` layout rules), active scissor tile count, VSC/IB2, draw/vertex counts, attachment format/samples, load/store/resolve, UBWC, framebuffer fetch/barriers, GPU duration, and external memory traffic; **rank by aggregate GPU milliseconds**.
- Keep high-tile, pre-VSC, low-reuse passes on `SYSMEM`; prefer `GMEM` for high-overdraw passes with tile-local attachment traffic. Run forced A/B only for pass signatures legal on both paths, comparing `tile replay + load/store` against `SYSMEM` traffic, and admit only repeatable winners into the cost table.
- Pair with GL-layer batching preserving transparency order, compatible pass fusion, and transient attachment discards after last use; preserve memoryless, `D32S8`, MSAA resolve, framebuffer fetch, visibility, and alias synchronization gates.

### 3.3 Submission Packing & Range-Coalesced Cache Maintenance (`gpu-submit-pack=1`, `gpu-import-range=1`)

- **`gpu-submit-pack=1`**: Build on R12's inline eligible GL commits by tracking GL frontend / `NativeMetal` logical command buffers separately from physical submissions. Pack same-queue work within admission-to-deadline slack, closing immediately on required flush, cross-queue event, CPU-visible fence, readback, present, `waitUntilSubmitted`, error, or capacity limit, while preserving per-CB `scheduled`/`completed`/`error` callbacks and retirement. If every GL flush is an observable boundary, shift to game-side multi-draw and a persistent vertex ring rather than breaking driver contracts.
- **`gpu-import-range=1`**: Build on R12's submit-side skip, WB-IS/WC mapping, and out-of-lock completion retirement by breaking down the historical Vanilla 3K `~1.37 ms` `publish` sample into lock waits, manifest work, `dc` bytes, and barriers. Coalesce dirty cache lines only for Managed roots with verified identity, offsets, and write generations; perform full-range maintenance on first import, unknown writers, Shared aliases, or ownership transitions. Separate CPU→GPU publication, reverse invalidation, and fence retirement; never submit or advance generations after failed maintenance.

### 3.4 Ring Budgeting & Preemption Moderation (`gpu-ring-budget=1`, KGSL Preemption Policy Reference)

- Build on R12's `1.2 ms` Ring 1 min slice while preserving `WindowServer` deadline preemption and accounting switches by context, ring, trigger reason, and waiting age.
- Budget short bursts for the game, bound background IB duration, and reserve headroom ahead of the next `WindowServer` latch; coalesce switches only between equal-priority requests with slack at both ends.
- Preserve hangcheck/reset, context isolation, and SMMU/TZ boundaries; capture full fence/IB and recovery duration on timeouts and **never mask timeouts by extending the watchdog**.

---

## 4. P2 · Architectural Ceiling Breakers (3-Cluster, Direct Scanout, Standalone Renderer Prototype)

### 4.1 Native 3-Cluster Scheduling (`edge-three-pset=1`, not yet implemented, ACK EAS + `thermal_pressure` Reference)

- Distinguish physical EPSS domain, logical `cluster_id`, and `pset_type` across `zzyf-sheng-amp.patch`, `zzzzzzzzzzz-sheng-edge-matrix.patch`, and `sheng-edge-prime-cpu.patch`. Target one E-type `E(0–2)` and two P-type psets `Gold(3–6)` and `Prime(7)`; boot-test whether two IDs of the same P type are safe across all arrays, recommended/online masks, IPIs, idle, hotplug, sleep/wake, load balancing, and RT fallback. If not, retain two psets with intra-pset capacity selection.
- Update runnable/running windows and EMA every `8 ms`; normalize capacity by measured `IPC × sustainable delivered frequency`, deducting LMh/thermal loss once. Role min/max limits analogous to `uclamp` constrain placement and votes only; minimize `queue + execution + migration` time under overload and optimize for energy when slack exists.
- **Compliant Edge matrix**: Initially replicate identical six directed edges across all timeshare buckets (reusing qualified cross-type weights/permissions, homogeneous defaults for `Gold ↔ Prime`, and preserving self-edges and fixed/RT exceptions). Run the branch's `sched_edge_config_verify_non_decreasing_qos_strictness` per edge across buckets, using equality as the monotonic baseline. Differentiate roles through TG/bucket recommendations and CPU selection rather than flipping global `weighted_spill` on a single bucket.

### 4.2 Fullscreen Direct-Scanout Lease and DPU 9.0 Synergy (`display-direct-lease=1`)

- Building on SM8550 DPU 9.0 multi-layer hardware composition, QSEED4 scaling, YUV/UBWC 4.0 direct scanout, and bidirectional GPU/DPU synchronization ([HYBRID_PAGE_TABLE_AND_DPU.md](HYBRID_PAGE_TABLE_AND_DPU.md)), negotiate a lease between `WindowServer` and `GopFramebuffer` strictly for fullscreen, unoccluded surfaces matching scanout dimensions, colorspace, format, and stride, paired with acquire/release fences, atomic vblank flips, generation tracking, and old-BO retirement.
- For off-native fullscreen game surfaces (such as `1524 × 1016`), let DPU 9.0 ViG-pipe QSEED4 handle hardware scaling alongside UBWC 4.0 direct scanout to avoid a 3K linear-conversion bandwidth pass; return the surface to `WindowServer` composition immediately on overlays, screen capture, color transforms, notifications, resize, or sleep, preserving protected-content and Seatbelt policies.

### 4.3 Separate Renderer-Bypass Prototype (`[Proposed / Not yet implemented]`, Standalone Track, Not Counted in the 15 Switches)

- Start with a fixed-chunk terrain-only replay comparing two candidates at matched quality:
  1. `VulkanMod / LWJGL → MoltenVK → NativeMetal` (evaluate Vulkan portability subset and shader translation overhead);
  2. `JNI → native Metal batched terrain backend` (requires materials, transparency sorting, synchronization, UI, and mod interop; LWJGL itself is not a full game Metal renderer).
- Verify arm64 native libraries, device feature support, and cache reuse; expand beyond prototype only if it saves **`≥ 2 ms/frame`** versus equal-quality GL with full-screen correctness.

---

## 5. On-Device A/B Qualification & Long-Term Release Gates (Pending Qualification)

### 5.1 Controlled Test Methodology

- Pin exact SHAs across repos, mod/JDK versions, JVM heap flags, panel brightness, charging and ambient conditions, world seed, entity population, and fixed camera replay.
- Run at least **3 randomized AB/BA pairs** per candidate switch against **fixed R12 or the current verified build** at equal quality (keep historical R16 as a separate reference rather than attributing R1–R12 gains to new switches), each including cold start, warmup, and **`≥ 20 min` thermally steady operation** (extending if temperature is still climbing).
- Cover stationary dense forest, continuous turns, chunk streaming, native 3K forest (explicitly stating historical `3048×1706` vs. fullscreen `3048×2032`), sky-pitch, desktop window drags, Stage Manager, Control Center, and heavy Chrome pages.
- Report per-minute stage P50/P95/P99, unique display latches, duplicate/drop rates, MSPT/TPS, energy/frame, LMh residency, per-domain `vote/state`, memory footprint, and input latency. Match starting temperatures and run a final `2×2` interaction matrix over passing switches.

### 5.2 Long-Term Qualification Gates (Status: Pending Qualification)

- **`1524×1016` dense forest & desktop animations**: Deliver **`≥ 118` unique displayed frames/s** in every thermally steady minute, duplicates/missed latches **`≤ 1%`**, frame production **`P95 ≤ 8.33 ms`** and **`P99 ≤ 10 ms`**; maintain **`20 TPS`** and **`MSPT P95 ≤ 50 ms`** in Minecraft (note: R12's full session was `566 s` with `32 s` dynamic measurement windows; long-soak steady state and P95/P99/TPS qualification remain pending).
- **Native 3K dense forest (fixed `3048×1706` or `3048×2032`)**: First qualify **`≥ 90` unique frames/s** and production **`P95 ≤ 11.11 ms`** (reporting the `8.33 / 16.67 ms` display-interval histogram separately on the fixed 120 Hz panel) before applying the same `120 FPS` gate.
- **Mandatory rollback triggers**: Judge each heavy scene individually (exclude static screens); roll back immediately on any pixel regression, sync error, preemption recovery regression, TSENS/battery protection weakening, input defect, or Seatbelt/security regression. Before retaining a candidate, check idle energy, sleep/wake, memory pressure, `WindowServer`, and audio fairness.
- Record host unit tests, RAM image builds, and device results separately in [TODO_TRACKER.md](TODO_TRACKER.md) per [CONTRIBUTING.md](../CONTRIBUTING.md) (keep all code PRs in `Draft` until self-tested and passed).

---

## 6. Mechanism References (Verify Target Branch ABI and Device Tree Before Porting)

- [Linux IPA (Power Allocator)](https://docs.kernel.org/driver-api/thermal/power_allocator.html)
- [Linux EAS (Energy Aware Scheduling)](https://docs.kernel.org/scheduler/sched-energy.html)
- [QCOM CPUFreq HW (`qcom-cpufreq-hw.c`)](https://github.com/torvalds/linux/blob/master/drivers/cpufreq/qcom-cpufreq-hw.c)
- [QTI `memlat` Governor (`governor_memlat.c`)](https://android.googlesource.com/kernel/msm/+/refs/heads/android-msm-redbull--s-beta-1/drivers/devfreq/governor_memlat.c)
- [XNU `sched_clutch` / `sched_edge`](https://github.com/apple-oss-distributions/xnu/blob/main/doc/scheduler/sched_clutch_edge.md)
- [VulkanMod](https://github.com/xCollateral/VulkanMod) · [MoltenVK](https://github.com/KhronosGroup/MoltenVK)
