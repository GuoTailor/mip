# NativeMetal `nm03` Hardware Audit & `nm04` Execution Plan

> **Language**: [简体中文](../../../native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md) | English

- **Tested Build**: `nm03` (`NativeMetal@43ed43b1`, equivalent rebased commit `7d113aa`, `CDHash=b44af1f2...`, single 360 s `bot-debug` run)
- **Baseline**: [M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md) (`m52-final` / `m50`) and `nm02` (`120c6f9`)

---

## 1. Confirmed `nm03` Breakthroughs & Independent Visual Audit

### Confirmed Major Wins
1. **`OPT-NM1` GMEM `[[color(0)]]` Silicon Breakthrough**:
   - `obs5_fetch_blend_heavy`: **`2.507 ms` P50** (`0` wrong px, `gmem=16/sys=0`), **-45.7%** faster than `nm02` (`4.618 ms`) and **`2.16×` (-53.8%) faster than `m2v` (`5.424 ms`)**!
   - `obs5_fetch_blend_order`: `26/29 PASS` entirely in GMEM (`gmem=29/sys=0`; only 3 single-draw self-overlap `primitive_id` cases off by `1/255`, **7–10× fewer** wrong pixels than `m2v`).
2. **256 KiB Small-Buffer Slab Obliterated `<=64K` BO Churn**:
   - `[bo sizes] <=64K`: `985/5 MiB` -> **`22/0 MiB` (`-97.8%`!)**; WS live BOs: `489` -> **`95` (`-80.6%`!)**.
3. **`16 KiB` `NMV2NoCopyImportRoot` Dedup**:
   - WS alive imports: `74` -> **`24` (`-68%`)**; `am`: `392` -> **`154` (`-61%`)**; `trunc`: `2,177` -> **`1,262` (`-42%`)**; `e1 fb`: `1,185` -> **`539` (`-55%`)**; `WaitFence` timeouts: `287` -> **`96` (`-67%`)**.
4. **Desktop Wins & Memory Dominance**:
   - `safari_scroll_multiwindow` `26.84 fps` (`fw 1.13 ms`, `-56%`), `window_drag` `12.14 fps` (`P50 32.92 ms` beats `m2v`), `liquid_glass_drag` `22.14 fps` (`3.3×` `m2v`), `obs5_blur_chain_3k_window` `119.37 fps`, `[mfb lag] bin0` `70.20%`, Wired `1.25–1.58 GiB` (`0` swap), BO Live `172 MiB`, `0` GPU faults / panics / OODMEM / Seatbelt denies / `find` denies.
5. **Independent CDC `3048×2032` Visual Verification**:
   - `offwindow_t335s.png` & `offwindow_t350s.png`: spotless live `Obs5Bench` 3K Blur (fullscreen & bordered window + desktop/widgets/Dock behind, zero corruption/tearing).
   - `offwindow_t090s.png`: `clear_stale_icon_caches` ran cleanly on the new SHA (~38s boot shift), so `t=90s` captured the dark login screen before System Settings opened (Dock & `Data` icon crisp). Shift first CDC capture to `t=130s` on the next `nm04` run to visually verify all 14+ System Settings icons.
6. **Early `fence=236` `[gpu switch timeout]` Cleared of `nm03` Regression**:
   - `#slot 27` `[gpu stall]` proves `rptr == wptr == 0x101d`, `cntl = 0x341` (idle Ring 1): the exact same known `Adreno740@18384cb4` idle-ring switch-timeout quirk seen in `nm02` (`fence=9065`) and `m50` (`fence=1089`), NOT caused by `OPT-NM1` or persistent GMEM CCU.

---

## 2. Four Root-Caused Targets for `nm04`

### P0-1: Fix `obs5_pass_fusion_matrix` Regression (`wrong=500`, `max_abs_err=0.875`)
- **Exact Pixel Math**: In `Obs5Bench.mm:1024-1146`, `linear=false` uses a `64×64` UBWC4 target with `rw=31, rh=29` render area. The 16×4-aligned tile margin outside `31×29` is **`32×32 - 31×29 = 125` pixels**; `4` cases (`withDepth ∈ {F,T}` × `sep ∈ {0,1}`) × `125` = **`500` pixels** (or `sep=0` `125` expected + `375` twin bytes), with `|1.0 - 0.125| = 0.875`.
- **Exact Suspects**:
  1. `NativeMetal/cpp/pm4-a740/src/gmem_a740.cpp:2208`: `emit_gmem_inter_pass_sync` omits `CCU_CLEAN_COLOR`/`CCU_INVALIDATE_COLOR` between fused Passes 1–3 and chained GMEM Pass 4 (`sep=0`).
  2. `NativeMetal/cpp/pm4-a740/src/gmem_a740.cpp:1977-L2103`: `BLIT_EVENT_LOAD` + `CCU_RESOLVE_CLEAN` + `BLIT_EVENT_STORE` (`32×32`) on non-16×4 aligned `31×29` UBWC4 when Pass 4 runs `OPT-NM1` in GMEM.
