# 16 KiB CPU + 4 KiB GPU Hybrid Page Table and SM8550 DPU 9.0 Display Architecture

> **Language**: [简体中文](../../native-metal/HYBRID_PAGE_TABLE_AND_DPU.md) | English

This document describes two foundational architectures underlying the mainline `NativeMetal` graphics and display stack on `sheng` (SM8550-AB / Adreno 740):

1. **16 KiB CPU + 4 KiB GPU SMMU (`ArmSmmu4K`) hybrid page table architecture** (plus the optional 4 KiB CPU page table compile profile);
2. **SM8550 DPU 9.0 display pipeline architecture** (multi-layer hardware composition, QSEED4 scaling, YUV/UBWC 4.0 direct scanout, bidirectional GPU/DPU synchronization, and 120 Hz pacing).

---

## 1. 16 KiB CPU + 4 KiB GPU SMMU Hybrid Page Table Architecture

### 1.1 Why a Hybrid Page Table

- **Native 16 KiB CPU page tables (default)**: Snapdragon SM8550-AB (Cortex-X3 / A715 / A710 / A510) natively supports the ARMv8 16 KiB translation granule. macOS and iPadOS userspace virtual memory, Mach-O segment alignment, and code signing all operate on **16 KiB** pages. Running the XNU kernel natively on 16 KiB pages cuts page-table walk depth, reduces TLB pressure and `pmap` memory overhead, and validates 16 KiB code signatures directly without deriving 4 KiB signature hash caches.
- **4 KiB GPU / peripheral SMMU page tables**: On SM8550, the hardware SMMU serving Adreno 740 and UFS storage translates at **4 KiB** page granularity (48-bit input VA, 40-bit output PA, `va_start = 0x0000000100000000`, `va_size = 0x0000ffff00000000`). The SMMU hardware cannot consume CPU 16 KiB page tables directly.
- **Cross-granule bridging via `ArmSmmu4K`**: `UniXNU/ArmSmmu4K` maintains 4 KiB ARMv8 stage-1 SMMU tables independently for GPU (`Adreno740`) and storage (`ShengUfs`). When mapping or importing each 16 KiB CPU physical page, `ArmSmmu4K` expands it into four contiguous 4 KiB SMMU leaf descriptors (`4 × 4096 B`), keeping full CPU 16 KiB VM benefits while preserving:
  - Per-process GPU `TTBR0` address-space isolation and `address_space_generation` tracking;
  - Transient retry protection during observed `TTBR0` context switches (preventing false fault attribution on live switches);
  - Cache maintenance aligned to 16 KiB host physical pages (`dc cvac`, WB-IS / WC / `NativeAdrenoMapFlagRequireUncached`) and zero-copy `IOSurface` / `newBufferWithBytesNoCopy:` import bounds.

```text
[Snapdragon SM8550 CPU (XNU VM / pmap)]           [Adreno 740 GPU / UFS SMMU]
  16 KiB granule (PAGE_SIZE = 16384)                 4 KiB granule (ArmSmmu4K)
  ├─ Native 16 KiB code signing (no 4K hash cache)   ├─ 48-bit GPU VA -> 40-bit PA
  ├─ Lower TLB miss rate and pmap overhead           ├─ Each 16 KiB phys page -> 4x 4 KiB leaves
  └─ 16 KiB-aligned IOSurface / Buffer pages         └─ Per-context TTBR0 + A740 UBWC 4.0 layout
```

### 1.2 Compile-Time Page Table Profiles (Default 16 KiB Hybrid vs. Optional 4 KiB Fallback)

`sheng` defaults to the **16 KiB CPU + 4 KiB SMMU hybrid profile**, while retaining **4 KiB CPU page tables** as an explicit compile-time option for legacy platforms, older boot-memory layouts, or cross-platform diagnostics:

