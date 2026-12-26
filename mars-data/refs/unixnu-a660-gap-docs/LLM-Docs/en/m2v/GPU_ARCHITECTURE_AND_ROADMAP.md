# `m2v + Turnip + Adreno740` Optimization Roadmap and Core Mechanisms

> **Language**: [简体中文](../../m2v/GPU_ARCHITECTURE_AND_ROADMAP.md) | English

> [!WARNING]
> **Deprecated / Legacy Reference (Not Recommended for New Ports)**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and archived for historical reference only. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all new ports and active development.

This document records the phased optimization methodology, gating rules, and 4 core system mechanisms resolved during this cycle on `sheng` (Adreno 740, `3048×2032 @ 120 Hz`, macOS 27.3 `26C5035r`) across `AdrenoMetal → metal2vulkan → Turnip/IR3 → Adreno740 → GopFramebuffer`.

## 1. Phased Optimization Roadmap and Gating Methodology

Development follows "observe to establish baseline → modify behavior only after meeting gate criteria → interleaved same-binary A/B toggles", with every behavioral optimization retaining a `=0` fallback boot-arg:

| Stage | Objective | Gate Evidence and Final Status |
| --- | --- | --- |
| P0 (M1) | Remove observation interference, establish a pure lightweight `phase1-obs=1` A/A baseline and cross-layer correlation (`OBS-5`) | A/A CV `0.00%–2.81%`; WindowServer `plain ∩ ONLY_STATIC_FEEDBACK` accounted for `70.70% / 71.09%` of deduplicated in-window GPU time, triggering P1-B1 |
| P1-B1 (M2) | Replace static feedback bits with `VK_EXT_attachment_feedback_loop_dynamic_state` and add Turnip `tu_renderpass_begin` state reset | Static feedback dropped from `92.6%` to `0%`, unlocking multi-draw GMEM for the first time; `window_drag` P95 dropped `29.6%` |
| P1 Observation (M3) | Land `OBS-3` (Method 19 submit access manifest), `INV-IM`, and `OBS-SH` 3-path cold-start sampling | `RangeHeight4Pad` accounted for `100%` of `ImageMemory` (triggering `OPT-C`); all 3 cold-start paths stayed `<50 ms` on the main thread with `color_writes != 0xf` at `0/145` (`OPT-P2` deferred) |
| P2 (M4) | Advance single-variable `OPT-A1`, `OPT-PF`, `OPT-C`, `OPT-FE`, C2 fix, `OPT-FB-INPASS`, CPU recording optimizations, and 3-stage direct-scanout pipeline | `ImageMemory` and `RenderReach` hit zero, kernel `publish` dropped to `0.013–0.019 ms/sub`, 3K scenes reached `119.44–119.66 fps` |
| Phase 2 (M5–M8) | System Settings icons, 8 GiB physical/Wired memory governance, app rendering (Flutter/Safari/Chrome/Krita/PCQQ), and dynamic wallpaper fix | `hw.memsize` raised to `7.198 GiB`, system Wired lowered to `1.72–2.39 GiB` (`0` swap), Chrome TestUFO direct scanout reached `118.01 fps` |
| P3 (M9) | `R2-1` read-only shared status page, `R3-1` 2-stage PLL `latchTimer`, M6.5 compact descriptor pool, and 7-repo upstream merge | `GetStatus` traps reduced by `99.94%`; all 7 upstream PRs merged |

## 2. C2 `CAMetalLayer` / `CAImageQueue` 3-Frame Stall Root Cause and Fix

### 2.1 Root-Cause Chain

1. In `IOMobileFramebufferLegacy`, offsets `+0x108` (`kLegacySwapInfoTime`) and `+0x110` are written only by `note_vbl_ISR()`, never by `swap_notify_dispatch_gated()`.
2. `NativeLegacyDisplay::collectCompletionReports()` previously copied `this + 0x108` directly into `SwapInfo::words[0]`, causing every swap reported to `SkyLight` to carry `presented_host_time = 0`.
3. When `SkyLight` passed `presented_time = 0.0` into `CARenderPresentRelease()`, `CA::Render::ImageQueue::did_display()` evaluated `CAHostTimeWithTime(0.0) == 0` and skipped to the next slot without transitioning the slot state from `0x11111111` to reclaimable `0x33333333`.
4. `CAMetalLayer` creates a `CAImageQueue` with capacity `6` and `3` reserved slots. After displaying 3 frames, free slots were exhausted, `CAImageQueueInsertImage_` failed continuously, and clients fell into a single-drawable drop loop.

### 2.2 Key Fixes

