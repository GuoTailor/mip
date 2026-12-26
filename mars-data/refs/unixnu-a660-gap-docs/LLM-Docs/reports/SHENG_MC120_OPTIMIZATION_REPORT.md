# `sheng` Minecraft R1–R12 实机优化报告

> **Language**: 简体中文 | [English](../en/reports/SHENG_MC120_OPTIMIZATION_REPORT.md)

- **合入状态**：已合入上游 `UniXNU/*:main`（`Merged`：`UniXNU/Adreno740#37`、`UniXNU/UniXNU-sheng#171` + `#177`、`UniXNU/NativeMetal#69` + `#70`、`UniXNU/UniXNU#351`）
- **验证对象**：基于 §1 四仓本地提交构建的 R12 最终候选镜像
- **验证结果**：构建：通过；单测：通过（主机 ASan/UBSan + `Adreno740` 8/8 单测 + `NativeMetal` Rust 单测 + `porting-record.py check`）；实机：通过（R1–R12 多轮实机回归，镜像通过 RAM `fastboot boot` 启动，日志通过只读 TWRP 采集，测试期间未刷写 UFS）
- **证据类型**：跨仓源码审查 + 构建/单测 + R1–R12 实机回归与同次启动 A/B 对照
- **核心实机结论（R12 最终候选）**：
  - `1524×1016` 动态 `5.6 m/s` 渲染森林（连续两轮 90 s 奔跑扫视）：32 s 连续窗口均值 **`96.19` / `95.72 FPS`**，末段 16 s 稳定段均值 **`101.62` / `102.81 FPS`**，2 s 槽峰值 **`115.5` / `112.0 FPS`**；`41,676` 个动态 GPU 作业中超过 `8 ms` 的计数为 `0`，完成侧缓存维护 `[maint] complete = 0 ops / 0 KiB`。
  - `1524×1016` 静态森林：冷启 10 s 均值 **`96.60 FPS`**（峰 `101.5`），热稳前段 12 s **`98.00 FPS`**（峰 `102.5`）、后段 12 s **`97.42 FPS`**（峰 `101.0`）；同架构 R9–R11 热稳复测曾达 `101.40–105.30 FPS`（峰 `113.0`）。
  - `3048×2032` 静态 3K：10 s 均值 **`59.80 FPS`**（峰 `61.5`，超过 `16 ms` 的 GPU 作业数为 `0`）。
  - 注：本报告记录 R1–R12 本地实机已达成结果，不等同于路线图中的长期门禁（`≥118 FPS` 持续 20 分钟热稳态与 3K `≥90 FPS`，见 [SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md) §5）。
