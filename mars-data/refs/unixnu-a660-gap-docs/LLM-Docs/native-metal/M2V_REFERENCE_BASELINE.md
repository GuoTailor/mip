# `m2v` 实测指标参考基线（NativeGPU 推进对照用）

> **Language**: 简体中文 | [English](../en/native-metal/M2V_REFERENCE_BASELINE.md)

本文档汇总 `sheng`（Xiaomi Pad 6S Pro，8 GiB LPDDR5X，SM8550-AB，Adreno 740 `FD740`，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）上已完成上游合并的 `m2v + Turnip + Adreno740 + GopFramebuffer` 实测指标，作为推进原生 `Metal → Adreno 740`（`NativeMetal`）时的性能、内存、稳定性与兼容性对标基线。

## 1. 测试口径、状态边界与参考提交

### 1.1 测量口径
- **运行方式**：全程采用 RAM `fastboot boot`，未刷写或擦写 UFS。
- **观测隔离**：性能回归采用纯轻量观测模式（关闭重追踪参数），视觉核验全部取自计时窗外的原生 `3048×2032` CDC 串口帧。
- **频点与帧率口径**：GPU 频率通过 `gpu-dcvs-min=8` 固定在 `680 MHz`；帧率以显示端 `GopFramebuffer` `CTL_FLUSH`（`P1DISP01` / `[direct obs]`）确认的新内容帧数为准，并单独列出 `P50 / P95 / P99` 帧间隔。

### 1.2 数据状态边界
- **已实机验证**：下文中 M1–M5.2、M5（系统设置图标）、M6.0–M6.4（物理与 Wired 内存）、M7（Flutter / Safari / Chrome 158 / Krita 5）、M8（`Macintosh` 动态壁纸）数据均来自 `sheng` 实机实测（`m49` / `m50` / `m52` 轮次）。
- **已合入上游、待合并后整包实机复测**：Post-`m52` 三项增量（PCQQ ANGLE failed-CB `scheduledHandler` 修复、M6.5 紧凑 descriptor pool 与 4 MiB slab、`GopFramebuffer` `gSnapshotLock`）目前仅完成跨 SDK 构建与单测，尚未在合并后整包镜像上复测。

### 1.3 上游合并参考基线（`origin`）

| 仓库 | PR | 合并提交 |
| --- | --- | --- |
| `UniXNU/AdrenoMetal` | `#78` | `a4f768f65f08cd7c1b1e33588a1d600774641049` |
| `UniXNU/Adreno740` | `#32` | `18384cb4f5ed73538c05c16ee5e66b8015f39028` |
| `UniXNU/GopFramebuffer` | `#13` | `96c183498769aadd9af774ee71588570afb9b5e3` |
| `UniXNU/DarwinBoot` | `#7` | `98f528dd3c367c22de8635254494b52a0d67e343` |
| `UniXNU/uefi-sheng` | `#9` | `4e782bdcb040f3e5b1754b7f11f28a75e1a98871` |
| `UniXNU/UniXNU-sheng` | `#159` | `279a5668eb4268dfbdc4f9ec607c4edb84263460` |
| `UniXNU/UniXNU` | `#332` | `0251c95b021d5bc023f388b63a5d9549106a6e99` |

---

## 2. 显示端帧率与离屏合成基准

### 2.1 窗口化与桌面动画场景（`GopFramebuffer` `P1DISP01`）

以下为 Phase 1 初始基线到 `m49` / `m50-final` / `m52-final` 实机收敛区间：