- **Display side (`GopFramebuffer`, disable via `legacy-swap-time=0`)**: Added `pendingSwapTime`, recording `mach_absolute_time()` only at the true completion point and writing it to `SwapInfo::words[0]`. Both the 50 ms timeout (`pending == true`) and `early == 1` GPU-copy early-retire paths continue reporting `0` to avoid forging presentation timestamps. Offset `this + 0x108` is left untouched so it stays consistent with VBL ISR field `+0x110`.
- **Metal frontend (`AdrenoMetal`, disable via `m2v-surface-use-cmdbuf=0`)**: Tightened the render-server IOSurface use-count lifetime from texture object lifetime to in-flight command buffer lifetime, removing reuse stalls.

## 3. `GopFramebuffer` 3-Stage Direct-Scanout Pipeline and Front-Buffer Invariant

### 3.1 Prohibiting Early Retire on the Direct-Scanout Path

On the GPU-copy path, the DPU scans a private boot framebuffer, making early swap retirement safe. Under direct scanout (`dpu-scanout=2`), however, DPU `VIG0/1` reads the currently displayed page `A` directly until the next page `B`'s `CTL_FLUSH` latches at the next VSYNC. QuartzCore reclaims page `A` immediately upon receiving `swap_wait(N+1)` completion. Calling `retireSwap()` before `CTL_FLUSH` clears causes two failures:

- The producer overwrites the front buffer still being scanned by the DPU, producing tearing or corruption.
- `collectCompletionReports()` reports a timestamp before latch, corrupting `CADisplayTimer` phase (or sending `0` re-triggers the C2 slot leak).

### 3.2 3-Stage Parallel Pipeline and Concurrency Safety

- **State split**: On `IOWorkLoop`, track `shownSlot` (actively scanned, page `A`), `pendingSlot` / `latchRequest` (programmed into `VIG0/1` waiting on `CTL_FLUSH`, page `B`), and `stagedSlot` / `stagedRequest` (pre-mapped via `firstUntaken()` and pre-waiting on `Adreno740` fence IRQ, page `C`). `kDpuSlots = 4` holds 3 active slots plus 1 free slot to avoid SMMU eviction.
- **Switch on latch**: Once `latchTick()` observes `CTL_FLUSH == 0`, it calls `retireThrough()` at the true latch timestamp, confirms via `NativeScanReturn` that page `A` has left the DPU, and flips the ready `stagedSlot` in the same workloop turn.
- **CDC snapshot concurrency safety**: `NativeSnapshotPin` pins the target slot during VRAM reads and defers reclamation; `gSnapshotLock` is initialized via atomic CAS and held during `native_legacy_direct_snapshot()` lookup and `stop()` clearing of `gDirectDisplay`, preserving the acyclic lock order `gSnapshotLock -> IOWorkLoop`.

## 4. Sandboxed Hardware Metal (`3D-0`) and ARM64 Cache Coherency (`P0-B1`)

### 4.1 `3D-0`: Sandboxed Processes Failing to Load GPU Bundles

`IOGPU` calls `gpu_bundle_find_trusted` to validate `/Library/GPUBundles` and `/System/Library/Extensions`, invoking `Sandbox.kext::_match_rootless`. When `/Library/GPUBundles` is mounted onto `/System/Library/Extensions` via `bindfs`, `bindfs` leaves `mp->mnt_devvp == NULLVP`, causing `vfs_devvp()` to return `NULLVP` and `backing_rdev = NODEV`. `_rootless_protect_device(-1)` then immediately returns `*protected = 0`, rejecting the bundle before checking `SF_RESTRICTED` or `com.apple.rootless`.

