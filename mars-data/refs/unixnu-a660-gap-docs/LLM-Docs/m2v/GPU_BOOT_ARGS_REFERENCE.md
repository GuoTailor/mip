# `sheng` GPU 与显示启动参数参考

> **Language**: 简体中文 | [English](../en/m2v/GPU_BOOT_ARGS_REFERENCE.md)

> [!WARNING]
> **已弃用栈（`m2v`）/ 共享参数参考**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）GPU 路线已弃用，不建议新移植采用；所有新开发请使用主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。本文仍保留共享内核启动参数与 `NativeMetal` 进程环境变量的查阅入口。

本文档汇总 `AdrenoMetal`、`Adreno740`、`GopFramebuffer`、`DarwinBoot`、`UniXNU-sheng`（CPU/GPU 调频温控与 XNU 调度补丁）提供的内核启动参数，以及 `UniXNU/NativeMetal` 的进程环境变量。各条目分别标明上游默认值、本地默认值与经验证的回退设置（不限于 `=0`）。

> [!NOTE]
> 状态标记说明：
> - 无状态标签：已合入 `UniXNU/*:main` 的现行参数。
> - **`[待合入]`**：仅存在于集成开发分支（`CrossDarwin/*` `integrate/prs-2026-12-01` 或关联上游 Draft PR），尚未合入 `UniXNU/*:main`。
> - **`[本地实机已验证 / 待合入上游]`**：原为 `sheng` Minecraft R1–R12 四仓本地提交中实现并实机验证的条目，现已随 `Adreno740#37`、`UniXNU-sheng#171/#177`、`NativeMetal#69/#70` 与 `UniXNU#351` 合入 `UniXNU/*:main`（最终合并 SHA 见 [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md) §1）。
> - **`[提案 / 待实现]`**：路线图设计提案，尚未实现解析器。

## 1. 传递方式

内核参数通过 `boot-args` 以空格分隔传入，并在**下次引导**生效；用户态环境变量按进程传入，并在对应子系统初始化或首次读取时缓存。历史 `m2v` 多参数语法示例（不代表 Minecraft 推荐配置）：

```text
gpu-dcvs-min=8 m2v-inline=0 tu-autotune=0
```

Minecraft R12 实机使用的完整内核参数配置见 [SHENG_MC120_OPTIMIZATION_REPORT.md](../reports/SHENG_MC120_OPTIMIZATION_REPORT.md)。

## 2. `AdrenoMetal` / `metal2vulkan` / Turnip 参数

由 `AdrenoMetal/NativeAdrenoMetalPlugin.mm` 解析并转换为对应环境变量：