| Build Option / Property | `sheng` Default: 16 KiB CPU + 4 KiB SMMU Hybrid | Optional Fallback: 4 KiB CPU + 4 KiB SMMU |
| --- | --- | --- |
| `CONFIG_XNU_ARM64_16K_PAGES` | `y` (default) | `n` |
| `CONFIG_XNU_NATIVE_CS_HASH_CACHE` | `n` (default) | `y` |
| CPU kernel page granule | `16 KiB` (matches Darwin VM and code signing natively) | `4 KiB` (derives 4 KiB hashes from verified 16 KiB signature blocks) |
| GPU / storage SMMU granule | `4 KiB` (`UniXNU/ArmSmmu4K` bridges 16 KiB host pages) | `4 KiB` (`UniXNU/ArmSmmu4K` maps 4 KiB host pages 1:1) |
| Code-signature verification | Direct 16 KiB verification for `dyld` shared cache and Mach-O | Uses `native-4k-signature-hash-cache` to derive and cache 4 KiB hashes |
| Target use case | Mainline `sheng` `NativeMetal` builds and 120 Hz performance baseline | Platforms requiring 4 KiB CPU tables, layout compatibility, and fault isolation |

### 1.3 Driver and Memory Contract Rules

1. **Host page import and deduplication**: `NativeMetal` userspace `newBufferWithBytesNoCopy:` and `IOSurface` imports anchor refcounted import roots on CPU page boundaries; sub-page dirty writes across 16 KiB pages still follow `Adreno740` range cache-maintenance rules.
2. **Texture and linear stride alignment**: Moving the CPU granule to 16 KiB does not relax Adreno 740 hardware row-pitch constraints (`BGRA8 = 256 B`, `RGBA16F = 512 B` for linear textures; `16 B` reported for CoreImage / IconFoundation `IOSurface` alignment with 64 B shadow fallback when stride `< 64 B`).
3. **Atomic sub-page consistency**: Every `ArmSmmu4K` map, unmap, and permission update must update all four 4 KiB SMMU leaves backing a 16 KiB host page consistently, leaving no partial mappings or stale TLB entries.

---

## 2. SM8550 DPU 9.0 Display Pipeline Architecture

`sheng` drives its `3048 × 2032 @ 120 Hz` panel through SM8550 DPU 9.0 (Display Processing Unit 9.0), bridged to XNU and `WindowServer` (`MobileFramebuffer` / `NativeLegacyDisplay`) by `UniXNU/GopFramebuffer`.

### 2.1 Multi-Layer Hardware Composition

- DPU 9.0 exposes multiple Source Surface Processor Pipes (**SSPP**: ViG pipes for YUV and scaling, DMA pipes for RGB/cursor/flat layers), Layer Mixers (**LM**), Display Post-Processing (**DSPP**), and timing interfaces (**INTF / DSI**).
- Multi-layer hardware composition assigns wallpaper, application content, video overlays, system UI layers, and cursors to separate SSPPs blended in real time by the LM during scanout, avoiding full-screen `3048 × 2032` GPU recomposition on every frame.
- On the fullscreen direct-scanout path (`dpu-scanout=2`), display pipes fetch 8-bit `BGRA` surfaces (linear or single-plane compressed) directly. Half-float `RGBA16F` surfaces (EDR or VM render servers) cannot be fetched directly by the 8-bit pipe and convert via the GPU client (`fb-gpu=1`), or fall back to the CPU when no GPU client claims the surface (`fb-half=2` reads pre-encoded half-float values).

### 2.2 QSEED4 Hardware Scaling

- DPU 9.0 ViG pipes integrate **QSEED4** (Qualcomm Scaling and Enhancement Engine v4), a polyphase directional hardware scaler.
- Off-native-resolution surfaces (such as `1524 × 1016` fullscreen game scanout or 1080p/4K video layers) scale directly in the display pipe during scanout, saving a full-screen 3K GPU post-processing pass and its external DDR read/write bandwidth.

### 2.3 YUV and UBWC 4.0 Direct Scanout