| 场景 | Phase 1 基线 | `m2v` 收敛实测（新内容 FPS / 帧间隔） | 备注与对标要点 |
| --- | --- | --- | --- |
| `obs5_blur_chain_3k_window`（`3048×2032` 全屏模糊） | `fid=6` 停滞（C2 死锁） | `119.44–119.66 fps`（`0%` dup，`P50 8.31–8.32` / `P95 8.51` / `P99 8.56 ms`）；`m52-final` `114.96 fps`（`P99 9.06 ms`） | `NativeMetal` 需至少达到稳定 120 Hz 且 `P99 ≤ 9 ms` |
| `obs5_blur_chain_3k_bordered`（`3048×2032` 有边框模糊） | `fid=3` 停滞（C2 死锁） | `118.65–118.79 fps`（`P50 8.33–8.34` / `P95 8.49` / `P99 8.51–8.80 ms`）；`m52-final` `113.64 fps`（`0%` dup） | 检验窗口合成路径是否引入多余 VSYNC 延迟 |
| `window_fullscreen_cycle` | `19.28 fps` / `P50 16.61 ms` | `20.93–21.29 fps`，最佳 `P50 8.65 ms`（单 VSYNC 120 Hz） | 含系统动画停顿，重点看 `P50` 与 `P95` |
| `dock_minimize_cycle` | `13.36 fps`（`P95 232.2 ms`） | `17.08–21.69 fps`（`P50 25.02–33.34` / `P95 100.1–117.9 ms`） | 桌面网格形变与缩略图合成 |
| `window_max_restore_tile` | `8.96 fps`（`P50 41.58 ms`） | `10.68–11.22 fps`（最佳 `P50 25.73` / `P95 237.6 ms`） | 窗口尺寸频繁变化与纹理重建压力 |
| `window_drag`（3× Finder 拖窗） | `5.72–6.34 fps`（`P50 33.4 ms`） | `11.64–12.23 fps`（`~25` raw fps，`P50 33.5–41.5` / `P95 50.0 ms`） | 注意稀疏采样统计下纯色窗口区会拉低 distinct FPS，需同看 raw flips |
| `liquid_glass_drag` | `3.38` dist / `55.4` raw fps | `6.77` dist / `61.2` raw fps（最佳 `P50 16.86 ms`） | 高频透明模糊叠加拖拽 |

### 2.2 离屏合成微基准（`Obs5Bench`）

| 场景 | 实测耗时（`P50 / P95 / P99`） | 像素正确性基线 |
| --- | --- | --- |
| `obs5_pass_fusion_plain_1k`（`1024×1024` 4-pass） | `0.372–0.374 / 0.377–0.380 / 0.380–0.383 ms` | PASS（`0` 错像素） |
| `obs5_fetch_blend_heavy`（`1280×720` × 64 draws） | `5.424–5.467 / 5.800–5.944 / 5.890–5.961 ms` | PASS（`0` 错像素，容差 0） |
| `obs5_blur_chain_offscreen`（`3048×2032` 7-pass × 60） | `2.256–2.260 / 2.269–2.350 / 2.583–4.159 ms` | PASS（CPU 参考容差 `3/255`，`0` 错像素） |
| `obs5_pass_fusion_matrix`（8 组合 `64×64`） | - | PASS（`0` 错像素） |
| `obs5_optc_boundary_sentinel` / `obs5_optc_rt_sentinel` | - | PASS（`0` 错像素，`0/12,416` canary 损坏，`0` fault） |
| `obs5_fetch_blend_order` | - | 既有基线差异 `68,869–93,445 px`（单 draw 自重叠） |

### 2.3 显示直扫零拷贝基线（`GopFramebuffer`）
- **直扫路径**：`VIG0+VIG1` IOVA 零拷贝直扫 `100.0%`（`directToBoot = 0`，`half_swaps = 0`，`latch_timeouts = 0`，`latch_canceled = 0`，`[mfb scan] ovl = 0`）。
- **0 帧排队延迟占比（`[mfb lag] bin0`）**：标准 360 s 回归为 `64.69%–72.21%`；Chrome 158 `testufo.com` 120 Hz 窗内达 **`91.77%`**。

---

## 3. 浏览器与真实应用渲染基线（M5 / M7 / M8）

