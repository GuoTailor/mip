# `sheng` NativeGPU 实机测试与优化 TestTodo

> **Language**: 简体中文 | [English](../en/reports/TestTodo.md)

- **更新时间**：2026-12-04
- **适用平台**：Xiaomi Pad 6S Pro（`sheng`，SM8550-AB，Adreno 740 `0x43050a01`，8 GiB LPDDR5X，`3048×2032 @ 120 Hz`），macOS 27.3 `26C5035r`
- **当前验证基线（R16）**：
  - `UniXNU/NativeMetal`：`feat/a740-bringup` `b264bf8ccf73ffe14d78b48840560445136d9624`（本地未推送，零 `m2v`/`Turnip`/LLVM 运行时依赖，`CDHash=2fb481e522f2b3671ad80e63346309c82256c3d9`，`air-cache-v25.nmpack` `9,669` 条预编译条目）
  - `UniXNU/UniXNU`：`main` `816e8d19003b18ecbe725540bd62783030330f19`
  - `UniXNU/Adreno740`：`main` `f85a890caf297b51ea38b83c46a9a0632219a6f1`
  - `UniXNU/UniXNU-sheng`：`main` `d5dc6ea1fd1ad4371317ecbd437c55bccba58e7d`
  - `UniXNU/uefi-sheng`：`sheng` `3dccc855218fff19cf23f80320f5d407f640d623`
  - 关键启动参数：`gpu-dcvs-min=8 outside-unused-pil=1 edge-prime-cpu=7 edge-pe-spill=1 gpu-metal=1 fb-gpu=1 fb-bgra=1 gpu-dcvs=1 gpu-addon=1 vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1 ci-mps=0`
- **测试边界**：
  - 实机仅使用 RAM `fastboot boot` 与只读 TWRP 日志提取，严禁 `fastboot flash` 或写 UFS；严禁削弱 Seatbelt。
  - 帧率指标以 `GopFramebuffer` 显示端实际出帧（`[mfb c2]` / `CTL_FLUSH` FPS、P50/P95/P99）为准，内存以 `sysctl hw.memsize`、`vm_stat` 与 `Adreno740` BO 统计交叉核对。
  - 28 PR 逐组验收清单见 [2PRs_TodoList.md](2PRs_TodoList.md)；`NativeMetal` PR 与架构进度见 [../native-metal/TODO_TRACKER.md](../native-metal/TODO_TRACKER.md)。

---

## 1. 启动物理内存回收到约 8 GiB（动态适配 8/12/16 GiB，激进回收）

- **进度状态**：已完成（R3–R16 连续多轮实机稳定复验）
- **验证结果**：构建：通过；单测：通过；实机：通过（`sheng` R3–R16 多轮 `pure-obs` / `desktop` / `interactive` 完整实机回归）
- **实测结果**：
  - 前置 `m2v` 基线：`hw.memsize = 7,852,572,672 B`（`7,488.8 MiB` / `7.313 GiB`）；设备树 `/memory/reg` 列出 `7,888.625 MiB`（板载 `8,192 MiB`）。NativeGPU 初始实测基线 R1c 为 `7,731,593,216 B`（`7,373.4 MiB` / `7.201 GiB`）。
  - **R3–R16 实机稳定达成**：`hw.memsize = 8,073,469,952 B`（**`7,699.5 MiB` / `7.519 GiB` / `8.07 GB`**，较 R1c 净增 **`+341,876,736 B`（`+326.0 MiB`）**，较前置 `m2v` 基线净增 **`+220,897,280 B`（`+210.7 MiB`）**，动态接管 29 段 outside 内存 / `1,602 MiB`，`0` 拒绝，`0` panic / `0` SError / `0` SMMU / `0` TZ fault）；支持从 ABL FDT 动态适配 8/12/16 GiB。
  - Wi-Fi / 外设复核：R8c–R16 全程 `ShengUfs` 多 UPL DMA 修复有效，`en0` 正常关联取址并可实时拉取网络天气；蓝牙、UFS、触控、HID、USB-CDC、音频与显示全部零功能报错。
