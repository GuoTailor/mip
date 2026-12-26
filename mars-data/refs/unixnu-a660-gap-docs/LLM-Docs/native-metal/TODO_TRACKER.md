# `NativeMetal`（Adreno 740）桌面渲染进度与性能优化跟踪表

> **Language**: 简体中文 | [English](../en/native-metal/TODO_TRACKER.md)

- **更新时间**：2026-12-14
- **硬件安全限制**：`sheng` 仅使用 RAM `fastboot boot` 与只读 TWRP `dd`，禁止刷写或擦写 UFS
- **适用实机基线**：Xiaomi Pad 6S Pro（`sheng`，8 / 12 GiB，SM8550-AB，Adreno 740 `chip_id=0x43050a01`，`3048×2032 @ 120 Hz`），macOS 27.3 `26C5035r`
- **关键启动参数**：`gpu-metal=1 fb-gpu=1 fb-bgra=1 gpu-dcvs=1 gpu-addon=1 gpu-owned-coherent=1 ci-mps=0`（默认 `gpu_backend = "native"`）；120 Hz 实机基准详见 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)
- **上游代码基线**：`UniXNU/NativeMetal` 当前上游默认分支为 `main`；早期桌面点亮历史基线为 `feat/a740-bringup`（PR `#1`–`#18` 合入点 `e27eb323b04fa9c914827677c4e6a0851dbb6392`，其后推送 `nm01`–`nm04a` 变基提交 `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b` 与测试工具路径清理 `87877edc491c869bff5288178ee4d6609bce562b`；早期 PR 开发基线 `ed1ac63e`），Mesa 编译器锁版本 `85fda3b36405bcaea8bffc64aa4f2651dc90770d`
- **对标参考**：[README.md](README.md)（120 Hz 三档验收门槛）、[M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md)（`m2v` 实测帧率/延迟/内存基线）、[NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)（`nm01`–`nm04a` 实机优化报告）、[../reports/SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md)（Minecraft R1–R12 本地实机优化报告）、[SHENG_120FPS_ROADMAP.md](SHENG_120FPS_ROADMAP.md)（剩余路线提案）

---

## 1. 当前总体状态

### 桌面渲染与核心应用正确性收敛（Phase 3 / Phase 4 功能闭环）

- 进度状态：已合并（`UniXNU/NativeMetal#1`–`#18` 共 18 个 PR 已合入 `feat/a740-bringup` `e27eb323`，并已基于该合入点完成 `nm01`–`nm04a` 120 Hz 优化迭代并推送至 `87877edc`；另有少量 macOS 27 选择器与 CoreImage SPI 增量改动待按需对齐）
- 验证结果：构建：通过（macOS 27.3 `arm64e` release 驱动包，`air_cache_entries = 296`，零 `m2v`/`Turnip` 运行时依赖）；单测：通过（各 PR 对应 Rust `metal-plan` / `pm4_a740_test` ASan+UBSan / 实 Mesa `test_air_v6_unit` ASan+UBSan / ObjC++ 语法检查全过）；实机：通过（`sheng` 单轮实机验证）
- 证据类型：单轮实机（功能/视觉核验 + 裸 Metal / CoreAnimation / CoreImage 硬件微测）；早期单轮未记录 120 Hz 显示端量化指标，后续已在 `PERF-2` 与 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md) 中补齐。
- 结果：
  - 桌面全链路渲染正常：菜单栏透明、Dock 玻璃底板与全部图标、窗口圆角与阴影、音量 HUD、控制中心图标、Music 界面、Safari 网页与中文地址栏均无斜线、无空白方块、无缺失矢量。
  - 硬件微测通过：`MTLVertexFormatFloat2 -> float4` 中心像素读回 `(0.062500, -0.062500, 0.000000, 1.000000)`（匹配 Apple Silicon）；原生 `512×512` `CAShapeLayer`（默认及 `CA_DISABLE_GENERIC_SHADERS=1`）`inside_blue = 30172/30171`、`outside_nonwhite = 0`；`get_num_samples()` 在 `1× / 2× / 4×` 读回 `1.000 / 2.000 / 4.000`；`8 bpp` 私有纹理采样 `8/8` 格式通过；`CoreImage` 滤镜 `7/7` 非零；`32` 个自重叠帧缓冲读取三角形全部累加为 `32/255`；`300×150` 未对齐线性目标 `4× MSAA` 清除返回 `status 4`。
  - 系统健康：`WindowServer` `runs = 1`，驱动 `runtime-stderr.log` 0 报错，Safari/WebKit 统一日志 `ANGLE: ERR` **0 条**，`MTLFunctionStitching` / `Metal library creation failed` **0 条**，无新增 `.ips` 崩溃。
- 下一步：其余 Phase 5 / Phase 6 优化与长稳项见 §4。

### 2026-12-01：桌面回归修复与下游进度逐项上游化（`#20` 起）