| 应用 / 场景 | `m2v` 实测结果 | 对 `NativeMetal` 的关键参考 |
| --- | --- | --- |
| **Chrome 158（默认参数 `SkiaGraphite` + Dawn Metal）** | `testufo.com` HUD `120 fps / 120 Hz READY*`；32.276 s 窗内 `[direct obs]` **`118.01 fps`**（`3,809` 次直扫，`mean 8.46 ms`，`98.7% <= 12.5 ms`，`bin0 = 91.77%`）；`cn.bing.com` 中英文清晰 | Dawn Metal 会检查 `MTLDevice` 识别信息与一组 Metal 选择器；此前缺失导致 `GetVendorIdFromVendors` 失败、文字透明与 TestUFO 白屏 |
| **Safari 27.3（`cn.bing.com` + `testufo.com`）** | `0` Seatbelt 拒绝、`0` `OODMEM`；`safari_scroll_multiwindow` **`42.55 fps`**（`P50 24.99` / `P95 25.71 ms`）；`safari_drag_and_scroll` **`21.76 fps`**；`safari_drag_120hz` `67.7` raw fps；解锁 60 Hz 后 `testufo.com` HUD `95–96 fps`（实测 `52.27–59.85 fps`，`0%` dup） | 必须核对沙盒路径与 WebKit 60 Hz 开关（见 §6）；`NativeMetal` 在 `/Library/GPUBundles` 下仍受 `WebKit.GPUProcess.sb` 沙盒约束 |
| **Flutter（`LocalSend` 1.19.0 Impeller Metal）** | UI 与旋转动画正常，无黑屏与花屏，`0` Metal 错误 | 现代 Flutter 3.x 直接跟随 `NSScreen.maximumFramesPerSecond = 120` |
| **Krita 5.3.5（Qt5 `GLMetal`）** | `canvasState=OPENGL_SUCCESS`，彩色画布与面板正常 | 验证 OpenGL-on-Metal 兼容层工作正常 |
| **Krita 6.0.5 beta（Qt 6.11.3）** | 界面正常，画布区域透明未绘制 | 平台边界：受 `AppleMetalOpenGLRenderer` 闭源 `GLCoreIR` SPI 限制，非底层驱动独有缺陷 |
| **系统设置图标（M5）** | `0` `System Policy: find` 拒绝，4 组 `3048×2032` CDC 14+ 图标前景完整 | 排查图标缺失时需先区分系统权限/图标缓存问题与 GPU 渲染问题 |
| **`Macintosh` 动态壁纸（M8）** | `NativeSnapshotPin` 修复后 4 帧 60 fps 实机 CDC 零黑带、零撕裂、`ovl=0` | `GopFramebuffer` 必须同步至最新 `main`，否则动态扫描期间 CDC 快照会出现竞态黑带 |
| **PCQQ（Electron 40 / ANGLE Metal）** | 已合入 failed-CB 按 `scheduledHandler → completedHandler` 回调修复（待整包实机复测） | ANGLE Metal 依赖 `scheduledHandler` 推进 `mScheduledSerial`，失败或被拒 CB 若跳过 `scheduledHandler` 会触发 50 s `EGL_ClientWaitSyncKHR` 死锁 |

---

## 4. CPU 录制、内核通道与 GMEM 遥测基线

### 4.1 `WindowServer` CPU 耗时拆解（`m2v-cpu-prof=1`）

实测不同渲染负载档位下 `WindowServer` 单次提交的 CPU 耗时构成（单位：`ms/submit`）：

| 负载档位 | Submits | 平均 Pass/sub | `c_wall` | `c_mtl`（ObjC 桥） | `non-Metal`（系统 Host CPU） | `c_mtl` 占比 | `m2v` | `Turnip` | `tu_sub` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `p1_8` | 5,539 | 1.9 | `0.74` | `0.09` | `0.65` | `12.5%` | `0.05` | `0.20` | `0.110` |
| `p9_50` | 2,384 | 27.7 | `2.84` | `0.49` | `2.35` | `17.3%` | `0.30` | `0.67` | `0.180` |
| `p51_110` | 2,057 | 72.8 | `7.91` | `0.97` | `6.94` | `12.3%` | `0.51` | `0.90` | `0.115` |
| `p111_plus` | 256 | 124.9 | `14.50` | `1.72` | `12.79` | `11.8%` | `0.88` | `1.51` | `0.092` |
| `OBS5 p1_8` | 5,187 | 6.9 | `0.34` | `0.23` | `0.11` | `67.5%` | `0.05` | `0.17` | `0.091` |