**Fix** (without weakening Seatbelt or mutating `bindfs`'s `mp->mnt_devvp`, which would cause double-close on unmount):

- Added boot-mount flag `BINDM_INHERIT_DEVVP (0x40000000ULL)` in `bsd/miscfs/bindfs/bindfs.h`, enabled only under `gpu-bundle-system=1`.
- Added `bindfs_boot_lower_devvp(mount_t mp)` in `bind_vfsops.c`, safely fetching the lower mount's `mnt_devvp` under `mount_lock(mp)` with `vnode_get()`, invoked from `vfs_devvp()`.

### 4.2 `P0-B1` and `OverSeedState` Cache Coherency

- **Kernel skipping redundant `dc cvac` (`gpu-impw-seed-skip`)**: Turnip attaches per-imported-surface CPU tags to the Method 19 submit manifest. The kernel flushes cache lines only for ranges written on the CPU, skipping `23.45–31.5 GiB` of redundant cache maintenance per regression run.
- **Cross-process GPU write synchronization (`OverSeedState`)**: Cross-process GPU writes to the same IOSurface do not increment `IOSurfaceGetSeed()`. Every imported texture taking the `Form::Copied` (`Over`) path (including read-only imports) must match both `IOSurfaceGetSeed()` and a non-zero `gpu_gen` from `Adreno740` `SurfaceGenTable`. `OverSeedState` uses a single `Mutex` and commits new watermarks strictly after all `vkQueueSubmit2` calls succeed; when partially overlapping physical subrange imports exist, `SurfaceGenTable` triggers conservative full invalidation.

## 5. System-Wide 120 Hz Unlock and 60 Hz Cap Troubleshooting

| Layer / App | Capped at 60 Hz by Default | Root Cause and Unlock Method |
| --- | --- | --- |
| `GopFramebuffer` / `WindowServer` / `QuartzCore` | No | Boot-args enable `vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1`; `TimingElements` advertises `120 << 16` and a `791.09 MHz` pixel clock (note: synthetic EDID 1.4 base DTD's 16-bit pixel clock cap truncates at `99.41 Hz`, but `CoreDisplay` prefers `TimingElements` on the IOMFB path, so 120 Hz is unaffected) |
| `AppKit` / `Metal` / `CADisplayLink` / `Flutter` | No | Follows fixed 120 Hz; ensure Low Power Mode is off (`pmset -g \| grep lowpowermode` outputs `0`) |
| `Safari` (`com.apple.Safari`) | Yes | WebKit feature `PreferPageRenderingUpdatesNear60FPSEnabled` is on by default; writing only the experimental toggle without `SafariVersionForExperimentalFeatures` causes Safari to wipe all `WebKitExperimental*` keys on launch. Write both version and toggle into the sandbox container plist and restart `cfprefsd` |
| Non-Safari `WKWebView` apps | Yes | Ignores global `defaults write -g`; can only be disabled by the host app via private `WKPreferences` APIs |
| `Chrome` / `Chromium` / `Electron` | Power-policy dependent | Disable Chrome Energy Saver on battery (`chrome://settings/performance`), and pass `--enable-features=CADisplayLinkInGpu` if needed |

Safari 120 Hz unlock commands:

```sh
SAFARI_DIR="$HOME/Library/Containers/com.apple.Safari/Data/Library/Preferences"
SAFARI_PLIST="$SAFARI_DIR/com.apple.Safari.plist"
SAFARI_INFO="/System/Volumes/Preboot/Cryptexes/App/System/Applications/Safari.app/Contents/Info.plist"
[ -f "$SAFARI_INFO" ] || SAFARI_INFO="/Applications/Safari.app/Contents/Info.plist"
SAFARI_VER=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$SAFARI_INFO")

mkdir -p "$SAFARI_DIR"
defaults write "$SAFARI_PLIST" SafariVersionForExperimentalFeatures -string "$SAFARI_VER"
defaults write "$SAFARI_PLIST" WebKitExperimentalPreferPageRenderingUpdatesNear60FPSEnabled -bool false
killall cfprefsd 2>/dev/null || true
```

## 6. Historical Next Stage: `m2v` High-ROI Incremental Hot-Path Native Migration (N0–N4)

Without touching the standalone `NativeAdrenoMetalV2` repository, the archived next stage on the legacy `m2v` track followed a "cold/hot split + selective native replacement of highest-ROI hot paths" model rather than a full runtime rewrite (now superseded by mainline `NativeMetal`):

- **N0**: Collect per-CB correlated traces and wired-memory peak attribution; freeze POD batch schema and `MetalPipelineLayout` / `tu_darwin_metal_*` contracts.
- **N1 (First Strike)**: Frontend POD command batching + batched FFI (`nmb_render_encode_batch`) + semantically sound binding deduplication (`m2v-cmd-batch=0/1`).
- **N2**: Intra-batch dependency-safe pass fusion and qualified large-area GMEM evaluation (including hardware bounds verification for `no_linear_height4_pad`).
- **N3 (Parallelizable)**: Bucketed BO reuse, stable GPU VA, and pressure-aware eviction in `tu_knl_darwin.cc` + `Adreno740`; separate per-frame trace investigation for `[mfb e1]` presentation sync.
- **N4**: Co-located native 2D compositing executor inside Turnip Darwin emitting direct A740 PM4, sharing `tu_bo`, unified submission arbiter, and Method 19, with whole-CB/whole-pass fallback to `m2v`.

See [NATIVE_HOTPATH_ROADMAP.md](NATIVE_HOTPATH_ROADMAP.md) for baseline telemetry, metric caveats, the 5 engineering contracts, exact file targets, and milestone gates, and [TODO_TRACKER.md](TODO_TRACKER.md) for progress tracking.
