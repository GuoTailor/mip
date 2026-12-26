# `sheng` GPU 优化与专项修复报告（2026-11-29）

> **Language**: 简体中文 | [English](../en/m2v/M2V_GPU_REPORT_2026-11-29.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

本报告汇总 `sheng`（Xiaomi Pad 6S Pro，8 GiB LPDDR5X，SM8550-AB，Adreno 740 `FD740`，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）上 `m2v + Turnip + Adreno740 + GopFramebuffer` 优化（M1–M5.2）与阶段二专项修复（M5–M8）的实机测试结果、Post-`m52` 代码增量及 7 仓上游合并状态。

## 1. 验证范围与状态边界

- **已完成全量真机验证**：M1–M5.2、M5（系统设置图标）、M6.0–M6.4（物理内存回收与 Wired 压降）、M7（Flutter / Safari / Chrome 158 / Krita 5）与 M8（`Macintosh` 动态壁纸），对应纯观测回归镜像（`pure-obs`，`autoreset=360`，SHA-256 `18abb471efd81430cc139eefcae5a4b973f94c0d3d2f17d5ae9385da96672f90`）与交互验证镜像（SHA-256 `a8276ea02c9b3a5de38fbc02afeeeada0303572c225ddb68007d413c85ba2dc6`）。所有测试均采用 RAM `fastboot boot`，未刷写 UFS。
- **已合入上游、待下轮整包真机验证**：Post-`m52` 增量包括 PCQQ ANGLE failed-CB `scheduledHandler` 修复（`AdrenoMetal@e14b5d0` / `8ae847d`）、M6.5 紧凑 descriptor pool 与 4 MiB slab（patch `0014`，`SEMANTICS_VERSION = 2303`）及 `GopFramebuffer@2b9c953` `gSnapshotLock` 加固。这些变更已通过三 SDK 编译、Rust/ObjC++/C++20 单测及 `porting-record` CI，尚未进行合并后整包实机回归。

## 2. 基线与最终实机结果对比

以下指标来自 Phase 1 基线与 `m50-final` / `m52-manual` / `m52-final` 真机实测，帧率均以 `GopFramebuffer` `P1DISP01` / `[direct obs]` 显示端确认出帧为准：

| 项目 | Phase 1 基线 | `m50` / `m52` 实测结果 | 变化与状态 |
| --- | --- | --- | --- |
| `3048×2032` 全屏 3K 模糊 (`P1DISP01`) | 卡死于 `fid=6`（C2 死锁） | `119.44–119.66 fps`（`0%` dup，P50 `8.31` / P95 `8.51` / P99 `8.56 ms`；`m52-final` `114.96 fps`，P99 `9.06 ms`） | 已解除死锁，达 120 Hz |
| `3048×2032` 有边框 3K 模糊 (`P1DISP01`) | 卡死于 `fid=3`（C2 死锁） | `118.65–118.79 fps`（P50 `8.33` / P95 `8.49` / P99 `8.51–8.80 ms`；`m52-final` `113.64 fps`，`0%` dup） | 已解除死锁，近 120 Hz |
| Chrome 158（默认参数 `SkiaGraphite` + Dawn Metal） | Dawn 校验失败、文字透明、TestUFO 白屏 | `testufo.com` HUD `120 fps / 120 Hz READY*`；`[direct obs]` `118.01 fps`（`mean 8.46 ms`，`98.7% <= 12.5 ms`，`bin0 = 91.77%`）；`cn.bing.com` 中英文清晰 | 通过 |
| Safari 27.3（`cn.bing.com` + `testufo.com`） | Seatbelt 拒绝（`3D-0`）+ `WebKit.GPU` `OODMEM` | `0` Seatbelt 拒绝、`0` `OODMEM`；`safari_scroll_multiwindow` `1.14 → 42.55 fps`（`37.3×`）；解锁 60 Hz 后 TestUFO HUD `95–96 fps`（实测 `52.27–59.85 fps`，`0%` dup） | 通过 |
| 桌面动画 (`P1DISP01`) | `dock_minimize` `13.36 fps`、`max_restore` `8.96 fps`、`fullscreen` P50 `16.61 ms` | `dock_minimize` `21.69 fps`（`+62.4%`）、`max_restore` `11.22 fps`（`+25.2%`）、`fullscreen` `21.26 fps` / P50 `8.65 ms`、`window_drag` `12.14–12.23 fps`（P95 `49.99 ms`） | 已提升 |
| WindowServer `TU1.gmem` | `0` 多 draw GMEM（`92.6%` 静态 feedback） | `6,445` pass（`1.76%`，较 `m49-full` `12.5×`），`0%` 静态 feedback | 已启用 |
| `IC3` 影子拷贝（`ImageMemory` + `RenderReach`） | `ImageMemory` `5.48 GB` + `RenderReach` `589.4 MB` | `ImageMemory = 0 B`、`RenderReach = 0 B`；`obs5_optc_{rt,boundary}_sentinel` 0 fault | `-100%` |
| 内核 `publish` 与缓存维护（`OPT-A1` + `P0-B1`） | `publish = 1.056 ms/sub`，`45.77 GiB` `impw` `dc cvac` | `publish = 0.013–0.019 ms/sub`，每 6 分钟跳过 `23.45–31.5 GiB` `impw`（`[obs3 ws]` `100%`） | 耗时降至约 `1/80` |
| `R2-1` 共享状态页 | `GetStatus (8)` `49,684` 次，`WaitFence (6)` 超时 `40,922` 次 | `GetStatus (8) = 28–34` 次（总耗时 `7–11 µs` / `18k–47k` submit），`WaitFence` 超时减少 `97.9%–99.3%` | 减少 `99.94%` 状态陷阱 |
| 显示直扫零拷贝 | 存在回退路径 | `VIG0+VIG1` 直扫 `100%`（`directToBoot=0`，`half=0`，`timeouts=0`，`[mfb scan] ovl=0`） | 通过 |
| M5 系统设置图标 | 前景缺失（`find` DataVault 拒绝） | `0` `find` 拒绝，4 组 `3048×2032` CDC 截图中 14+ 图标前景完整 | 通过 |
| M6.0 物理内存 (`sysctl hw.memsize`) | `7.02 GiB` | `7,728,316,416 B`（`7,370.3 MiB` / `7.198 GiB`），`0` SError | `+182 MiB` |
| M6.2–M6.4 Wired 内存（`vm_stat` + `[bo memory]`） | 系统 Wired `4.11 GiB`；GPU BO 实时 `1,704` / 峰值 `2,634 MiB` | 系统 Wired `1.72–2.39 GiB`（`0` swap）；GPU BO 实时 `737–830` / 峰值 `1,052–1,584 MiB`；空闲进程 `78 → 30 MiB` | Wired 下降 `42%–58%` |
| M7.1 Flutter (`LocalSend` 1.19.0 Impeller) | 疑似黑屏 | 界面与动画正常，无黑屏或花屏 | 通过 |
| M7.3 Krita（5.3.5 vs 6.0.5） | 未验证 | Krita 5.3.5（Qt5 `OPENGL_SUCCESS`）画布正常；Krita 6.0.5 beta（Qt 6.11.3）受限于 `AppleMetalOpenGLRenderer` 闭源 SPI | Krita 5 通过；Krita 6 见限制 |
| M8 `Macintosh` 动态壁纸 | 初测出现 CDC 黑带竞态 | 引入 `NativeSnapshotPin` 后，4 帧连续 60 fps 实机 CDC 零黑带、零撕裂、`ovl=0` | 通过 |

## 3. 回归验证摘要（纯观测回归与 Chrome TestUFO）

- **纯观测回归**：运行 `361 s`，`180` 槽位 `0` 错误、`0` panic、`0` SError、`0` GPU fault、`0` 显示超时、`0` `OODMEM`、`0` `NativeAdreno`/`find` 拒绝，自动化检查全通过；`t=335 s` 与 `t=350 s` 两张窗外 `3048×2032` CDC 截图桌面无残留窗口。
  - 内存：内核 `[mem]` 记录 `max=7370MiB actual=7370MiB sane=7191MiB`，`wire=2321MiB`、`free=967MiB`；`vm_stat` 从 `1,780.6 MiB`（启动）至 `2,446.4 MiB`（收尾，`0` swap）；GPU BO 实时 `830 MiB`、峰值 `1,584 MiB`。
  - GPU 与显示：`[obs3 ws]` `10,936/10,936`（`100%`），`sskip = 16,710 / 23.45 GiB`，`publish = 0.018 ms/sub`；直扫 `paths = [8,294, 0, 0, 0, 0]`，`[mfb scan] chk=8,257 hand=8,257 ovl=0`；抢占 `9,169/9,170` 次成功，尾部出现 1 次空闲环切换超时并无错恢复（`failed=0`，`faults=0`）。
- **Chrome 158 `testufo.com`（`m52-manual`）**：`32.276 s` 窗内 `[direct obs]` 记录 `3,809` 次零拷贝直扫（`118.01 fps`，`paths=[3808,0,0,0,0]`，`bin0=91.77%`）。同窗 24 点稀疏摘要显示 `59.92 fps` 是采样点未落入 120 fps 顶轨（`y=[1066,1227]`）而落入 60 fps 中轨（`y=1270`）的几何混叠，详细证明见 [GPU_SOURCE_AUDIT_2026-11-29.md](GPU_SOURCE_AUDIT_2026-11-29.md)。

## 4. Post-`m52` 增量与 7 仓上游合并记录

### 4.1 增量内容与构建校验

- **PCQQ（Electron 40 / ANGLE Metal）同步修复（`AdrenoMetal@e14b5d0`、`8ae847d`）**：在 `NativeBridgeMetalFrontend.mm` 中保证失败或拒绝的 command buffer 按 `scheduledHandler → completedHandler` 顺序回调，补齐 late handler 异步派发与 `NBTexture.parentRelativeLevel`/`parentRelativeSlice`，并用 `static constexpr MTLBarrierScope kRenderTargetsScope = (1u << 2)` 替代 `API_UNAVAILABLE(ios)` 常量。已通过 macOS x86_64、macOS arm64、iOS arm64 三 SDK `-Wall -Wextra -Werror` 编译及 `dawn_metal_selectors_host`（`missing=0`）、`m48_wave1_host`、`surface_use_cmdbuf_host`（`WindowServer`）单测。
- **M6.5 紧凑 descriptor pool 与 4 MiB slab（`AdrenoMetal@e14b5d0` patch `0014`、`UniXNU@9f9aa483`）**：收紧 `TEXTURES`（`65,536 → 16,384`）、`LEVEL_ELEMENTS`（`65,536 → 4,096`）、`SAMPLERS`（`4,000 → 2,000`）、`SAMPLER_VARIANTS`（`4,000 → 2,000`）、`ALLOCATION_LEN` / `REGION_LEN`（`16 → 4 MiB`）与 `reserve_low_water_bytes`（`4 → 1 MiB`），`SEMANTICS_VERSION` 升至 `2303`。已通过 `build-adreno-metal-bridge.py --target macos27 --check-only` 与 `metal2vulkan-runtime` `cargo test --lib`（224 项通过）。
- **卸载锁加固与文档校验**：`GopFramebuffer@2b9c953` 合入 `gSnapshotLock`（5 项 C++20 `-Werror` 单测通过）；`UniXNU-sheng@8a1951b` 补齐 9 个领域 `porting.toml` 记录并通过 `porting-record` CI。

### 4.2 上游合并总表

| 上游仓库 | PR | 合并提交 (`origin`) |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | [#78](https://github.com/UniXNU/AdrenoMetal/pull/78) | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | [#32](https://github.com/UniXNU/Adreno740/pull/32) | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | [#13](https://github.com/UniXNU/GopFramebuffer/pull/13) | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | [#7](https://github.com/UniXNU/DarwinBoot/pull/7) | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | [#9](https://github.com/UniXNU/uefi-sheng/pull/9) | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | [#159](https://github.com/UniXNU/UniXNU-sheng/pull/159) | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | [#332](https://github.com/UniXNU/UniXNU/pull/332) | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

## 5. 已知限制与参考文档

- `obs5_fetch_blend_order` 存在既有单 draw 自重叠基线差异（`68,869–93,445 px`），本周期零回归。
- 偶发单次空闲环 `[gpu switch timeout]` 可安全恢复且不引发 fault，`R2-1` 在 `#806` 修复后不受其影响。
- Krita 6.0.5 beta（Qt 6.11.3）受 `AppleMetalOpenGLRenderer` 闭源 `GLCoreIR` SPI 限制，Krita 5.3.5 稳定版工作正常。
- Post-`m52` 增量（PCQQ 硬件 GPU 渲染、M6.5 实机 Wired 收益与 `GopFramebuffer@96c18349` CDC 快照锁）待下次整包镜像构建后在 `sheng` 实机复测。
- 相关文档：[GPU_DEVELOPMENT_GUIDE.md](GPU_DEVELOPMENT_GUIDE.md) · [GPU_BOOT_ARGS_REFERENCE.md](GPU_BOOT_ARGS_REFERENCE.md) · [GPU_SOURCE_AUDIT_2026-11-29.md](GPU_SOURCE_AUDIT_2026-11-29.md) · [TODO_TRACKER.md](TODO_TRACKER.md)