- **测试平台与默认基准配置**：
  - **硬件与系统**：Xiaomi Pad 6S Pro（`sheng`，SM8550-AB：`cpu0–2` `3×A510` 位于 `VDD_APC0`，`cpu3–4` `2×A715` + `cpu5–6` `2×A710` + `cpu7` `1×Cortex-X3` 共享 `VDD_APC1`；Adreno 740 `0x43050a01`；8 GiB LPDDR5X；面板尺寸 `3048×2032 @ 120 Hz`），macOS 27.3 `26C5035r` / XNU 12377。
  - **软件与游戏配置**：Minecraft `1.21.4`（`1.21.4-fabric-perf`）、`Fabric Loader 0.20.1`、`fabric-api 0.119.4+1.21.4`、`Sodium 0.6.13+mc1.21.4`、`Lithium 0.15.3+mc1.21.4`、ARM64 `Java 21`（G1GC，堆上限 `max_mem_mib=2048`），固定 `ShengBenchWorld` 稠密森林，`renderDistance=8`，`enableVsync=false`。
  - **分辨率区分**：面板物理尺寸固定 `3048×2032`；Retina 档逻辑窗口 `762×508`、渲染目标 `1524×1016`；原生 3K 档逻辑窗口 `1524×1016`、渲染目标 `3048×2032`（历史 R15 3K 森林对照使用 `3048×1706` 窗口，单列不混算）。
  - **桌面与动态基准条件**：默认关闭台前调度与活动监视器（个别早期轮次例外在表内逐条标出）。动态基准脚本每 tick 前进 `0.28` 格（按 20 TPS 折合 `5.60` 格/秒，对应原版奔跑速度；单轮未单独记录实时 MSPT/TPS），在 `Y=92`、`pitch=0` 沿 `±25°` 偏航扫视运行约 `90 s`（单轮总位移 `327–351` 格，折合 `20.4–21.9` 个 16 格等效区块宽度）；帧率表取预热后 `32 s` 连续窗口及其末段 `16 s` 稳定段，起止两张截屏均经目视核验在采样时刻显示已完整加载的稠密森林、无未加载虚空。
  - **R12 实际内核启动参数**：`cpufreq=4 vsync=120 vsync-fixed=1 ca-triple-buffer=1 ca-free-wakeup=1 outside-unused-pil=1 edge-prime-cpu=7 edge-pe-spill=0 gpu-power=9 gpu-metal=1 fb-gpu=1 fb-bgra=1 gpu-dcvs=1 gpu-addon=1 ci-mps=0`，叠加内核内置 `armcpu-edge=1 cpufreq-boost=1 thermal=1 thermal-level=1`；未显式传入 `gpu-dcvs-min`（因此 `GpuPowerProbe.cpp` 采用本地默认 `floor=3` / `activeMin=3` 即 `348 MHz`、`displayTop=0`、`thermal=1`、`span=3`），`CpuFreqProbe.cpp` 采用本地默认 `edge-gold-lmh-shed=1`、`cpufreq-e-shed=1`、`cpufreq-d1-lmh-cap` 省略默认 `2323200 kHz`，用户态未设置 `NM_V2_*` 覆盖项。全部参数定义、上游对照与回退设置统一维护在 [GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md)。
- **关联文档**：剩余路线提案与长期门禁见 [SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md)，此前 NativeGPU R1–R16 实机快照见 [TestTodo.md](TestTodo.md)，参数与环境变量权威手册见 [GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md)。

---

## 1. 四仓基线与 R12 已合入提交汇总