- 进度状态：待合并（[UniXNU/NativeMetal#20](https://github.com/UniXNU/NativeMetal/pull/20)–[#29](https://github.com/UniXNU/NativeMetal/pull/29) 已提交，见 §2；其余下游提交按“小而独立、上游确有同样问题”的顺序继续拆分提交）
- 背景：下游分支（基于 `ed1ac63e`）在 `sheng` 上出现台前调度窗口缩回再恢复后丢 UI、玻璃层内容消失。统一日志里 WindowServer 每次开机有数百个命令缓冲区因 `nm_pm4_a740_emit_batch_inprocess status=-12` 整批丢弃。下游加了 emit 失败定位（记录 `file:line` 并转储失败批次），转储批次在主机回放全部复现，根因是 SYSMEM 帧缓冲读取路径把附件的 `array_pitch_bytes = stride × height` 交给描述符打包，UBWC 单层视图因此被拒（见 `#20`）。修复后同一设备开机日志 emit 失败 0、命令缓冲错误 0，台前调度与玻璃层恢复正常。
- 验证结果：构建：通过；单测：按各 PR（`#20`、`#21`、`#26` 有新测试并先红后绿；ObjC 改动因上游无 ObjC 测试框架仅做语法检查）；实机：下游同改动通过，移植到 `feat/a740-bringup` 的版本均未上机
- 证据类型：单轮实机（下游） + 构建/单测（移植版）
- 对照测量（下游，单轮实机，不入任何代码仓）：
  - 工具：自写 `nm-gpubench`。`Obs5Bench` 未公开，按 [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md) 的场景描述用 ObjC++/Metal 重写，管线预建，每次一个命令缓冲；负载与 `Obs5Bench` 不同，绝对值不能与该基线直接比较。
  - 条件：Xiaomi Pad 6S Pro `sheng`，macOS 27.3 `26C5035r`；两套镜像内核、Data 种子、启动参数（含 `gpu-owned-coherent=1 vsync-fixed=1 gpu-dcvs-min=8`）一致，只差 GPU 用户态。
    - NativeMetal：下游驱动（等于 `#20` 修复 + 可选 GPU 时间戳）。
    - m2v：`UniXNU/AdrenoMetal` `main` `a4f768f` + 开放 PR `#79`–`#84`，以及 `UniXNU/UniXNU` `main` `4765758` + PR `#338`、`#346`。
  - 指标：每套 5 轮 × 60 次，取每轮 P50 的中位数。GPU 时间两边都取命令缓冲首尾的 `CP_ALWAYS_ON_COUNTER`（NativeMetal 用可选时间戳，m2v 用 Vulkan 时间戳）。

    | 场景 | NativeMetal GPU / 墙钟 ms | m2v GPU / 墙钟 ms |
    | --- | --- | --- |
    | `pass_fusion_plain_1k`（1K，4 pass） | 0.150 / 0.319 | 0.256 / 0.497 |
    | `fetch_blend_heavy`（720p，64 次帧缓冲读取 draw） | 11.01 / 11.44 | 11.00 / 11.60 |
    | `blur_chain_offscreen`（3048×2032，7 pass） | 5.94 / 6.41 | 6.22 / 6.90 |

  - 正确性：NativeMetal 7/7 场景通过；m2v `fetch_blend_order`（单 draw 自重叠帧缓冲读取混合）每轮错 261,575 / 261,968 覆盖像素，与 [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md) 记录的既有差异同类（该场景重叠更深）。轮间差 < 2%。
- 下一步：继续拆分提交下游其余改动（反射约束的 bindless 切片、`SB6_FS_TEX` 顺序、GPU 时间戳与基准工具、emit 失败诊断、AIR 编译器若干修复等）；BC1–BC7 与 PR `#19` 同值不同名，改为与 `#19` 协调。


### 2026-12-01（续）：其余下游进度整体移植、集成验证并提交（`#31`–`#60`、Adreno740 `#33`）

- 进度状态：待合并。
  - 其余各项都按“上游确有同样问题/缺口”逐项核对后重新移植。决定不提的有：Mesa 初始化加锁（Mesa 已线程安全）、CoreImage 拼接常量（上游复现不出）、分桶 BO 缓存、scratch 复用、完成路径合并、MTLCompiler 回复缓存（在上游收益可忽略或与已有机制重复）。BC1–BC7 与 `#19`/`#30` 重合，不提。
  - 交叉合并说明写在各 PR 的 “Merge notes” 里：函数克隆要复制的新 ivar、air-to-nir `kRevision` 递增、测试辅助函数去重等。
- 提交前查重：上游新开的 `#30`（A750 AAA bringup）逐项按内容核对，与本批无重复，只有文本冲突；它的 `ACCESS_CAN_REORDER` 作用于 `load_global`，本批 `#44` 作用于 SSBO/常量缓冲，两者互补。
- 验证结果：
  - 构建：通过。
  - 单测：通过。集成分支（`feat/a740-bringup` `87877ed` + `#20`–`#60`）上，`cargo test` 89/0、`pm4_a740_test` ASan/UBSan、ObjC 主机测试 27/0（含实 Mesa）、实 Mesa `test_air_v6_unit` 26/0、`arm64e` `-O3 -Werror` 编译均通过。
  - 实机：集成镜像单轮通过（各 PR 未单独上机）。
- 证据类型：构建/单测 + 单轮实机（Xiaomi Pad 6S Pro `sheng`，macOS 27.3 `26C5035r`，集成镜像）。
- 实机结果：
  - 用户目视台前调度、玻璃层、静止与拖窗：无回归。驱动 emit 失败 0、命令缓冲错误 0。
  - `nm-gpubench` 5 轮 × 60 次全过，GPU p50 与 `#20`–`#29` 时期的下游驱动对比：
    - `fetch_blend_heavy` 11.0 → **3.85 ms**（m2v 11.0 ms）。推测主要来自 `#44`，与 `#33` 未拆开验证。
    - 1K 融合 0.151 ms、3K 模糊链 5.96 ms，持平。
  - 共享纹理句柄往返成功（`#51`）；四种 16 位格式清屏读回与 Apple M5 逐值一致（`#34`）。
  - Method 21 16834 次提交 0 失败（`#60` + 同格式下游内核）；WindowServer 8 个线程实时优先级 79R（`#58`）。
- 未解决：Music 图标以 IconServices 未缓存的尺寸重新渲染时，有散落白色斑点，Apple GPU 渲染干净。来源（本批还是基线）尚未二分。

### 2026-12-02：40 个分散 PR 精简整合为 3 个子系统 PR（`#61`–`#63`），并合入四项新定位实机缺陷修复

- 进度状态：提交当日为待合并（[UniXNU/NativeMetal#61](https://github.com/UniXNU/NativeMetal/pull/61)、[#62](https://github.com/UniXNU/NativeMetal/pull/62)、[#63](https://github.com/UniXNU/NativeMetal/pull/63) 随后均已合入上游 `2077` 分支，见 §2；配套内核 [UniXNU/Adreno740#33](https://github.com/UniXNU/Adreno740/pull/33) 上游仍待合并；原分散提交的 `#20`–`#29`、`#31`–`#60` 共 40 个 PR 已关闭并逐一链接至对应整合 PR）。
- 新增定位与修复（均已实机闭环验证）：
  1. **`GBGR422`/`BGRG422` 4:2:2 纹理拷贝失败（`#62`）**：`emitter.cpp` 拷贝格式表缺 4:2:2 导致 `copyFromBuffer:...toTexture:` 报 `UNSUPPORTED_FEATURE`；按 Turnip 线性 16-bit 布局以 `FMT6_8_8_UNORM` 原样搬移。
  2. **`VTMTSComputeFunction` 间接局部数组 `a0.x` 寄存器冒险与 IB1 段尾缓存清理 / 非整组 `dispatchThreads:`（`#61` + `#62` + `#63`）**：开启 `force_indirect_unrolling |= nir_var_function_temp` + 兜底 `nir_lower_indirect_derefs_to_if_else_trees` 将局部间接数组降为 SSA（`0 a0.x`），根除 HEIF 解码品红/绿点行；补齐 IB1 段尾/批尾 CCU+Blit 缓存清理（`CCU_RESOLVE_CLEAN` + `CACHE_FLUSH7`）、无模板平面关模板、非整组 `SP_CS_NDRANGE_1/3/5/7`、根 BO 跟踪与含屏障计算核 `max_waves`/`has_barrier` 工作组上限反射。
  3. **桌面 `BC1–BC7` 14 格式与非整块区域上传（`#62` + `#63`）**：采用与 `#19`/`#30` 相同的枚举值与命名（`130..153`）以利协调，并放宽块压缩 `replaceRegion:` / `getBytes:` / blit 的区域尺寸限制（仅要求原点块对齐且不越出层边界），匹配 Apple Metal 与 Photos `4080×240` BC7 缩略图图集（如 `240×150`、`120×90`）上传行为。
  4. **PM4 `NM_CMD_BIND_RENDER_PIPELINE` 漏清 `pstate.last_pf_valid`（`#62`）**：`emit_render_pipeline_state[_dynamic]` 在 SDS/非 SDS、GMEM/SYSMEM 下均会内联重置 `SP_PS_INITIAL_TEX_LOAD_CNTL(.count = 0)`，原代码仅清 `last_dbias_valid` 漏清 `last_pf_valid`，导致同一渲染通道切换到另一条共享相同 `NmFsPrefetchPayload` 的管线（如 Photos `Tungsten` 精灵管线或 `IconRendering` 图层）时 `NM_CMD_SET_FS_PREFETCH` 被省略、片元读未初始化 SP 寄存器垃圾。补上 `pstate.last_pf_valid = false;`（保留同管线早退 elision）后彻底恢复。
- 验证结果：
  - 构建：通过（macOS 27.3 `arm64e` release 驱动包，`objc_sync_imports = 0`，`air_cache_entries = 308`；`#61` 零 Mesa C-ABI + `#62` 全量 `pm4-a740` `arm64e -O3 -fno-exceptions -Werror` + `#62` 对上游 `NativeAdrenoMetalV2.mm` 兼容语法检查均通过）。
  - 单测：通过（`#61` 真实 Mesa `85fda3b36405` `test_air_v6_unit` ASan/UBSan **27/27 `failures=0`**；`#62` `verify_schemas.py` 4 schemas / 34 structs、`pm4_a740_test` + `compiler_shim_test` + C11 CABI ASan/UBSan、Rust 工作区 **92/92** `-D warnings` + `host-mock` 通过；`#63` `run_objc_tests.py` mock-AIR **29/29** + 真实 Mesa **30/30** 通过）。
  - 实机：通过（`#63` 零字节差异驱动树在 Xiaomi Pad 6S Pro `sheng` / SM8550 / Adreno 740 / macOS 27.3 `26C5035r` RAM `fastboot boot` 全项验证通过）。
- 证据类型：构建/单测 + 单轮实机（Xiaomi Pad 6S Pro `sheng`，macOS 27.3 `26C5035r`）。
- 实机结果：
  - 目视确认 `Photos.app` 相册网格缩略图（BC7 图集 + 多 PSO 精灵）与双击原图、活动监视器小图标、App Store 商品图、台前调度与玻璃层全部恢复正常；`Photos` 驱动统一日志 0 报错，0 GPU / `WindowServer` / `Photos` `.ips` 崩溃。
  - 实机探针全绿：多 PSO 预取切换探针（`single_b` / `same_pf_switch` / `via_nopf_switch` / `diff_pf_switch` / `cull_change_same_pso`）**5/5 `bad=0/4096`**；`bc_partial_region`（`120×90` / `90×120` / `121×61`）**3/3 `status=4`**；`bc_sample_quad` **5/5 `0/2280`**；`icon_render` **8/8**（`Music 7`、`Activity Monitor 16`、`Photos 32`、`Safari 13`）；`VTPixelTransferSession` 1:1（30 轮）与缩放重采样 **0 坏点**。

### 2026-12-03：基于 `2077`（`d339595`）的 A740 与 Cyberpunk 2077 渲染/稳定性整合修复（`NativeMetal#64` + `Adreno740#34`，12 GiB `sheng`）

- 进度状态：[UniXNU/NativeMetal#64](https://github.com/UniXNU/NativeMetal/pull/64) 已合入上游 `main`（`6fd6a42b2a5a27045a5b5cdc330219f76f647126`，亦已在本地经 `df82300` 合入 `feat/a740-bringup`）；配套内核 [UniXNU/Adreno740#34](https://github.com/UniXNU/Adreno740/pull/34) 上游仍为待合并（指向 `main`，尚未进入下文 2026-12-04 本地 `Adreno740@f85a890c`）；此前 `#61`–`#63` 已合入上游 `2077`。
- 适用范围：12 GiB `sheng`（`hw.memsize=10.32 GiB`），`air-to-nir-v22`（`308` 条预编译条目），Rust `92/92`。
- 新增定位与修复（均已在 12 GiB `sheng` 实机闭环验证）：
  1. **Adreno740 切分辨率/GPU 挂起恢复 221 s 整机锁死根治（`Adreno740#34`）**：CP2077 超大 IB1（近百万 dword）触发 `far=0x240` SMMU 读页故障后，`NativeAdrenoSubmit::snapshot()` 在持有全局驱动锁下调用 `findIb2()` + `findFault()` → `peekWordsUncached()` 逐 4 字节执行 `ml_io_map_unmappable()`/`unmap()` 与 $O(S)$ span 查找，独占锁 >220 s 阻塞 `WindowServer` 与直接扫出。新增 `SnapshotScanBudget` 双限幅（`16384` dwords 与 `50 ms` 墙钟）+ CP 邻域 `[reached - 4096, reached + 4096]` 优先扫描，并将 `NativeAdrenoVm::peekWords()` 未映射路径优化为 $O(S+N)$ 单调游标。
  2. **Tier-2 `air.indirect_buffer` → `GlobalAddr` 与 FP16 片元导数展宽（`NativeMetal#64`）**：新增 `NM_AIR_FLAG_TIER2_ARGBUF` 避免 Tier-2 指针参数缓冲被 Tier-1 槽位 256+ 劫持（保留 `d339595` 的 `BufferArray` 与 slot-31 GPU VA table）；合入 `Allenwdk/NativeMetal`（`cadfe4e`+`950c5ad`）FP16 `dfdx`/`dfdy` 展宽至 FP32 与 `air.fast_dfdx`/`fast_dfdy` 精细化（缓存版本升级至 `air-to-nir-v22`）。
  3. **A740 自适应 1x `SYSMEM`/`GMEM` 分流、动态内存档位配额与跨重启持久化 AIR 缓存（`NativeMetal#64`）**：保持 A750 无条件 1x `SYSMEM`，A740 保留桌面 BGRA8 GMEM 融合/填充率并将多 tile 3D 深度 pass（`>=16` draws）与多 tile HDR 浮点 pass 提前转 1x `SYSMEM`（保留环境变量覆盖）；恢复无屏障 scratch IB2、`hw.memsize` 动态驻留配额（`<=10 GiB` 48% / `>10 GiB` 55%，`[4, 8] GiB` 钳制）与 `pvtmem` 上限（`256 MiB` / `192 MiB`）、16 KiB `NMV2NoCopyImportRoot` 去重，以及 `_CS_DARWIN_USER_CACHE_DIR` → `NSCachesDirectory` 跨重启持久化 `.nmir3` 缓存。
  4. **单平面深度/模板 `buffer <-> texture` 拷贝与 `d339595` 回归修复（`NativeMetal#64`）**：在 `copyFromBuffer:toTexture:` 与 `copyFromTexture:toBuffer:` 中补齐 1x 单平面 `Depth32Float` / `Depth16Unorm` / `Stencil8`（含 `TILED_6_3` 数组层与 `Depth32Float_Stencil8` 分平面视图）；修复 `d339595` 在 `nm_v2_clone_*` 中漏拷贝 `_parentLibrary`/`_specializedBitcodeData`/`_usesBufferVaTable`、将 `_nmV2BitcodeForStitchedFunction:` 两处禁止 `@synchronized(parentLib)` 改为 `NMV2Library` 上的 `NMV2_LOCK(parentLib)`、恢复 `_descArenaOffset` 递增及 Rust FFI 13 处 `not(feature = "host-mock")` 守卫。
- 验证结果：
  - 构建：通过（`arm64e` macOS 27.3 release 驱动包，`objc_sync_imports = 0`，`objc_msgsend_stubs = 0`，PAC `584 blr / 0 x30 left`，`air-to-nir-v22` 308 项；`Adreno740` 已编入预链接 XNU 内核）。
  - 单测：通过（`verify_schemas.py`、真实 Mesa `test_air_v6_unit` ASan/UBSan `failures=0`、`pm4_a740_test` ASan/UBSan、Rust 5 crate **92/92** `-D warnings`、真实 Mesa `run_objc_tests.py` `-Wall -Wextra -Werror`、`Adreno740` `test_vm` + `test_submit` ASan/UBSan 含 512K-dword 未映射 IB1 与 50 ms 超时回归）。
  - 实机：通过（Xiaomi Pad 6S Pro `sheng` / 12 GiB / SM8550 / Adreno 740 / macOS 27.3 `26C5035r`，`hw.memsize=10.32 GiB`）。
- 证据类型：构建/单测 + 单轮实机（12 GiB `sheng`）。
- 实机结果：
  - 桌面与 Metal 3 探针全绿：`icon_render` 8/8、`fs_prefetch_pso_switch` 5/5（`0/4096`）、`metal3_heap_alias`（`0/1024`, `0/4096`）、`metal3_residency_parallel`（`0/4096`）、`metal3_bc_atomics_spill` 3/3、**Tier-2 `GlobalAddr` `0/64`**、**Private 单平面 `Depth32Float` `0/2048` / `Depth16Unorm` `0/1024` / `Stencil8` `0/512` 实机回环**；`vm.cs_native4k_stats` `bad 0 err 0 refused 0`（`778,485` checks）；持久化 AIR 缓存自动写入用户 Cache（`344 → 1,815` `.nmir3`，热启命中率 `>99%`）。
  - 6 次连续 `CGDisplaySetDisplayMode` 实时分辨率切换（`1280×854` ↔ `1024×682` ↔ `1524×1016`）全部 `rc=0`（`718–1012 ms`），0 卡死、0 崩溃。
  - Cyberpunk 2077 `-benchmark -skipStartScreen`（连续 6 轮启动 0 崩溃）：`1524×1016` **`FSR2 Performance` 冷启平均 `8.44 FPS`（979 帧，较同分辨率原生 `5.09 FPS` 提速 +66%）**、热启平均 `7.97 FPS`（976 帧），目视无伪影；`1280×854` `FSR2 Performance` 平均 **`8.74 FPS`（978 帧，min `5.94` / max `15.82`）**，目视无伪影；`1524×1016` `MetalFX Performance`（`MFXEnabled=true`）平均 `7.04 FPS`（977 帧），原整屏纯白过曝已彻底消除，但 `MTLFXTemporalScaler` 输出仍残留细密 `8×8` 砖纹网格（后续单独跟进）。

### 2026-12-04：`sheng` 8 GiB NativeGPU TestTodo（R1–R16）全量收口与 OpenGL-over-Metal / Minecraft 优化闭环

- 进度状态：已完成本地集成与全量实机验证（本地未推送；`UniXNU/NativeMetal` `feat/a740-bringup` `b264bf8ccf73ffe14d78b48840560445136d9624`、`UniXNU/UniXNU` `main` `816e8d19003b18ecbe725540bd62783030330f19`、`UniXNU/Adreno740` `main` `f85a890caf297b51ea38b83c46a9a0632219a6f1`、`UniXNU/UniXNU-sheng` `main` `d5dc6ea1fd1ad4371317ecbd437c55bccba58e7d`、`UniXNU/uefi-sheng` `sheng` `3dccc855218fff19cf23f80320f5d407f640d623`；详细分项验收见 [../reports/TestTodo.md](../reports/TestTodo.md)）。
- 本轮本地集成改动：
  1. **启动物理内存与系统内存治理**：`hw.memsize` 稳定推进至 **`7,699.5 MiB`（`8,073,469,952 B`，较 NativeGPU R1c `+326.0 MiB`、较前置 `m2v` `+210.7 MiB`）**，`29` 段 outside 内存零 fault；结合 `air_cache.cpp` 索引 + `pread()`、惰性 `_airCompiler`、WS IOSurface LRU 裁剪与内核受限空闲压缩器，R14–R16 桌面与 Minecraft 后稳态总已用内存稳定在 **`2.941–3.385 GiB`**（`swap = 0/0`，末槽 Wired **`~1.11–1.12 GiB` / `1,141–1,149 MiB`** 不回弹）。
  2. **`v25` 离线种子包与 `195/195` 实机 ShaderCache 硬门禁**：`air-cache-v25.nmpack` 打包 `9,669` 条 `.nmir3`（`48.16 MiB`、`0` 崩溃）；`sheng` 实机一次通过 `195/195`（`0` 崩溃 / `0` 超时、Pass 2 `NATIVE_METAL_AIR_CACHE_ONLY=1` `256/256` `100%` 磁盘复用），R14 / R16 跨重启与英文切简体中文验证 `62,428 → 62,428`（`.nmir3` 文件数净增 `0`）。
  3. **Chrome 液态玻璃与桌面 120 Hz**：R16 `nm-desktop-r16`（简体中文 `zh-Hans-CN` 界面）实测 `chrome_complex_scroll = 49.97 FPS`（span `50.28 FPS`、`1.48%` 重复帧、`P50 = 16.767 ms`、`drops = 0`、`PASS`，较 `m2v` `43.80 FPS` 领先 `+14.1%`），`0` `exit(34)`；`Method 21` 降至 **`175 us/submit`**（`5,744` 次 `0` 失败）；`[gpu recovery]` `hangs=0, faults=0`，`[gpu preempt]` `2,138/2,138`（`100%`）。
  4. **OpenGL-over-Metal 与 Minecraft R11–R16 热路径优化**：打通 `IOAccelSurface` / `IOSurfaceSendRight` Drawable Broker 与 `AppleMetalOpenGLRenderer`，并落地用户态未修改 Managed NoCopy dcache 清理跳过（`96.3%` 跳过率）、范围化 `didModifyRange:` `dc cvac`、64B bindless 切片、`HazardTracker` O(1) 读后读、零拷贝借用 PM4 TLS 发射及 GMEM CSR TLS 修复（根除 R15 早期启动单次 fence hang）。实测 120 Hz 管线天花板达 **`110–115 FPS`**（天际视角，`17,810` 作业 `0 > 16 ms`），稠密森林同视角 `renderDistance=8` 达 **`79.0–83.5 FPS`**（`1524×1016`）与 **`50.0–51.0 FPS`（峰值 `54.5 FPS`，原生 3K，`2.65×`）**；启动及全部 3 轮 `1524×1016`（`48,647` 作业）`0` hang / `0` fault（Run 4 `3k-qos` `slot 173 t=348s` 出现 1 次抢占切换超时无损恢复 `fence=51319`, `guilty=0, failed=0`，全程 `16,220/16,221` 抢占），全部截屏目视无异常。
- 验证结果：构建：通过（`arm64e` release，`CDHash=2fb481e522f2b3671ad80e63346309c82256c3d9`，零 `m2v`/`Turnip`/LLVM 运行时依赖）；单测：通过（`cargo test --workspace` `103/103`、`pm4_a740_test` ASan/UBSan、`run_objc_tests.py` `-Werror` 全过）；实机：通过（Xiaomi Pad 6S Pro `sheng` / 8 GiB / macOS 27.3 `26C5035r`，R1–R16 多轮 RAM `fastboot boot` 实机回归）。
- 证据类型：构建/单测 + 多轮完整实机回归（详见 [../reports/TestTodo.md](../reports/TestTodo.md)）。

### 2026-12-07：`sheng` Minecraft R1–R12 全栈优化与实机验证（已合入 `UniXNU/*:main`）

- 进度状态：已合入（`Merged`：`UniXNU/Adreno740#37` -> `fabdf173f4de125f4e5d09c961539658694e95f6`、`UniXNU/UniXNU-sheng#171` + `#177` -> `632d260efe314b07a481d260367b4d4984a2c4b2`、`UniXNU/NativeMetal#69` + `#70` -> `e6fc48081f8ccf01c17d11fe4aabb98128549158`、`UniXNU/UniXNU#351` -> `3014db88f04d6a4c8cb58220264a900eb068f51a`；完整逐轮数据、基线对比与负结果见 [../reports/SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md)）。
- 验证结果：构建：通过；单测：通过（主机 ASan/UBSan + `Adreno740` 8/8 单测 + `NativeMetal` Rust 单测 + `porting-record.py check`）；实机：通过（R1–R12 多轮 RAM `fastboot boot` 回归，R12 实测 `1524×1016` 动态 `5.6 m/s` 两轮 32 s 均值 `96.19 / 95.72 FPS`、16 s 稳定段 `101.62 / 102.81 FPS`、峰值 `115.5 / 112.0 FPS`，`3048×2032` 静态均值 `59.80 FPS` / 峰 `61.5 FPS`，`41,676` 动态作业 `0 > 8 ms`，`[maint] complete = 0 ops / 0 KiB`；不替代下表 `PERF-7`/`PERF-8`/`PERF-12` 的桌面与长稳验收）。
- 后续范围：面向持续 `≥118 FPS` 与原生 3K `≥90 FPS` 的剩余 15 项提案见 [SHENG_120FPS_ROADMAP.md](SHENG_120FPS_ROADMAP.md)。

### 2026-12-11：`sheng` Adreno 740 PM4/VSC/屏障优化、显示深度待机 Stages 1A–1D、PSCI 核断电停放与真相干 UFS 合并 PR 批次（6/7 已合入，`UniXNU-sheng#183` 已更新）

- 进度状态：其中 6 个 PR 已于 2026-12-12 合入 `UniXNU/*:main`（`NativeMetal#73` -> `aaaa1f9`、`GopFramebuffer#15` -> `f39d82b`、`ArmCpu#9` -> `071fc8e`、`ShengUfs#16` -> `c0da442`、`RamBlock#6` -> `6064725`、`UniXNU#366` -> `46e73313`）；`UniXNU-sheng#183` 已于 2026-12-14 完成 rebase、评审修复与实机验证特性更新（见下方 2026-12-14 批次）：
  - `UniXNU/NativeMetal`：[UniXNU/NativeMetal#73](https://github.com/UniXNU/NativeMetal/pull/73)（Head SHA `b4b92e9f7f03693b1c4aa7879f22dfb69b7d1f6f`，stacked on `#71`）：A740 1x SYSMEM 默认与 1-tile 后置色彩降级、`CACHE_CLEAN` 写回屏障与 FastSync 归因、消除 UBWC4/计算冗余 L2 UCHE 清刷与空提交、dirty-CCU Fast Path A 死锁修复、12 槽 LRZ 与 `D32F`/`D32S8` 视图别名、HW-VSC 加固与 `nm-a740-vsc-smoke`、`air.abs_diff`/quadgroup VideoProcessing 支持及 `IOSurface` `aliasClass` 阴影回退。
  - `UniXNU/GopFramebuffer`：[UniXNU/GopFramebuffer#15](https://github.com/UniXNU/GopFramebuffer/pull/15)（Head SHA `ac8a31afd72fc7b52eb04e868883a12ce1d2d80a`）：显示待机弱符号唤醒栅栏、Night Shift / WindowServer 色彩矩阵自旋修复（`legacy-hw-color=1` / `colorRemapMode=0`）、单层缩放与黑边镜像交换、无锁 Fence 回退及 `native_legacy_panel_off` 导出。
  - `UniXNU/UniXNU-sheng`：[UniXNU/UniXNU-sheng#183](https://github.com/UniXNU/UniXNU-sheng/pull/183)（Head SHA `1247dd5a7c84a297356b1b7c254209ab04df929a`）：显示深度待机 Stages 1A–1D（KTZ8866 `BL_EN` + Dual-DSI LP DCS `0x28`/`0x10` + `INTF_1/2` 关停 + `DISP_CC` 10/10 CBCR 门控 + `0xd0010000:0x1000` 低端 WC CMD DMA 页）、PSCI `CPU_SUSPEND` 钩子与息屏核/SPI 停放、Adreno 740 Opt-In IFPC + 负载自适应 OOB Keepalive、SM8550 GPU LLCC、亮屏静置 L3 降频及 `ShengPowerPolicy` / `ShengLed` / 诊断导出。
  - `UniXNU/ArmCpu`：[UniXNU/ArmCpu#9](https://github.com/UniXNU/ArmCpu/pull/9)（Head SHA `cb890ff7d3e69b5a22c5c746788db7bd8dfdaccd`）：SMP 后外设 SPI P 核轮询路由、Opt-In `PSCI CPU_SUSPEND (0x40000004)` 核断电（`mode=0..4`，默认关闭）及 `mode=4` 息屏 GIC SPI 停放。
  - `UniXNU/ShengUfs`：[UniXNU/ShengUfs#16](https://github.com/UniXNU/ShengUfs/pull/16)（Head SHA `793cd156306f485e30d437f45db486cea295a2a4`）：SM8550 `i564` 兼容 Stage-1 36-bit 1 GiB WB-IS 真相干 UFS 映射（自指 `l1[0]=tblPa|3` + ATOS 验证 + 自动回退）、非中毒相干探测与自适应等待。
  - `UniXNU/RamBlock`：[UniXNU/RamBlock#6](https://github.com/UniXNU/RamBlock/pull/6)（Head SHA `85f7a1889d20b9d88a0a03f168ab851cecd24709`）：直通模式暂存页/池/并发段翻倍。
  - `UniXNU/UniXNU`：[UniXNU/UniXNU#366](https://github.com/UniXNU/UniXNU/pull/366)（Head SHA `4e9ef6491812d7c403dc05cac3d7f96212509d43`）：去除 macOS 27.3 `DEVELOPMENT` 调试追踪与 UBSan 开销、>8 GiB 空闲压缩与 50% 池上限自适应、修复 `locationd` `os_state` AB-BA 死锁。
- 验证结果：
  - 构建：通过（macOS 27.3 `arm64e` 内核与 `NativeMetal` 驱动包全量构建通过）。
  - 单测：通过（`NativeMetal` Rust `124/124` + `run_objc_tests.py` + `verify_schemas.py` + `pm4_a740_test` ASan/UBSan；`GopFramebuffer` 8/8；`UniXNU-sheng` 13/13 + `porting-record.py check` 18 区域通过；`ArmCpu` 3/3；`ShengUfs` 4/4；`RamBlock` 4/4）。
  - 实机：通过（Xiaomi Pad 6S Pro `sheng` / SM8550 / macOS 27.3 `26C5035r`，RAM `fastboot boot` 多轮验证）。
- 证据类型：构建/单测 + 多轮实机验证。
- 实机结果：
  - 3D 性能与能效：Cyberpunk 2077（`1024×768`）达 **`19.22 Avg FPS`**（`P50 48.77 ms`、`1.68 FPS/W`，零 GPU fault）；亮屏静置 GPU GX `100%` 断电、L3 50% 采样回落 `307/729 MHz`。
  - 息屏与真休眠功耗：息屏零 fork 纯电池功耗由 `2.511 W` 降至 **`1.748 W`（`-30.4%`）**（P 核唤醒率由 `116.7 Hz` 降至 `0.055 Hz`，10/10 `DISP_CC` CBCR 全门控，6+ 轮唤醒零错）；真 `platform-sleep` 10.57 分钟均值 **`1.137 W`（`-54.7%`）**。
  - 存储吞吐：UFS `[ufs] coh=1/1` 顺序读 **`164.6 → 318.5 MB/s (+93.5%)`**，Data 卷写 **`410.7 → 765.6 MB/s (+86.4%)`**，128 MiB / 32 MiB SHA-256 逐字节一致。

### 2026-12-14：`sheng` 硬件 DPU VBlank IRQ、面板偏压冷启动、PSCI 簇级深睡与调试器唤醒、Wi-Fi MHI M3 及 1.23 GB/s UFS 流水读 PR 批次（待合并）

- 进度状态：待合并（以下 6 个新 PR 及更新后的 `UniXNU-sheng#183` 均已完成主机 ASan/UBSan 单测、XNU `arm64e` `-Werror` 编译检查、实机验证并处于 `MERGEABLE` 状态）：
  - `UniXNU/GopFramebuffer`：[UniXNU/GopFramebuffer#16](https://github.com/UniXNU/GopFramebuffer/pull/16)（Head SHA `33e1ccbdc01a468db634ec8f6241743b627ede19`）：接入可选板级硬件 DPU VBlank IRQ 回调（`gop-hw-vblank=0|1`，零客户端/无挂起锁存自动撤防，保留 25 ms 看门狗回退），并修复 `retireSwap()` 失败路径下 `transferred`/`timedKickDeferred` 标志泄漏导致队列永久卡死的问题。
  - `UniXNU/ArmCpu`：[UniXNU/ArmCpu#10](https://github.com/UniXNU/ArmCpu/pull/10)（Head SHA `a46eb5f39c0082df6cca1007ce3a656c5dcead7d`）：在 XNU `DebuggerXCallEnter` 调试器会合（`mp_kdp_trap != 0`）期间禁止新入 PSCI 断电并并行预唤醒全部熄屏驻留核（50 ms 上限、每 2 ms 重发），修复熄屏 `stackshot`/`spindump` 触发 `Debugger synch pending on cpu 3..7` panic。
  - `UniXNU/ArmCpu`：[UniXNU/ArmCpu#11](https://github.com/UniXNU/ArmCpu/pull/11)（Head SHA `6cbd162015e59ea2c547e7318fe39e50a70b0356`）：新增 opt-in 主核平台休眠 PSCI `CPU_SUSPEND` 深睡等待（`platform-sleep-psci` + 运行时 `armcpu_sleep_psci_control`）、按需堆分配深睡上下文（零 `__DATA` 增长）、板级看门狗挂起/恢复门控，以及进入 `CPU_SUSPEND` 前对复位向量与深睡状态的 PoC 缓存刷写。
  - `UniXNU/ShengUfs`：[UniXNU/ShengUfs#18](https://github.com/UniXNU/ShengUfs/pull/18)（Head SHA `18eb14887fbc7a36f5da73207b752e6d444b5b2e`）：新增 opt-in UFSHCI Auto-Hibern8（`native-ufs-ah8=<ms>`、`AHIT` 0x18）、修复 Stage-1 相干模式下 UTRL 请求列表保持 WB-IS 并支持独立 SMMU bank、新增 4 槽位并发流水读 `native_ufs_store_readv` 与运行时回退开关。
  - `UniXNU/RamBlock`：[UniXNU/RamBlock#7](https://github.com/UniXNU/RamBlock/pull/7)（Head SHA `e073e0609c52d11b3e5980c9dc606ab11c2841c0`）：向 `IOBlockStorageDriver` 公布 4 MiB / 1024 段传输上限，并在直通长连续变更段读取时通过多暂存缓冲向存储后端批量发 `readv`。
  - `UniXNU/Ath12kWifi`：[UniXNU/Ath12kWifi#20](https://github.com/UniXNU/Ath12kWifi/pull/20)（Head SHA `7a7ea62c01535804e6da0e65ab01b5f01f6934df`）：新增排队式平台休眠 MHI M3 进出接口（`nw_wifi_m3_request` / `nw_wifi_m3_state`，WMI WoW 握手 + `ath12k_hif_suspend`/`resume`，免重载固件）。
  - `UniXNU/UniXNU-sheng`：[UniXNU/UniXNU-sheng#183](https://github.com/UniXNU/UniXNU-sheng/pull/183)（已 rebase 至 `main` 并更新至 Head SHA `48e6ba416af2d021382d8c204934b820061244f1`，`porting-record` CI 通过）：修复评审指出的 `TouchProbe.cpp` 未定义符号（改用上游 `nvt_touch_reset`），合入 Wave B1 亮屏节能、WCN7850 ASPM L1、平台休眠关射频与 MHI M3（`0..2`，跨仓弱符号兼容）、SM8550 硬件 DPU VBlank IRQ + 待机失败 `vblankResume` 修复、NT36532E 面板偏压断电与冷启动 DSC RC 寄存器（`0x91`/`0x92` + `0x0A` PPS）初始化、TDDI 唤醒固件重载、PSCI 深睡看门狗挂起与 PoC 刷写，以及 UFS `ah8`/`readv` 运行时 sysctl。
- 验证结果：
  - 构建：通过（上述全部改动文件通过 macOS 27.3 `arm64e` 真实 XNU `-Werror` 编译检查；`TouchProbe.cpp` 直接对照上游 `ShengNovatekTouch`/`ShengHidInput` 编过；`WifiProbe.cpp`/`WifiNet.cpp` 对照新旧两版 `Ath12kWifi` 头文件均编过）。
  - 单测：通过（`ShengUfs` 4/4 ASan/UBSan；`RamBlock` 5/5 ASan/UBSan；`ArmCpu` `check-psci-idle-host.py`、`check-sleep-host.py`、`check-mmio-access.py` 全过；`GopFramebuffer` 4/4；`UniXNU-sheng` 12 项主机套件 + `porting-record.py check` 18 区域绿灯）。
  - 实机：通过（Xiaomi Pad 6S Pro `sheng` / SM8550 / macOS 27.3 `26C5035r`，RAM `fastboot boot` 多轮验证）。
- 证据类型：构建/单测 + 多轮实机验证。
- 实机结果：
  - 显示与触控：硬件 DPU VBlank IRQ >6.5 h 稳定运行（`irqs=26032 spur=0 fault=0`，零拷贝 `[direct scanout] copied=0 latch>50ms=0`）；NT36532E 面板偏压冷断电/唤醒（`kern.unixnu_panel_bias_sleep=2`）实测 `cuts=1 cold_ups=1 inits=1 init_fail=0 up_ms=50`，画面清晰无花屏，TDDI 触控重载恢复正常（`st=4 err=0 fw=0x13`）。
  - 休眠与稳定性：PSCI 单核（`0x40000004`）与簇级（`0x41000044`）深睡均干净唤醒（`att=3 pd=3 err=0 src=240 wdt_off=2 wdt_on=2 wdt_rc=0`）；息屏驻留（`armcpu-psci-idle=4`）下执行 `spindump -noTarget 1` 连续 ~100 次调试器会合零 panic（`dbg wake=133 to=92 most_us=48811`）；WCN7850 ASPM L1（`en=1`）+ 平台休眠 MHI M3（`m3=1 m3_last=1`）唤醒后免重载固件自动重连 `en0`。
  - 存储吞吐：UFS AH8（`ah8=1/15ms/0xc0f`）+ WB-IS UTRL + 4 MiB 上限 + 多槽位流水读实测冷顺序读由 `465–525 MB/s` 提升至 **`1.16–1.23 GB/s`（~2.4×）**，2×512 MiB `purge` 后重读 SHA-256 逐位一致且 `poison=0/0/0`。
- 明确剔除与负结果记录（避免后续重复踩坑）：
  - **NT36532E AVR DFPS（120↔60 Hz）**：实机动态改写双 DSI `VID_CFG0 BIT(29)` / `INTF AVR` 导致 `st0=0x200b` / `intf st=0x3` 与花屏/黑屏故障，未纳入本批 PR。
  - **WCN7850 休眠档位 3（保持 `WLAN_EN` 拉高下进 PCIe L2 + 拉低 `PERST#`）**：实机退 L2 后 QMP PHY 锁相但链路停在 `DETECT_QUIET (ltssm=0x00)`（主线 `ath12k` 仅走 MHI M3 + ASPM L1 或切 `WLAN_EN` 整芯片 D3cold），未纳入本批 PR。
  - **2 层 DPU 硬件合成（`MaxNumLayers=2`）**：已修复非全屏 Layer 0 与触屏隐藏光标黑屏，但 `WindowServer` 120 Hz 光标仍报 `swap_end e00002c2` / `Cursor disabled`，暂不提上游 PR。
  - **系统级 PSCI `0x4100c344` + RPMh 休眠集**：实测唤醒后全部 8 核存活，但降 `mmcx.lvl` 导致 `disp-standby=3` 下 `MDSS_CORE_GDSC` 掉电黑屏（拆出 `MMCX` 的修复尚待实机验证），暂不提上游 PR。
  - **混合 PSCI `mode=5`**：实机亮屏效率低、跳过率过高，已剔除。

---

## 2. `UniXNU/NativeMetal` PR 合并汇总（`feat/a740-bringup`）

> 下表列出 `UniXNU/NativeMetal#1`–`#18` 全部 PR；均已通过双父合并链合入 `feat/a740-bringup`（含 2 笔合入后集成修复，总合入基线 `e27eb323b04fa9c914827677c4e6a0851dbb6392`），随后在其上推送了 `nm01`–`nm04a` 优化提交（`9cc52aeb` / `87877edc`）。

| PR | 范围 / 主题 | PR Head SHA | 进度状态 | 验证结果（构建 / 单测 / 实机） | 证据类型 / 备注 |
| --- | --- | --- | --- | --- | --- |
| [UniXNU/NativeMetal#1](https://github.com/UniXNU/NativeMetal/pull/1) | `fix(pm4,plan)`: Adreno 740 禁用 8 bpp 单平面 UBWC（对齐 Mesa `has_8bpp_ubwc=false`） | `d7806429a7dcddc20d693f6a22a3de5d6b7cd1d9` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（A8/R8 私有纹理 8/8 通过）；`#11` 内含同类改动 |
| [UniXNU/NativeMetal#2](https://github.com/UniXNU/NativeMetal/pull/2) | `fix(objc)`: 上报 `isFramebufferReadSupported` / `supportsProgrammableBlending` | `2d38833cb73d5602905541c7d364ea36e3f77d04` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（圆角遮罩恢复圆弧）；已与 `#12` 一并合入 |
| [UniXNU/NativeMetal#3](https://github.com/UniXNU/NativeMetal/pull/3) | `fix(objc)`: `newBufferWithBytesNoCopy:` 支持未页对齐指针与非整页长度 | `3699c2eeb00d70203627d2489e7c7ac07a161743` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（消除 `iconservicesagent` 270 次 `Could not make MTLBuffer`） |
| [UniXNU/NativeMetal#4](https://github.com/UniXNU/NativeMetal/pull/4) | `fix(objc)`: 未对齐 `constant` 缓冲暂存改为 `-commit` 时复制 | `b65246f1c8471052a1ddbc1d6d30d4d99f143da8` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（偏移 8 编码后写入通过；>256 KiB 截断见 §3） |
| [UniXNU/NativeMetal#5](https://github.com/UniXNU/NativeMetal/pull/5) | `fix(objc)`: 遵循每次绑定的采样器 LOD 钳制与偏置 | `d1e8a2098468cc390e308ffc8c5b956da1d55e69` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（`lodMaxClamp:0` 采样正确） |
| [UniXNU/NativeMetal#6](https://github.com/UniXNU/NativeMetal/pull/6) | `feat(objc)`: 支持平铺/UBWC 纹理间子矩形拷贝 | `1d8afae1737f425c0415d8b1880d3729464b28e6` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（私有 RGBA8 子矩形拷贝 `status 4`） |
| [UniXNU/NativeMetal#7](https://github.com/UniXNU/NativeMetal/pull/7) | `fix(objc)`: 接受含颜色附件但无片元函数的渲染管线 | `5ea415d1303c20bfeaac8c405bb8759304f16a22` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（RenderBox 前置检查失败 369 → 0，功能已由 `#11` 覆盖并以等价树合入） |
| [UniXNU/NativeMetal#8](https://github.com/UniXNU/NativeMetal/pull/8) | `fix(objc)`: 失败的命令缓冲区仍触发已编码事件 | `0db204507271129cd337ec027396389c3929a89f` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（防止事件等待方永久挂起） |
| [UniXNU/NativeMetal#9](https://github.com/UniXNU/NativeMetal/pull/9) | `feat(objc)`: 实现 Metal 3 动态顶点属性步长（`MTLBufferLayoutStrideDynamic`） | `57654319aaa1e93a6f4023206b881dcb2828dd59` | 已合并（`e27eb323`） | 构建：通过；单测：通过；实机：通过 | 单轮实机（动态步长三角形渲染通过） |
| [UniXNU/NativeMetal#10](https://github.com/UniXNU/NativeMetal/pull/10) | `perf`: 降低 Metal 前端、Bindless 与 PM4 提交 CPU 开销（社区提交） | `769191127f984b708f9de9f536e2451e12d664d2` | 已合并（`e27eb323`） | 构建：通过；单测：通过；A740 实机：随 `nm01`–`nm04a` 验证通过 | 芯片无关核心优化；A740 120 Hz 实测见 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md) |
| [UniXNU/NativeMetal#11](https://github.com/UniXNU/NativeMetal/pull/11) | `feat`: Adreno 750 支持、16 槽顶点输入、scoped submit、跨进程 `MTLSharedEvent` 等（社区提交） | `768806b1c9022f9c8824b14f3ab8a51a9ba997ef` | 已合并（`e27eb323`） | 构建：通过；单测：通过；A740 实机：随 `nm01`–`nm04a` 验证通过 | 叠在 `#10` 上；与 `#1`、`#7`、`#13`、`#16` 已统一冲突合入 |
| [UniXNU/NativeMetal#12](https://github.com/UniXNU/NativeMetal/pull/12) | `fix(pm4,plan)`: 帧缓冲读取自反馈 pass 设 `FLUSH_PER_OVERLAP_AND_OVERWRITE` | `f90e39359e34d3483c53b0a26ffa5fc847fdf8f7` | 已合并（`e27eb323`） | 构建：通过；单测：通过（PM4 ASan + `metal-plan` 20/20）；实机：通过 | 单轮实机（32 重叠三角形全像素 32/255）；`#2` 必需配套 |
| [UniXNU/NativeMetal#13](https://github.com/UniXNU/NativeMetal/pull/13) | `fix(pm4,plan,ffi)`: 未 16×4 对齐线性 MSAA 解析目标走 `store_cp_blit` 留 GMEM + 拒绝原因诊断 | `b044711c75039c496cfdcb41f62c6cf01a7c16bb` | 已合并（`e27eb323`） | 构建：通过；单测：通过（PM4 ASan + `metal-plan` 22/22）；实机：通过 | 单轮实机（`300×150` IOSurface 4× MSAA 清除 `status 4`）；`#11` 含同类改动 |
| [UniXNU/NativeMetal#14](https://github.com/UniXNU/NativeMetal/pull/14) | `fix(pm4,plan)`: 动态计算 A740 guardband + 对齐 `A8_UNORM` Sysmem A2D 清除到 DW3 | `bd5dde33b655570628514f71ccb48312ff6becc0` | 已合并（`e27eb323`） | 构建：通过；单测：通过（PM4 ASan + `metal-plan` 21/21）；实机：通过 | 单轮实机（桌面回归 + A8 掩码验证通过） |
| [UniXNU/NativeMetal#15](https://github.com/UniXNU/NativeMetal/pull/15) | `fix(air-to-nir)`: 大/不定长 `constant` 缓冲转只读 SSBO、支持 `fmedian3`、扩展指针预分析（v10） | `5f3fa7fac082074b858f2cc23fda06f86e484011` | 已合并（`e27eb323`） | 构建：通过（`-Werror`）；单测：通过（实 Mesa ASan 17/17）；实机：通过 | 单轮实机（桌面、CoreImage、Safari 回归通过） |
| [UniXNU/NativeMetal#16](https://github.com/UniXNU/NativeMetal/pull/16) | `fix(pm4,objc)`: `VFD_DEST_CNTL.WRITEMASK` 按着色器输入 `compmask` 编程 | `59acfdd83953a67974aa3debd75c4b6fda0969e6` | 已合并（`e27eb323`） | 构建：通过；单测：通过（PM4 ASan + ObjC 0 错）；实机：通过 | 单轮实机（根治 Safari/Music/音量 HUD/控制中心全屏斜线与缺失图标）；`#11` 含同类改动 |
| [UniXNU/NativeMetal#17](https://github.com/UniXNU/NativeMetal/pull/17) | `feat(air-to-nir,objc)`: 支持 `air.get_num_samples.i32/i16` 并按采样数（1/2/4）特化编译 | `57adcf19181a8220e1645005c5535bf11c4bdded` | 已合并（`e27eb323`） | 构建：通过（`-Werror`）；单测：通过（实 Mesa ASan 14/14 + ObjC 0 错）；实机：通过 | 单轮实机（`1/2/4` 读回精确，WebKit `ANGLE: ERR` 清零） |
| [UniXNU/NativeMetal#18](https://github.com/UniXNU/NativeMetal/pull/18) | `fix(objc,plan,ffi)`: 自有线性 RT 高度 4 行补齐、延迟 `set*StoreAction:` 与只读缓存回退 | `9007a2d34889ae4739c334531390a10aeb481682` | 已合并（`e27eb323`） | 构建：通过；单测：通过（`metal-plan` 23/23 + ObjC 0 错）；实机：通过 | 单轮实机（桌面回归通过） |
| [UniXNU/NativeMetal#61](https://github.com/UniXNU/NativeMetal/pull/61) | `feat(air-to-nir)`: 编译器整合 PR（1/3）：兄弟 MTLB 可见函数、SCCP FC 剪枝、FC manifest 预编译、资源数组、只读 SSBO 重排、AIR 元数据反射 C-ABI、局部间接数组降 SSA（0 `a0.x`）与 CS `max_waves`/`has_barrier` 反射（替代已关闭 `#32`/`#40`–`#44` 及 `#53` 编译器侧） | `6ec93ca5af58fd18aaeef7e60c272302fb0b498c` | 上游已合并至 `2077`（`802832002cc1e780d4330e56e0369b1f05765ea1`）；本地为 `b264bf8c` 祖先 | 构建：通过；单测：通过（真实 Mesa `test_air_v6_unit` ASan/UBSan 27/27）；实机：3-PR 集成驱动通过（本分支未单独上机） | 完全独立于 `feat/a740-bringup`，与 `#62` 零文件重叠；`VTMTSComputeFunction` 0 坏点，`fetch_blend_heavy` 11.0 → 3.85 ms |
| [UniXNU/NativeMetal#62](https://github.com/UniXNU/NativeMetal/pull/62) | `feat(pm4,plan,rust)`: 核心引擎整合 PR（2/3）：管线绑定清 `last_pf_valid`、IB1 段尾清缓存/模板守卫/`SP_CS_NDRANGE_7`、4:2:2 raw 16-bit blit、桌面 BC1–BC7 + 非整块上传、单层 UBWC 跨距、owned 池重初始化、sRGB/NaN 清屏、`SB6_FS_TEX` 顺序、16 位格式、GMEM 裁剪/精确写回/1-draw SYSMEM/索引优化、Plan Arena、Method 21、emit 失败转储回放与增量 FFI（替代已关闭 `#20`/`#26`/`#29`/`#31`/`#33`–`#39`/`#59`/`#60` 及 `#21`/`#28`/`#45` Rust/FFI 侧） | `8a5da71fb02ab5ddc2cab6b4ff3271fc8a20981f` | 上游已合并至 `2077`（`5dec159125567c9d97af137849415d2e9bc73034`）；本地为 `b264bf8c` 祖先 | 构建：通过（`arm64e -O3 -fno-exceptions -Werror` + 上游 `.mm` 语法兼容）；单测：通过（`verify_schemas`、`pm4_a740_test` + `compiler_shim_test` ASan/UBSan、Rust 92/92 `-D warnings`）；实机：3-PR 集成驱动通过（本分支未单独上机） | 完全独立于 `feat/a740-bringup`，与 `#61` 零文件重叠；BC1–BC7 枚举对齐 `#19`/`#30`；配套内核 PR [UniXNU/Adreno740#33](https://github.com/UniXNU/Adreno740/pull/33) |
| [UniXNU/NativeMetal#63](https://github.com/UniXNU/NativeMetal/pull/63) | `feat(objc,tests,tools)`: ObjC++ 运行时整合 PR（3/3）：主机测试框架 `run_objc_tests.py`（支持 mock-AIR 与真实 Mesa）、macOS 27 选择器与统一日志、链接/预载库与特化缓存、共享纹理句柄、反射驱动 bindless 切片与管线反射、CoreImage request 5、专用编译锁/QoS/WindowServer 实时线程、非整组 `dispatchThreads:`/根 BO 跟踪、BC1–BC7 + 非整块上传、GPU 时间戳与 `tools/nm-gpubench`（替代已关闭 `#22`–`#25`/`#27`/`#46`–`#52`/`#54`–`#58` 及 `#21`/`#28`/`#45`/`#53` ObjC 侧） | `f3ee25430be1c79b3307ff1e874ab0ca44a5b78e` | 上游已合并至 `2077`（`ff3d1c66b746912060fd916113612d96873d8511`）；本地为 `b264bf8c` 祖先 | 构建：通过；单测：通过（`run_objc_tests.py` mock-AIR 29/29 + 真实 Mesa 30/30）；实机：通过（本树零字节差异驱动实机全项验收） | 线性叠放于 `#61` + `#62` 之上；Photos 网格/原图、活动监视器小图标、App Store、台前调度全部正常 |
| [UniXNU/NativeMetal#64](https://github.com/UniXNU/NativeMetal/pull/64) | `feat(a740,air,objc)`: 基于 `2077`（`d339595`）的 A740 与 Cyberpunk 2077 整合修复：Tier-2 `NM_AIR_FLAG_TIER2_ARGBUF`、FP16 片元导数展宽（`air-to-nir-v22`）、A740 自适应 1x `SYSMEM`/`GMEM` + 动态内存配额 + 持久化 AIR 缓存、单平面深度/模板 B2T/T2B、修复 `d339595` 克隆漏 ivar / 禁止 `@synchronized` / `host-mock` cfg | `20258a05af5c5648b0feb28f51e0792678073c11` | 上游已合并至 `main`（`6fd6a42b2a5a27045a5b5cdc330219f76f647126`）；本地经 `df82300` 合入 `feat/a740-bringup`（`b264bf8c` 祖先） | 构建：通过（`objc_sync_imports=0`，PAC `584 blr / 0 x30 left`）；单测：通过（`verify_schemas`、实 Mesa `test_air_v6_unit`、`pm4_a740_test`、Rust 92/92、实 Mesa `run_objc_tests.py`）；实机：通过（12 GiB `sheng` CP2077 `FSR2 Performance` 冷启 `8.44` / 热启 `7.97` / `1280×854` `8.74 FPS` 无伪影，Tier-2 `0/64`，单平面 D/S `0` 错） | 配套内核 PR [UniXNU/Adreno740#34](https://github.com/UniXNU/Adreno740/pull/34)；`MetalFX` 纯白过曝已消但 `MTLFXTemporalScaler` 仍有细密 `8×8` 砖纹 |
| [UniXNU/Adreno740#33](https://github.com/UniXNU/Adreno740/pull/33) | `feat(abi,submit)`: Method 21 可变长提交清单（内核侧；附 `NativeAdrenoClient::open` 能力位修复） | `2e63cfe8074b56324c7037fb24a935b8058b50e5` | 上游待合并（指向 `main`）；本地已合并于 `3134f44`（`f85a890c` 祖先） | 构建：通过；单测：通过（主机 ASan/UBSan）；实机：通过（`sheng` R1–R16 全程走 Method 21，R16 `5,744/5,744` `175 us/submit`） | 8 GiB `sheng` R1–R16 完整实机回归验证 |
| [UniXNU/Adreno740#34](https://github.com/UniXNU/Adreno740/pull/34) | `fix(submit,vm)`: 限幅 `snapshot()` IB 扫描（`16384 dwords / 50 ms` + CP 邻域优先）并将未映射 `peekWords()` 优化为 $O(S+N)$ | `8afde5b24c2118efd860a9263a3d6bd00e3f9871` | 上游待合并（指向 `main`）；未包含于本地 `Adreno740@f85a890c` | 构建：通过（已编入预链接 XNU 内核）；单测：通过（`test_vm` + `test_submit` ASan/UBSan `-Werror`，含 512K-dword 未映射 IB1 与 50 ms 超时回归）；实机：通过（12 GiB `sheng` 6 次连续切分辨率 `718–1012 ms` 零 221 s 卡死 + 6 轮 CP2077 零挂死） | 根治大 IB1 GPU hang recovery 独占全局锁 221 s 问题（见 2026-12-03 条目） |

> 注：此前逐项拆分的 `UniXNU/NativeMetal#20`–`#29` 与 `#31`–`#60`（共 40 个 PR）已于 2026-12-02 统一关闭，由上述 `#61`–`#63` 完整替代并附带四项新增实机根因修复。

### 历史本地增量差异说明（已对齐 `#10` / `#11` 合入基线 `e27eb323`）

- **macOS 27 选择器补全 + 桌面像素格式扩展 + hangcheck 保持活 VM + CoreImage SPI 拼接门控**：可恢复 hangcheck 保持 SMMU VA 代次、扩展桌面像素格式、CoreImage DAG 拼接与 `os_unfair_lock` 锁替换主体已随 `#10` / `#11`（`e27eb323`）与 `#61`–`#63` 落地；若有新增 macOS 27 增量选择器或 SPI 需求再按需提交最小增量 diff。

---

## 3. 已确认负结果与系统边界（防重复排查）

1. **Adreno 740 不支持 8 bpp 单平面 UBWC**：
   - 基线：`UniXNU/NativeMetal` `ed1ac63e`；`sheng` Adreno 740，macOS 27.3 `26C5035r`。
   - 观测：私有 `A8Unorm`/`R8Unorm` 启用 UBWC 后采样全 0，且同命令缓冲区内会污染后续线性 R8 采样；锁版本 Mesa `85fda3b36405` 中 A740 `has_8bpp_ubwc = false`。
   - 边界：8 bpp 单平面格式固定走线性/TILE6_3，不进 UBWC（见 `#1`）。
2. **CoreAnimation 满屏斜线与缺失图标的根因是 VFD `WRITEMASK`，而非光栅序或动态步长**：
   - 基线：`#1`–`#9`、`#12` 已合入的本地集成构建；`sheng` Adreno 740。
   - 观测：仅修自重叠光栅序（`#12`）或动态步长（`#9`）均不能消除斜线；`MTLVertexFormatFloat2 -> float4 [[attribute(0)]]` 实测读回 `.z = 38.8428, .w = 0.2803`（SP 寄存器残留），系 `VFD_DEST_CNTL_INSTR.WRITEMASK` 被截断为格式宽度 `0x3` 导致 VFD 默认 `(0, 0, 1)` 写入被掩蔽。按 `compmask` 编程后彻底消除（见 `#16`）。
3. **未对齐 `constant` 缓冲暂存 > 256 KiB 限制**：
   - `#4` 将未对齐 `constant` 缓冲暂存推迟到 `-commit` 时复制，解决了编码后写入丢失，但受 256 KiB 数据块限制，读取 320,000 B 偏移仍会截断；需在后续改为按余数绑定替代大拷贝（见 §4 P2）。
4. **Photos 网格缩略图饱和花屏与活动监视器小图标异常的根因是 PM4 `last_pf_valid` 漏清（非 BC7 解码或 ir3 调度）**：
   - 基线：`UniXNU/NativeMetal` `87877edc`（`nm03` `7d113aa` 引入 `last_pf_valid` 缓存）；`sheng` Adreno 740，macOS 27.3 `26C5035r`。
   - 观测：单 PSO 采样 4080×240 BC7 图集与 Apple Silicon 位级一致（0/61200 块差），`NM_DISABLE_SDS`/`NM_V2_DISABLE_GMEM_IB2`/`IR3_SHADER_DEBUG=nodescprefetch` 全无效果；同渲染通道切换共享相同 32 B `_fsPrefetch` 的两条管线（`pso_plain -> pso_bc7`）必现 34/34 饱和 `{0, 255}` 坏精灵，插入 `count=2` 桥接绘制打断 `memcmp == 0` 后即降为 0/17。根因是 `emit_render_pipeline_state[_dynamic]` 内联写 `SP_PS_INITIAL_TEX_LOAD_CNTL(.count = 0)` 后 `NM_CMD_BIND_RENDER_PIPELINE` 未清 `pstate.last_pf_valid`（已在 `#62` 修复）。
5. **Adreno 740 `MERGEDREGS` 下间接局部 GPR 数组（`r<a0.x + K>` → `hr`）+4 周期延迟冒险**：
   - 基线：`UniXNU/NativeMetal` `87877edc` + 锁版本 Mesa `85fda3b36405`；`sheng` Adreno 740。
   - 观测：VideoToolbox `VTMTSComputeFunction` 的局部 `uint[32]` 间接索引生成 `mov.u32u32 r_full, r<a0.x + K>` 后隔 4 周期读半寄存器 `hr`，导致 HEIF 解码按像素列规律错乱为品红/绿点行。前端开启 `force_indirect_unrolling |= nir_var_function_temp` + 兜底 if-else 降级消除 `a0.x` 后彻底根治（见 `#61`）。
6. **Cyberpunk 2077 纯白过曝与酸黄绿块由 `MetalFX`（`MTLFXTemporalScaler`）触发（非 A740 GMEM），且游戏枚举按 `index` 生效**：
   - 基线：`UniXNU/NativeMetal` `2077`（`d339595` + `#64`）与合并前 A740 集成驱动；12 GiB `sheng` Adreno 740，macOS 27.3 `26C5035r`。
   - 观测：零重编 CLI 基准（`-benchmark -skipStartScreen`）A/B 证实：原生 `1524×1016` 无论默认 GMEM 还是 `NATIVE_METAL_PREFER_SYSMEM_1X=1` 均无伪影（`5.09` 平均 FPS）；`FSR2 Performance` 目视无伪影，同分辨率冷启 `8.44 FPS`（较原生 `5.09 FPS` 提速 **+66%**）、热启 `7.97 FPS`，`1280×854` 平均 `8.74 FPS`；单开 `MetalFX Performance`（注意 `UserSettings.json` 的 `string_list` 选项实际读 `index` 而非 `value`，`MetalFX` 须同步设 `index=2`）在 `#64` 上已彻底消除纯白过曝（`7.04 FPS`），但 `MTLFXTemporalScaler` 私有 ML 输出上仍残留细密 `8×8` 砖纹网格。当前在 Adreno 740 上应使用 **`FSR2 Performance`**。
7. **已证伪/非 GPU 根因（无需在图形驱动侧排查）**：
   - **AVIF 图片空白**：ImageIO 报 `AVIF initImage failed err=-39`（CPU / VideoToolbox 侧解码失败，非 Metal 驱动）。
   - **WindowServer 色彩矩阵报错**：`Failed to set ICC matrix/curve 0xE00002C7` 为显示色彩管理层，非 Metal 驱动。
   - **Music 播放无声**：旧版 Python sidecar `MusicKit.js` 报 `CONTENT_EQUIVALENT`，并非音频或 GPU 问题；切换 `UniXNU` `main`（`5659aef`，进程内 C++ EME 引擎）后已解除旧 sidecar 依赖。
   - **宿主机导入仅首次提交清缓存假设 / 三角带 `[[flat]]` 提供顶点假设 / IOSurface 读写后 CPU 改写污染假设**：均已在 `sheng` 上对照 Apple Silicon 实测证伪（全部 0 错）。

---

## 4. `NativeMetal` 性能优化与后续 TODO（Phase 5 / Phase 6）

> 已结合 [README.md](README.md) §4、[M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md) 及社区 PR `#10` / `#11` 去重排序。复现 `nm04a` 固定频率基准时使用 `gpu-dcvs-min=8`（680 MHz）；测试 DCVS、热预算或默认策略时，记录实际 `gpu-dcvs-min` / `gpu-dcvs-active-min` 下限并以同一构建的对应配置作交错 A/B，按 [../CONTRIBUTING.md](../CONTRIBUTING.md) §4 口径输出显示端 `CTL_FLUSH` FPS、P50/P95/P99 与 Wired 内存对比。

### P0：120 Hz 量化基线建立与前端 CPU 提交税压降

- [x] **PERF-1（合入并实机验证 `UniXNU/NativeMetal#10` 及 `nm01`–`nm04a` 前端/PM4 压降）**
  - 进度状态：已完成（`#10` 已随 `e27eb323` 合入；后续在 `nm01`–`nm04a` 追加 IB2 抽离、`OPT-NM1` GMEM `[[color(0)]]`、不可变 PSO `CP_SET_DRAW_STATE`、`PERF-2` 4 MiB PM4 Ring Arena、不可变 RO 导入与 Draw Bundle FFI，已推送至 `9cc52aeb` / `87877edc`）
  - 实机结果：在 `sheng`（`gpu-dcvs-min=8`、`3048×2032 @ 120 Hz`）`nm04a` 实测 `obs5_blur_chain_3k_window` `119.36 fps`（`P50 8.32 / P99 9.07 ms`，`0%` dup），`obs5_fetch_blend_heavy` `2.474–2.502 ms`（P99 快于 `m2v` `2.35×`），Wired `1,207–1,617 MiB`、BO 峰值 `426 MiB`；完整数据见 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)。
- [x] **PERF-2（建立 `NativeMetal` 120 Hz 实机量化基线）**
  - 进度状态：已完成（已完成 `nm01`–`nm04a` 四轮 360 s `bot-debug` / `P1DISP01` / `Obs5Bench` 串联基线，见 [NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md) 与 [reviews/NM04A_FINAL_AUDIT.md](reviews/NM04A_FINAL_AUDIT.md)；剩余 3 项桌面交互场景待 `nm04b` `OPT-NM2` A740 HW VSC 分箱收敛，人工真机应用复验待执行）

### P1：着色器冷启动编译延迟与内核提交/同步税

- [x] **PERF-3（扩大离线预编译 AIR 种子库与跨进程共享缓存）**
  - 进度状态：已完成（`v25` 离线单包 `air-cache-v25.nmpack` 已扩展至 `9,669` 条 `.nmir3` / `48.16 MiB`，配合 `air_cache.cpp` `376 KiB` 索引 + `pread()` 零进程复制；`sheng` 实机 `195/195` 预编译硬门禁通过并落盘 `62,428` 条系统共享缓存，R14 / R16 跨重启 `.nmir3` 文件数净增 `0`，见 [../reports/TestTodo.md](../reports/TestTodo.md) §3）
- [ ] **PERF-4（拆解全局着色器编译锁）**
  - 进度状态：待处理
  - 内容：排查并细化 `air-to-nir` / IR3 编译路径的全局互斥锁，避免多管线并行创建时串行阻塞主线程或 `WebKit.GPU`。
- [x] **PERF-5（采用可变长/作用域提交 ABI 与缩短 `commit` 持锁）**
  - 进度状态：已完成历史 R16 验收（`Method 21` 可变长提交清单已在 2026-12-04 本地 `Adreno740@3134f44..f85a890c` + `NativeMetal@b264bf8` 启用，截至 2026-12-04 [UniXNU/Adreno740#33](https://github.com/UniXNU/Adreno740/pull/33) 上游仍为待合并；配合 R14–R16 单锁计算批提交、每 CB 本地 Arena、零拷贝借用 PM4 TLS 发射与范围化 `dc cvac`，R16 实机 `Method 21` 达 `175 us/submit`、`5,744` 次 `0` 失败，见 [../reports/TestTodo.md](../reports/TestTodo.md) §4–§5；Minecraft R1–R12 对 CPU 帧活动计数、合格 GL 内联提交与锁外完成退休的后续变更见 [../reports/SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md) §2–§3）
- [ ] **PERF-6（跨进程 `MTLSharedEvent` 与超时等待语义验证）**
  - 进度状态：待处理
  - 内容：在 `#11` 已合入基线（`e27eb323`）之上补齐并实机验证 `IOSurfaceSharedEvent` 跨进程句柄闭环与 `encodeWaitForEvent:value:timeout:` 超时处理，消除跨进程同步退化与 Safari/WebKit GPU 等待卡顿。

### P2：GPU 端 GMEM / UBWC / Pass Fusion / FP16 与内存长稳

- [ ] **PERF-7（GMEM 收尾屏障顺序与冗余 Resolve / Cache Maintenance 清理）**
  - 进度状态：待处理
  - 内容：审计 GMEM 收尾阶段 `CACHE_INVALIDATE7` 与 `CP_WAIT_MEM_WRITES` 的发射顺序，消除非必要 resolve 与多余 `CACHE_CLEAN` / `CP_WAIT_FOR_IDLE`。
- [ ] **PERF-8（Liquid Glass / QuartzCore GMEM 成本模型与合法 Pass Fusion 调优）**
  - 进度状态：待处理
  - 内容：针对 `3048×2032` 多层模糊链（`backdrop-filter`、窗口圆角阴影、桌面合成）调优 GMEM tile 成本模型与跨 pass 融合条件，对标 `m2v` `obs5_blur_chain_offscreen` `P50 2.26 ms`。
- [ ] **PERF-9（≥16 bpp 私有渲染目标 UBWC 写/采样闭环验证）**
  - 进度状态：待处理
  - 内容：在保持 8 bpp 禁用 UBWC（`#1`）前提下，核验 `BGRA8` / `RGBA16F` 等 ≥16 bpp 私有 RT 的 UBWC 压缩写入与采样带宽收益（硬件上限：Private 相对 Linear 快 `4.2×–7.1×`）。
- [ ] **PERF-10（Milestone 0B：排查 Adreno 740 FP16 吞吐未翻倍）**
  - 进度状态：待处理
  - 内容：定位硬件基线中 `alu_fp16_fma`（`746 GFLOPS`）未相对 `alu_fp32_fma`（`743 GFLOPS`）翻倍的根因（核查 `air-to-nir` fp16 类型保留、IR3 半精度打包与 OPP 频点）。
- [ ] **PERF-11（`constant` 缓冲余数绑定、ANGLE 16 槽顶点输入验证与协议补齐）**
  - 进度状态：待处理
  - 内容：以余数绑定替代未对齐 `constant` 缓冲暂存（解除 256 KiB 截断与额外拷贝 BO）；验证 `#11` 已合入的 16 槽顶点输入在 ANGLE 下的实机表现；评估并补齐遮挡查询与三次插值过滤。
- [ ] **PERF-12（残留池裁剪与 Phase 6 长稳验收）**
  - 进度状态：进行中（R2–R11 已落地进程内存压力裁剪、WS IOSurface LRU 调优与 3.39 GiB 内桌面稳态，见 [../reports/TestTodo.md](../reports/TestTodo.md) §2）
  - 内容：完善残留瞬态/Staging 池裁剪，并在 `sheng` 上完成 Phase 6 长稳验收（空闲 10 min `wired ≤ +128 MiB`、100 次应用开关 `≤ +256 MiB`、2 小时混压、100 次 GPU reset 注入恢复、休眠/唤醒、WebGL/WebGPU 与 H.264/HEVC/P010 视频播放）。