| 启动参数 | 默认状态 | 对应环境变量 | 作用 |
| --- | --- | --- | --- |
| `m2v-dyn-fb=0` | 默认开启 | `METAL2VULKAN_DYN_FEEDBACK_LOOP=0` | 关闭动态 feedback loop，回退静态 feedback 位 |
| `m2v-ds-prune=0` | 默认开启 `[待合入]` | `NATIVE_METAL_DS_PRUNE=0` | `[待合入]`（[AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / 集成分支）关闭分离 depth/stencil 冗余传输裁剪 |
| `m2v-ds-continue=0` | 默认开启 `[待合入]` | `NATIVE_METAL_DS_CONTINUE=0` | `[待合入]`（[AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / 集成分支）关闭分离 depth/stencil 续接优化 |
| `m2v-ds-shared=1` / `=0` | 默认关闭 `[待合入]` | `NATIVE_METAL_DS_SHARED=1` / `0` | `[待合入]`（[AdrenoMetal#82](https://github.com/UniXNU/AdrenoMetal/pull/82) / 集成分支）可选启用共享 depth/stencil 存储（也支持 `NativeAdrenoMetal.ds-shared` / `NativeAdrenoMetal.ds-shared-disabled` 标记；显式关闭优先于开启） |
| `m2v-ds-native=1` | 默认关闭 `[待合入]` | `NATIVE_METAL_DS_NATIVE=1` | `[待合入]`（[UniXNU#338](https://github.com/UniXNU/UniXNU/pull/338) / 集成分支）实验开关：仅向运行时请求版本化原生分离 D/S 路径（也支持 `NativeAdrenoMetal.ds-native` 标记）；不自动启用未注册的 Mesa 编译器补丁 |
| `m2v-ds-feedback=1` | 默认关闭 `[待合入]` | `NATIVE_METAL_DS_FEEDBACK=1` | `[待合入]`（[AdrenoMetal#81](https://github.com/UniXNU/AdrenoMetal/pull/81) / 集成分支）可选启用原生 depth/stencil 反馈对照路径（也支持 `NativeAdrenoMetal.ds-feedback` 标记） |
| `m2v-fe-dedup=0` | 默认开启 | `METAL2VULKAN_FE_DEDUP=0` | 关闭前端/运行时渲染状态值去重 |
| `m2v-pass-fusion=0` | 默认开启 | 取消 `METAL2VULKAN_PASS_FUSION` | 关闭同 CB 相邻安全 render encoder 融合 |
| `m2v-fb-inpass=0` | 默认开启 | 取消 `METAL2VULKAN_FB_INPASS` | 关闭 pass 内 `BY_REGION` 反馈屏障与懒启动 |
| `m2v-surface-use-cmdbuf=0` | 默认开启 | `METAL2VULKAN_SURFACE_USE_CMDBUF=0` | 回退 render-server IOSurface 计数到纹理生命周期（用于隔离 C2 问题） |
| `m2v-inline=0` / `m2v-inline-encode=0` | 默认开启 | 取消 `METAL2VULKAN_INLINE_ENCODE` | 关闭调用线程内联编码，恢复独立编码线程 |
| `m2v-lazy-staging=0` | 默认开启 | 取消 `METAL2VULKAN_LAZY_STAGING` | 关闭 staging 内存懒分配 |
| `m2v-trim-reserves=0` | 默认开启 | 取消 `METAL2VULKAN_TRIM_RESERVES` | 关闭空闲 reserve / `PlaceBlock` 内存回收 |
| `m2v-reserve-idle-ms=N` | 未设（运行时默认；集成分支 `[待合入]` 改为 `2000`） | `METAL2VULKAN_RESERVE_IDLE_MS=N` | 设定空闲 reserve 回收超时（毫秒） |
| `m2v-reserve-low-water-mb=N` | 未设（运行时默认） | `METAL2VULKAN_RESERVE_LOW_WATER_MB=N` | 覆盖 reserve 回收低水位（MiB） |
| `m2v-purge-age-ms=N` | 未设 `[待合入]` | `NATIVE_METAL_PURGE_AGE_MS=N` | `[待合入]` 覆盖可回收资源老化阈值（毫秒） |
| `m2v-import-idle-ms=N` | 未设 `[待合入]` | `NATIVE_METAL_IMPORT_IDLE_MS=N` | `[待合入]` 覆盖外部导入资源空闲回收阈值（毫秒） |
| `m2v-dontcare-store=0` | 默认开启 | `METAL2VULKAN_DONTCARE_STORE=0` | 关闭 `DONT_CARE` 末写消除 |
| `m2v-over-directional=0` | 默认开启 | `METAL2VULKAN_OVER_DIRECTIONAL=0` | 关闭 `Over` 影子纹理定向拷贝跳过 |
| `m2v-over-seed-skip=0` | 默认开启 | `METAL2VULKAN_OVER_SEED_SKIP=0` | 关闭基于 `IOSurfaceGetSeed` 与 `SurfaceGenTable` 的上传跳过 |
| `m2v-mac-family=0` | 默认开启 | `METAL2VULKAN_MAC_FAMILY=0` | 关闭 Mac GPU family 能力声明 |
| `m2v-wait-sched-surface=0` | 默认开启 | `METAL2VULKAN_WAIT_SCHED_SURFACE=0` | 关闭表面提交等待调度同步 |
| `m2v-msaa=1` | 默认关闭 | `NATIVE_METAL_SINGLE_SAMPLE=0` | 启用多采样（默认单采样） |
| `m2v-honest-samples=1` | 默认关闭 | `METAL2VULKAN_HONEST_SAMPLES=1` | 按实际支持上报采样数 |
| `tu-bo-cache-trim=0` | 默认开启 | 取消 `TU_DARWIN_BO_CACHE_IDLE_TRIM` | 关闭 Turnip 大 BO 去重缓存与空闲驱逐 |
| `tu-bo-cache-tight=0` | 默认开启 `[待合入]` | 调整 `TU_DARWIN_BO_CACHE_MAX_MB` 与 `TU_DARWIN_BO_CACHE_MAX_BO_MB` 默认值 | `[待合入]` 关闭集成分支收紧后的 Turnip BO 缓存默认上限（合成器 `WindowServer`/`backboardd` `24/8 MiB`、其余进程 `4/2 MiB` 回退到上游 `48/16` 与 `16/8 MiB`；显式数值参数优先生效） |
| `tu-bo-cache-max-mb=N` | 未设（上游默认 `48`/`16`；集成分支 `[待合入]` 为合成器 `24` / 其余 `4`） | `TU_DARWIN_BO_CACHE_MAX_MB=N` | 显式覆盖 Turnip BO 缓存总上限（MiB，覆盖 `tu-bo-cache-tight`） |
| `tu-bo-cache-max-bo-mb=N` | 未设（上游默认 `16`/`8`；集成分支 `[待合入]` 为合成器 `8` / 其余 `2`） | `TU_DARWIN_BO_CACHE_MAX_BO_MB=N` | 显式覆盖 Turnip 单个可缓存 BO 上限（MiB，覆盖 `tu-bo-cache-tight`） |
| `tu-linear-exact-h=0` | 默认开启 | `TU_EXPLICIT_LINEAR_EXACT_HEIGHT=0` | 关闭采样线性纹理精确高度布局（`OPT-C`） |
| `tu-rt-h=0` / `tu-linear-exact-h-rt=0` | 默认开启 | 取消 `TU_EXPLICIT_LINEAR_EXACT_HEIGHT_RT` | 关闭 `COLOR_ATTACHMENT` 精确高度布局 |
| `tu-autotune=0..4` | 默认 `profiled` | `TU_AUTOTUNE_ALGO` / `TU_AUTOTUNE_FLAGS` | `0` 回退 `bandwidth`；`2` 为 `profiled+tune_small`；`3` 为 `bandwidth+big_gmem`；`4` 为 `prefer_gmem` |
| `tu-cb=0` | 默认开启 | `tu_allow_concurrent_binning=false` | 关闭 A7xx 并发 binning |
| `tu-fbc=0` | 默认开启 | `tu_enable_fast_border_color_for_undefined_formats=false` | 关闭硬件快速 border color |
| `m2v-cmd-batch=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_CMD_BATCH=1` | `[待合入]` N1 实验开关：启用前端 POD 渲染命令批处理与语义去重（实机 A/B 暂缓中） |
| `m2v-single-consumer=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_SINGLE_CONSUMER=1` | `[待合入]` N1 实验开关：启用单消费线程直编与内联提交 |
| `m2v-async-pso=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_ASYNC_PSO=1` | `[待合入]` G1 实验开关：启用受限并发异步管线状态编译 |
| `m2v-caps-strict=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_CAPS_STRICT=1` | `[待合入]` G1 实验开关：启用严格单采样能力一致性回答 |
| `m2v-pass-fusion-v2=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_PASS_FUSION_V2=1` | `[待合入]` N2 实验开关：启用批内扩展 Pass 融合 |
| `m2v-desc-opt=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_DESC_OPT=1` | `[待合入]` N2 实验开关：启用 Vulkan 绑定与 push-constant 优化 |
| `tu-gmem-qual=1` | 默认关闭 `[待合入]` | `TU_DARWIN_GMEM_QUAL=1` | `[待合入]` N2 实验开关：对合格大面积 2–4 draw Pass 启用 GMEM 剖析准入（保留 `no_linear_height4_pad` 守卫） |
| `m2v-block-reuse=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_BLOCK_REUSE=1` | `[待合入]` N3 实验开关：启用 `m2v` 设备内存块按 fence 退休复用 |
| `m2v-block-reuse-cap-mb=N` | 合成器 `32` / 其余 `12` `[待合入]` | `METAL2VULKAN_BLOCK_REUSE_CAP_MB=N` | `[待合入]` 设定 `m2v` 块复用缓存上限（MiB；合成器指 `WindowServer`/`backboardd`） |
| `m2v-upload-ring=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_UPLOAD_RING=1` | `[待合入]` N3 实验开关：启用每 CB 持久上传环 |
| `m2v-upload-ring-kb=N` | 合成器 `2048` / 其余 `512` `[待合入]` | `METAL2VULKAN_UPLOAD_RING_KB=N` | `[待合入]` 设定每 CB 持久上传环大小（KiB；合成器指 `WindowServer`/`backboardd`） |
| `m2v-import-reuse=1` | 默认关闭 `[待合入]` | `TU_DARWIN_IMPORT_REUSE=1`（并设 `TU_DARWIN_IMPORT_CACHE_*`） | `[待合入]` N3 实验开关：启用 Turnip 外部导入 BO/VA 复用（比较 17 成员导入身份结构含 `version`/`reserved`，合成器上限 `48/8 MiB`、其余 `16/4 MiB`） |
| `m2v-pressure-poll=1` | 默认关闭 `[待合入]` | `METAL2VULKAN_PRESSURE_POLL=1` | `[待合入]` N3 实验开关：启用低空闲内存轮询回退触发缓存回收 |
| `tu-lazy-cache=1` | 默认关闭 `[待合入]` | `TU_DARWIN_LAZY_CACHE=1` | `[待合入]` Turnip 实验开关：将导入的着色器缓存对象延迟至首次使用时再上传 |
| `tu-prime-raw=1` | 默认关闭 `[待合入]` | `TU_DARWIN_PRIME_ARCHIVE=1` | `[待合入]` macOS `ShaderCacheWorker` 专用实验开关：归档预热编译后的 Turnip 着色器对象 |
| `m2v-native-2d=1` | 默认关闭 `[待合入]` | `TU_DARWIN_NATIVE_2D=1` | `[待合入]` N4.1 实验开关：启用 Turnip 共置 2D BGRA8 原生执行路径与每队列提交仲裁器 |

## 3. `Adreno740` 内核驱动参数

| 启动参数 | 默认值 | 作用 |
| --- | --- | --- |
| `gpu-maint-scoped=0` | `1`（开启） | 关闭按提交清单局部缓存维护（回退全表） |
| `gpu-maint-all=1` | `0`（关闭） | 强制全表缓存维护，同时禁用 `gpu-maint-scoped` 与 `gpu-impw-seed-skip` |
| `gpu-impw-seed-skip=0..2` | 上游 `1`；R12 本地 `2` `[本地实机已验证 / 待合入上游]` | 控制已导入表面提交期 CPU 缓存刷写跳过策略（要求匹配 `cpu_tag` 且覆盖页范围；所有模式均保留 `WorkComplete` `dc civac`）：`1` 恢复仅对合格只读条目跳过，`0` 完全禁用，`2` 扩展到合格写入条目（本地无效值回落 `2`；解析位置：`NativeAdrenoVm.cpp`） |
| `gpu-import-coherent-exp=0..3` | `0`（关闭）`[待合入]` | `[待合入]` N3 实验开关（集成分支）：`1` 仅影子审计，`2` 保留非一致 PTE 并对合格单属主非扫描写入提交跳过冗余 `WorkSubmit` clean，`3` 为 WB-IS 预留入口（在跨 VM 与显示所有权可撤销前仍保持写入导入非一致并沿用模式 2 维护策略；`[walk]` 页表 clean 保持开启） |
| `gpu-import-rw-coherent=0\|1` | 上游无此参数；R12 本地 `1` `[本地实机已验证 / 待合入上游]` | `[本地实机已验证 / 待合入上游]` 允许非合成器客户端按标志请求 WB-IS RW 一致性导入（非零归一为 `1`，单个对象仍需通过资格检查，排除合成器扫描输出与 `ownerUncached`；设 `0` 下次引导关闭；解析位置：`NativeAdrenoUserClient.cpp`） |
| `gpu-preempt-min-slice-us=N` | 上游无此参数；R12 本地 `1200`（`0..4000`）`[本地实机已验证 / 待合入上游]` | `[本地实机已验证 / 待合入上游]` Ring 1 最小执行时间片（µs，上限 `4000`；仅在 Ring 0 无排队作业时生效；设 `0` 下次引导恢复 Ring 0 立即抢占；解析位置：`NativeAdrenoSubmit.cpp`） |
| `gpu-status-page=0` | 开启 | 关闭只读共享 fence/status 页（回退 `GetStatus` 陷入） |
| `gpu-fence-wake=0` | 开启 | 关闭硬件中断驱动 fence 唤醒 |
| `gpu-pool=0` | `1`（开启） | 关闭内核内存池复用 |

> 注：`gpu-dcvs-min` 由 `UniXNU-sheng/package/GpuPowerProbe.cpp` 解析，已统一归入 §5。

## 4. `GopFramebuffer`、`DarwinBoot` 与内存参数

| 启动参数 | 默认值 | 作用 |
| --- | --- | --- |
| `vsync=N` | `60`（板级可设 `120`） | 设置面板刷新率（Hz，有效范围 `1..240`） |
| `gop-vsync-pll=0` | `1`（开启） | 关闭 VSync PLL 锁定 |
| `gop-latch-2stage=0` | `1`（开启） | 关闭 2 级 PLL `latchTimer` |
| `gop-timed-present=1` | `0`（关闭） | 开启按时间戳呈现 |
| `legacy-swap-time=0` | `1`（开启） | 关闭 `kLegacySwapInfoTime` 写入 |
| `legacy-frame-info=0` | `1`（开启） | 关闭 `FrameInfo` 回调上报 |
| `early-retire=0` | `1`（开启） | 关闭提前退休路径 |
| `ca-triple-buffer=1` | 板级默认（`UniXNU-sheng/board.toml`） | 开启 CoreAnimation `CAMetalLayer` 三缓冲模式，避免 120 Hz 显示队列三帧卡死（参见 [GPU_ARCHITECTURE_AND_ROADMAP.md](GPU_ARCHITECTURE_AND_ROADMAP.md) 与 [../reports/TestTodo.md](../reports/TestTodo.md)） |
| `ca-free-wakeup=1` | 板级默认（`UniXNU-sheng/board.toml`） | 在可用缓冲区释放时及时唤醒 CoreAnimation 提交等待方（参见 [GPU_ARCHITECTURE_AND_ROADMAP.md](GPU_ARCHITECTURE_AND_ROADMAP.md) 与 [../reports/TestTodo.md](../reports/TestTodo.md)） |
| `edge-prime-cpu=N` | 上游 `-1`（关闭，历史 R16 显式传 `7`）；R12 本地 `7` `[本地实机已验证 / 待合入上游]` | 绑定 Edge/高优先调度主核（`UniXNU-sheng/patches/xnu-12377/sheng-edge-prime-cpu.patch`；R12 本地默认 `7` 启用 CPU 7 渲染租约与 `WindowServer` 隔离，设 `-1` 下次引导关闭） |
| `edge-gpu-render-boost=0\|1` | 上游无此参数；R12 本地 `1` `[本地实机已验证 / 待合入上游]` | `[本地实机已验证 / 待合入上游]` 启用活跃 GPU 渲染线程 `TH_BUCKET_SHARE_FG` 交互性下限与 Prime 保留（设 `0` 关闭；`sheng-edge-prime-cpu.patch`） |
| `edge-ep-bg-keep=0\|1` | 上游无此参数；R12 本地 `1` `[本地实机已验证 / 待合入上游]` | `[本地实机已验证 / 待合入上游]` 活跃 GPU 渲染期将 `UT`/`BG` 后台线程保留在 E 核（A510）（设 `0` 关闭；`sheng-edge-prime-cpu.patch`） |
| `edge-gold-spill-e=0\|1` | 上游无此参数；R12 本地 `1` `[本地实机已验证 / 待合入上游]` | `[本地实机已验证 / 待合入上游]` WFI 降推荐激活且 Gold 过载时允许普通 `role==0` 任务向 A510 溢流（设 `0` 关闭；`sheng-edge-prime-cpu.patch`） |
| `edge-pe-spill=1` | `0`（关闭） | 开启 Edge P/E 集群溢出调度策略（`UniXNU-sheng/patches/xnu-12377/zzzzzzzzzzz-sheng-edge-matrix.patch`，见 [../reports/TestTodo.md](../reports/TestTodo.md)） |
| `payload-disk-outside=0` | 开启 | 禁止 `DarwinBoot` 将 `DARWIN_INPUT_PAYLOAD_DISK` 移至低窗口之外 |
| `outside-bs=0` | 开启 `[待合入]` | `[待合入]` 禁止 `DarwinBoot` 回收低窗口外 `BsCode`/`BsData`/`Loader` 区间 |
| `outside-splash-tail=0` | 开启 `[待合入]` | `[待合入]` 禁止 `DarwinBoot` 回收活动帧缓冲保护区之后的 splash 尾部内存 |
| `outside-unused-pil=1` | `0`（关闭）`[待合入]` | `[待合入]` 实验开关：允许 `DarwinBoot` 回收未使用的非 macOS PIL 区间（保留 `/reserved-memory` 与 `/memreserve/`；已在 `sheng` R3–R16 实测验证，见 [../reports/TestTodo.md](../reports/TestTodo.md) §1） |
| `ramblock-seed-prune=0` | 开启 `[待合入]` | `[待合入]` 禁止 `RamBlock` 在直连持久化叠加挂载后裁剪被遮蔽的 Data seed 页 |
| `wifi-dma-mib=N` | `96`（`48..128`）`[待合入]` | `[待合入]` 调整 WCN7850 Wi-Fi DMA 窗口大小（上游默认 `128`；传 `128` 回退旧值） |
| `diag-keep-staging=1` | `0`（关闭）`[待合入]` | `[待合入]` 诊断导出完成后保留约 `48–50 MiB` 暂存缓冲（集成分支默认成功后释放） |

## 5. `UniXNU-sheng` CPU / GPU 调频与温控参数（`[本地实机已验证 / 待合入上游]`）

SM8550-AB `GpuPowerProbe.cpp` 的 GPU OPP 档位表 `kGpuMHz[9]` 中，有效档位 `1..8` 对应 **`220, 295, 348, 401, 475, 550, 615, 680 MHz`**（索引 `0` 为表项 `0`，不是 `gpu-dcvs-min` 或 `gpu-dcvs-active-min` 的有效下限）。

| 启动参数 | 上游 `origin/main` | R12 本地默认（范围） | 单项回退 / 禁用 | 解析位置 | 作用说明 |
| --- | --- | --- | --- | --- | --- |
| `gpu-dcvs-min=N` | 源码默认 `3`（板级或测试可显式设 `8`） | `3`（`1..8`，`348 MHz`） | 按需显式设档位（如 `8` 对应 `680 MHz`） | `package/GpuPowerProbe.cpp` | 设定最低 GPU OPP 档位（受热上限约束） |
| `gpu-dcvs-active-min=N` | 无此参数（硬编码活动档 `max(floor, 6)`） | `3`（`1..8`，有效下限 `max(floor, activeMin)`） | `6`（`550 MHz`，模拟原硬编码活动档） | `package/GpuPowerProbe.cpp` | 设定活跃期 GPU DCVS 最低档位 |
| `gpu-dcvs-display-top=0\|1` | 无此参数（条件式默认顶票开启） | `0`（关闭） | `1`（恢复条件式显示顶票） | `package/GpuPowerProbe.cpp` | `1` 在满足 `sumBusy/sumNs >= 3%` 且 `dispAgeNs <= 250 ms` 时投顶档 `680 MHz` |
| `gpu-dcvs-thermal=0\|1` | 无此参数 | `1`（开启） | `0`（关闭渐进曲线与 `TRAPPING` 4 档限制；`SLEEPING` 恒限 1 档仍保留） | `package/GpuPowerProbe.cpp` | 启用 GPU 温控上限（`88/92/96 °C` 配 `2 °C` 迟滞限 7/6/4 档 + `TRAPPING` 4 档），严格后置于 floor/touch/wake |
| `gpu-dcvs-span=N` | `1` | `3`（`1..8` 采样窗口，每轮名义 16 ms） | `1` | `package/GpuPowerProbe.cpp` | 参与多窗口负载估计与升降档决策的窗口跨度 |
| `cpufreq-thermal-legacy=0\|1` | 无此参数（仅旧策略） | `0`（关闭） | `1`（切换旧 `over_any` 75%/50% 策略并禁用新分域/降推荐；注意本地默认 `cpufreq-boost-max-c` 仍为 `95`） | `package/CpuFreqProbe.cpp` | 启用旧版 CPU 温控分支（`boostResumeC` 差值回退 `7 °C`） |
| `cpufreq-e-shed=0\|1` | 无此参数 | `1`（开启） | `0` | `package/CpuFreqProbe.cpp` | 启用 E 核优先退频与 `(framing \|\| gold_shed) && d2_busy_pm >= 500` 下的 `d0` 效率拐点上限（`1344/1017.6/902.4 MHz`） |
| `cpufreq-prime-frame-pct=N` | 无此参数（与 `framePct=60` 共用） | `100`（`0..100`） | `60` | `package/CpuFreqProbe.cpp` | 渲染帧期内 Prime X3（`d2`）非 Turbo 帧地板百分比 |
| `cpufreq-d1-lmh-cap=N` | 无此参数 | 省略默认 `2323200 kHz`（显式非零按 `2188..2803` MHz 钳位并存为 `MHz×1000+999`） | `0`（禁用 `d1` 协同上限） | `package/CpuFreqProbe.cpp` | 活跃渲染且 `d2_busy_pm >= 500` 时多核 Gold / `d2` 受限协同上限（`2323.2 / 2188.8 / 2054.4 MHz`） |
| `edge-gold-lmh-shed=0..3` | 无此参数 | `1`（`>3` 钳位至 `3`） | `0`（禁用，恒返 `0xFFu`） | `package/CpuFreqProbe.cpp`、`ThermalPolicy.h` | 就绪、渲染活跃、`d2_busy_pm >= 500` 且 `(d2_clipped \|\| d1_hot_cores >= 3)` 时降低核心推荐度：`1`=固定 `0xBFu`（停 `cpu6`），`2`=固定 `0x9Fu`（停 `cpu5–6`），`3`=自适应 `0xBFu↔0x9Fu`；`pressure_level >= 3` 立即恢复 `0xFFu` |
| `cpufreq-d2-shed-turbo=0\|1` | 无此参数 | `0`（关闭） | `0`（关闭实验） | `package/CpuFreqProbe.cpp` | 可选允许在降推荐且无 `d2` 限频时尝试 `d2` `3187.2 MHz` Turbo |

> [!NOTE]
> 即使将 `gpu-dcvs-display-top=1`、`gpu-dcvs-active-min=6` 与 `gpu-dcvs-span=1` 同时设回旧值，R12 `GpuPowerProbe.cpp` 的升降档门限（连续忙 `32 ms` vs 旧 `50 ms`、需求裕量 `115%` vs `110%`、降档比例 `85%` vs `80%`）仍与上游不同；单项开关仅用于同镜像隔离对照，严格旧策略对比须固定上游构建。

## 6. `UniXNU/NativeMetal` 进程环境变量（`[本地实机已验证 / 待合入上游]`）

| 环境变量 | 默认行为 | 回退 / 覆盖规则 | 缓存与生效时机 | 解析位置 | 作用说明 |
| --- | --- | --- | --- | --- | --- |
| `NM_V2_COHERENT_CLIENT_IOSURFACE` | 非合成器进程默认开启 | 设为 `0` / `false` / `FALSE` / `off` / `OFF` 关闭（忽略首尾空白） | `OnceLock` 首次检查时缓存 | `rust/backend-xnu-adreno/src/lib.rs` | 允许非合成器客户端外部 IOSurface 请求 WB-IS RW 一致性导入（`WindowServer`/`backboardd` 强制关闭） |
| `NM_V2_SKIP_WC_IMPORT_MAINT` | 默认开启 | 设为 `0` / `false` / `FALSE` / `off` / `OFF` 关闭（忽略首尾空白） | `OnceLock` 首次检查时缓存 | `rust/backend-xnu-adreno/src/lib.rs` | 探测经内核 `NativeAdrenoMapFlagRequireUncached` 确认的 WC/NC 导入并跳过冗余提交侧 `dc cvac` |
| `NM_V2_GL_ASYNC_COMMIT` | 默认关闭（合格 GL CB 内联提交） | 首字符为 `1` 时恢复 GL 异步提交 | 静态局部变量首次调用时缓存 | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | 合格 OpenGL 命令缓冲内联提交（含 waits/segments/shadow work 的 CB 仍安全回退 `_submitQueue`） |
| `NM_V2_GCD_COMPLETION` | 默认关闭（非 RT 分支创建专用执行器） | 首字符为 `1` 时跳过创建非 RT 专用执行器，回退 GCD `_completionQueue` | 在非 RT 队列初始化分支读取（不覆盖 RT 执行器路径） | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | 控制非 RT 队列的命令缓冲完成回调派发路径 |
| `NM_V2_ZERO_FULL_DESC_SLICE` | 默认关闭（选择性清零） | 未设、空串或首字符 `0` 为假；其余非空首字符为真（如 `1`，注意字符串 `false` 首字符亦判真） | 静态局部变量首次调用时缓存 | `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm` | 开启后恢复每次整段清零描述符切片 |

## 7. 观测与诊断参数

以下参数默认关闭，仅用于性能剖析或故障复现：

| 启动参数 | 作用 |
| --- | --- |
| `phase1-obs=1` | 开启轻量观测环（`GopFramebuffer` 与 `AdrenoMetal`） |
| `phase1-stamps=1` | 配合 `phase1-obs=1` 采集短时 GPU 时间戳 |
| `phase1-sh=1` | 配合 `phase1-obs=1` 采集冷启动着色器编译语料 |
| `phase1-im-detail=1` | 记录 `>256 KiB` 的 `IC3` 影子拷贝明细 |
| `m2v-cpu-prof=1` | 开启单帧 CPU 录制分段剖析 |
| `diag=1` | 开启整栈诊断遥测与导出（引入额外开销，不用于正式帧率测量） |
| `gpu-trace=1` | 开启 GPU 追踪并设置 `SHENG_GPU_TRACE`（引入额外开销，不用于正式帧率测量） |

## 8. 持续 120 FPS 路线剩余拟议开关（`[提案 / 待实现]`）

面向持续 `≥118 FPS` 与原生 3K `≥90 FPS` 的 15 项尚未实现的路线图拟议开关统一维护在 [SHENG_120FPS_ROADMAP.md](../native-metal/SHENG_120FPS_ROADMAP.md#13-ack--qti-机制融合与拟议开关总表) §1.3，待实现并进入集成验证后合入本手册。