- **任务清单**：
  - [x] 完整盘点 `uefi-sheng`、EFI Final MemoryMap、设备树 `/reserved-memory` 与 `DarwinBoot`/XNU outside-table。
  - [x] R2 阶段回收：动态 FDT `LocateFirmwareFdt` HOB 修复、UEFI 常规可回收区段与 ABL payload disk（较 R1c `+212.1 MiB` → `7,585.5 MiB`）。
  - [x] R3 阶段回收：接入 UEFI `DBI Dump`（`15 MiB` 与 ABL `Free[]` 求交，`uefi-sheng@3dccc855`）与 `outside-unused-pil=1`，实机 `hw.memsize` 推进至 **`7,699.5 MiB`（`7.519 GiB`）**，29 段 / `1,602 MiB` 零 fault。
  - [x] 全量内核日志跨子系统审计与 Wi-Fi 多 UPL 回归根因修复（`UniXNU@8f64750e`、`UniXNU-sheng@7f866c9`）。
  - [x] 在 R8c–R16 连续复核 Wi-Fi、外设与 0 SMMU/TZ fault 稳定性（休眠/唤醒长周期专项留待后续长稳回归）。
- **验收标准**：`hw.memsize` 逼近硬件安全上限（~8 GB），连续运行无 panic、无 SMMU/TZ fault、无外设回归。

---

## 2. 总已用内存（3–4 GB，≤ 4 GB，逼近闲置 macOS-VM）、App 内存与 Wired 联合压降

- **进度状态**：已完成（R10b–R16 稳态均 `≤ 3.4 GiB`，远优于 `≤ 4 GB` 目标）
- **验证结果**：构建：通过；单测：通过；实机：通过（`sheng` R10b / R14 / R15 / R16 完整实机回归）
- **实测结果**：
  - **R14 `nm-desktop-r14` 结束态**：总已用 **`3.163 GiB`（`3.40 GB`）**，`swap = 0/0`。
  - **R15 `nm-interactive-r15` 4 轮 Minecraft 后空闲态**：总已用 **`3,011.2 MiB`（`2.941 GiB` / `3.16 GB`）**（`app 969.5 + wired 1,491.0 + comp 550.8 MiB`），`swap = 0.00M / 0.00M`。
  - **R16 `nm-interactive-r16` 5 轮 Minecraft 后空闲态**：总已用 **`3,231.7 MiB`（`3.156 GiB` / `3.39 GB`）**（`app 1,203.9` [`anon 1,208.6 - purge 4.7`] `+ wired 1,513.6 + comp 514.2 MiB`；按 `anon + wired + comp` 计 `3,236.5 MiB` / `3.161 GiB`），末槽 `wire = 1,141–1,149 MiB`（`~1.11–1.12 GiB`），`swap = 0.00M / 0.00M`。
  - **R16 `nm-desktop-r16`（简体中文界面，Chrome + 台前调度结束后 `mem-desktop-end`）**：总已用 **`3,466.1 MiB`（`3.385 GiB` / `3.63 GB`）**（`app = 1,313.9 MiB`、`wire = 1,607.6 MiB`、`comp = 544.6 MiB`），**`swap = 0/0`**；末槽 `t=363s` `wire = 1,141 MiB`（`1.114 GiB`）、`free = 4,428 MiB`，无 Wired 回弹。
