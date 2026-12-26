# `sheng` GPU 开发、审查与排障指南

> **Language**: 简体中文 | [English](../en/m2v/GPU_DEVELOPMENT_GUIDE.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

本文档面向 `sheng`（Xiaomi Pad 6S Pro，SM8550-AB，Adreno 740 `FD740`，8 GiB LPDDR5X，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）的图形与显示栈开发，覆盖 `AdrenoMetal → metal2vulkan → Turnip/IR3 → Adreno740 → GopFramebuffer` 路径的性能分析、二次源码审查重点、构建验证和常见故障定位。

## 1. 上游基线

当前开发基于以下已合并上游提交：

| 仓库 | 上游 PR | 合并提交 |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

## 2. 性能分析与内存优化原则

### 2.1 以显示端出帧作为主指标

- 面板 VSync 周期为 `8.33 ms`（120 Hz），SM8550-AB GPU 最高安全工作频率为 `680 MHz`（`gpu-dcvs-min=8`）。
- 帧率以 `GopFramebuffer` 的 `P1DISP01` / `[direct obs]` 显示端确认记录为准，同时统计完整窗口 FPS、P50/P95/P99、重复帧占比和 `[mfb lag] bin0`。网页或客户端自行统计的帧率仅作辅助对照。
- 优化前先做 CPU 与 GPU 独占耗时分段（如 `m2v-cpu-prof=1` 与 `c_mtl` 统计）。在多窗口和半透明模糊场景中，WindowServer 重帧 CPU 耗时可达 GPU `fence_wait` 的 `2–5×`，其中 `NativeAdrenoMetal` 占 `11.8%–12.3%`，`m2v + Turnip` 占 `1.41–2.39 ms`，其余位于 `QuartzCore` 与 `SkyLight`。

### 2.2 8 GiB 统一内存平台内存治理

- **引导层回收（M6.0）**：`uefi-sheng` 回收 `0xA8000000+256 MiB` 内空闲页，`DarwinBoot` 将 `DARWIN_INPUT_PAYLOAD_DISK` 移出低窗口，`sysctl hw.memsize` 从 `7.02 GiB` 提升至 `7.198 GiB`。
- **运行时与驱动回收（M6.2–M6.4）**：启用 `m2v-lazy-staging=1`、`m2v-trim-reserves=1` 与 `tu-bo-cache-trim=1`，限制 Turnip 对 `>4 MiB` BO 重复缓存并回收空闲池，全系统 Wired 内存从 `4.11 GiB` 降至 `1.72–2.39 GiB`（`0` swap）。
- **单进程固定开销收紧（M6.5，patch `0014`）**：将 `metal2vulkan` bindless descriptor 数组缩减为 `TEXTURES=16,384`、`LEVEL_ELEMENTS=4,096`、`SAMPLERS=2,000`、`SAMPLER_VARIANTS=2,000`（同步升级 `SEMANTICS_VERSION` 至 `2303`），并将 `ALLOCATION_LEN` / `REGION_LEN` 降至 `4 MiB`、`reserve_low_water_bytes` 降至 `1 MiB`。单进程 descriptor pool 理论占用从约 `28 MiB` 降至约 `6 MiB`，实机收益待合并后整包构建验证。

<a id="sheng-boot-memory"></a>

#### sheng 启动内存回收（2026-12-01）

在 macOS 27.3（26C5035r）的同一次启动中，开机和两小时着色器测试结束时，`sysctl -n hw.memsize` 均为 **7,852,572,672 字节（7.313 GiB）**。另有早期实机观察称活动监视器「内存 → 物理内存」曾显示 **8 GB**，对应启动包和原始读数已无法核对。

以 8192 MiB 板载容量计，恢复环境设备树的 `/memory/reg` 列出 7888.625 MiB，其中约 254.06 MiB 与已启用的固定保留区重叠。对照 macOS 启动时接管的低地址区间，尚有约 145.74 MiB 需要逐段核对。

| 优先级 | 区域 | 候选容量 | 接管前的检查 |
|---|---|---:|---|
| 1 | UEFI 旧内核预留区，两段 | 74.54 MiB | 当轮 initrd 位于两段之外。读取 DarwinBoot 的 `darwinboot-loader-inputs`，核对启动镜像和 initrd 的实际范围及移交状态。 |
| 2 | UEFI DXE 堆 | 56.10 MiB | 对照 EFI 最终内存图，排除运行时服务、设备及启动载荷仍在引用的页。 |

若两类候选页均可释放，最多可增加 **130.64 MiB**，对应这一基线约 **7.441 GiB**。估算已排除 15 MiB 固件转储区以及运行时数据、ADSP 缓冲和不足一页的余量。

逐段用相同配置做临时启动对照。记录 XNU 新增接管页数和页大小，核对其乘积与 `hw.memsize` 增量，再记录活动监视器「物理内存」与睡眠唤醒结果。Wired 占用单独计量。

### 2.3 观测校验与反证

- **环形缓冲回卷校验**：读取 `phase1.ws.corr.bin` 等定长环形日志时，必须与场景起止时间戳对齐；超过环形容量时，在场景结束点导出边界快照。
- **稀疏采样几何校验**：`GopFramebuffer::sampleSurfaceDigest()` 使用固定 24 点 FNV-1a 摘要。被测动画区域未覆盖采样点时会产生假重复帧，需对照像素坐标与 `[direct obs]` 实际翻转间隔核实。
- **CDC 串口抓取时序**：USB CDC 读取全屏显存约需 `25 ms`，须置于计时窗口之外执行，避免影响帧率统计；高速运动画面出现水平扫描带属正常读取时序，出现黑色斜切带或撕裂则检查 `NativeSnapshotPin` 与 `gSnapshotLock`。

## 3. 二次源码审查重点

涉及 GPU、内核、驱动、运行时与跨进程 ABI 的改动，合并前需执行独立二次源码审查，重点核查并发、内存序、ARM64 缓存一致性、生命周期、refcount 与 wire ABI。以下为本周期在审查中拦截并修复的 10 类缺陷：

| 类别 | 触发位置 | 问题与后果 | 处理方式 |
| --- | --- | --- | --- |
| 寄存器名核对 | PM4 `.rd` 校验脚本 | 沿用 A6xx `SP_*_OBJ_START` 导致 A740 着色器 VA 解析数为 0 | 改用 A740 `SP_*_BASE`（解出 204 个 VA） |
| 观测窗对齐 | `phase1.ws.corr.bin`（4,096 槽） | 长跑结束时缓冲已回卷至空闲桌面时段，无法代表拖动场景占比 | 在场景结束边界保存快照后再算门禁交集 |
| 错误路径状态失步 | `metal2vulkan-runtime/src/render_encoder.rs` | `feedback_loop_needed()` 在 `write_ring?` 前更新缓存；DGC 后未清空状态；改动公开结构体 `Features`/`Capabilities` | 移至 `write_ring?` 后更新；DGC 后置 `None`；保持公开结构体不变 |
| 前缓冲扫描保护 | `GopFramebuffer/NativeLegacyDisplay.cpp` | 在 `directOn` 直接提前调用 `retireSwap()` 会允许生产者覆写正在扫描的前缓冲 | 改为 3 级直出流水线配合 `NativeScanReturn` 分离扫描与回收 |
| 跨进程 GPU 写同步 | `AdrenoMetal` `0009`/`0010` (`texture.rs`) | `OverSeedState::check_uploaded` 对 `read_only_imported` 跳过 `SurfaceGenTable`，跨进程 GPU 写不更新 `IOSurfaceGetSeed()` 导致定格第一帧 | 移除 `read_only_imported` 旁路，统一要求 `seed` 与非零 `gpu_gen` 同时匹配（`AdrenoMetal@5d9d948`） |
| 提交前发布与原子撕裂 | `AdrenoMetal` `submit.rs`、`texture.rs` | 在 `vkQueueSubmit2` 前标记已上传，且 `uploaded_seed` / `uploaded_gpu_gen` 分离存储导致并发读取撕裂 | 合并为单 `Mutex<OverSeedInner>`，严格在 `vkQueueSubmit2` 成功后提交（`AdrenoMetal@5d9d948`） |
| IOKit wire ABI 步长 | `Adreno740/NativeAdrenoABI.h`、`tu_knl_darwin.cc` | Method 19 保持 `4,080 B` 大小但将数组步长由 `60×16 B` 改为 `40×24 B`，跨版本调用会静默错位 | 通过 `NativeAdrenoManifestFlagHasCpuTags` 显式区分 16 B / 24 B 布局并校验能力位（`Adreno740@4e2f2b4`） |
| 物理子区间别名 | `Adreno740/NativeAdrenoSubmit.cpp` | `SurfaceGenTable` 仅匹配 `{first_pa, mid_pa, last_pa}`，可能漏检部分物理子区间导入写入 | 增加 `byte_len` 比对，并在存在部分重叠导入时触发保守全失效（`Adreno740@4e2f2b4`） |
| 卸载路径无锁竞态 | `GopFramebuffer/NativeLegacyDisplay.cpp` | `native_legacy_direct_snapshot()` 无锁读取 `gDirectDisplay` 与 `stop()`/`free()` 存在并发 UAF 风险 | 使用原子 CAS 初始化 `gSnapshotLock`，在 `stop()` 进入 `revoke` 前加锁清空 `gDirectDisplay`，保持 `gSnapshotLock -> IOWorkLoop` 无环锁序（`GopFramebuffer@2b9c953`） |
| iOS SDK 可用性 | `AdrenoMetal/NativeBridgeMetalFrontend.mm` | `MTLBarrierScopeRenderTargets` 标记为 `API_UNAVAILABLE(ios)`，导致 iOS SDK 编译失败 | 使用 `static constexpr MTLBarrierScope kRenderTargetsScope = static_cast<MTLBarrierScope>(1u << 2)`（`AdrenoMetal@8ae847d`） |

## 4. 构建、跨平台检查与多仓发布操作

### 4.1 必做编译与单测检查

1. **Bridge 与补丁检查**：
   ```sh
   python3 scripts/build-adreno-metal-bridge.py --target macos27 --check-only
   ```
2. **Rust 运行时单测**：在 `metal2vulkan-runtime` 目录运行 `cargo test --lib`，确认内存池、staging 与 reserve 回收用例通过。
3. **三 SDK ObjC++ 编译检查**：修改 `NativeBridgeMetalFrontend.mm` 后，使用 `-Wall -Wextra -Werror` 分别检查 macOS x86_64、macOS arm64 和 iOS arm64 三个 SDK。
4. **主机单测**：
   - 运行 `dawn_metal_selectors_host`、`m48_wave1_host` 和 `surface_use_cmdbuf_host`（`surface_use_cmdbuf_host` 校验进程名为 `WindowServer`，编译输出文件名需设为 `WindowServer`）。
   - ObjC block 捕获 `std::atomic<T>` 会因拷贝构造被禁用而失败，改捕获原始指针。
   - 运行 `DarwinBoot/Test/test-loader-inputs.py` 时使用 Apple `/usr/bin/clang`。
   - 修改 `UniXNU-sheng` 涉及 `porting.toml` 领域时，先运行 `scripts/porting-record.py check` 验证。

### 4.2 多仓合并顺序

1. 先合并底层组件与引导仓：`AdrenoMetal`、`Adreno740`、`GopFramebuffer`、`DarwinBoot`、`uefi-sheng`。
2. 合并设备仓 `UniXNU-sheng`（确认 `porting-record` CI 通过）。
3. 更新主仓 `UniXNU` 的 4 个驱动 gitlink、`components.toml` 与 `devices.toml` 至已合并的 `origin/main` 提交，再合并主仓 PR。

### 4.3 真机验证安全边界

- **禁止刷写 UFS**：`sheng` 全程仅使用 RAM `fastboot boot` 与只读 TWRP `dd` 拉取日志，禁止执行 `fastboot flash` 或擦写 UFS 分区。
- **同二进制 A/B 验证**：所有默认开启的新特性均保留 `=0` 回退启动参数，验证时使用同一镜像切换参数做对照。
- **测试前后清场**：启动自动化测试前清理历史窗口与 `Saved Application State`，避免 `data-persist=2` 跨重启残留影响帧率。

## 5. 常见故障快速定位

| 现象 | 根因 | 核查证据 | 对应修复 |
| --- | --- | --- | --- |
| `CAMetalLayer` 应用运行 3–6 帧后卡死 | `GopFramebuffer` 未写 `kLegacySwapInfoTime (0x108)`，且 `surface_use` 生命周期错配 | `[mfb c2]` 的 `sfi`/`sm`/`dsi`/`presented_time_nonzero` | `GopFramebuffer` FrameInfo + `m2v-surface-use-cmdbuf=1` |
| Safari 或沙盒进程无 GPU 加速或报 `VK_ERROR_OUT_OF_DEVICE_MEMORY` | `bindfs` 缺 `vfs_devvp` 触发 Seatbelt 拒绝；Mesa `os_misc.c` 在 Apple 上走 `sysconf` 误报内存 | Sandbox 拒绝日志、`OODMEM` 计数 | XNU `BINDM_INHERIT_DEVVP` + Mesa `os_misc.c` 修复 |
| Chrome 158（Skia Graphite / Dawn Metal）白屏或文字透明 | `NativeAdrenoGpu` 缺 `vendor-id`/`device-id`，前端缺 10 参数 blit `options:` 等选择器 | Chrome stderr Dawn 日志、`dawn_metal_selectors_host` | `Adreno740@a79222d` + `AdrenoMetal@364b42f` |
| Electron / ANGLE Metal（如 PCQQ）黑屏，50 s 后触发 `GpuWatchdog` 回落软件渲染 | failed command buffer 丢弃 `_scheduledHandlers`，导致 `EGL_ClientWaitSyncKHR` 阻塞等待 `mScheduledSerial` | Electron GPU 进程日志、`dawn_metal_selectors_host` | `AdrenoMetal@e14b5d0` + `8ae847d` |
| 全系统 Wired 内存超过 `4 GiB` 引发卡顿或 OOM | `payload_disk` 占用低窗口、Turnip BO 双重缓存、`m2v` 16 MiB slab 与 28 MiB/进程 descriptor pool | `sysctl hw.memsize`、`vm_stat`、`[bo memory]` | `uefi-sheng#9` + `DarwinBoot#7` + `AdrenoMetal` M6.2–M6.5 (`0014`) |
| 60 fps 动画期间 CDC 抓图出现黑色斜切带 | `NativeLegacyDisplay::snapshot()` 读取显存时未固定 slot，与 swap 回收发生竞态 | `[mfb scan] ovl` 与 CDC 原图 | `NativeSnapshotPin` (`fd3079e`) + `gSnapshotLock` (`2b9c953`) |
| TestUFO HUD 显示 120 fps，但内核 `sampleSurfaceDigest` 报 60 fps | 24 点稀疏采样未落入 120 fps 顶轨，命中 60 fps 中轨 | 连续两帧原图 diff Y 区间与 `sampleSurfaceDigest` 坐标 | 以 `[direct obs]` 翻转间隔、`bin0` 与像素坐标核验为准 |

## Uke 合成工作线程调度策略

| 项目 | 结果 |
| --- | --- |
| 状态 | 已合并：`UniXNU/AdrenoMetal#84`（`bfb49d4e`）、`UniXNU/UniXNU#346`（含 `13774047` pin 对齐）与 `UniXNU/LLM-Docs#7` |
| 适用平台 | Xiaomi Pad 7／SM7675／Adreno 732，iPadOS 27.0.1 24A446；`sheng`（Xiaomi Pad 6S Pro 12 GiB）macOS 27.3 `26C5035r` |
| 问题 | 编码线程继承CoreAnimation调度策略后主要优先级54；runtime四个工作者仅请求QoS时主要37。较早基线的提交／完成线程主要31 |
| 方案 | 就绪前安装worker-start回调并设置交互QoS；编码线程继承参考策略后向runtime工作者复制Mach时间约束或固定策略；Darwin围栏watcher继承请求者QoS和相对优先级 |
| 线程权利 | 进程生命周期内最多持有4项；晚注册应用已捕获策略、设置失败重试、死线程替换、重复权利释放 |
| 验证 | 上游独立导出树的worker注册与回归、watcher失败分支、桥接iOS27类型检查；生产移植版 `d453fd276e7c` 部署后确认应用切换恢复流畅；`sheng` macOS 27.3 `spindump` A/B 实测 `m2v-reaper`/`m2v-blocks`/`m2v-submit`/`m2v-complete` 由 `31` 提升至 `79`，`darwin_fence_watcher` 由 `31` 提升至 `37`，8 线程 Interactive 突发竞争无卡顿 |
| 实机范围 | iPadOS 生产移植版使用 m2v `28b527f39`；`sheng` macOS 27.3 对照基于官方 `87a869f7` 加原补丁系列 |

新增C入口 `nmb_device_open_with_worker_start` 保留旧入口行为。回调必须线程安全、迅速返回、在进程生命周期内有效，且不得回调设备。普通客户端与编译／缓存辅助线程保持现有调度行为。

## Related pull requests

- AdrenoMetal implementation: https://github.com/UniXNU/AdrenoMetal/pull/84 (merged in `bfb49d4e`)
- UniXNU build and Turnip integration: https://github.com/UniXNU/UniXNU/pull/346 (merged, AdrenoMetal pin aligned in `13774047`)
- LLM-Docs evidence and progress: https://github.com/UniXNU/LLM-Docs/pull/7 (merged in `0d896a03`)