> **对 `NativeMetal` 的校准意义**：在重型桌面帧（`p51_110` / `p111_plus`）上，约 `88%` 的客户端墙钟时间来自 `QuartzCore` / `SkyLight` 自身 CPU；脱离 `m2v + Turnip` 后，驱动侧可消除的主要是 `0.25–2.39 ms/sub` 的翻译与 Vulkan 命令录制税、跨层对象开销，以及 Vulkan 语义导致的 GMEM 回退。

### 4.2 内核提交、状态页、影子拷贝与 GMEM 遥测

| 子系统指标 | Phase 1 基线 | `m2v` 终态实测 | 说明 |
| --- | --- | --- | --- |
| 内核 `publish` 耗时（`OPT-A1` + `P0-B1`） | `1.056 ms/sub`（`45.77 GiB` `impw` `dc cvac`） | **`0.013–0.019 ms/sub`**（跳过 `23.45–31.52 GiB` / 6 min；`[obs3 ws]` `100%`） | `NativeMetal` 共享 `Adreno740` 内核时应保持完整访问清单（Method 19）与一致性导入 |
| 共享状态页（`R2-1`） | `GetStatus (8)` `49,684` 次；`WaitFence` 超时 `40,922` 次 | **`GetStatus (8)` `28–34` 次**（总耗时 `7–11 µs` / 18k–47k submits）；`WaitFence` 超时降 `97.9%–99.3%` | 降低用户态→内核态状态轮询陷阱 |
| 影子拷贝（`IC3`） | `ImageMemory` `5.48 GB` + `RenderReach` `589.4 MB` | **`ImageMemory = 0 B`**，**`RenderReach = 0 B`** | 避免非对齐纹理或渲染目标触发隐藏拷贝 |
| `WindowServer` GMEM 命中（`TU1.gmem`） | `0` 多 draw GMEM（`92.6%` 静态 feedback） | `6,445` pass（`1.76%`），`0%` 静态 feedback | `m2v` 仍受限于跨 API 渲染通道切分，`NativeMetal` 应以此作为下限并大幅超越 |
| 28.6 分钟交互长稳（`m50-manual`） | - | `33,695` submits、`20,807` 次直扫、`0` GPU fault、`0` panic、`0` `OODMEM`、`0` Seatbelt 拒绝 | 1 次早期 hang 恢复成功（`restarts=1`，`failed=0`） |

---

## 5. 8 GiB 设备内存与 GPU BO 占用基线（M6.0–M6.5）

### 5.1 系统物理内存与 `vm_stat` 分阶段快照

- **可见物理内存（`sysctl hw.memsize`）**：`7,728,316,416 B`（`7,370.3 MiB` / `7.198 GiB`，较优化前 `+182 MiB`），内核 `[mem]` 记录 `max=7370MiB actual=7370MiB sane=7191MiB`。

| 阶段 | Wired | Active | Inactive | Free | Compressed | Swap In / Out |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `mem-startup`（启动后约 24 s） | `1,758.1 MiB`（`1.72 GiB`） | `2,800.0 MiB` | `1,636.9 MiB` | `1,173.3 MiB` | `0.0 MiB` | `0 / 0` |
| `mem-pre-gui`（桌面稳态） | `2,178.6 MiB`（`2.13 GiB`） | `2,496.6 MiB` | `2,442.6 MiB` | `106.1 MiB` | `144.4 MiB` | `0 / 0` |
| `mem-teardown`（回归收尾） | `2,391.0–2,446.4 MiB`（`2.33–2.39 GiB`） | `1,719.3 MiB` | `1,665.1 MiB` | `992.7–1,139.1 MiB` | `453.1 MiB` | `0 / 0` |
| 28.6 分钟多应用交互态（含 Chrome/Safari/Krita/Flutter/动态壁纸） | `2.08 → 2.67 GiB` | - | - | - | - | `0 / 0` |

*(注：优化前全系统 Wired 为 `4.11 GiB`，M6.2–M6.4 压降 `42%–58%`。)*

### 5.2 GPU 内核 `[bo memory]` 占用基线