- **任务清单**：
  - [x] 分场景采集 Wired、`App + Wired + Comp` 与全进程 `root-mem-top` 剖析。
  - [x] 落地 R2–R11 内存综合治理：`GpuAddon` `-28.6 MiB` 泄漏修复、`recommendedMaxWorkingSetSize` 预算、真实 `setPurgeableState:`、惰性 `_airCompiler`、`air_cache.cpp` `376 KiB` 索引 + `pread()`、`_pipelineCache` 硬上限、`unloadShaderCaches`、惰性 `lrz_scratch_bo` / 自适应 `PM4_RING`、Switch 惰性 COW unnest 守卫 + `80%` 清理预警 + 受限空闲压缩器（`UniXNU@b7a9d5b5` / `3c98b9ab`）、进程内存压力裁剪与 WS IOSurface LRU 调优（`NativeMetal@e573615` / `bf3ddde`）。
  - [x] 在 R10b / R14 / R15 / R16 `v25` 热缓存下复测桌面 / Chrome / 台前调度 / Minecraft，稳态总已用 **`2.941–3.385 GiB`**，末槽 Wired **`~1.11–1.12 GiB`（`1,141–1,149 MiB`）**不回弹，`swap = 0`。
- **验收标准**：总已使用内存稳定在 **`3–4 GB`（不得超过 `4 GB`）**，App 内存压降且 Wired 不回弹，`swap = 0`。

---

## 3. Shader Cache 实机完整编译与收口（Minecraft 前置硬门禁）

- **进度状态**：已完成（`195/195` + Pass 2 `256/256` + R10b–R16 跨重启 `v25` 零增量复用全部达成）
- **验证结果**：构建：通过；单测：通过；实机：通过（`sheng` R9m 全量预编译门禁 + R10b / R14 / R16 跨重启复用实机回归）
- **实测结果**：
  - **Build VM 语料预编译（`v25`）**：`air-cache-v25.nmpack` 打包 **`9,669` 条 `.nmir3`**（`48.16 MiB`），`Crashes = 0`；合并 `NativeMetal@3634eb1` 分阶段 `ir3_spill` 矩阵上限保护后，桌面图形 uber-shader 特化与 `MXI.framework` 均无溢出超时。
  - **`sheng` 实机 `195/195` 全量硬门禁（R9m `nm-shader-precompile.json`）**：
    - `libraries_done = 195 / 195`，`crashed_paths = []`（`0` 崩溃 / `0` 超时），`pass1_elapsed_s = 1571.24 s`，编译 `functions_compiled = 18,512 / 37,354`。
    - Pass 2 `NATIVE_METAL_AIR_CACHE_ONLY=1`：`pass2_ok = 256 / 256`、`pass2_fail = 0`、`pass2_timed_out = false`，耗时 `2,897.7 ms`（`100%` 磁盘命中）。
    - 系统级磁盘缓存最终落盘 **`62,200 → 62,428` 个 `v25` `.nmir3` 文件**（`~519 MiB`）。
  - **跨重启与跨语言切换复用验证（R14 & R16 `nm-desktop-r16`）**：`startup writable_air_v3 = 62,428 → desktop-end = 62,428`（**`.nmir3` 文件数净增 `0`**，英文切简体中文 `zh-Hans-CN` 后缓存文件数无增长），`0` GPU hang / `0` fault，`msgbuf` 内核 GPU 报错 `0` 且 `WindowServer`/`Chrome` 致命 `nmv2-err = 0`（`100%` 磁盘命中指标限定于上述 Pass 2 `NATIVE_METAL_AIR_CACHE_ONLY=1` `256/256`）。
- **任务清单**：
  - [x] 完成 `26C5035r` 全量语料 `v25` 预编译打包（`9,669` 条目，`0` 崩溃）与 `MPSMatrix` / `MPSNDArray` / `MXI.framework` 根治。
  - [x] 在 `sheng` 实机完成 **`195/195`（`0` 崩溃、`0` 超时）+ Pass 2 `256/256` `100%` 磁盘复用**硬门禁。
  - [x] 跨多轮镜像重启（R10b / R14 / R16 含语言切换）验证 `writable_air_v3 = 62,428 → 62,428`（`.nmir3` 文件数净增 `0`）。
- **验收标准**：在 `sheng` 实机完整编译通过 `195/195` ShaderCache、Pass 2 `100%` 磁盘复用、跨重启复用验证通过（缓存文件数净增 `0`）、零驱动编译报错。

---

