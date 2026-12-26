# GPU 核心链路源码审计记录（2026-11-29）

> **Language**: 简体中文 | [English](../en/m2v/GPU_SOURCE_AUDIT_2026-11-29.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

本记录汇总 `sheng` GPU 120 Hz 优化与阶段二修复合并至 `UniXNU` 前的 7 仓源码审计结论、已闭环缺陷验证结果，以及 Chrome 158 TestUFO 稀疏采样 2:1 比例的像素坐标验证。

## 1. 审计范围与最终基线

审计覆盖 M4.8 之后至 7 仓上游合并的全部变更（包含 Wave 3 `R2-1`/`R3-1`、M5–M8 修复、Mesa Darwin `os_misc.c` 修复、Chrome 158 Dawn Metal 选择器、PCQQ ANGLE 同步修复、M6.5 patch `0014` 与 `GopFramebuffer` 卸载锁加固）：

| 仓库 | 合并 PR | 合并提交 (`origin`) | 关键审计内容 |
| --- | --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08` | `OverSeedState`、`m52` Dawn Metal 选择器、failed-CB `scheduledHandler`、M6.5 patch `0014`、iOS SDK barrier 常量 |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed` | Method 19 16 B/24 B ABI、`SurfaceGenTable` 子区间保护、`R2-1` 状态页、12 KiB 栈清理、`vendor-id`/`device-id` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769` | 3 级直扫流水线、`NativeScanReturn`、`NativeSnapshotPin`、`gSnapshotLock` 卸载锁 |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c36` | M6.0 R2 `payload_disk` 移出低窗口、右下角状态方块 |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040` | M6.0 R1 `0xA8000000+256 MiB` 空闲页回收 |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb42` | `AGXAccelerator` 绑定、`[mem]` 日志、`porting.toml` 9 领域记录 |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d` | `3D-0` `bindfs` `vfs_devvp`、Mesa `os_misc.c`、patch `0014` 登记、4 驱动 gitlink 与 `components.toml`/`devices.toml` 对齐 |

## 2. 审计发现与最终状态

### 2.1 已闭环高危项

| 编号 | 位置 | 问题描述 | 修复提交与验证 |
| --- | --- | --- | --- |
| 1 | `GopFramebuffer/NativeLegacyDisplay.cpp` | `native_legacy_direct_snapshot()` 无锁读取 `gDirectDisplay` 与 `stop()`/`free()` 存在并发卸载竞态 | `GopFramebuffer@2b9c953`：原子 CAS 初始化 `gSnapshotLock`，在 `native_legacy_direct_snapshot()` 加锁查找并执行 `snapshotLocked()`，在 `stop()` 调用 `revoke` 前加锁清空 `gDirectDisplay`（保持 `gSnapshotLock -> IOWorkLoop` 无环锁序）；5 项 C++20 `-Wall -Wextra -Werror` 单测通过，合入 `#13` |
| 2 | `AdrenoMetal/NativeBridgeMetalFrontend.mm` | `MTLBarrierScopeRenderTargets` 在 iOS SDK 标记为不可用导致跨 SDK 编译失败 | `AdrenoMetal@8ae847d`：改用 `static constexpr MTLBarrierScope kRenderTargetsScope = static_cast<MTLBarrierScope>(1u << 2)` 并补齐 failed-CB `scheduledHandler` 与 `NBTexture` 视图偏移单测；macOS x86_64 / macOS arm64 / iOS arm64 三 SDK `-Werror` 通过，合入 `#78` |
| 3 | `AdrenoMetal` `texture.rs` / `submit.rs`（前序 `#767`） | `OverSeedState` 跳过 `read_only_imported` 表的 `SurfaceGenTable` 检查；`mark_uploaded_with_gpu_gen` 在 `vkQueueSubmit2` 前提交且双原子撕裂 | `AdrenoMetal@5d9d948`：统一检查 `seed` + `gpu_gen`，合并为单 `Mutex<OverSeedInner>` 并在 `vkQueueSubmit2` 成功后提交 |
| 4 | `Adreno740` `NativeAdrenoABI.h` / `NativeAdrenoSubmit.cpp`（前序 `#767`） | Method 19 16 B/24 B 步长 ABI 歧义；`SurfaceGenTable` 遗漏部分子区间物理别名 | `Adreno740@4e2f2b4`：按 `HasCpuTags` 标志区分线缆布局并核对能力位；增加 `byte_len` 与 `partial_imported_alias_count_` 保守全失效保护 |

### 2.2 已核实的非阻断边界

- **Method 19 跨版本兼容**：新内核按 `HasCpuTags` 正确区分 M4.7（16 B）与 M4.9+（16 B / 24 B）格式；所有已发布与合并构建均为内核、Turnip、Metal 同步打包。
- **`computeCommandEncoderWithDescriptor:` / `blitCommandEncoderWithDescriptor:`**：当前未处理 `sampleBufferAttachments`。经核查 `AdrenoMetal` 的 `NativeBridgeMetalFrontend.mm` 与 `NativeMetalCapabilities.rs`，`counterSets` 与 `supportsCounterSampling:` 均返回 `nil` / `NO`，接口契约一致。
- **其他已确认无缺陷模块**：M6.0 内存回收、`3D-0` `bindfs`、`Adreno740` 栈空间与 `R2-1` 共享状态页、Mesa `os_misc.c` Darwin 条件编译、`GopFramebuffer` `kDirectSlots=4` 不变量与 `NativeScanReturn::peekRetired()`、以及全部 6 项默认启用特性的 `=0` 回退开关。

## 3. Chrome 158 TestUFO 稀疏采样 2:1 几何验证

`m52-manual` 实测中 Chrome 158 在 `testufo.com` 的 `[direct obs]` 直扫为 `118.01 fps`（`3,809` 帧 / `32.276 s`，`mean 8.46 ms`，`98.7% <= 12.5 ms`，`bin0 = 91.77%`），而内核 `sampleSurfaceDigest()` 报告 `59.92 fps`（`1,934/3,809`）。

比对 `3048×2032` 连续两帧 CDC 原图与 `NativeLegacyDisplay.cpp:201-236` 采样点坐标（4×4 网格 `y ∈ {254, 762, 1270, 1778}`、中线与中心 4 点 `y = 1016`、左上标记 `y = 128`）：

| 屏幕区域 | 动画像素 Y 区间 | 落入该区间的采样 Y 行 | 两帧变化点数 | 刷新节拍 |
| --- | --- | --- | --- | --- |
| Track 1（120 fps 顶轨） | `y = [1066, 1227]` | 无（中线 `1016` 偏上 `50 px`） | `0 / 12` | 每 VSYNC |
| Track 2（60 fps 中轨） | `y = [1258, 1419]` | `y = 1270`（`r = 2`，全部 4 列） | `4 / 4` | 每 2 VSYNC |
| Track 3（30 fps 底轨） | `y = [1450, 1611]` | 无 | `0` | 每 4 VSYNC |
| 底部 HUD | `y = [1753, 1871]` | `y = 1778`（`r = 3`） | `2 / 4` | 约 1 Hz |

两帧对照显示，Track 1（120 fps 顶轨）未落入任何采样点，而 Track 2（60 fps 中轨）在 `y = 1270` 更新 4 点；全窗 `3,809` 次直扫与 `1,934` 次摘要变化构成约 2:1 的稀疏摘要比例（`3,809 / 1,934 ≈ 1.969`）。

## 4. 相关文档

- 汇总报告：[M2V_GPU_REPORT_2026-11-29.md](M2V_GPU_REPORT_2026-11-29.md)
- 开发指南：[GPU_DEVELOPMENT_GUIDE.md](GPU_DEVELOPMENT_GUIDE.md)
- 参数参考：[GPU_BOOT_ARGS_REFERENCE.md](GPU_BOOT_ARGS_REFERENCE.md)
