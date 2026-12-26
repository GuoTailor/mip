# NativeMetal (`NativeGPU`) `nm04a` Final Audit Report & Campaign Wrap-Up (`846c4ae0`)

> **Language**: [简体中文](../../../native-metal/reviews/NM04A_FINAL_AUDIT.md) | English
> **Reference Baseline**: [M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md) (`m2v` frozen baseline `m52-final` & per-scene peaks)
> **Tested Build**: `NativeMetal` `feat/a740-bringup @ 846c4ae0906b6d231c616dd7b6409ef47c123917` (`CDHash=07886dfb85dc3077511e1086253bd1219e7ace02`)
> **Equivalent Pushed Commit**: After merging PRs `#1`–`#18` (`e27eb323`), the rebased commit pushed to `feat/a740-bringup` is `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b` (0-byte Git tree diff vs. `846c4ae0`, not re-run on hardware), followed by offline test-path cleanup `87877edc491c869bff5288178ee4d6609bce562b`
> **Hardware Run**: Single 360 s automated `bot-debug` run (`sheng`, macOS 27.3 `26C5035r`, `180 slots`, `errors=0`, RAM-only `fastboot boot`, CDC captures at `130s/335s/350s`)

---

## 1. Phase Verdict (Automated Single-Run Pass with Open Boundaries Noted)

**Verdict: `nm04a` (`846c4ae0`) passed the listed 360 s automated `bot-debug` purity, security, and stability checks and resolved the `obs5_pass_fusion_matrix` regression, while leaving three explicitly recorded open items: `obs5_fetch_blend_order` still reports `8,233` wrong pixels (26/29 subcases pass), 3 automated desktop scenes still trail `m2v` peak, and System Settings 14+ icons plus manual real-app testing remain pending. This baseline is frozen and pushed per milestone scope, with the remaining items deferred to `nm04b` and manual verification.**