## 4. 全局 120 Hz、全场景系统动画与 Chrome 液态玻璃（≥ m2v 基线）优化

- **进度状态**：已完成（Chrome 稳定 `~50 FPS` 全面反超 `m2v` `+14%`；简体中文桌面 UI 实机验收通过）
- **验证结果**：构建：通过；单测：通过；实机：通过（`sheng` R6–R16 完整实机回归，含最终 `nm-desktop-r16`）
- **实测结果**：
  - **`Obs5Bench 9/9 PASS`**（`7shapes_exact_tol_0` 零误差）；`obs5_blur_chain_3k_window` **`119.50 FPS`**（`P50 = 8.344 ms`）；`[mfb lag] bin0` `81.67%`（显示 IRQ `97.5–99.0%`）。
  - **Chrome 158/159 液态玻璃（大幅超越 `m2v` `43.80 FPS` 最高基线）**：
    - R14 `nm-desktop-r14`：`chrome_complex_scroll = 50.01 FPS`，`chrome_complex_warm = 359 ms`，`0` `exit(34)`，`0` hang/fault。
    - **R16 `nm-desktop-r16`（最终简体中文桌面回归）**：**`chrome_complex_scroll = 49.97 FPS`（span `50.28 FPS`）**，`200/203` 去重帧（**`1.48%` 重复帧，历史最低**），`P50 = 16.767 ms`，`drops = 0`，像素校验 `PASS`（较 `m2v` `43.80 FPS` 领先 **`+6.17 FPS / +14.1%`**）；**`0` `exit(34)`**、`0` Chrome GPU 崩溃。
  - **台前调度与驱动健康（R16 `nm-desktop-r16`）**：
    - 台前调度 `7/8 PASS`（`访达` `stage_switch_4 = 39.35`、`stage_switch_6 = 46.57`、`stage_switch_8 = 41.10 FPS`，`P50 = 16.55–16.69 ms`；仅 `stage_switch_2` 在切换瞬时 `outVisible=1` 并于 `+0.5s` 恢复为 `inVisible=1 outVisible=0`，视觉无异常）。
    - **`Method 21 (SubmitNative)`**：`5,744` 次调用 `0` 失败，平均 **`175 us/submit`**（历史最快，较 R14 `215 us/submit` 再降 `18.6%`）；`sskip = 14,081 BOs / 29.7 GiB`。
    - **`[gpu recovery]`**：`hangs=0, restarts=0, failed=0, faults_ended=0`；**`[gpu preempt]`**：`2,138 / 2,138`（`100.0%`，`0` fault / `0` rescue）；`[mfb c2]` `col=1985/1985 dsi=1985/1985 err=0x0`；`msgbuf` `panic/SError/OODMEM/gpu_seatbelt_deny` 与 `WindowServer`/`Chrome` 致命 `nmv2-err` 全 `0`（不含历史无害的 `MTLBinaryArchive`/`replayd` `imgBlk` oslog 记录）。
  - **简体中文桌面 UI 实机核验（R16）**：已切换系统与用户默认语言至 `zh-Hans-CN` / `zh_CN`，R16 桌面截屏目视确认菜单栏、访达（Finder）、天气/日历/照片小组件与 Dock 全链路渲染干净无乱码、无花屏。
- **任务清单**：
  - [x] 完成 `origin/2077` 双亲合并、`UniXNU-caihong` 与 Switch iPadOS 安全性能优化移植（`Adreno740` 物理页索引 O(pages) 别名预检 `b63099b`、批量缓存维护 `544a097`、`GopFramebuffer` `RelbufInfo`、`sched_clutch` UI 关键线程组）。
  - [x] 彻底修复 Chrome 158/159 `exit(34)`，液态玻璃滚动稳定 **`50.0 FPS`**（领先 `m2v` `43.80 FPS` `+14%`）。
  - [x] 收口 `Obs5Bench 9/9 PASS` 并完成 R14 / R16 简体中文桌面回归验证（`0` GPU hang / `0` `WebKit.GPU` hang / `0` Seatbelt 拒绝）。
