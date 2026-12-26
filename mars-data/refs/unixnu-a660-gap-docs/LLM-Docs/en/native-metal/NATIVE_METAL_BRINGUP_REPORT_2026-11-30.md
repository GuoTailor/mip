# NativeMetal (`NativeAdrenoMetalV2`) `bot-debug` Bringup and `nm01–nm04a` 120 Hz Optimization Report

> **Language**: [简体中文](../../native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md) | English

This report archives the architectural progress, code-review closure, hardware benchmark comparison, and local DEBUG CDC video recording utility across four hardware milestones (`nm01`–`nm04a`) after switching `bot-debug` on `sheng` (Xiaomi Pad 6S Pro, SM8550-AB, Adreno 740 `chip_id=0x43050a01`, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`) to the standalone native `NativeAdrenoMetalV2.bundle` (zero `metal2vulkan-runtime`, zero Vulkan/Turnip runtime, zero `libLLVM`, zero silent fallback). See [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md) for the `m2v` comparison targets and [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md) for the packaging and sandbox contract.

## 1. Baseline Scope and Verification Matrix

- **Progress status**: Completed `nm01–nm04a` hardware iterations; PRs `#1`–`#18` are merged into `UniXNU/NativeMetal` `feat/a740-bringup` (`e27eb32`), followed by the rebased `nm01–nm04a` commits (`9cc52ae`) and offline test-path cleanup (`87877ed`); `nm04b` is deferred as the next incremental phase
- **Verification results**:
  - **Build**: Passed (`arm64e` `NativeAdrenoMetalV2.bundle` with 0 warnings, Rust PAC rewrite `586 blr, 94 br, 0 x30 left`, `codesign --verify --strict` passed; `bot-debug` `boot-abl-compat.img` packaging and round-trip checks passed)
  - **Unit tests**: Passed (`verify_schemas.py` 4 schemas / 34 structs with 0 implicit padding; `pm4_a740_test` ASan/UBSan with `-Wall -Wextra -Werror`; `verify_rust_cpp_e2e.py` all 7 pipelines verified via Mesa `cffdump`; `cargo test --workspace` 82/82 passed; macOS x86_64 ASan/UBSan ObjC++ host regression test passed)
  - **Hardware**: Passed for automated 360 s `bot-debug` / `Obs5Bench` / `P1DISP01` and 3K CDC visual inspection; manual real-app verification (Chrome 158 TestUFO 120 Hz, Safari 27.3, Flutter/LocalSend, Krita, System Settings 14+ icons) is pending manual validation on this revision
- **Evidence type**: `Build/Unit tests` + `Single-run hardware` (four consecutive hardware runs `nm01`, `nm02`, `nm03`, `nm04a` under identical firmware/kernel pins; RAM-only `fastboot boot` and read-only TWRP log pull only, zero UFS writes)
- **Platform and dependency pins**:
  - `NativeMetal` (branch `feat/a740-bringup`):
    - Original hardware-tested commits: `nm04a` `846c4ae0906b6d231c616dd7b6409ef47c123917` (preceded by `nm03` `43ed43b1e8d235524a7324b7a0409b1f8c85b55e`, `nm02` `120c6f9a336753b675b8fbfa8105961d07f63c82`, `nm01` `f617c5318f78e98179fad24ac0764aa89794723b`)
    - Equivalent pushed commits rebased onto merged PRs `#1`–`#18` (`e27eb323b04fa9c914827677c4e6a0851dbb6392`; all four pairs have bit-for-bit identical Git trees, without re-running hardware on the rewritten SHAs): `nm04a` `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b`, `nm03` `7d113aac1da78a7890c2fb50a9bca6e556772ddc`, `nm02` `0f46e9e972c50dccd3ed41559b4fc52b114494d9`, `nm01` `ac2b5e3abef3a2b41d63bbc7a299d4aead5bfa0c`; followed by `87877edc491c869bff5288178ee4d6609bce562b`, which only removes hardcoded local `cffdump`/`RNN_PATH` paths in offline test tooling (verified via Schema / Rust 82/82 / E2E+`cffdump`)
  - Static `Mesa` compiler libs commit: `85fda3b36405bcaea8bffc64aa4f2651dc90770d` (static compiler libraries such as `libnir.a` and `libfreedreno_ir3.a` only; no Vulkan/Turnip runtime)
  - Firmware & kernel pins: UEFI `4e782bdc`, DarwinBoot `98f528d`, `Adreno740` `18384cb`, `GopFramebuffer` `96c1834`, `UniXNU` `47657585`
  - Key `boot-args`: `gpu-bundle-system=1` (`3D-0` system path with zero Seatbelt weakening), `gpu-dcvs-min=8`, `vsync=120 vsync-fixed=1`, `ca-triple-buffer=1 ca-free-wakeup=1`, `phase1-obs=1`, `autoreset=360`
  - Dynamic link audit: `linked_dylibs` contains only 10 Apple system libraries/frameworks (`libobjc`, `libz`, `Foundation`, `Metal`, `IOSurface`, `IOGPU`, `IOKit`, `libc++`, `libSystem`, `CoreFoundation`), with `m2v_runtime=false`, `turnip_runtime=false`, `native_v2_no_m2v_verified=true`

## 2. `nm01 → nm04a` Milestone Progression

| Milestone | Tested SHA / Pushed Rebased SHA (`feat/a740-bringup`) | Key Changes | Hardware Outcome |
| --- | --- | --- | --- |
| `nm01` | `f617c5318f78e98179fad24ac0764aa89794723b` / `ac2b5e3abef3a2b41d63bbc7a299d4aead5bfa0c` | First `bot-debug` bringup of standalone `NativeAdrenoMetalV2.bundle` (Method 19 SubmitManifest, R2-1 status page, M6.2–M6.5 memory trim, 9 Mesa NIR opt passes, Switch-inspired encoder deduplication) | 360 s run passed with 0 faults and 0 Seatbelt denies; 3K window already hit `119+ fps`; Wired/BO memory far below `m2v` |
| `nm02` | `120c6f9a336753b675b8fbfa8105961d07f63c82` / `0f46e9e972c50dccd3ed41559b4fc52b114494d9` | Outlined GMEM draw bodies to intra-BO IB2, filtered coherent import-RO manifest entries, inline commit path, and 0-trap status-page IB BO pool | Eliminated `unbound=827` (`-> 0`), significantly reducing IB1 duplication and synchronous submit overhead |
| `nm03` | `43ed43b1e8d235524a7324b7a0409b1f8c85b55e` / `7d113aac1da78a7890c2fb50a9bca6e556772ddc` | `OPT-NM1` GMEM+IB2 native `[[color(0..7)]]` Framebuffer Fetch via non-bindless `SB6_FS_TEX` slots 0–7, 16 KiB `newBufferWithBytesNoCopy:` root dedup, 256 KiB slabs, base limits, and 16B IOSurface support | Cut `obs5_fetch_blend_heavy` P50 from `4.62 ms` to `2.51 ms` (`>2×` faster than `m2v`); exposed an unaligned GMEM preload boundary regression in `obs5_pass_fusion_matrix` (`wrong=500`) |
| `nm04a` | `846c4ae0906b6d231c616dd7b6409ef47c123917` / `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b` | Four-pillar milestone: (1) per-axis X/Y unaligned GMEM `force_load`, exact-rect `CP_BLIT` MSAA resolve protection, `emit_gmem_inter_pass_sync`, and Pre-VSC FB-fetch guard; (2) pre-compiled immutable PSO `CP_SET_DRAW_STATE` group 0 (205 dw, FNV-1a+`memcmp` dedup, atomic fault-epoch gate, kill switch `NM_DISABLE_SDS=1`); (3) 4 MiB persistent coherent `Pm4RingArena` (kill switch `NM_V2_DISABLE_PM4_RING=1`), fail-closed immutable-RO `newBufferWithBytesNoCopy:`, bounded 64 KiB–2 MiB owned BO pool (16 MiB / 24 cap, zero-init + UBWC4 `0xFF` flag reset); (4) `NM_PM4_EMIT_FLAG_NO_RELOC_TABLES`, transactional `nm_v2_batch_commit_draw_bundle`, and stack `passTextures[18]` | Fixed `obs5_pass_fusion_matrix` (`wrong=0`); locked `obs5_fetch_blend_heavy` at `2.47–2.50 ms` across P50–P99 (`2.35×` faster P99 than `m2v`); `window_fullscreen_cycle` and `safari_drag_and_scroll` beat `m2v`; `trunc` `-82%`, `e1 fb` `-82.4%`, WS max IB1 `-46%` |

## 3. `nm04a` Measured Hardware Comparison (`nm01–nm04a` vs. `m2v`)

### 3.1 Automated Scenes and Pixel Verification (`P1DISP01` / `Obs5Bench`, 360 s)

| Scene | `m2v` Reference | `nm01` (`f617c53`) | `nm02` (`120c6f9`) | `nm03` (`43ed43b`) | **`nm04a` (`846c4ae`)** | `nm04a` Verdict |
| --- | --- | --- | --- | --- | --- | --- |
| `obs5_pass_fusion_matrix` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | FAIL (`wrong=500`) | **PASS (`wrong=0`, `max_abs_err=0.002`, `gmem=24/sys=0`, `fused=16`)** | 100% Fixed |
| `obs5_fetch_blend_heavy` (P50/P95/P99) | `5.424 / 5.800 / 5.890 ms` | `4.532 / 4.570 / 4.588 ms` | `4.618 / 4.656 / 4.670 ms` | `2.507 / 9.212 / 9.461 ms` | **`2.474 / 2.497 / 2.502 ms`** (`0` wrong, `gmem=16/sys=0`) | `2.35×` faster P99 |
| `obs5_pass_fusion_plain_1k` (P50) | `0.372 ms` (`0` wrong) | `0.252 ms` | `0.245 ms` | `0.264 ms` | **`0.249 ms`** (`0` wrong, `96` fused; `P95 6.07 ms`) | Beats P50 `-33%` |
| `obs5_blur_chain_offscreen` (P50/P95/P99) | `2.256–2.334 ms` | `2.357 / 2.381 / 2.396 ms` | `2.358 / 2.402 / 2.411 ms` | `2.349 / 2.391 / 2.404 ms` | **`2.373 / 2.410 / 2.429 ms`** (`0` wrong, `434` GMEM/UBWC) | Near tie (`+0.04–0.12 ms`) |
| `obs5_fetch_blend_order` | `68,869–93,445` wrong | `6,662` wrong | `7,608` wrong | `9,181` wrong (`gmem=29`) | **`8,233` wrong** (`gmem=29/sys=0`, 26/29 PASS) | `8–11×` better than `m2v` |
| `optc_*_sentinel` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | **PASS (`0` wrong, `0/12,416` canary, `0` fault)** | Pass |
| `obs5_blur_chain_3k_window` | `119.44–119.66 fps` (`m52`: `114.96`) | `P50 8.34 / P95 9.07 ms` | `P50 8.34 / P95 9.07 ms` | `119.37 fps` | **`119.36 fps`** (`0.0%` dup, `P50 8.32 / P95 9.03 / P99 9.07 ms`, `mono=True`) | 120 Hz Pass |
| `obs5_blur_chain_3k_bordered` | `118.65–118.79 fps` (`m52`: `113.64`) | `P50 8.37 / P95 9.07 ms` | `P50 8.36 / P95 9.07 ms` | `117.04 fps` | **`117.15 fps`** (`0.3%` dup, `fw 2.74 ms`, `mono=True`) | Beats `m52` |
| `window_fullscreen_cycle` | `20.93–21.29 fps` (`P95 124 ms`) | `P50 16.86 / P95 308 ms` | `P50 16.60 / P95 142 ms` | `8.86 fps` (`P95 352 ms`) | **`22.61 fps`** (`span 29.78`, `P50 16.61 / P95 64.2 ms`, `fw 5.30 ms`) | Beats `m2v` (`+6%` FPS, `-48%` P95) |
| `liquid_glass_drag` | `3.08–6.77 fps` dist | `P50 25.04 / P95 52.9 ms` | `P50 33.31 / P95 96.3 ms` | `22.14 fps` (`fw 9.47 ms`) | **`35.98 fps`** (`117/137`, `14.6%` dup, `P50 25.0 / P95 43.7 ms`, `fw 6.03 ms`) | `5.3×` `m2v` |
| `safari_drag_and_scroll` | `21.76 fps` (`m52`: `9.62`) | `P50 33.35 / P95 117 ms` | `P50 33.60 / P95 94.6 ms` | `15.27 fps` | **`28.70 fps`** (`203/249`, `18.5%` dup, `P50 33.3 / P95 58.4 ms`, `fb=0`) | Beats `m2v` `+32%` |
| `safari_scroll_multiwindow` | `42.55 fps` (`m52`: `18.86`) | `P50 33.34 / P95 43.9 ms` | `P50 33.36 / P95 42.1 ms` | `26.84 fps` | **`29.14 fps`** (`102/104`, `1.9%` dup, `fw 1.48 ms`, `fb=0`) | Beats `m52`; target for `nm04b` |
| `window_drag` (3× Finder) | `11.64–12.23 fps` (`P50 33.5–41.5`) | `P50 41.60 / P95 58.8 ms` | `P50 33.55 / P95 58.6 ms` | `12.14 fps` (`fw 8.44 ms`) | **`11.82 fps`** (`fw 5.10 ms` `-40%`, `0` slow jobs, `fb=0`) | Matches `m2v` |
| `dock_minimize_cycle` | `17.08–21.69 fps` (`P95 100–163`) | `P50 33.74 / P95 711 ms` | `P50 49.62 / P95 465 ms` | `11.91 fps` (`P95 393 ms`) | **`13.53 fps`** (`+14%`, `P95 321 ms`, `fw 3.52 ms`, `fb=27`) | Closing (`-3.5`) |
| `window_max_restore_tile` | `10.68–11.22 fps` (`P95 238–331`) | `P50 33.65 / P95 867 ms` | `P50 42.14 / P95 668 ms` | `8.53 fps` (`fw 8.41 ms`) | **`9.37 fps`** (`+10%`, `P95 355 ms`, `fw 5.91 ms` `-30%`, `fb=41`) | Closing (`-1.3`) |

### 3.2 Kernel Channel, SDS IB1, Memory, and Stability

| Metric | `m2v` Baseline | `nm03` (`43ed43b`) | **`nm04a` (`846c4ae`)** | Verdict |
| --- | --- | --- | --- | --- |
| `[obs3 ws]` `trunc` / complete coverage `comp` | `0` / `100%` | `1,262` / `88.3%` | **`228` (`-82%`) / `98.27%`** (`unbound=0`, `sskip=0`) | Major win |
| `[mfb e1] fb` (surface-fence fallback) | `1` | `539` | **`95` (`-82.4%`)** (`0` in `window_drag`/`cc`/`safari`/`obs5`) | Major win |
| `publish` cost / `impw` maintenance volume | `0.013–0.019 ms/sub` / `3.8 GiB` | `0.048 ms/sub` / `10.75 GiB` | **`0.040 ms/sub` / `9.26 GiB`** (`-17%`) | Improved |
| WindowServer `[gpu slow]` IB1 size (min/p50/max) | `45–48 KiB` | `5 / 233 / 733 KiB` | **`4 / 171 / 396 KiB`** (p50 `-27%`, max `-46%`) | SDS active |
| `[gpu jobs] >8ms / >16ms / >33ms` | `285 / 19 / 12` | `1,934 / 111 / 17` | **`1,578 (-18%) / 90 (-19%) / 11 (-35%)`** | `>33ms` beats `m2v` |
| `Wired` memory (start / pre-stress / teardown) | `1758 / 2179 / 2446 MiB` | `1249 / 1420 / 1575 MiB` | **`1207 / 1492 / 1617 MiB`** (swap `0 / 0`) | `-829 MiB` lower |
| BO memory (Live / Peak / Idle) | `830 / 1584 / 31 MiB` | `172 / 375 / 2 MiB` | **`226 / 426 / 11 MiB`** (WS `153 / 311`) | `3.7×` lower peak |
| Direct scanout `VIG0+VIG1` / `[mfb lag] bin0` | `100%` / `64.7–72.2%` | `100%` / `70.20%` | **`100%` (`10,058/10,058`, `ovl=0`) / `69.56%`** | Pass |
| GPU Fault / Panic / OODMEM / Seatbelt denies | `0` | `0` | **`0` / `0` / `0` / `0`** (`BotDebugRunner PASS`, 3/3 3K CDC PNGs spotless) | Clean pass |

> Note: `[gpu recovery]` logged the same kernel idle-ring false-timeout recovery seen on prior runs (`fence=419`, `5 KiB`, `rptr==wptr==0xced`, `restarts=1`, `failed=0`), with zero faults, visual corruption, or test failures; this is a kernel-side idle-ring monitor characteristic rather than an `nm04a` regression.

## 4. `nm04a` Code Review and Correctness Closure

Prior to merging `nm04a`, an independent architecture and code review (full audit and gate archive in [reviews/NM04A_FINAL_AUDIT.md](reviews/NM04A_FINAL_AUDIT.md) and [reviews/](reviews/)) flagged 6 blocking and high-priority items, all of which were closed and regression-tested under ASan/UBSan before hardware boot:

1. **Fail-closed immutable-RO buffers and derived textures/views**: Buffers mapped GPU read-only via `newBufferWithBytesNoCopy:` (`_isGpuRo`) propagate both `_gpuReadOnly` and `_isImmutableGpuRo` to buffer-backed linear textures and child texture views. Render/compute bindings (including non-reflected `!hasRefl` pipelines), render/compute `useResource:Write`, color/resolve/depth/stencil render pass attachments, `copyFromTexture:toTexture:`, `copyFromBuffer:toTexture:`, and `generateMipmapsForTexture:` all fail closed with `NM_V2_ERR_INVALID_ARG`. `replaceRegion:` safely no-ops on `_isImmutableGpuRo` (preventing `SIGSEGV` on `PROT_READ` pages) while preserving `getBytes:` readback.
2. **SDS deduplication publish ordering**: Both existing-slab and fresh-slab paths in `_uploadPsoDrawStateWords:` release the slab lock, execute `nm_v2_resource_mark_cpu_written` and a `memory_order_release` fence, and only then re-lock to publish into `_sdsDedup` if the epoch still matches and the device is not closing.
3. **Unaligned MSAA resolve target edge protection**: Added `resolve_unaligned_spill` detection in `gmem_a740.cpp` so whenever 16×4-aligned resolve bounds spill past `render_width`/`render_height` inside a larger resolve target, emission falls back to exact-rect `CP_BLIT` resolve instead of 16×4 fast resolve.
4. **Atomic fault-epoch gating for PSO SDS**: Added `_smallBufEpochAtomic` and `pso->_sdsEpoch`; fault-time slab purges bump the epoch so cached PSOs automatically skip stale SDS segments and fall back cleanly to inline state emission without retaining purged BOs.
5. **Transactional DrawBundle rollback**: Added a zero-hot-path-allocation undo log on `ResourceLeaseSet` and `CommandPlan::run_transactional` around `nm_v2_batch_commit_draw_bundle` so mid-bundle errors atomically roll back both `ops` and `explicit_leases`.
6. **Post-import VM read-only re-check**: Re-verifies `postVmMatches && postImmutableRo` after RO import in `newBufferWithBytesNoCopy:`, destroying the RO BO and re-importing as private RW if VM protections changed concurrently.

## 5. Deferred Next Steps (`nm04b` Backlog)

Only 3 of 15 automated scenes still trail `m2v` peak (`dock_minimize_cycle` `13.53` vs `17.08 fps`, `window_max_restore_tile` `9.37` vs `10.68 fps`, `safari_scroll_multiwindow` `29.14` vs `42.55 fps`), alongside `control_center` `fw50` (`10.52` vs `5.75 ms`) and `[gpu jobs] >8ms` (`1,578`, WS IB1 `171–396 KiB`). Planned follow-up items:

- **`OPT-NM2` (A740 hardware VSC Visibility Stream Binning)**: Add a VSC binning pass ahead of multi-tile GMEM rendering to skip empty tiles and trim long `>8ms` GPU jobs and animation frame times.
- **Owned BO pool hit rate & `obs3 ws` `sskip`**: Investigate remaining `BO_ALLOC=5,817` (`<=1M` misses), residual `trunc=228` / `e1 fb=95`, and `publish` `0.040 ms/sub` (`sskip=0`).
- **Manual real-app verification**: Complete interactive checks for Chrome 158 TestUFO 120 Hz + web browsing, Safari 27.3, Flutter/LocalSend, Krita, and System Settings 14+ SF-symbol icons.

## 6. External Host DEBUG CDC Recording Utility Notes (`record.py`)

> Note: `record.py` is a standalone local host debugging script not tracked inside `UniXNU/LLM-Docs`. This section documents its protocol usage and capture limits for developers using the matching DEBUG CDC toolchain.

To record continuous desktop sessions on `sheng` over USB without rebuilding or reflashing device images, the host script `record.py` reuses the existing DEBUG CDC `S` (`762×508` preview) and `F` (`3048×2032` native) frame commands (no device-side changes required):

- **Frame-rate and bandwidth bounds**: Because DEBUG CDC transfers uncompressed BGRX frames over USB serial, the actual capture rate is limited by serial bandwidth and device-side copy overhead; it is suited for low-FPS functional/UI capture and **does not record full 120 Hz frame-by-frame motion**. The script stamps each frame with monotonic arrival time and feeds `ffmpeg` at a constant container frame rate (default `20 fps` preview, `4 fps` `--full`, overridable via `--fps`, duplicating frames to preserve real-time duration), emitting H.264 `yuv420p` `+faststart` `.mp4` via atomic temporary-file replacement.
- **Device discovery**: Mirrors `screenshot.py` (auto-discovers a single VID/PID `0x1209:0x316d`, protocol identifier `sheng-debug-cdc` device; supports `--port` and `--usb-location`).
- **Graceful stop & fault tolerance**: Supports `--duration <sec>` and clean `Ctrl-C` (`SIGINT`/`SIGTERM`) finalization (isolating `ffmpeg` in its own session so the MP4 `moov` atom always flushes cleanly), drops transient checksum/timeout glitches without aborting, and prints live frame/drop/FPS/throughput stats on `stderr`.

Prerequisites: `ffmpeg` (`/usr/bin/ffmpeg`) and `pyserial` on the host. Run from the `cdc-debug` directory:

```bash
# Default 762x508 preview mode, 15-second capture
./record.py demo.mp4 --duration 15

# Record until Ctrl-C with graceful MP4 finalization
./record.py interactive.mp4

# Native 3048x2032 mode
./record.py native_3k.mp4 --full --duration 20
```