以下四仓已按自底向上顺序通过 PR 合入 `UniXNU/*:main`（其中前置依赖 [UniXNU/UniXNU-sheng#171](https://github.com/UniXNU/UniXNU-sheng/pull/171) 与 [UniXNU/NativeMetal#69](https://github.com/UniXNU/NativeMetal/pull/69) 已先行合入）：

| 仓库 | 合入前 `origin/main`（完整 40 位 SHA） | 最终合入 `main`（完整 40 位 SHA） | 关联 PR 与核心改动范围 |
| --- | --- | --- | --- |
| `UniXNU/UniXNU-sheng` | `1dea4c6533b7d178e31292dac2dd1970ceebf487` | `632d260efe314b07a481d260367b4d4984a2c4b2` | [PR #171](https://github.com/UniXNU/UniXNU-sheng/pull/171)（`6e26fe4b50e0852ba8deb6a1b1f5fb3dae39acf3`）+ [PR #177](https://github.com/UniXNU/UniXNU-sheng/pull/177)：`ThermalPolicy.h` 分域温控与 `d0`/`d1` 效率拐点策略、多源 `ThermalLevel`、`CpuFreqProbe.cpp` 解耦提交计数与 WFI 核心降推荐、`GpuPowerProbe.cpp` 取消显示活动默认满频投票并新增温控上限、`sheng-edge-prime-cpu.patch` Prime X3 保留与 `edge-gold-lmh-shed=1` 默认固定 `0xBFu`、ASan/UBSan 主机测试与 `porting.toml` 记录对齐（相对 R12 实测代码无代码变更） |
| `UniXNU/NativeMetal` | `f884d7ea60213e366d6b3da4d3427ac151b41ad2` | `e6fc48081f8ccf01c17d11fe4aabb98128549158` | [PR #69](https://github.com/UniXNU/NativeMetal/pull/69)（`47bc91567553c7e01023f374b51a445cd64d4f5d`）+ [PR #70](https://github.com/UniXNU/NativeMetal/pull/70)：非合成器客户端 IOSurface 可选 WB-IS RW 一致性导入、`NativeAdrenoMapFlagRequireUncached` WC 导入探测跳过提交侧 `dc cvac`、合格 OpenGL 命令缓冲内联提交、每队列 OQ scratch 空闲表、64 槽 `ro_cache` 与 16 槽 `domain_cache`、选择性描述符清零与延迟 CB 集合初始化 |
| `UniXNU/Adreno740` | `a8a41de8c65c903887083ad7e02ef2b69ab8cbde` | `fabdf173f4de125f4e5d09c961539658694e95f6` | [PR #37](https://github.com/UniXNU/Adreno740/pull/37)：导出 `native_adreno_submit_count()` 与 GPU 渲染线程调度钩子、默认 `gpu-impw-seed-skip=2`、Ring 1 `1.2 ms` 最小时间片、可选 WB-IS 客户端导入与 `NativeAdrenoMapFlagRequireUncached` 探测、分两阶段退休（在释放 `g.lock` 后执行完成侧 `dc civac` 并施加跨 VM 提交排斥） |
| `UniXNU/UniXNU` | `f383c9fad229bee0e9b2161fd05c6eaf78bc858e` | `3014db88f04d6a4c8cb58220264a900eb068f51a` | [PR #351](https://github.com/UniXNU/UniXNU/pull/351)：组件清单与子模块指针单提交更新为已合入的 `UniXNU/Adreno740#37` 最终提交 `fabdf173f4de125f4e5d09c961539658694e95f6` |

---

## 2. 实机性能演进（历史 R15/R16 对照 → Minecraft R1–R12）

本节帧率均采用显示端 `GopFramebuffer` `[mfb c2]` 确认翻页帧率（按 2 s 采样槽统计；`WindowServer` 提交率仅作同窗辅助核对，不替代显示翻页计数）。历史 NativeGPU R15/R16 为早期本地集成镜像快照（见 [TestTodo.md](TestTodo.md)），不代表当前上游 `origin/main`。

### 2.1 静态稠密森林与原生 3K 对照

| 轮次 | 场景与渲染目标 | 窗口长度 | 全窗均值（FPS） | 稳定段（时长 / 均值 FPS） | 2 s 槽峰值（FPS） | 改动与关键观测 |
| --- | --- | --- | --- | --- | --- | --- |
| **历史 R16** | `1524×1016` 森林（`qos`/`qos2`，冷热未拆分） | 见 `TestTodo.md` | `79.0–83.0` | 未记录 | 未记录 | 早期本地集成镜像；`over_any` 将 `d1/d2` 压至 50%，`d0` 仍满频 `2016 MHz`；`publish` 子阶段 `172.4 µs/sub`，16k+ 抢占切换 |
| **历史 R15** | `3048×1706` 森林（历史窗口尺寸） | 见 `TestTodo.md` | `50.0–51.0` | 未记录 | `54.5` | 历史 3K 森林对照（与 R1–R12 的 `3048×2032` 渲染尺寸不同，不直接做差） |
| **R1** | `1524×1016` 森林（冷启） | 20 s（前）/ 6 s（后） | `74.5`（前） / `79.5`（后） | 未记录 | `81.0` | 改动：分域温控、E 优先退频、去 GPU 默认显示顶票、`native_adreno_submit_count()`、`gpu-impw-seed-skip=2`、Ring 1 `1.2 ms` 切片。观测：`publish` 子阶段降约 72×（`172.4 → 2.4 µs/sub`），稳态 0 抢占；但 CPU 7 忙度跌至 39–59%（Render 仍迁移至 Gold）。*（同次启动 3K `3048×2032` 测得 `58.2–59.5 FPS` 为天际仰角，不计入森林序列。）* |
| **R2** | `1524×1016` 森林 / `3048×2032` 3K 森林 | 20 s / 16 s | `71.5–77.0` / `45.0–48.1` | 未记录 | `79.5` / 未记录 | 改动：`d2` 100% 帧地板、OQ scratch 空闲表、`commitAndWaitUntilSubmitted` 优化。观测：`pool_h=0`，Wired `-134 MiB`；`sched_edge` 空闲窃取仍使 CPU 7 仅 40–52% 忙 |
| **R3** | `1524×1016` 森林 / `3048×2032` 3K 森林 | 18 s / 14 s | `86.8` / `51.0` | 未记录 | `92.5` / `52.5` | 改动：CPU 7 `bound_runq` 绑定防窃取 + 合格 GL 内联提交。观测：CPU 7 `cpu_busy_pm[7]` 中位升至 `978‰`、提交线程条件等待归零，1524 增 `+13–15 FPS`；暴露热态 `d2` LMh 压频 |
| **R4** | `1524×1016` 森林（同机热启） / `3048×2032` 3K 森林 | 20 s / 14 s | `83.8` / `47.4` | 未记录 | `87.5` / `51.5` | 改动：非 RT 完成执行器、批量脏 BO、试行 `d1` 软件退频至 `2054 MHz`。观测：**硬件负结果**：共享 `VDD_APC1` 下 `d2=2956 MHz` 时硬件仍将 `d1` 维持在 `2592 MHz`；`[submit us]` 总耗时降至 `12.86 µs/sub` |
| **R5** | `1524×1016` 冷 / 热；`3048×2032` 3K | 14 s / 16 s / 14 s | `82.36` / `88.38` / `54.71` | 未记录 | `90.5` / `92.0` / `56.5` | 改动：非合成器 IOSurface WB-IS 一致性 + 锁外两阶段退休 + UT/BG 留驻 A510。观测：**完成侧 `[maint] complete` 从 R4 的 `10.47–12.88 GiB` 降至 `0 ops / 0 KiB`**；热稳态 GPU 作业 `0 > 8 ms` |
| **R6** | `1524×1016` 冷 / 热；`3048×2032` 3K | 10 s（稳）/ 8 s（稳）/ 18 s | `86.63`（19 s） / `88.72`（18 s，含台前调度倾斜） / `56.06` | `10 s: 93.80` / `8 s: 94.00` / 未记录 | `95.5` / `107.0` / `58.0` | 改动：`NativeAdrenoMapFlagRequireUncached` 提交侧探测跳过 `dc cvac`、`PrepareScratch` 池化、`d1` LMh 上限 `2188–2323 MHz`。观测：`NativeMetal` 主线程采样占比从 R5 `21.4%` 降至 `9.4%`；热稳态首次出现 `>100 FPS` 槽峰值 |
| **R7** | `1524×1016` 冷（后台含活动监视器） / 热（干净桌面）；`3048×2032` 3K | 12 s / 16 s / 18 s | `86.75` / `91.94` / `54.17` | 未记录（热稳全窗 min `90.0`） | `92.5` / `94.0` / `58.5` | 改动：阻断多核 Gold 活跃时 `d2` 的 `3187.2 MHz` Turbo 升压请求、64 槽 `ro_cache` / 16 槽 `domain_cache`、选择性描述符清零。观测：热稳 16 s 全窗区间 `90.0–94.0 FPS`；3–4 个 Gold 满载下 `d2` 仍均值 `~2686 MHz` |
| **R8** | `1524×1016` 冷 / 热；`3048×2032` 3K | 16 s / 18 s / 11 s | `73.19` / `90.50` / `48.27` | 未记录 | `77.5` / `93.0` / `55.0` | 改动：首次引入 CLPC WFI 核心降推荐（停双 A710 `0x9Fu`）+ `edge-gold-spill-e=1`。观测：**负结果**：`d2` 在冷启 11/11 样本保持 `2956.8 MHz`（电池温度 `31.3 °C`），但 `WindowServer` 抢占 CPU 7 且 2×A715 饥饿导致帧率反降 |
| **R9** | `1524×1016` 冷 / 热 / 热复测；`3048×2032` 3K | 20 s / 30 s / 32 s / 12 s | `93.10` / `97.43` / `101.66` / `57.08` | `8 s: 101.50` / `24 s: 99.92` / `20 s: 105.30` / `6 s: 59.83` | `102.5` / `107.0` / `113.0` / `61.5` | 改动：`sheng_prime_reserved_for_render` 将 `WindowServer` 导至 A715 并行 + 改为默认单核 A710 降推荐（`0xBFu`）。观测：静态 `1524` 稳态突破 `100 FPS`（复测 20 s 连续 `105.30 FPS`，峰 `113.0`），3K 峰 `61.5 FPS` |
| **R10** | `1524×1016` 冷 / 热（前 / 后）；`3048×2032` 3K | 16 s / 12 s & 10 s / 10 s | `86.94` / `86.92 & 88.90` / `60.10` | 未记录 / 未记录 / `8 s: 60.38` | `94.0` / `91.0 & 93.5` / `60.5` | 改动：自适应 `0xBFu→0x9Fu` + 解除 `d0` 限频放至 `2016 MHz`。观测：**负结果**：`d0` 拉至 `1730–2016 MHz` 伴随 `d2` 下跌并在静态热稳 10/11 样本误触发 `0x9Fu`，静态退步 `11–15 FPS`；3K 达 `60.10 avg / 60.5 peak`（`0 > 16 ms`） |
| **R11** | `1524×1016` 冷 / 热（前 / 后）；`3048×2032` 3K | 12 s / 12 s & 10 s / 10 s | `98.00` / `97.00 & 101.40` / `59.10` | 未记录 | `102.5` / `102.0 & 104.5` / `61.5` | 改动：`d0` 效率拐点上限（`1344/1017.6/902.4 MHz`）+ `0xBFu` 主态 + `d1` 限频修剪 `2054.4 MHz` + 保守后备 `0x9Fu`。观测：静态热稳恢复 `101.40 avg / 104.5 peak`，`0xbf` 11/11 零误触 `0x9f` |
| **R12（最终候选）** | `1524×1016` 冷 / 热（前 / 后）；`3048×2032` 3K | 10 s / 12 s & 12 s / 10 s | `96.60` / `98.00 & 97.42` / `59.80` | 未记录 | `101.5` / `102.5 & 101.0` / `61.5` | 改动：默认 `edge-gold-lmh-shed=1` 切为固定 Stage-1 `0xBFu`（`=3` 保留自适应）。观测：三静态场景 `0xbf` 31/31（`0` `0x9f`），1524 `0 > 8 ms`，3K `0 > 16 ms`，`[maint] complete = 0 ops / 0 KiB` |

### 2.2 真实渲染稠密森林 `5.6 m/s` 动态奔跑扫视（`1524×1016`）

*注：R9 首次尝试 `0.85 blocks/tick`（`17.0 m/s`）直线飞行跑赢单人区块生成并进入未加载虚空，该组数据已作废；下表全部采用 `0.28 blocks/tick`（按 20 TPS 折合 `5.60 m/s`）且起止双截屏均为完整渲染森林的有效测试。*

| 轮次与跑次 | 总位移（等效 16 格区块） | 采样掩码 `rec_mask` | 预热后连续窗口（时长 / 均值 FPS） | 末段稳定段（时长 / 均值 FPS） | 2 s 槽峰值（FPS） | GPU 作业 / 维护与关键观测 |
| --- | --- | --- | --- | --- | --- | --- |
| **R9 跑 B** | `351.05` 格（`21.9`） | `0xbf` 16/16 | `38 s`: `71.89` | 未记录 | `90.5` | `26,612` 作业 `0 > 8 ms`，`[maint] complete = 0 KiB`；3 核 Gold 满载下 `d2` 均值 `2491.2 MHz` |
| **R9 跑 C** | `326.67` 格（`20.4`） | `0xbf` 17/17 | `30 s`: `89.03` | `14 s`: `94.21` | `98.5` | `25,779` 作业 `0 > 8 ms`，`[maint] complete = 0 KiB`；`d2` 均值 `2579.6 MHz`（C2 降载后回升至 `2592–2956.8 MHz`） |
| **R10 跑 1** | `330.41` 格（`20.7`） | `0x9f` 15/16 | `34 s`: `84.85` | `28 s (≥80)`: `88.00` | `97.0` | `20,117` 作业 `0 > 8 ms`；`d0=1783 MHz`，`[submit us]` 降至 `12.17–13.14 µs/sub`，G1GC safepoint 与 OpenAL 锁等待下降 |
| **R10 跑 2** | `334.42` 格（`20.9`） | `0x9f` 15/17 | `34 s`: `83.41` | `30 s (≥80)`: `84.77` | `91.5` | `20,196` 作业 `0 > 8 ms`；同次启动对照见 `d0=2016 MHz` 时 `d2=2342.4 MHz` vs `d0=787.2 MHz` 时 `d2=2956.8 MHz` |
| **R11 跑 1（`0xbf`）** | `337.02` 格（`21.1`） | `0xbf` 16/16 | `32 s`: **`96.41`** | `16 s`: **`102.69`** | **`112.0`** | `20,981` 作业 `0 > 8 ms`，`[submit us] 11.93 µs`，`[maint] complete = 0 KiB`；`d0=1015 MHz`，`d2=2687 MHz` |
| **R11 跑 2（`0x9f`）** | `333.08` 格（`20.8`） | `0x9f` 15/17 | `32 s`: `85.36` | 未记录 | `92.0` | **同次启动 A/B 负对照**：与 R11 跑 1 同镜像同路径，尽管 `d2` 均值更高（`2707` vs `2687 MHz`），误锁 `0x9f` 后 32 s 全窗均值仍低 **`11.05 FPS`**（Render `cv` 等待 `0.7% → 8.6%`） |
| **R12 跑 1** | `337.37` 格（`21.1`） | `0xbf` 17/17 | `32 s`: **`96.19`** | `16 s`: **`101.62`** | **`115.5`** | `20,842` 作业 `0 > 8 ms`，`[submit us] 12.12 µs`，`[maint] complete = 0 KiB`，`d0=974.7` / `d2=2709.5 MHz` |
| **R12 跑 2（热态连测）** | `338.98` 格（`21.2`） | `0xbf` 16/16 | `32 s`: **`95.72`** | `16 s`: **`102.81`** | **`112.0`** | `20,834` 作业 `0 > 8 ms`，`[submit us] 11.95–12.00 µs`，`[maint] complete = 0 KiB`，`d0=888.0` / `d2=2784.0 MHz`（`2956.8 MHz` 占 10/16 样本） |

---

## 3. 核心机制与代码实现总结

1. **分域温控曲线、PR #171 压力分级与 `d0`/`d1` 效率拐点治理（`UniXNU-sheng/package/{ThermalPolicy.h,ThermalLevel.h,ThermalLevel.cpp,CpuFreqProbe.cpp}`）**：
   - 替换旧版 `over_any` 触发全 CPU 75%/50% 阶梯限频：`ThermalPolicy.h` 中 `d1` 在 `98–106 °C`、`d2` 在 `100–107 °C` 线性将非 Turbo 上限从 100% 降至 65%。PR #171 `ThermalLevel.h` 的 CPUSS 阈值保持 `90 / 95 / 108 °C`（各有 `2 °C` 迟滞），SoC `≥108 °C` **或**电池 `≥52 °C` 持续至少 3 秒进入 `SLEEPING` 并由 `ThermalLevel.cpp` 向 `IOPMrootDomain` 上报 `kIOPMOverTemp`。
   - DDR 热保护（`sheng_thermal_mem_update`）：`≥90 °C` 置位、`<85 °C` 清除、中间区间保持，输入为 `THERMAL_NONE` 时清除；激活期间将 `d0` 百分比上限收紧至 `66%`、`d1/d2` 收紧至 `85%`。E 核默认下限 `gEFloorKHz = 768000 kHz`（可由 `cpufreq-e-min` 覆盖），在非 Turbo 上限 `≥1500000 kHz` 且稀疏 LUT 守卫满足时保留该下限。
   - **效率拐点 `d0`/`d1` 上限**（基于 R10 同次启动中 `d0=2016 MHz` 与 `d2` 下跌强相关的观测，推断 SM8550 固件 LMh 存在整包共享功耗预算）：当启用且 `(framing || gold_shed >= 1) && d2_busy_pm >= 500`（并满足非 Turbo 上限条件）时，`sheng_d0_framing_cap_khz()` 按状态输出 `1344 / 1017.6 / 902.4 MHz`（调用方在交付频率低于 92% 时传入严重限频布尔值）；`sheng_d1_lmh_cap_khz()` 通过同样准入后，在多核 Gold 负载或 `d2` 受限时收紧至 `2323.2 / 2188.8 MHz`，若 `gold_shed >= 1` 且 `d2` 受限则再微修 1 档至 `2054.4 MHz`（下界守卫相应放宽至 `2054400 kHz`）。同时阻断多核 Gold 活跃时 `d2` 的 `3187.2 MHz` Turbo 升压请求。
   - **解耦提交帧计数**：`UniXNU/Adreno740`（`NativeAdrenoUserClient.cpp`）导出 `native_adreno_submit_count()`（当前基于上游 `main` 累加 `NativeAdrenoMethodSubmit=5` 与 `NativeAdrenoMethodSubmitManifest=19`，未来合入 [UniXNU/Adreno740#33](https://github.com/UniXNU/Adreno740/pull/33) Method 21 后仅需在驱动侧扩展计数），`CpuFreqProbe.cpp` 通过弱符号调用并豁免 `d0` 免受 60% 帧地板拉高。
2. **XNU 异构调度隔离与 CLPC WFI 核心降推荐（`UniXNU-sheng/patches/xnu-12377/sheng-edge-prime-cpu.patch` + `CpuFreqProbe.cpp`）**：
   - 补丁提供 8 槽无锁 seqlock GPU 渲染租约、`sheng_sched_note_gpu_client_thread()` 登记及 `sheng_prime_reserved_for_render()` 选核保护：在测试中将 Minecraft 渲染线程稳定留驻 Prime X3（CPU 7），同时把 `WindowServer` 导至 A715（`cpu3–4`）并行执行，减少对 CPU 7 的抢占；活跃渲染期还将 `UT`/`BG` 保留在 A510 并允许普通 `role == 0` 溢出队列向 E 核分流（`edge-gold-spill-e=1`）。
   - `sheng_gold_shed_update()` 仅在就绪、渲染活跃、`d2_busy_pm >= 500` 且 `(d2_clipped || d1_hot_cores >= 3)` 时激活：模式 `1`（R12 默认）选 `0xBFu`（仅降低 `cpu6` 推荐度，保留 `2×A715 + 1×A710 + 1×X3`，不进行物理下电），模式 `2` 选 `0x9Fu`，模式 `3` 自适应；停用、未就绪或 `pressure_level >= 3` 立即返回 `0xFFu`。`CpuFreqProbe.cpp` 仅在 `armcpu_cpu_init_completed != 0` 且释放 `gLock` 后调用 `sched_perfcontrol_update_recommended_cores()`。
3. **GPU DCVS 与 `NativeMetal` / `Adreno740` 缓存维护路径**：
   - `GpuPowerProbe.cpp` 默认关闭显示触发的顶票（`gpu-dcvs-display-top=0`；开启时需活动占比 `sumBusy/sumNs >= 3%` 且 `dispAgeNs <= 250 ms`），将默认活动下限设为 `max(floor, 3)`（`348 MHz`，原硬编码 `6 = 550 MHz`），并在 floor/touch/wake 之后单调施加 GPU 温控上限（启用 `gpu-dcvs-thermal=1` 时 `88 / 92 / 96 °C` 配 `2 °C` 迟滞分别限 7/6/4 档、`TRAPPING` 限 4 档；`SLEEPING` 恒限 1 档；快照未通过新鲜度检查时沿用先前 `lastThermalCap`）。
   - 缓存维护与提交优化分三部分协同：
     1. 非合成器客户端外部 IOSurface 可按 `gpu-import-rw-coherent=1` 与 `NM_V2_COHERENT_CLIENT_IOSURFACE` 请求 WB-IS RW 一致性导入（**严格排除 `WindowServer`/`backboardd` 扫描输出与 `ownerUncached` 表面**）；
     2. `NativeAdrenoMapFlagRequireUncached` 在 `Adreno740` 中校验导入的 RW 非一致性对象（要求 `wb=0, sh=2`，不符返回 `kIOReturnUnsupported`），使 `NativeMetal`（`NM_V2_SKIP_WC_IMPORT_MAINT`）在已验证的 WC/NC 表面（含合成器表面）上跳过冗余提交侧 `dc cvac`；
     3. `Adreno740` 将 `WorkComplete` `dc civac` 改为两阶段退休并在释放 `g.lock` 后执行（期间通过 `retire_in_flight` 阻断并发 `submit()` 保证跨 VM 别名安全），叠加 `gpu-impw-seed-skip=2`、`1.2 ms` Ring 1 最小时间片（`PreemptMinSliceDefaultUs=1200`，上限 `4000`，仅在 Ring 0 空闲时生效）、合格 GL 命令缓冲内联提交、OQ scratch 空闲表、64 槽 `ro_cache` / 16 槽 `domain_cache` 与选择性描述符清零，R5–R12 中完成侧 `[maint] complete` 降至 `0 ops / 0 KiB`，R12 稳态 `[submit us]` 维持 `11.95–12.12 µs/sub`。

---

## 4. 参数配置与回退参考

所有 17 项内核 boot-args 与 5 项 `NativeMetal` 进程环境变量的上游基线、本地默认值、有效范围、解析位置与回退方式统一归口维护在 **[GPU_BOOT_ARGS_REFERENCE.md](../m2v/GPU_BOOT_ARGS_REFERENCE.md)**（§3–§6），本报告不再重复建表。

- **生效时机**：内核 boot-args 在下次引导生效；用户态 `NM_V2_*` 环境变量在对应子系统首次初始化/读取时缓存（详见参数手册各条目解析规则）。
- **单开关对照边界**：即便将 `gpu-dcvs-display-top=1`、`gpu-dcvs-active-min=6`、`gpu-dcvs-span=1` 全部设回旧值，R12 `GpuPowerProbe.cpp` 的升降档门限（连续忙 `32 ms` vs 旧 `50 ms`、需求裕量 `115%` vs `110%`、降档比例 `85%` vs `80%`）仍与上游存在差异；单项开关适用于同镜像隔离对照，严格上游基线对比须使用上游构建。

---

## 5. 安全边界与自动化验证清单

1. **设计保留与代码可核验保护**：
   - **设计保留（未修改策略语义）**：Seatbelt 规则、TSENS 硬 trip、PMIC/电池保护、固件 LMh、共享 TCS 2 `AppsSmmuLock` + 轮询完成机制（不开启 `RSC_DRV_IRQ_ENABLE` bit 2）与 PR #171 `ThermalLevel.{h,cpp}` 原有触发逻辑均作为硬红线保留。
   - **代码分支已核验**：`ThermalPolicy.h` 在 `pressure_level >= 3`（`TRAPPING`/`SLEEPING`）立即撤销核心降推荐返回 `0xFFu`；GPU `SLEEPING` 恒限 1 档（即使 `gpu-dcvs-thermal=0`）；`ThermalPolicy.h` 与 `CpuFreqProbe.cpp` 强制执行稀疏 LUT 下界守卫与单调温控后置上限；`NativeMetal` 将 `WindowServer`/`backboardd` 排除出 WB-IS 客户端导入；`Adreno740` 在 `retire_in_flight` 期间串行化并发 `submit()`。
   - **测试流程约束**：全部 R1–R12 镜像均通过 RAM `fastboot boot` 启动、只读 TWRP 回收日志，测试期间未刷写 UFS。
2. **主机单测与 R12 全周期观测结果**：
   - **主机测试通过**：`check-thermal-level-host.py`（ASan/UBSan）、`check-thermal-policy-host.py`（ASan/UBSan + 20k 并发 seqlock 压测）、`check-cpufreq-snapshot-host.py`（ASan/UBSan，全部 14 场景含 `e-headroom-policy: 169` 与 `gold-shed-policy: 144` 项校验）、`porting-record.py check`（18 个结构化区域）、`Adreno740` 8/8 主机测试及 `NativeMetal` Rust 单元测试。
   - **R12 实机 566 s 全会话观测**：`0` panic、`0` SError、`0` OODMEM、`0` `gpu_seatbelt_deny`、`0` `ThermalTrap`、`0` `kIOPMOverTemp`、`0` `watchdog`、`0` `guilty`、`swap = 0.0 MiB`、电池温度收尾 `33.3 °C`；5 个测试场景共采集 `64/64` 个有效 `cpufreq` 掩码样本均为 `0xBF`；在 5 个稳态 Minecraft 测量窗口内 `0` GPU hang 与 `0` 显示回退（`fb`）（仅在 `1524-cold` 退出至 `3K` 启动的切换间隙出现 1 次可恢复 `hangs=1`、`restarts=1, failed=0, guilty=0` 及 `3K` 启动瞬态 `fb=2`）。