- **验收标准**：Chrome 硬件加速不回退 SwiftShader 且液态玻璃成绩显著超过 `m2v` 基线，全场景系统动画 0 GPU hang / 0 视觉回归并向 120 Hz 收敛。

---

## 5. Minecraft 历史验收（NativeGPU R11–R16，HMCL 离线启动，目标 90–120 FPS）

- **进度状态**：已完成 NativeGPU R11–R16 阶段优化闭环（天际仰角 120 Hz 管线天花板实测 `110–115 FPS`，`17,810` 次 GPU 作业中超过 `16 ms` 的计数为 `0`；截至 R16，同视角 `renderDistance=8` 稠密森林较 R11c 提升 `2.65×–3.0×` 至 R16 `1524×1016` `79–83 FPS` [R15 `80.0–83.5 FPS`、峰值 `84`]、R15 原生 3K `50.0–51.0 FPS` [峰值 `54.5 FPS`]，该轮尚未在稠密森林视角触及 90–120 FPS 目标；后续独立迭代进展见下文）
- **验证结果**：构建：通过；单测：通过（`cargo test --workspace` `103/103`、`pm4_a740_test` ASan/UBSan、`run_objc_tests.py` `-Werror` 全绿）；实机：通过（`sheng` NativeGPU R11–R16 多轮 `nm-interactive` 实机测量与目视截屏校验）
- **关键工程突破（NativeGPU R11 → R16）**：
  - **OpenGL-over-Metal 实机打通（R11）**：`UniXNU-sheng@d5dc6ea`（`AGXAccelerator` 广播 `IOGLBundleName = AppleMetalOpenGLRenderer`）、`Adreno740@f85a890`（`IOAccelSurface` / `IOSurfaceSendRight` GL Drawable Broker）、`NativeMetal@add7149` / `3d25737` / `43b7461`（解决 `IOSurfaceIsInUse` 死锁、GLCoreIR/GLIR → AIR 编译、Y-flip/空视口与插件数据尺寸兼容）。
  - **CPU/GPU 热路径深度压降（NativeGPU R12 → R16）**：
    - `6de1a88`：GL Drawable GMEM/WC 优化、反射驱动 bindless 脏标记与瞬态池化。
    - `c229e9e`：Compute bindless 优化、异步 GL 提交、批量回收与 Managed NoCopy `cpu_tag`。
    - `02bc486`：消除每提交堆分配、纯索引绘制合批与叶锁 `didModifyRange:` 快路径。
    - `7ad5167`（R15）：用户态未修改 Managed NoCopy `make_gpu_visible` dcache 清理跳过（`sskip` 跳过率 **`96.3%`**）、64B bindless 描述符切片、单锁计算批提交、每 CB 自适应本地子块 Arena 与条件变量等待计数优化。
    - `b264bf8`（R16）：修复 GMEM CSR `reloc_offsets` TLS 构建（根除 R15 早期启动单次 fence hang）、范围化 `didModifyRange:` `dc cvac`（`make_gpu_visible_range`）、`HazardTracker` `HeapRange` O(1) 读后读与 2 槽 MRU 缓存、零拷贝借用 PM4 TLS 发射及零分配 lease 祖先/GMEM TLS 缓冲。