- **Gate**: Restore `obs5_pass_fusion_matrix` to **`wrong=0`** + add `31×29` UBWC4 GMEM FB-fetch & chained GMEM pass regression test.

### P0-2: Break the 120 Hz Desktop Smoothness Wall (`>8ms = 1,934`, WS IB1 `p50=233 KiB / max=733 KiB`, `window_drag fw 8.44 ms`)
- **Why `obs5_fetch_blend_heavy` dropped `-46%` (`2.51 ms`) while `window_drag` (`5.61->8.44 ms`) & `liquid_glass_drag` (`6.30->9.47 ms`) rose `+3 ms`**:
  - On `3048×2032` WindowServer (`16–24` tiles, dozens of small scattered `[[color(0)]]` rects), **non-binned GMEM (`CP_SET_VISIBILITY_OVERRIDE=1`) replays EVERY draw AND EVERY `emit_a740_gmem_fb_fetch_barrier` (`WFI + CACHE_INVALIDATE7 + WFI`) `16–24×` per frame** (e.g., `20` draws × `24` tiles = `480` full pipeline stalls!).
- **`nm04` Knockout**:
  1. **`OPT-NM2` A740 Hardware VSC Visibility Stream Binning** (Turnip `tu_cmd_buffer.cc:2758`, persistent device VSC BOs, gated on `total_tiles > 1 && draw_count >= 8`, full `VSC_OVERFLOW` fallback + `CP_SET_MARKER` preemption boundary safety), so each tile runs only the 1–3 draws actually intersecting it!
  2. **A740 `CP_SET_DRAW_STATE` (`Switch state_segment.h`)**: Pre-compile immutable PSO regs once into a 64 KiB append-only BO -> **`350 -> 3 dwords` per bind (`-99%`)**, cutting WS IB1 from `233 KiB` to `<40 KiB` and letting VSC-culled tiles skip state fetches!
  3. **Multi-tile GMEM FB-fetch cost gate**: Guard unbinned/high-tile-count scattered FB-fetch passes so `fb_fetch_barriers * total_tiles` never multiplies stalls across untouched tiles.

### P0-3: Eliminate Remaining `trunc=1,262 -> 0` / `e1 fb=539 -> 0` & Cut `BO_ALLOC=5,948 -> <1,500`
- **Proof (`slots.txt #slot 85`)**: WS hits **`218` live imported BOs (`104 MiB`) with `am = 0`** (`mc = 186 > 40`). Unlike `m2v` (`AdrenoMetal b27440f` / `NativeMetalHostMapping.rs:97`), `NativeMetal` imports `PROT_READ` read-only `mmap`ed CoreUI/font/asset `newBufferWithBytesNoCopy:` buffers as `impw` (`3u`)!
- **Read-Only Import Safety Boundary**: Checking `mach_vm_region_recurse` for **`(current & VM_PROT_WRITE) == 0 && (max_protection & VM_PROT_WRITE) == 0`** only guarantees that *this* mapping cannot be `mprotect`ed writable; it does **not** by itself rule out another writable alias on the same shared backing object or prove cross-mapping cache coherency. Treat it as a necessary (not sufficient) precondition for coherent **`import ro` (`1u`)**: additionally enforce post-import VM/protection re-verification (`postVmMatches && postImmutableRo`), fail-closed write rejection across the imported buffer and all derived textures/views, and backing cache-visibility / lifetime invariants (no external writable alias or dirty writes while in GPU use). Under those constraints, ~180 read-only asset BOs can be removed from WS's 40-slot manifest, sharply reducing `trunc`, `e1 fb`, and `publish` cost.
- **`BO_ALLOC=5,948` Remaining Churn**: `<=64K` is already solved (`985 -> 22`); remaining churn is **`<=1M: 92/48 MiB`** transient textures/buffers (`64 KiB .. 2 MiB`). Add a bounded idle recycle pool (capped `16 MiB`, drained on pressure/fault) targeting `BO_ALLOC < 1,500`, BO Live `< 250 MiB`.

### P0-4: Legacy Pruning + `PERF-2` Persistent PM4 Ring Arena (per [NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md))
- Prune unread Stage-A `drm/msm` `bo_refs`/`relocs`/`fences` (`NM_PM4_EMIT_FLAG_NO_RELOC_TABLES`) + land **`PERF-2` Persistent Coherent PM4 Ring Arena** and Draw Bundle FFI (note: Objective-C encoder instance pooling was subsequently rejected in `nm04a` due to ARC lifetime/UAF risk; see [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)).