- **100% Redline Compliance**: `backend_mode=native-v2`, `native_v2_no_m2v_verified=true`, `m2v_runtime=false`, `turnip_runtime=false`, `linked_dylibs` restricted to 10 Apple system frameworks/dylibs (zero `m2v`/Turnip/Vulkan/`libLLVM`); `gpu-bundle-system=1` (`3D-0`, zero Seatbelt weakening); exact `UEFI #9` + `DarwinBoot #7` + `Adreno740@18384cb4` + `GopFramebuffer@96c18349` pin; RAM-only `fastboot boot` (zero UFS writes).
- **No Listed Failures Observed in the 360 s Run**: `BotDebugRunner PASS (0 failed checks)`, `0` GPU SMMU faults, `0` kernel panics/SErrors, `0` `OODMEM`, `0` `nmv2-err`, `0` GPU/WebKit Seatbelt denies, `0` `find` denies, `0/0` swap.
- **Headline Correctness & Performance Breakthroughs**:
  1. `obs5_pass_fusion_matrix` **100% fixed**: `nm03` `wrong=500` → **`PASS` (`wrong=0, max_abs_err=0.002, gmem=24/sys=0, fused=16`)**.
  2. `obs5_fetch_blend_heavy`: **`2.474 / 2.497 / 2.502 ms`** (`0` wrong px tol 0, **`2.35×` faster P99** than `m2v` `5.890 ms`, completely eliminating `nm03`'s `9.21/9.46 ms` tail spike).
  3. Core desktop scenes beat or match `m2v`: `window_fullscreen_cycle` **`22.61 fps`** (`+6%` FPS, `-48%` P95), `safari_drag_and_scroll` **`28.70 fps`** (`+32%` vs peak, `3×` `m52`), `liquid_glass_drag` **`35.98 fps`** (**`5.3×`** `m2v`), `window_drag` **`11.82 fps`** (`fw 5.10 ms` `-40%`, `0` slow jobs).
  4. A740 `CP_SET_DRAW_STATE` + immutable RO import + `PERF-2` 4 MiB PM4 Ring verified on silicon: WS IB1 size **`5/233/733 KiB → 4/171/396 KiB` (`-46%` max)**; `[obs3 ws]` `trunc` **`1,262 → 228 (-82%)`** (`complete` **`98.27%`**); `[mfb e1] fb` **`539 → 95 (-82.4%)`**; Wired memory **`1,207/1,492/1,617 MiB`** (**~700–830 MiB lower** than `m2v`), BO peak **`426 MiB`** (**`3.7×` smaller** than `m2v`'s `1,584 MiB`).

---

## 2. `nm01` → `nm04a` End-to-End Comparison (vs `m2v` Baseline)

### 2.1 Automated Scenes & `Obs5Bench` Correctness / Frame Rate

| Scene / Metric | `m2v` Baseline (Peak / `m52`) | `nm02` (`120c6f9`) | `nm03` (`43ed43b1`) | **`nm04a` (`846c4ae0`)** | Verdict vs `m2v` |
| --- | --- | --- | --- | --- | --- |
| `obs5_pass_fusion_matrix` | PASS (`0` wrong) | PASS (`0` wrong) | FAIL (`wrong=500`) | **PASS (`wrong=0`, `err=0.002`, `gmem=24/sys=0`, `fused=16`)** | **100% FIXED** |
| `obs5_fetch_blend_heavy` (P50/P95/P99) | `5.424 / 5.800 / 5.890 ms` | `4.618 ms` (SYS) | `2.507 / 9.212 / 9.461 ms` | **`2.474 / 2.497 / 2.502 ms`** (`0` wrong, `gmem=16/sys=0`) | **CRUSHED (`2.35×` P99)** |
| `obs5_pass_fusion_plain_1k` (P50) | `0.372 ms` (`0` wrong) | `0.260 ms` | `0.264 ms` | **`0.249 ms`** (`0` wrong, `96` fused) | **BEATS `-33%`** |
| `obs5_blur_chain_offscreen` (P50/P95/P99) | `2.256–2.334 ms` | `2.340 ms` | `2.349 ms` | **`2.373 / 2.410 / 2.429 ms`** (`0` wrong, `434` GMEM/UBWC) | ~Tie (`+0.04 ms`) |
| `obs5_fetch_blend_order` | `68,869–93,445` wrong | `10,160` wrong | `9,181` wrong (`gmem=29`) | **`8,233` wrong** (`gmem=29/sys=0`, `26/29 PASS`) | **`8–11×` better** |
| `optc_*_sentinel` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | **PASS (`0` wrong, `0/12,416` canary, `0` fault)** | **PASS** |
| `obs5_blur_chain_3k_window` | `119.44–119.66` (`m52`: `114.96`) | `119.37 fps` | `119.37 fps` | **`119.36 fps`** (`0.0%` dup, `P50 8.32/P99 9.07 ms`, `mono=True`) | **120 Hz PASS** |
| `obs5_blur_chain_3k_bordered` | `118.65–118.79` (`m52`: `113.64`) | `117.11 fps` | `117.04 fps` | **`117.15 fps`** (`0.3%` dup, `fw 2.74 ms`, `mono=True`) | Beats `m52` |
| `window_fullscreen_cycle` | `20.93–21.29` (`P95 124 ms`) | `19.46 fps` | `8.86 fps` | **`22.61 fps`** (`P50 16.61 / P95 64.2 ms`, `fw 5.30 ms`) | **BEATS (`+6%` FPS, `-48%` P95)** |
| `liquid_glass_drag` | `3.08–6.77` dist | `15.10 fps` | `22.14 fps` (`fw 9.47 ms`) | **`35.98 fps`** (`P50 25.0 / P95 43.7 ms`, `fw 6.03 ms`) | **BEATS `5.3×`** |
| `safari_drag_and_scroll` | `21.76` (`m52`: `9.62`) | `16.43 fps` | `15.27 fps` | **`28.70 fps`** (`P50 33.3 / P95 58.4 ms`, `fb=0`) | **BEATS `+32%` (`3×` `m52`)** |
| `safari_scroll_multiwindow` | `42.55` (`m52`: `18.86`) | `22.50 fps` | `26.84 fps` | **`29.14 fps`** (`1.9%` dup, `fw 1.48 ms`, `fb=0`) | Beats `m52` (`+55%`), trails peak |
| `window_drag` (3× Finder) | `11.64–12.23` (`P50 33.5–41.5`) | `12.01 fps` | `12.14 fps` (`fw 8.44 ms`) | **`11.82 fps`** (`fw 5.10 ms` `-40%`, **`0` slow jobs**, `fb=0`) | **MATCHES `m2v`** |
| `dock_minimize_cycle` | `17.08–21.69` | `12.25 fps` | `11.91 fps` | **`13.53 fps`** (`+14%`, `P95 321 ms`, `fw 3.52 ms`, `fb=27`) | Closing (deferred VSC) |
| `window_max_restore_tile` | `10.68–11.22` | `9.24 fps` | `8.53 fps` (`fw 8.41 ms`) | **`9.37 fps`** (`+10%`, `fw 5.91 ms` `-30%`, `fb=41`) | Near `m2v` (deferred VSC) |

### 2.2 Kernel Channel, SDS IB1, Manifest, BO & Memory Telemetry

| Metric | `m2v` Baseline | `nm02` | `nm03` | **`nm04a` (`846c4ae0`)** | Summary |
| --- | --- | --- | --- | --- | --- |
| `[obs3 ws]` `trunc` / `complete` | `0` / `100%` | `2,177` / `80.8%` | `1,262` / `88.3%` | **`228` (`-82%`) / `98.27%`** (`unbound=0`) | Immutable RO + 16K root dedup win |
| `[mfb e1] fb` (surface-fence fallback) | `1` | `1,185` | `539` | **`95` (`-82.4%`)** (`0` in `drag/cc/safari/obs5`) | Sharp drop |
| `publish` ms/sub / `impw` maint | `0.013–0.019` / `3.8 GiB` | `0.056` / `12.1 GiB` | `0.048` / `10.75 GiB` | **`0.040 ms/sub` / `9.26 GiB`** (`-17%`) | Steady improvement |
| WS `[gpu slow]` IB1 KiB (`min/p50/max`) | `45–48 KiB` | `5 / 238 / 740 KiB` | `5 / 233 / 733 KiB` | **`4 / 171 / 396 KiB`** (`p50 -27%`, **`max -46%`**) | `CP_SET_DRAW_STATE` proven on HW |
| `[gpu jobs] >8ms` / `>16ms` / `>33ms` | `285 / 19 / 12` | `1,816 / 98 / 15` | `1,934 / 111 / 17` | **`1,578 (-18%) / 90 (-19%) / 11 (-35%)`** | Improved |
| `BO_ALLOC` / `<=64K` BO count | `975` / `324` | `6,340` / `985` | `5,948` / `22` | **`5,817` / `21`** (`<=1M: 229/80 MiB`) | `<=64K` stays `-97.9%` |
| `VIG0+VIG1` zero-copy / `[mfb lag] bin0` | `100%` / `64.7–72.2%` | `100%` / `69.8%` | `100%` / `70.20%` | **`100%` (`10,058/10,058`, `ovl=0`) / `69.56%`** | **PASS** |
| `GetStatus` trap count | `28–34` | `35` | `33` | **`43` (`12 µs` total)** | 0-trap status page active |
| `Wired` (`start/pre/tear`) | `1,758 / 2,179 / 2,446 MiB` | `1,254 / 1,440 / 1,590` | `1,249 / 1,420 / 1,575` | **`1,207 / 1,492 / 1,617 MiB`** (`0/0` swap) | **~700–830 MiB less than `m2v`** |
| `BO` (`Live / Peak / Idle`) | `830 / 1,584 / 31 MiB` | `215 / 421 / 3` | `172 / 375 / 2` | **`226 / 426 / 11 MiB`** (`WS 153/311`) | **`3.7×` smaller peak than `m2v`** |

> **Independent Verification of `fence=419` Preemption Recovery**: `slots.txt` confirms `[gpu stall] fence=419` had `rptr == wptr == 0xced`, `restarts=1, failed=0, guilty=0, faults ended 0`, identical to the known `Adreno740@18384cb4` kernel idle-ring switch-timeout quirk previously observed in `m50 (fence=1089)`, `nm02 (fence=9065)`, and `nm03 (fence=236)`. **Not a userspace `nm04a` defect.**

---

## 3. Single-Run CDC `3048×2032` Visual Inspection

Three native `3048×2032` CDC captures from the single run were visually inspected:

1. **`t=130s` desktop frame**: Menu bar (`Finder`, status icons, centered notch, clock), Calendar/Weather/Photos frosted glass widgets, wallpaper, `Data` volume icon, and all 18 Dock icons appeared crisp with no observed tearing, black blocks, or color corruption.
2. **`t=335s` animation frame**: Captured a single **Chrome Genie minimize** frame curving into the Dock: warped page content, omnibox, and blue button over dimmed frosted widgets and wallpaper showed no observed tearing or UBWC corruption (note: a single frame reflects visual output at that instant and does not by itself prove defect-free `CP_SET_DRAW_STATE` or `Pm4RingArena` behavior across all paths).
3. **`t=350s` desktop frame**: Chrome-active desktop with dimmed frosted widgets, intact wallpaper, and Dock; no visible artifacts.

> **Note**: System Settings was not auto-opened at `t=130s`, so direct visual verification of all 14+ System Settings SF-symbol squircles remains a manual check (the underlying `16 B` IOSurface alignment fix + `clear_stale_icon_caches` + fresh `gpu-build.json` is landed in `nm03`/`nm04a` and verified at source, unit-test, and packaging level).

---

## 4. Pre-Merge Review Findings & Fixes Log

During pre-merge architecture and diff review across `nm02`–`nm04a`, the authors recorded and resolved **8 high-priority defects and 7 medium/low-priority hardenings** prior to build/boot (recorded as pre-merge review findings backed by the corresponding commits and unit tests, rather than a standalone formal safety proof):

- **`nm02` Audit & `nm03` Blueprint**: Established `OPT-NM1` (GMEM+IB2 `[[color(0)]]`), `16 KiB` `NMV2NoCopyImportRoot` dedup, `256 KiB` small-buffer slabs, and the `16 B` IOSurface alignment fix (matching upstream `AdrenoMetal PR #74`).
- **`nm03` Pre-Merge Review (5 P0 + 4 P1/P2)**: Blocked unsupported GMEM FB-fetch fallthrough, `NMV2NoCopyImportRoot` sibling `_deallocator` UAF, recycled slab `memset` missing `mark_cpu_written`, layered SYSMEM FB-fetch silent layer drop, and `nm_v2_fill_base_limits` null-pointer subtraction UB.
- **`nm04a` Pre-Code & Diff Review (3 P0 + 3 P1 + static SDS register cross-check)**:
  - Pre-code review rejected `NMV2RenderCommandEncoder` Objective-C object recycling at `endEncoding` (callers may retain an ended encoder under ARC, risking dangling-pointer/aliasing UAF), noted existing `NMV2DataArena` `setBytes:` support, and defined A740 lazy SDS register ownership & `DISABLE_ALL_GROUPS` transition contracts.
  - Diff review caught and resolved: P0-1 (fail-closed `_isGpuRo` across reflectionless/explicit-write binds and buffer-backed textures/views), P0-2 (SDS `mark_cpu_written` + `Release` strictly before `_sdsDedup` publication), P0-3 (exact-rect `CP_BLIT` for unaligned MSAA resolve destination spill), P1-4 (atomic fault-epoch fallback for cached PSO SDS), P1-5 (`CommandPlan::run_transactional` atomic rollback for Draw Bundle), and P1-6 (post-import `postImmutableRo` re-check with RW re-import fallback).
  - Static cross-checking of the 72 immutable registers in SDS group 0 against post-bind dynamic inline register writers in `cpp/pm4-a740/src/*.cpp` found no overlap in the reviewed paths.

---

## 5. Deferred Future Backlog (Paused)

Documented in [NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md) for future `nm04b` work if resumed later:

1. **`OPT-NM2` A740 HW VSC Visibility Stream Binning** (isolated A/B): Targets the remaining 3 automated scenes below `m2v` peak (`dock_minimize_cycle` `13.53` vs `17.08`, `window_max_restore_tile` `9.37` vs `10.68`, `safari_scroll_multiwindow` `29.14` vs `42.55`) and `[gpu jobs] >8ms` (`1,578`).
2. **Remaining `trunc=228` / `obs3 ws` `sskip=0` & `<=1M` BO pool tuning**: Push `publish` from `0.040 ms/sub` to `<0.02 ms/sub` and `BO_ALLOC` from `5,817` to `<1,500`.
3. **Manual Real-App Visual Confirmation**: System Settings 14+ SF-symbol icons, Chrome 158 TestUFO 120 Hz + Bing, Safari, Flutter LocalSend, Krita 5, and `Macintosh` dynamic wallpaper.