- **实机量化对比（`sheng`，macOS 27.3 `26C5035r`，`GopFramebuffer` `[mfb c2]` 实际显示帧率，全部截屏目视无异常、`0` `java nmv2-err`、`swap = 0.00M`）**：

  | 场景与配置 | 视角条件（目视核验） | R11c 基线 | R15 (`7ad5167`) | R16 (`b264bf8`) | GPU 延迟 / 稳定性 |
  | --- | --- | --- | --- | --- | --- |
  | Fabric+Sodium+Lithium `1524×1016` Retina（`renderDistance=8`，G1GC + 前台 QoS） | 稠密森林同视角（apples-to-apples） | ~28 FPS | **80.0–83.5 FPS**（峰值 84，`Cortex-X3` 降频 2.34 GHz 下） | **79.0–83.0 FPS**（`Cortex-X3` 2.957 GHz；视角微抬至半天际 `96.0 FPS`） | `99.1–99.3% < 8 ms`，`0 > 100 ms`，`sskip 96.3%`（`+95.65 GiB`），启动及全部 3 轮 `1524×1016`（`48,647` 作业）`0` hang / `0` fault |
  | Fabric+Sodium+Lithium `1524×1016`（120 Hz 管线天花板实测） | 天际仰角（显式区分于稠密森林目标视角） | 未测 | 未测 | **110.0–115.0 FPS**（`688.2 sub/s`） | `17,810` 次 GPU 作业耗时 **`0 > 16 ms`**、`99.3% < 8 ms`（GPU 作业延迟指标），`0` hang / `0` fault |
  | Fabric+Sodium+Lithium 原生 3K（`3048×1706`） | R15 为稠密森林同视角；R16 为天际仰角 | 19.14 FPS | **50.0–51.0 FPS**（峰值 **54.5 FPS**，`2.65×`，稠密森林） | 60.0–62.0 FPS（天际仰角，`th = 555`） | `0 > 100 ms`，`0` fault（R16 Run 4 `3k-qos` `slot 173 t=348s` 出现 1 次抢占切换超时恢复 `fence=51319`, `guilty=0, failed=0`，全程 `16,220/16,221` 抢占） |
  | Vanilla `1.21.4` 原生 3K（`3048×1706`） | 稠密森林同视角 | ~11–12 FPS | **22.0–24.0 FPS**（`2.0×`） | **22.0 FPS** 稳定平台 | `0 > 100 ms`，`0` hang / `0` fault |

- **瓶颈说明与后续进展**：
  - 在 R15 符号化采样中，约一半主线程采样位于 Java JIT 生成的游戏代码或 JVM 执行路径；GPU 与 NativeMetal 管线在天际仰角已测得 `110–115 FPS`（`17,810` 次 GPU 作业中超过 `16 ms` 的计数为 `0`）。后续 Minecraft R1–R12 专项迭代已实测分域温控、Prime X3 放置、CLPC WFI 核心降推荐与缓存提交路径优化，实机结果见 [SHENG_MC120_OPTIMIZATION_REPORT.md](SHENG_MC120_OPTIMIZATION_REPORT.md)；面向持续 `≥118 FPS` 与原生 3K `≥90 FPS` 的剩余提案见 [../native-metal/SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md)。
- **任务清单**：
  - [x] 备齐 macOS ARM64 版 **HMCL**、Zulu 21 FX、离线 `Minecraft 1.21.4` 双配置（Vanilla / Fabric+Sodium+Lithium）与自动化基准脚本。
  - [x] 合入 `AppleMetalOpenGLRenderer` 兼容性、Drawable Broker 与 NativeGPU R11–R16 全链路性能优化并通过全部主机测试。
  - [x] 通过 `195/195` ShaderCache 硬门禁后，在 `sheng` 实机完成 R11c → R16 多轮双配置实机评测、截屏视觉核验与内存/稳定度验收（R16-0 彻底消除早期启动 hang，启动及全部 3 轮 `1524×1016` 共 `48,647` 作业零 hang/零 fault；R16 Run 4 `3k-qos` `slot 173 t=348s` 仅 1 次抢占切换超时无损恢复 `guilty=0, failed=0`）。
- **本轮验收结果**：HMCL 离线启动进图稳定运行，画面目视无异常、0 崩溃 / 0 SMMU fault；天际仰角 120 Hz 管线天花板实证 `110–115 FPS`（`17,810` 次 GPU 作业中 `0 > 16 ms`），稠密森林 `renderDistance=8` 实景达 R16 `1524×1016` `79–83 FPS`（R15 `80.0–83.5 FPS`、峰值 `84`）与 R15 原生 3K 平均 `50.0–51.0 FPS`（峰值 `54.5 FPS`）。
