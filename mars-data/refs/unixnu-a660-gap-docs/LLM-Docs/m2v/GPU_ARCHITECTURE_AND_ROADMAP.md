# `m2v + Turnip + Adreno740` 优化路线与核心机制

> **Language**: 简体中文 | [English](../en/m2v/GPU_ARCHITECTURE_AND_ROADMAP.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

本文档记录 `sheng`（Adreno 740，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）上 `AdrenoMetal → metal2vulkan → Turnip/IR3 → Adreno740 → GopFramebuffer` 路径的分阶段优化方法、门禁原则，以及本周期解决的 4 项核心系统机制。

## 1. 分阶段优化路线与门禁方法

开发按「先观测建基线 → 达门禁才改行为 → 同二进制开关交错 A/B」推进，每个行为优化均保留 `=0` 回退参数：

| 阶段 | 目标 | 门禁依据与最终状态 |
| --- | --- | --- |
| P0（M1） | 清理观测干扰，建立纯轻量 `phase1-obs=1` A/A 基线与跨层关联（`OBS-5`） | A/A 变异系数 `0.00%–2.81%`；WindowServer `plain ∩ ONLY_STATIC_FEEDBACK` 占窗内去重叠 GPU 时间 `70.70% / 71.09%`，触发 P1-B1 |
| P1-B1（M2） | 用 `VK_EXT_attachment_feedback_loop_dynamic_state` 替换静态 feedback 位，并补齐 Turnip `tu_renderpass_begin` 重置 | 静态 feedback 从 `92.6%` 降至 `0%`，首次解锁多 draw GMEM，`window_drag` P95 下降 `29.6%` |
| P1 观测（M3） | 落地 `OBS-3`（Method 19 提交访问清单）、`INV-IM` 与 `OBS-SH` 3 路径冷启动采样 | `RangeHeight4Pad` 占 `ImageMemory` `100%`（触发 `OPT-C`）；3 条冷启动路径主线程均 `<50 ms` 且 `color_writes != 0xf` 为 `0/145`（`OPT-P2` 暂缓） |
| P2（M4） | 单变量推进 `OPT-A1`、`OPT-PF`、`OPT-C`、`OPT-FE`、C2 修复、`OPT-FB-INPASS`、CPU 录制优化与 3 级直扫流水线 | `ImageMemory` 与 `RenderReach` 归零，内核 `publish` 降至 `0.013–0.019 ms/sub`，3K 场景达 `119.44–119.66 fps` |
| 阶段二（M5–M8） | 系统设置图标、8 GiB 物理/Wired 内存治理、应用渲染（Flutter/Safari/Chrome/Krita/PCQQ）与动态壁纸修复 | `hw.memsize` 升至 `7.198 GiB`，系统 Wired 降至 `1.72–2.39 GiB`（`0` swap），Chrome TestUFO 直扫 `118.01 fps` |
| P3（M9） | `R2-1` 只读共享状态页、`R3-1` 2 级 PLL `latchTimer`、M6.5 紧凑 descriptor pool 与 7 仓上游合并 | `GetStatus` 陷入减少 `99.94%`，全部 7 仓 PR 已合并 |

## 2. C2 `CAMetalLayer` / `CAImageQueue` 三帧卡死根因与修复

### 2.1 根因链路

1. `IOMobileFramebufferLegacy` 中偏移 `+0x108`（`kLegacySwapInfoTime`）与 `+0x110` 仅由 `note_vbl_ISR()` 写入，`swap_notify_dispatch_gated()` 不写入该字段。
2. `NativeLegacyDisplay::collectCompletionReports()` 原先直接复制 `this + 0x108` 到 `SwapInfo::words[0]`，导致每次 swap 上报给 `SkyLight` 的 `presented_host_time` 恒为 `0`。
3. `SkyLight` 将 `presented_time = 0.0` 传入 `CARenderPresentRelease()` 后，`CA::Render::ImageQueue::did_display()` 计算 `CAHostTimeWithTime(0.0) == 0`，直接跳到下一个槽位，未将槽位状态从 `0x11111111` 迁移至可回收态 `0x33333333`。
4. `CAMetalLayer` 创建的 `CAImageQueue` 容量为 `6`、保留槽位为 `3`。显示 3 帧后剩余空闲槽位不足，`CAImageQueueInsertImage_` 持续失败，客户端进入单 drawable 丢帧循环。

### 2.2 修复要点

- **显示侧（`GopFramebuffer`，`legacy-swap-time=0` 可关闭）**：新增 `pendingSwapTime`，仅在真实完成点记录 `mach_absolute_time()` 并写入 `SwapInfo::words[0]`；50 ms 超时（`pending == true`）与 `early == 1` GPU 拷贝提前退休路径继续传 `0`，避免伪造呈现时间戳。同时不改写 `this + 0x108`，保持与 VBL ISR 字段 `+0x110` 一致。
- **Metal 前端（`AdrenoMetal`，`m2v-surface-use-cmdbuf=0` 可关闭）**：将 render-server 的 IOSurface 使用计数生命周期从纹理对象生命周期收紧至在途 command buffer 生命周期，解除复用阻塞。

## 3. `GopFramebuffer` 3 级直扫流水线与前缓冲不变量

### 3.1 禁止在直扫路径提前退休

在 GPU 拷贝路径下，DPU 扫描私有引导帧缓冲，因此提前退休 swap 安全。但在直扫模式（`dpu-scanout=2`）下，DPU `VIG0/1` 直接读取当前显示页 `A`，直到下一页 `B` 的 `CTL_FLUSH` 在下次 VSYNC 锁存。QuartzCore 会在收到 `swap_wait(N+1)` 完成通知时立即回收页 `A`。如果在 `CTL_FLUSH` 清零前调用 `retireSwap()`，会引发两类故障：

- 生产者覆写 DPU 正在扫描的前缓冲，导致画面撕裂或花屏。
- `collectCompletionReports()` 在锁存前上报时间戳，破坏 `CADisplayTimer` 相位，传 `0` 则重新触发 C2 槽位泄漏。

### 3.2 3 级并行流水线与并发安全

- **状态拆分**：在 `IOWorkLoop` 上维护 `shownSlot`（正在扫描，页 `A`）、`pendingSlot` / `latchRequest`（已写入 `VIG0/1` 等待 `CTL_FLUSH`，页 `B`）和 `stagedSlot` / `stagedRequest`（通过 `firstUntaken()` 预映射、预等待 `Adreno740` fence IRQ，页 `C`）。`kDpuSlots = 4` 可同时容纳 3 个活跃槽位与 1 个空闲槽位，避免 SMMU 驱逐。
- **锁存即切换**：`latchTick()` 检测到 `CTL_FLUSH == 0` 后，按真实锁存时刻调用 `retireThrough()` 并由 `NativeScanReturn` 确认页 `A` 已脱离 DPU，随后在同一 workloop 回合立即翻转已就绪的 `stagedSlot`。
- **CDC 快照并发安全**：`NativeSnapshotPin` 在读显存期间固定目标槽位并推迟回收；`gSnapshotLock` 采用原子 CAS 初始化，在 `native_legacy_direct_snapshot()` 查找与 `stop()` 清空 `gDirectDisplay` 期间加锁，保持 `gSnapshotLock -> IOWorkLoop` 无环锁序。

## 4. 沙盒硬件 Metal（`3D-0`）与 ARM64 缓存一致性（`P0-B1`）

### 4.1 `3D-0`：沙盒进程加载 GPU Bundle 失败

`IOGPU` 通过 `gpu_bundle_find_trusted` 检查 `/Library/GPUBundles` 与 `/System/Library/Extensions`，并调用 `Sandbox.kext::_match_rootless`。当 `/Library/GPUBundles` 通过 `bindfs` 挂载至 `/System/Library/Extensions` 时，`bindfs` 的 `mp->mnt_devvp` 为 `NULLVP`，导致 `vfs_devvp()` 返回 `NULLVP`、`backing_rdev = NODEV`，`_rootless_protect_device(-1)` 直接返回 `*protected = 0`，在检查 `SF_RESTRICTED` 与 `com.apple.rootless` 前即判定不可信。

**修复方式**（不削弱 Seatbelt，也不直接写 `bindfs` 的 `mp->mnt_devvp` 避免卸载双重关闭）：

- 在 `bsd/miscfs/bindfs/bindfs.h` 增加启动挂载标志 `BINDM_INHERIT_DEVVP (0x40000000ULL)`，仅对 `gpu-bundle-system=1` 启用。
- 在 `bind_vfsops.c` 提供 `bindfs_boot_lower_devvp(mount_t mp)`，在 `mount_lock(mp)` 下安全获取底层挂载的 `mnt_devvp` 并 `vnode_get()`，由 `vfs_devvp()` 调用。

### 4.2 `P0-B1` 与 `OverSeedState` 缓存一致性

- **内核跳过冗余 `dc cvac`（`gpu-impw-seed-skip`）**：Turnip 在 Method 19 提交清单中附带每个导入表面的 CPU tag，内核仅在 CPU 侧发生过写操作时执行对应范围的缓存刷写，单轮回归跳过 `23.45–31.5 GiB` 冗余维护。
- **跨进程 GPU 写同步（`OverSeedState`）**：跨进程 GPU 写入同一 IOSurface 不会递增 `IOSurfaceGetSeed()`。因此所有走 `Form::Copied`（`Over`）路径的导入纹理（含只读导入）均须同时核对 `IOSurfaceGetSeed()` 与 `Adreno740` `SurfaceGenTable` 返回的非零 `gpu_gen`。`OverSeedState` 内部使用单 `Mutex` 保护，且仅在所有 `vkQueueSubmit2` 返回成功后提交新水印；若存在部分物理子区间重叠导入，`SurfaceGenTable` 触发保守全失效。

## 5. 系统 120 Hz 解锁与 60 Hz 限帧排查

| 层级 / 应用 | 默认是否限 60 Hz | 根因与解锁方法 |
| --- | --- | --- |
| `GopFramebuffer` / `WindowServer` / `QuartzCore` | 否 | 启动参数启用 `vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1`；`TimingElements` 发布 `120 << 16` 与 `791.09 MHz` 像素时钟（注：合成 EDID 1.4 基础 DTD 的 16-bit 像素时钟上限截断在 `99.41 Hz`，`CoreDisplay` 在 IOMFB 路径优先使用 `TimingElements`，不影响 120 Hz） |
| `AppKit` / `Metal` / `CADisplayLink` / `Flutter` | 否 | 跟随固定 120 Hz；确认低电量模式关闭（`pmset -g \| grep lowpowermode` 为 `0`） |
| `Safari`（`com.apple.Safari`） | 是 | WebKit 特性 `PreferPageRenderingUpdatesNear60FPSEnabled` 默认开启；若只写实验开关不写 `SafariVersionForExperimentalFeatures`，Safari 启动时会清空全部 `WebKitExperimental*` 键。需向沙盒容器 plist 同时写入版本号与开关并刷新 `cfprefsd` |
| 非 Safari `WKWebView` 应用 | 是 | 不读取全局 `defaults write -g`，仅能由宿主应用通过 `WKPreferences` 私有 API 关闭 |
| `Chrome` / `Chromium` / `Electron` | 视电源策略 | 电池模式下关闭 Chrome 省电模式（`chrome://settings/performance`），必要时加 `--enable-features=CADisplayLinkInGpu` |

Safari 120 Hz 解锁命令：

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

## 6. 下一阶段：`m2v` 链路高 ROI 渐进原生化（N0–N4）

在保持 `NativeAdrenoMetalV2` 独立演进的前提下，历史 `m2v` 路线原规划按「冷热分离 + 渐进替换最高 ROI 热路径」推进（现已被主线 `NativeMetal` 取代），不重写整套运行时：

- **N0**：补齐每 CB 关联 trace 与 Wired 峰值拆解，冻结 POD 批格式与 `MetalPipelineLayout` / `tu_darwin_metal_*` 契约。
- **N1（第一刀）**：前端 POD 批量命令流 + 批量跨 FFI（`nmb_render_encode_batch`）+ 语义等价绑定去重（开关 `m2v-cmd-batch=0/1`）。
- **N2**：基于批量命令的相邻安全 Pass 融合与合格大面积 Pass GMEM 评估（含 `no_linear_height4_pad` 硬件边界验证）。
- **N3（可并行）**：`tu_knl_darwin.cc` + `Adreno740` 分桶 BO 复用、稳定 GPU VA 与压力回收；`[mfb e1]` 呈现同步独立按帧排查。
- **N4**：在 Turnip Darwin 库内共置原生 2D 合成执行器直出 A740 PM4，共用 `tu_bo`/统一提交仲裁器/Method 19，未覆盖特性整 CB/整 pass 回退 `m2v`。

完整基线数据、口径校正、五项工程契约、精确代码落点与各里程碑验收门禁见 [NATIVE_HOTPATH_ROADMAP.md](NATIVE_HOTPATH_ROADMAP.md)，进度跟踪见 [TODO_TRACKER.md](TODO_TRACKER.md)。