- **Bi-planar YUV hardware fetch**: ViG SSPPs fetch `NV12` (8-bit 4:2:0) and `P010` (10-bit 4:2:0 HDR) video planes directly with hardware color-space conversion (CSC), eliminating intermediate GPU conversion into 3K `BGRA8`/`RGBA16F` buffers.
- **End-to-end UBWC 4.0 compression**: DPU 9.0 natively reads the exact **UBWC 4.0** tile format emitted by Adreno 740 (`ubwc_version = 4`, `highest_bank_bit = 16`, `ubwc_swizzle = 6`, `macrotile_mode = 1`).
  - Adreno 740 silicon measurements show 3K `BGRA8` linear `IOSurface` stores achieve only `2.78–4.22 GPix/s` versus `17.66–18.68 GPix/s` for Private/compressed layouts (`4.2×–6.7×` faster); 3K `RGBA16F` shows a `4.6×–7.1×` gap.
  - Keeping surfaces in UBWC 4.0 from Adreno 740 render output straight through DPU 9.0 scanout substantially cuts DDR traffic and SoC thermal load for sustained 3K 120 Hz desktop and gaming workloads.

### 2.4 Bidirectional GPU/DPU Synchronization

To guarantee tear-free presentation, prevent use-after-retire corruption, and minimize input-to-photon latency, the GPU (`Adreno740` / `NativeMetal`) and DPU 9.0 (`GopFramebuffer`) coordinate via bidirectional fences:

1. **Producer sync (GPU → DPU Acquire Fence)**:
   - Direct-display swaps snapshot the first valid GPU completion fence for each swap.
   - Busy or transient query failures retry at `200 µs` intervals; reaching `250 ms` logs a slow-wait record while holding the current frame on screen until the target completes or the display family cancels the swap (cancellation clears pending fence timers and snapshots immediately).
   - Entering a producer fence wait can emit a board GPU DCVS demand hint so GPU clocks do not drop prematurely on tight frames.
2. **Consumer sync (DPU → GPU Release / Retire Fence)**:
   - Hardware DPU 9.0 VBLANK and frame-latch confirmation (`CTL_FLUSH` completion) drive surface retirement.
   - Old BOs and `IOSurface` backing buffers are returned to GPU pools or unlocked for producer reuse only after the new frame is latched and the previous buffer is no longer being scanned out by any SSPP.

### 2.5 120 Hz Pacing Architecture

The `sheng` panel runs at fixed `120 Hz` (`8.333 ms` nominal period). `GopFramebuffer` anchors pacing directly to hardware VBLANK edges using two-stage latch scheduling and phased timed presents:

- **Two-stage latch schedule (`NativeLatchSchedule.h`)**:
  - **Stage 1 (coarse wake)**: Sleeps relative to the last hardware-confirmed VBLANK anchor (`vsyncPllAnchor`), waking `leadAbs` ahead of the next refresh edge to avoid continuous polling overhead.
  - **Stage 2 (fine poll)**: Polls briefly across the VBLANK window to confirm the true hardware refresh edge and lock `vsyncPllAnchor` (`AnchorLocked`). If Stage 1 overshoots VBLANK (`CoarseOvershoot`), `vsyncPllAnchor` resets to `0` for automatic single-frame self-healing.
- **Timed-present phase handling (`NativeTimedPresent.h`)**:
  - Separates ordinary next-vsync timestamps (`1 period + wake jitter <= P/16`) from explicit future presentation deadlines so 120 Hz animations are never trapped at 60 Hz (`16.67 ms`) by stale phase state.
- **End-to-end diagnostics**: Enabling `gpu-trace=1` records display arrival, `fence_start`, `surf_ready`, hardware `CTL_FLUSH` latch timestamps, and `P1E10001` shadow fence telemetry (including `>= 8 ms` missed-flip counts) in the kernel GPU ring for direct correlation with `NativeMetal` traces.

---

## 3. Related Documents

- Mainline `NativeMetal` architecture and hardware baseline: [README.md](README.md)
- `sheng` 120 FPS and ACK mechanism fusion roadmap: [SHENG_120FPS_ROADMAP.md](SHENG_120FPS_ROADMAP.md)
- `NativeMetal` progress tracker: [TODO_TRACKER.md](TODO_TRACKER.md)
- Shared kernel boot-args and environment variable reference: [../m2v/GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md)