| 维度 | 优化前 | M6.2–M6.4 实测 | 备注 |
| --- | ---: | ---: | --- |
| 实时 GPU 系统 BO（Live） | `1,704 MiB` | **`737–830 MiB`** | 下降 `51%–57%` |
| 全程中位（Median，180 slots） | `1,800 MiB` | **`775–868 MiB`** | `0` 分配拒绝 |
| 峰值 GPU 系统 BO（Peak） | `2,634 MiB` | **`1,052–1,584 MiB`** | 下降 `40%–60%` |
| `WindowServer` BO（Live / Peak） | `292 / 665 MiB` | **`193 / 569 MiB`** | - |
| 空闲常驻 Metal 进程（Dock/Finder/MenuBar 等） | `78–79 MiB`/进程 | **`30–31 MiB`/进程** | M6.5 预期再降约 `22 MiB`/进程（待实机复测）；`NativeMetal` 无 Vulkan bindless 巨型描述池，目标应显著低于 `30 MiB`/进程 |

---

## 6. 推进 NativeGPU 时直接复用的系统与 120 Hz 避坑清单

以下结论已在 `m2v` 阶段实证，推进 `NativeMetal` 调优与 120 Hz 锁帧（如排查 `TestUFO` `SYNC FAILURE`）时可直接对照，避免重复排查：

1. **同步最新 `UniXNU/*` 上游显示与内核基线**：`GopFramebuffer@96c18349` 与 `Adreno740@18384cb4` 已包含固定 `120 Hz`（`vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1`）、3 级直扫流水线、`R2-1` 状态页、`P0-B1` 与 `NativeSnapshotPin`。基于旧分支测试 `NativeMetal` 会缺失这些显示时序与快照修复。
2. **Safari 27.3 默认锁 60 Hz 且启动会清空未带版本号的实验开关**：
   - Safari 读取沙盒容器 plist（`~/Library/Containers/com.apple.Safari/Data/Library/Preferences/com.apple.Safari.plist`），而非非沙盒 `~/Library/Preferences/`。
   - 必须同时写入 `SafariVersionForExperimentalFeatures`（等于 `Safari.app` 的 `CFBundleShortVersionString`）与 `WebKitExperimentalPreferPageRenderingUpdatesNear60FPSEnabled = false`，并在启动前刷新 `cfprefsd`；缺少前者会被 Safari 启动时自动清零并退回 60 Hz。
3. **非 Safari `WKWebView` 无法全局解锁 60 Hz**：`WKWebView` 仅按独立 `pageGroupID` 读取开关，不认全局 `defaults write -g`。
4. **电量与节能模式限帧**：确认 `pmset -g | grep lowpowermode` 为 `0`，并在 Chrome 中关闭 Energy Saver，否则系统或浏览器会主动将 `rAF` 降至 60 Hz / 30 Hz。
5. **沙盒加载路径限制（`3D-0`）**：macOS 27.3 `com.apple.WebKit.GPUProcess.sb` 拒绝映射 `/Library/GPUBundles/` 下的可执行文件，需通过系统允许路径部署（不要绕过或削弱 Seatbelt）。
6. **`sampleSurfaceDigest` 稀疏采样混叠**：`GopFramebuffer` 的 24 点稀疏摘要采样在 `testufo.com` 多轨道页面上，若采样点未落入 120 fps 顶轨（`y=[1066,1227]`）而落入 60 fps 中轨（`y=[1258,1419]`），会把真实的 `118+ fps` 直扫统计成约 `59.9 fps` 稀疏 distinct FPS；核验 120 Hz 时必须同时交叉检查 `[direct obs]` 总确认翻页间隔、`[mfb lag] bin0` 与页面 HUD。

## 相关文档
- [README.md](README.md)（Adreno 740 实测硬件上限与 `NativeMetal` 120 Hz 三档验收标准）
- [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md)
- [../m2v/M2V_GPU_REPORT_2026-11-29.md](../m2v/M2V_GPU_REPORT_2026-11-29.md)
- [../m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](../m2v/GPU_ARCHITECTURE_AND_ROADMAP.md)
- [../m2v/GPU_SOURCE_AUDIT_2026-11-29.md](../m2v/GPU_SOURCE_AUDIT_2026-11-29.md)
