# UniXNU 主线（NativeMetal V2 + Adreno740 + GopFramebuffer）移植到 Xiaomi 11 Pro mars（SM8350 / Adreno 660）缺口清单

分析日期：2026-12-20。只读分析，未改任何现有仓库，未执行设备命令。
分析目录：`E:/hackios/mars-data/unixnu-a660-gap/`（浅克隆，均为只读参考）。
本地对照：`E:/hackios/UniXNU`、`E:/hackios/UniXNU-zeta`、`E:/hackios/mars26`、`E:/hackios/mars-data/mars.dts`、`E:/hackios/mars-data/cc-artifact-notes.md`。

## 0. 结论摘要

主线栈当前是 **A740/SM8550 专用实现**，不是"改几个 chip ID 就能跑 A660"：

1. **内核侧 Adreno740** 与 `Sm8550Platform/ShengGmu` 强耦合：GMU 按 5 窗口（Core/Rscc/Pdc/Gpu/CxMisc）描述与启动；A660 实机是 4 窗口冷启动路径，TCM/CM3 偏移、PDC 在 AOP、RSCC 写法和 HFI 校验均不同。Ring/CP/fence 全部按 A7xx 两环/BV 线程/preemption 框架编写。`NativeAdrenoService.cpp` 里 `gpu_context_ready_` 从未置位，也没有调用 `NativeAdrenoGpuContextBringUp`，A740 当前主路径本身需先补齐上下文装配。
2. **展示/提交 ABI** NativeAdreno ABI v2（Method 21 `SubmitManifestFlex`）和 `NativeAdrenoPublish.cpp` 的 display watch/fence/mailbox 协议大体 SoC 无关，可复用；但 A6xx 必须改用单线程、无 BV 线程的 4-word prologue + `CP_EVENT_WRITE7 CACHE_FLUSH_TS` fence（zeta 已给出补丁）。
3. **SMMU**：A660 需要 TBU alias/掩码 SID（GMU 5/0x405，GPU 0/0x400 与 1/0x401）和容忍 Qualcomm 复位值 `0x007220ff` 的 free-slot 检查；主线 `ArmSmmu4K` 只支持精确 SID，缺 mask 字段。
4. **NativeMetal V2** 在 schema、`air-to-nir`、`pm4-a740`、`rust/metal-plan`、`backend-xnu-adreno`、`native-metal-v2-ffi`、ObjC 层多处硬编码 A740/A750（chip `0x43050a01/0x43051401`、GMEM 3 MiB、`num_ccu=6`、VA 48-bit、`load_shader_consts_via_preamble`、descriptor/PM4 集合）。A660：chip `0x06060001`、GMEM 1.5 MiB（`0x180000`）、`num_ccu=3`、`tile_align_w=96`、`highest_bank_bit=16`、`num_vsc_pipes=32`、UBWC 4.0（swizzle 6/macrotile 1）；`air-to-nir` 明确拒绝 non-gen7（`fd_dev_gen != 7`）。
5. **显示**：`GopFramebuffer` 的 `NativeDpuBackend` 接口、fence/latch/timed-present/snapshot 状态机和 `NativeGOPPresenter` 可复用；内置 `NativeLegacyDisplay` 只有 SM8550 DPU9 风格的简化两管直扫，并硬编码 sheng splash（`kBootIova=0xb8000000`）。mars 需要 SM8350 DPU 7.0 后端：8 pipes、QSEED3LITE、UBWC 4.0、DSI0 `0xae94000`/DCS 面板命令和背光。mars26 的 `MiniFramebufferFlip.inc`/`DpuScale.inc`/`DCS.inc` 是当前唯一在 mars 上跑通的 DPU 参考实现，但它是 CPU 拷贝 + 简化管线，不是 `NativeDpuBackend`。
6. **平台/构建**：SM8350 SoC 公共仓库（`UniXNU-sm8350-common`）在 GitHub 404，SM8350 仍是私有/未发布状态；`UniXNU-venus`/`UniXNU-odin` 仅各自带 A660/A660+UFS 片段。mars 无 FEAT_PAuth，而 `ipados-27.0.1` profile 是 arm64e（NativeMetal V2 要求该 profile），需离线 PAC 改写或补 arm64 profile 并解决 Metal ABIs；UFS 原生接管在 mars26 中仍挂（保留 loader mailbox）。
7. **最小闭环**建议分为：SM8350 SoC/board 仓库与可变基线 → A660 内核 probe/GMU/SMMU/CP（复用 zeta/venus/mars26） → NativeMetal V2 A660 硬件 profile 与 A6xx PM4/descriptor 适配（三角/像素） → GopFramebuffer SM8350 DPU 7.0 后端（直扫/UBWC4/QSEED3LITE） → 合成器。按现有代码密度，粗略 12–20 人周量级，最大不确定项在 A6xx descriptor/PM4 与 DPU 7.0 图层/命令模式。

---

## 1. Adreno740 内核驱动到 A660 的改动清单

根目录：`E:/hackios/mars-data/unixnu-a660-gap/Adreno740`（HEAD `0bd6c5e`，与 `E:/hackios/UniXNU/components.toml` 中 pin `0bd6c5e45288...` 一致）。对照 `E:/hackios/mars26/kernel/xnu/files/bsd/dev/annibale/annibale_a660.c`、`E:/hackios/UniXNU-zeta/package/` 和 `E:/hackios/mars-data/mars.dts`。

### 1.1 芯片识别与设备树匹配

| 位置 | A740 现状 | A660 需要 |
|---|---|---|
| `NativeAdrenoService.cpp:98-112` `advertisesAdreno` | 用 `"qcom,adreno"` 子串匹配，会误命中 `qcom,adreno-smmu` 等节点 | 改为精确 compatible 列表或按 `reg` + `chipid` 校验；match `qcom,kgsl-3d0`（mars.dts:22935） |
| `NativeAdrenoService.cpp:207-282` `start()` | 解析 `reg` 要求 ≥2 窗口，并找已发布的 GMU 服务（要求 ≥3 窗口），填 5 窗 `ShengGmu` | A660 DT：GPU 节点 7 个 reg 窗口（含 `rscc 0x3de0000/0x10000`，mars.dts:22935-22958）；GMU 节点只有 2 个（`kgsl_gmu_reg 0x3d6a000/0x34000` + `pdc_cfg 0xb290000/0x10000`，mars.dts:23770-23786） |
| `NativeAdrenoGmuService.cpp:140-209` | 匹配 `"qcom,adreno-gmu"`，映射全部 reg 并发布 base | mars GMU compatible 为 `qcom,gmu`，窗口顺序/数量不同；要么扩展 service 支持 2 窗并映射 GPU 节点的 RSCC，要么新增 A660 平台 provider |
| `NativeAdrenoA740HwInit.h:7-61,151-257` | A740/A730 生成的 hwcg 54 条、protect 46 条与寄存器宏 | A660 用 `UniXNU-zeta/package/ZetaA660HwInit.h`（`ZetaA660Hwcg`、`ZetaA660Protect`、`ZetaA650Gbif`、`ZetaA650IfpcPwrup`、`ZetaA6xxIfpcPwrup`、`ZetaA6xxPwrup`、`ZetaA650Pwrup`）替换/分支 |
| `NativeAdrenoBoard.cpp:8-57` | 通用 `parseIommus`/`parseReg` | 可复用；A660 `#iommu-cells=2` 的 stream id + mask 需保留 mask（mars.dts:13590-13608） |

A660 事实来源：mars.dts:22944 `qcom,chipid = <0x6060001>`、22946 `highest-bank-bit = <0x10>`、22948 `ubwc-mode = <0x04>`；mars26 `annibale_a660.c:130-148` `chip_id=0x06060001`、`highest_bank_bit=16`、`gmem_bytes=1536*1024`。

### 1.2 GMU 启动、窗口与 `ShengGmu` 耦合

| 模块 | A740 主线 | A660 实际/现有参考 | 差距 |
|---|---|---|---|
| 窗口模型 | `Adreno740/NativeAdrenoGmuPlatform.h/.cpp` 的 `ShengGmuWindows` 5 窗（Core/Rscc/Pdc/Gpu/CxMisc，来自 `UniXNU-sm8550-common/kits/Sm8550Platform/ShengGmu.h:8`） | Zeta：`ZetaGmu.c:10-11` 4 窗元组 `{0x03d6a000,0x03de0000,0x0b290000,0x03d00000}`，尺寸 `{0x34000,0x10000,0x10000,0x40000}`；无 CxMisc | 平台抽象从固定 5 窗改为表驱动；RSCC 在 GPU 节点窗口（mars.dts:22956 附近）；CX_MISC 在 GMU 域另址或不需要 |
| 冷启动 | `UniXNU-sm8550-common/kits/Sm8550Platform/ShengGmu.c:91-203` 校验 5 窗，走生成 `ShengGmuSource.h`，RSC setup 19 条，A7xx TCM `0x1f800/0x1f81c`，PDC setup，HFI init | Zeta `ZetaGmu.c:14-72,185-315`（源于 `msm_kgsl.ko 5.4.233` `a6xx_gmu_first_boot` for `adreno_gpu_core_a660v2`）：TCM `0x1b400/0x1c400`、`CM3_SYSRESET 0x1f800`、`FW_INIT_RESULT 0x1f81c`、`HFI_CTRL_STATUS 0x1f980`、`GENERAL_7 0x1f9cc`、AO regs `0x23b04..`、`CHIPID_FOR_GMU 0x06060100`；15 block 固件加载；PDC `SEQ_START_ADDR=0`、`ENABLE_PDC=0x80000001`；固定 17 条 RSCC 写（`RSC_STATUS0`、`PDC_SLAVE_ID=1`、`SEQ_MEM_0_DRV0` 值 `0xeaaae5a0...`、`PDC_MATCH...`）；`GMU_HFI_CTRL_INIT=1`；HFI 版本 `hfi_version>>28 < 2` 拒绝 | 不能复用 ShengGmu 冷启动；需新增 A660 GMU 平台实现或移植 ZetaGmu.c 为 SoC-neutral 模块 |
| GMU 配置/内存 | `NativeAdrenoGmuConfig.cpp`：Icache `0xffc000`、Dummy `0x4000`、Debug `0x7000`、Log `0x4000`、Hfi `0x4000`，校验 span/iova | A660 固件 `a660_gmu.bin` 55256 字节，hash pin（ZetaGmu.c:68-72）；需重算各段大小与 mask | 配置表按 chip/A660 参数化；A660 不支持 16K 页场景需确认（mars 是 4K） |
| GMU vote/频点 | `UniXNU-sm8550-common/kits/Sm8550Platform/ShengGmuVotes.c`、`ShengGmuCommandDb.c`（8 命令名 + SM8550 约束） | Zeta `ZetaGmuVotes.c`：A660 档位 11/12（speed bin 0/5/7 与 1/3），GMU 200 MHz，DDR8 BCM SH0/MC0/ACV + CNOC CN0；`ZetaGmuGpuLevels` 53-60，`ZetaGmuBuildStartup` 112-165 | 新 A660 command DB/vote 表；验证与 Qualcomm `a660_gmu.bin` HFI 协议 |
| ZAP / SQE | `NativeAdrenoService.cpp:352-374` 校验 gmu/sqe/zap 镜像；Sheng 用 `a740_sqe.fw`、`a740_zap.mbn` | Zeta `GpuPowerProbe.cpp`：`a660_sqe.fw` 拷贝跳过首 dword；ZAP 由 TrustZone PAS 加载 `a660_zap.mdt/.b02`；mars26 `userland/firmware-a660/` 已有 gmu/sqe/zap | 固件文件名/hash/大小替换；ZAP 加载方式（TZ PAS vs 内核直写）与 A740 不同 |

结论：`ShengGmu`/`Sm8550Platform` 与 A660 是两套 GMU 硬件流。建议新建 `A660Gmu` 平台 provider，不篡改 Sheng 语义，让 `NativeAdrenoService` 通过接口选择。

### 1.3 SMMU 上下文、SID 掩码与 GPU VA

A660 SMMU 事实（mars.dts:13590-13608；`annibale_a660.c:1082-1250`；Zeta `GpuPowerProbe.cpp:131,620-730`；`GpuPowerBoard.h`）：

- `kgsl-smmu@3da0000`：`qcom,qsmmu-v500`，3-level/split table，`dma-coherent`，激活 `SMMU_ACTLR` 含 mask `0x400`；`#iommu-cells=2`。
- GMU：context bank 1、ASID 1、SMR/S2CR slot 2 与 3，SID `0x005` + alias `0x405`（`NATIVE_ADRENO_ROUTE(2,3)` / `NATIVE_ADRENO_STREAM(5,0x400)`）。
- GPU：context bank 0、ASID 2，slot 0/1 用 SID `0x000/0x001`，slot 4/5 用 alias `0x400/0x401`。

主要缺口：

1. `E:/hackios/mars-data/unixnu-a660-gap/ArmSmmu4K`（HEAD `caa70b0`）SMR 只支持 exact SID；需加 `ArmSmmu4KStream { sid, mask }` 并同时编程 SMR 的 ID + MASK（TCU 中 alias 0x400）。zeta `NativeAdreno-tbu-alias.patch` 给出 `NATIVE_ADRENO_ROUTE/NATIVE_ADRENO_STREAM`、`NativeAdrenoRoutes()` 以及对 `NativeAdrenoGmuContextBringUp`/`NativeAdrenoGpuContextBringUp` 的签名改动，并要求校验 mask 为单 bit、slot alias。可移植为 ArmSmmu4K 通用能力。
2. `ArmSmmu4K` free-slot S2CR 检查过严：A660 Qualcomm SMMU 复位值是 `0x007220ff`（CBNDX 0xff），主线会判 fault。zeta `ArmSmmu4K-fault-slot.patch` 只比较 TYPE 位 `(3u<<16)==FAULT`，应合入。
3. `NativeAdrenoGmuContext.cpp:18-90`：当前按 GMU bank/asid/slot/sid 固定单 SID 启 bank、映射 0..2 GiB；需改成 route 数组（GMU 2 路 alias）。
4. `NativeAdrenoGpuContext.cpp:294-375`：硬编码固定 IOVA `GpuSqeIova 0x100000`、`GpuRingIova 0x200000`、`GpuMemptrsIova 0x300000`、`GpuPwrupIova 0x301000`、`GpuScratchIova 0x302000`、零页在 0；按 48-bit/2GiB VM 设计。A660 `annibale_a660.c`/zeta 使用 32-bit GPU aperture（`GpuPowerProbe.cpp:745` `gDeviceInfo` `{0x06060001,0x180000,...,0x1fffffffff000,...}`；zeta 另有 `NativeAdrenoAddressSpace.h` 补丁：32-bit aperture、kernel/board 512 MiB、client 窗口 `0x20000000` 起、2 GiB/768 MiB/768 MiB、GPU 4 GiB）。需 A660 地址空间策略分支或直接采用 zeta `zzzzz-gpu-address-space` 设计，但注意与 NativeMetal V2 48-bit VA 假设冲突（见 §2.1）。
5. `NativeAdrenoGpuContext.cpp:391-462` `createVm` 按每个 ASID 建 VM；A660 当前只用首个 context/单 ASID，且 `annibale_a660.c:3237-3440` 是单 context + 32-bit 空间，需降低/配置 VM 数并核对 GPU 物理地址高位。

`UniXNU-zeta/package/NativeAdreno-16k-vm.patch`、`vm-object-budget`、`client-object-budget` 等为页大小/对象预算通用补丁，A660 4K 页不是必需，但 object budget/view unmap 等修复可参考。

### 1.4 电源、时钟与复位（GPUCC `0x3d90000`）

- 主线 `ShengGmu`/`Sm8550Platform` 面向 SM8550 GPUCC/GDSC；A660 需要 mars 的偏移：
  - `annibale_a660.c:508-526` GPUCC 基址 `0x3d90000` 与相关 GDSC/时钟寄存器。
  - `UniXNU-zeta/package/GpuPowerBoard.h`：GCC GPU page `0x171000`、vote page `0x152000`、GPUCC `0x3d90000/0x9000`、SMMU `0x3da0000/0x1000`（仅 gr0）、GPU `0x3d00000/0x1000`；GCC cfg AHB `0x004`、memnoc `0x00c`、dnoc `0x018`、ddrss `0x154`；PLL vote `0x52000` bits 15/16；GPUCC CX GDSCR `0x106c`、GX `0x100c`、AHB `0x1078`、CX GMU `0x1098`、SMMU vote `0x5000`、CX HW CTRL `0x1540`；GDSC mask 与 SMMU ID regs；RBBM_STATUS dword `0x210`。
- Zeta `gpb_gmu_clocks_on`：使能 GMU PLL/GPLL0、hub 150 MHz、GMU 200 MHz、CX/GX/AHB/CX_GMU/SMMU vote 等，必须替换主线板级电源调用。
- A660 init 寄存器表：Zeta `GpuPowerProbe.cpp:408-465` `a660Start()`（UBWC4 hbb16、`UCHE_CMDQ_CONFIG=0x66906`、`UCHE_CLIENT_PF=1`、`CP_APRIV_CNTL`、`PC_DBG_ECO_CNTL`、hwcg、`RB_CCU_CNTL` 等）对照主线 `NativeAdrenoA740HwInit.h` 与 `NativeAdrenoGmu*`；无 A660 `a660PwrupList`（`GpuPowerProbe.cpp:467-486`，4 组 list：IFPC、IFPC+preemption、A650 list、GBIF/PERFCTR 含 CPU-GPU lock header）。
- 需要把 `NativeAdrenoPwrupRegs.h` 的 16 个 A7xx 寄存器（`0x00000e09...0x0000b602`）与 `NativeAdrenoPwrup.h` A7xx 3×u32 lock + union u8 ifpc/preemption/u16 dynamic 语义替换成 A6xx 2×u16 形式（见 §1.6）。

### 1.5 Ring、CP 初始化、fence 与 A6xx 提交帧格式

这是从 A7xx 到 A6xx 最大的结构差异。主线 `Adreno740/NativeAdrenoRing.cpp`：

- 常量 `13-94`：A7xx 包定义、`CP_THREAD_CONTROL 0x17`、`CP_SET_MARKER 0x65`、`CP_RESET_CONTEXT_STATE 0x1f`、`CP_SMMU_TABLE_UPDATE 0x53`、`CP_SET_PSEUDO_REG 0x56`、`CP_CONTEXT_SWITCH_YIELD 0x6b`、`CP_EVENT_WRITE7 0x31/0x32/0x33`、`CP_SET_AMBLE 0x55`、WFI 等。
- `emitPrologue` `206-257`、`emitFence` `259-272`、`emitFramedFence` `273-311`、`submitWords` `623-670`：A740 带 framed fence、preemption yield、SMMU table switch、BV 线程；fence 使用 framed 机制。
- `program()` `453-466`：写 base/rptr/cntl/wptr/scratch，但 `control_` **缺 bit27**。A6xx 要求 `CP_RB_CNTL` 的 `NO_UPDATE`（bit27，禁止硬件回写 rptr）与 `annibale_a660.c:2511` `CP_RB_CNTL_VALUE = 12 | 2<<8 | 1<<27` 对应。
- `CP_ME_INIT`：`NativeAdrenoCpInit.cpp:6-12,29-62` A740 写 `CP_THREAD_CONTROL`（含 `CONCURRENT_BIN_DISABLE 1<<27`）+ `CP_ME_INIT (0x48)` 7 payload words、mask `0x13b`、3 contexts、`0x20000000`、opmode 2、pwrup lo/hi、`1<<31`。A660 现有差异：
  - mars `annibale_a660.c:2519,2862-2870`：8-payload 最小 init（`0x2f,3,0x20000000,0,...`）。
  - Zeta `GpuPowerProbe.cpp:686-699`：`CP_ME_INIT` 11 payload words、mask `0x16f`、3 HW contexts、`0x20000000`、opmode 2、4 组 pwrup list iova（lo/hi）+ 0。
  - 需选定 A660 质量基线（建议以 Zeta 的 11-word + `a660PwrupList` 为准），并核对 `CP_SQE_INSTR_BASE` (`0x830`)、`CP_SQE_CNTL=1`、`CP_SET_SECURE_MODE 0x66`、`CP_MEM_WRITE 0x3d` 写 `0x5e9a660`（`GpuPowerProbe.cpp:700-730`）。
- fence：A6xx 不用 framed fence，也不发 BV/thread control。zeta `NativeAdreno-a6xx-fence.patch` 给出：
  - `emitPrologue` 4-word A6xx 变体（`CP_EVENT_WRITE 0x18` depth invalidate、`0x19` color invalidate），对应 `annibale_a660.c:3692-3701`。
  - `emitFence` 用 `CP_EVENT_WRITE7` opcode `0x46`、event `0x04 CACHE_FLUSH_TS` + IRQ bit31（`annibale_a660.c:3708-3712` 用 `CP_EVENT_WRITE EVENT_CACHE_FLUSH=0x04` 的写法也需对照 A6xx packet 编码）。
  - `submitWords` 加 `RingA6xxPrologueWords+RingFenceWords`，去掉 framed fence。
- 两环/preemption：`NativeAdrenoRing.cpp:335-372`、`NativeAdrenoSubmit.cpp:561-583,834-876,953-1260,1187-1219,1487-1979` 是双环 + BV 线程 + preemption 设计。A660 是单环单线程，不支持 A7xx preemption；需在 submit/ring 层按 `isA6xx` 关闭 secondary ring/preempt/framed 路径，仅保留单序号 fence 和 hang check。oracle：A740 双环 fence 与 preemption 逻辑不可原样用于 A660。
- `NativeAdrenoPublish.cpp:301-480,1017-1140,2047-2224` 的 export（`native_adreno_register_display_wake`、`native_adreno_fences`、`native_adreno_surface_fence`、`native_adreno_both_rings_fences`、`native_adreno_ring_done_lockfree`、`native_adreno_new_user_client`、mailbox/display handoff）大部分 SoC 无关，但 `both_rings_fences`/ring_done/display drain 假定两环，A660 需单环兼容；`AGXDeviceUserClient` 命名与 IOKit glue 可复用。

### 1.6 ABI v2 / Method 21 与用户客户端

- `NativeAdrenoABI.h:13-60,193-198,237-247,282-286`：方法编号、`SubmitManifestFlex`（Method 21）结构与 flags；`NativeAdrenoUserClient.cpp:737-780` 方法表、`502-617` Method 19/21 校验与 `submitManifestFlex`；`NativeAdrenoClient.cpp:16` flags。这部分 ABI 与 SoC 无关，可复用。
- `NativeAdrenoService.cpp:430-468`：ring/fence/SQE 分配与映射，SQE 拷贝；A660 需改 SQE hash/首 dword 跳过（Zeta：`a660_sqe.fw` 跳过首 4 字节，`GpuPowerProbe.cpp`），并把 `NativeAdrenoRingIo`、ring attach 接到 A6xx ring。
- `NativeAdrenoService.cpp:495-499,503-509`：中断 attach/programMask、execbuf、`NativeAdrenoUserClient::open`；A660 中断/寄存器基址需使用 GPU 节点 reg 窗口，`NativeAdrenoGpuContextBringUp` 必须在 service start 中实际调用并置 `gpu_context_ready_`（当前文件无调用、`gpu_context_ready_` 成员 line 70 默认 false，而 CP 路径 line 428 检查它）。
- `NativeAdrenoService.cpp:475-488` `NativeAdrenoPwrupList::buildA740` 需替换为 A660 pwrup list 构建。
- `NativeAdrenoService.cpp:309-343` `gpu-bringup=1` 调试路径可作为 A660 分阶段 bring-up 入口，但要把 GPU context bank/asid/routes 与 32-bit aperture 改成 A660 参数。

### 1.7 与 `UniXNU-zeta/package/NativeAdreno-*.patch` 及 mars `annibale_a660.c` 的复用对照

| 来源 | 能力 | 可直接复用性 | 备注 |
|---|---|---|---|
| zeta `NativeAdreno-a6xx-fence.patch` | A6xx 4-word prologue + `CACHE_FLUSH_TS` fence + 无 framed fence | 高（需适配 Adreno740 新常量/寄存器命名） | 建议直接作为 `isA6xx()` 路径 |
| zeta `NativeAdreno-tbu-alias.patch` | SMMU route/alias、GMU/GPU context bringup 多 SID | 中高（依赖旧 ABI 签名，需重放到 A740 API） | 与 `ArmSmmu4K` mask 一起做 |
| zeta `ArmSmmu4K-fault-slot.patch` | 容忍 free slot S2CR `0x007220ff` | 高 | 通用修复 |
| zeta `zzzzz-gpu-address-space`（`NativeAdrenoAddressSpace.h`） | 32-bit GPU aperture、client 窗口、GMU/GPU table pages | 中（与 NativeMetal V2 48-bit VA 冲突） | 若保留 NativeMetal 48-bit 则改用 A660 4K/48-bit 映射并验证 |
| zeta `ZetaA660HwInit.h`、`ZetaGmu.c`、`ZetaGmuVotes.c`、`GpuPowerProbe.cpp` | A660 完整 probe、4 窗 GMU 冷启动、HFI v2、RSCC 17 写、a660Start、pwrup list、CP init、单轮用户态提交 | 高（实测单次真机走到 HFI ready/GPU context/CP/ZAP/publish/4 次提交） | 与 `ZetaGmu.h/.c` 和 `A660-LIVE-DIAGNOSTICS.md` 对应；缺 Metal/显示 |
| zeta `NativeAdreno-16k-vm`、`client-object-budget`、`metal-text`、`scope-fresh`、`view-free/unmap`、`zz*` | 对象预算、view 生命周期、host stall、iOS26 client 状态等 | 中高（不少是 ABI/IOKit 通用 bug 修复） | 需逐个审阅是否已进主线 Adreno740 |
| mars26 `annibale_a660.c:130-148,508-526,936-1022,1082-1250,2314-2538,2554-2609,2790-2998,3237-3440,3670-3715` | 真实 iOS 26 下工作的 A660 电源/GMU/SMMU/CP/ring/submit 参数 | 高（数值与流程参考） | 旧 redwood/annibale 驱动风格，非 IOKit NativeAdreno 架构；GMU 窗口 2 个 reg + RSCC、SMMU IDs、`CP_RB_CNTL` bit27、CP init 8 词、submit prologue、`CP_SCRATCH_REG2`/`ring_time` 可对齐 |
| mars26 `annibale_gpu_dispatch.c` | mars 到 redwood A660 API 桥 | 低（旧架构） | 仅说明 mars 硬件路径已验证 |
| `UniXNU-venus/package/Adreno660/*`、`A660-LIVE-DIAGNOSTICS.md` | Mi 11 SM8350 上 GMU ready、votes、cold start、GPU context/SQE/ring/CP init、ZAP stage9、CP_MEM_WRITE、publish、2 轮 user client 提交 4/4 | 高 | 证明 A660 NativeAdreno（旧 zeta 架构）可跑；无 frame/desktop，显示仍 CPU/GOP |

---

## 2. NativeMetal V2 到 A660 的改动清单

根目录：`E:/hackios/mars-data/unixnu-a660-gap/NativeMetal`（HEAD `db624fa`；注意 `UniXNU/components.toml` pin 为 `677cdbb...`，存在版本漂移，落地前需对齐 pin）。

### 2.1 芯片选择与全局常量（schema / ABI）

- `schema/rust/src/resource.rs:4-20`：仅 `ADRENO740_CHIP_ID=0x4305_0A01`、`ADRENO750_CHIP_ID=0x4305_1401`，`is_supported_adreno_chip` 只接受两者；`ADRENO740_GMEM_BASE=0x1000000`、`GMEM_BYTES=3_145_728`（3 MiB）、VA 48-bit（`VA_START=0x1_0000_0000`、`VA_SIZE=0xFFFF_0000_0000`）、`UCHE_TRAP_BASE`、`UBWC_VERSION=4`、`HIGHEST_BANK_BIT=16`、`UBWC_SWIZZLE=6`、`MACROTILE_MODE=1`，线性对齐 256/512、页 4096、sheng GOP 直扫常量 `3048x2032@120 stride 12192 total 24774144`。
- `schema/include/native_metal/resource_contract.h:14-25` 同组常量。
- A660 需要：`ADRENO660_CHIP_ID=0x0606_0001`（或 `0x06060001` 及 `0x06060000` 变体检查，mars.dts 用 `0x6060001`，odin 文档提到 `0x06060000`）、GMEM 1,572,864 字节（1.5 MiB）、`num_ccu=3`、`tile_align_w=96`、`highest_bank_bit=16`、`num_vsc_pipes=32`、UBWC4 swizzle 6/macrotile 1；GMEM base/CCU carveout 与 A740 不同（Mesa fd6 A660 参数），不能沿用 `0x2F4000`/6 CCU/`0x1000000`。48-bit GPU VA 与 A660 当前 32-bit aperture 的取舍需先定案（A660 可支持 48-bit? 需核对 `ArmSmmu4K` stage1 T0SZ 与硬件 TTBR0 位宽；mars6 实际使用 32-bit GPU 地址空间）。
- GOP 扫描常量是 sheng 面板 3048x2032@120 专用；mars 面板 1320x2868@120，需改为每板/每显示配置。

### 2.2 `cpp/air-to-nir` 与 IR3

- `cpp/air-to-nir/src/air_to_nir_cabi.cpp:265-275`：`nm_air_compiler_create` 只接受 740/750；`279` `fd_dev_gen(&ctx->dev_id) != 7` 直接拒绝 A660（gen6）。需放开 A660 并映射 Mesa `fd_dev_info`（A660 为 gen6/A6xx 参数）。
- 同文件 `286-316` 属性：`load_shader_consts_via_preamble=false`（compute）、`has_alias_rt`、`has_early_preamble`（仅 750 true/740 可选）、`has_scalar_alu=false`；`opts.storage_16bit`、`opts.uche_trap_base=0x1fffffffff000`；`317-340` 编译器创建；`71-86` 版本串 A740/A750；`670` chip id 接口；`2636` 传 chip_id 给 ir3。需按 A660 设置 gen6 属性：确认 `has_fs_tex_prefetch`（mars `cc-artifact-notes.md` 已发现 AIR23 `has_fs_tex_prefetch=False` 是 artifacts 相关观察，但非根因）、`UCHE_TRAP_BASE`、preamble 常量上传方式（A660 不支持 A7xx 的某些 preamble/alias RT 特性需核对 Mesa fd6）。
- `air_to_nir_cabi.h:15-16,470`：仅定义 `NM_AIR_CHIP_ADRENO_740/750` 与公开接口，需加 660。
- `cpp/air-to-nir/src/ir3_pipeline.cpp:9927,9936,11437,11543,11822-11824`：`chip_id` 参数基本未使用，注释与 `load_shader_consts_via_preamble` 分支带 A740 假设；主体 NIR/IR3 lowering 平台无关，但需 A6xx ISA 差异审查：
  - A6xx vs A7xx IR3 指令、寄存器数量/索引、`samp`/`isam`、`ldg`、shared/const 布局、`f2f16`/MAD f16 contract、atomic NAND reject（`air_to_nir.cpp:8061,10279`）、bindless arg table 槽位（`4838-4844`）、SB6_FS_TEX 槽位（`3710`）、fs_primid_loc（`3679`）等都要按 A660 校验。
- 着色器 variant chip 参数目前通过 `nm_air_compiler_create` 的 chip_id + 编译时属性传递；无独立 A660 profile 结构，需新增（或从 Mesa fd6 生成表）。

### 2.3 `cpp/pm4-a740`（A740 专用 PM4/寄存器/descriptor）

- `include/pm4_a740/gmem_a740.h:1-13,21-60,63-76`：注释即写明 Mesa `FD740` 参数：GMEM 3 MiB、可用 `0x2F4000`（48 KiB CCU at `0x2F4000`）、`num_ccu=6`、`tile_align_w=96`（1bpp 192）、`tile_align_h=32`、tile max 2016x2032、gmem align 16x4；宏 `NM_A740_TOTAL/CCU/USABLE`、A750 VPC attr/CCU/usable、`NM_A740_VSC_MAX_PIPES=32`、VSC pitches/offsets/min BO。A660 的 `tile_align_w=96` 与 `num_vsc_pipes=32` 相同，但 `num_ccu=3`、GMEM 1536 KiB、CCU carveout 大小/位置不同。需把宏/函数参数化为 chip profile，而非只区分 A750 三元式。
- `src/gmem_a740.cpp:1359,1522-1533,1752,2229-2430`：`nm_a740_plan_gmem_tiles` 硬编码 `NM_A740_TILE_ALIGN_W/H`，usable bytes 只做 A750 vs A740 二选一；CCU carveout offset line 1752 同样；VSC 规划用 `NM_A740_VSC_MAX_PIPES=32` 与 UBWC4 检查。A660 需新 profile：total 0x180000、CCU 3 个、usable 计算按 Mesa fd6 A660、`tile_align` 96/32、hbb16。
- `src/ubwc_a740.cpp`/`include/.../ubwc_a740.h`：UBWC 4.0 macrotile/flag 布局（align 4096、flag pitch align 64、height align 16/64、max 15 mips、uncompressed `0xFF`、min width 16）；`base_cpp_ubwc` `266-270` 注明 A740/750 `has_8bpp_ubwc=false`；`get_ubwc_blocksize` `313+`；`nm_a740_compute_ubwc4_mip_layout` `392+`、validate `547+`、D32S8 双平面。mars.dts 确认 `sde-ubwc-version=0x400`、swizzle 6、macrotile 1，UBWC4 支持存在；仍需按 Mesa fd6 核对 A660 block geometry、8bpp/64bpp 标志、hbb 与 flag layout（mars26 的 Mesa FD660 已能产出 UBWC4，可交叉验证）。
- `include/pm4_a740/pm4_a740_cabi.h:12-34,63`：`NmPm4EmitConfig.chip_id`（0 默认 A740、传 A750 切分支），`nm_pm4_lrz_active_slots` A750 8 槽/否则 12 槽；`NmPm4LrzTracker` 槽数。A660 需 A660 分支（LRZ 槽/UBWC/CCU/性能配置待定，可参考 A6xx）。
- `src/emitter.cpp`（11445 行）：大量 `limits.chip_id == NM_ADRENO740_CHIP_ID / 750` 分支（如 `101-111` `hw_vsc_disabled` 返回 chip != 750、`156` `vsc_max_draws_limit`、`477/483` UBWC4 flags、`1300+` coherency、`1325` `a740_ubwc_uche_ok`、`4090/4096/4207/4290/4388/4525/5583/5604/5957/6137` 等），以及 A7xx 包：CP_SET_DRAW_STATE group mask、preemption/BV、CCU events、CP_LOAD_STATE6、A7xx SSBO descriptor 编码。A660 需要第 3 套 profile 或独立 A6xx emitter 路径：确认 A6xx 的 CP_SET_DRAW_STATE 用法、无 BV/preemption、CCU 事件语义（A6xx `EVENT_WRITE`/`CACHE_FLUSH`）、shader const/SSBO 描述符格式、render target/UBWC flag 编码。这是最大工作量区之一。
- `src/descriptors_a740.cpp`（1488 行）：A740 64B bindless 描述符打包，使用 UBWC4、`TILE6_3`、显式 UBWC metadata、WZYX 与 A7xx SSBO words。A6xx 的 texture/sampler/image/SSBO 描述符位域与 TILE6_3/UBWC 元数据格式不同，不能原样用；需要 A660 descriptor packer（Mesa fd6 是参考）和 ABI 校验。
- `src/ib_writer.cpp/.hpp`、`src/sysmem_3d.cpp`：IB 写入、dirty domains、barrier/coherency 为 A7xx 假设；A660 需对齐 cache flush/invalidate events 与 `CP_EVENT_WRITE7` 能力（A6xx 支持 `CP_EVENT_WRITE7` 但部分 cache op/事件不同）。
- `cpp/pm4-a740` 无 A660 芯片 profile；建议新增 `pm4-a660` 或 `chip_profile` 表，避免把 A6xx 逻辑塞满 A740 文件（也利于 3000 行限制；emitter 已 11445 行）。

### 2.4 `rust/metal-plan`、`backend-xnu-adreno`、`native-metal-v2-ffi`、ObjC

- `rust/metal-plan/src/layout.rs:14-39,1772`：常量含 `ADRENO750_GMEM_USABLE_BYTES=0x2AC000`、UBWC 常量；`is_supported_adreno_chip(self.chip_id)` 只支持 740/750。A660 需 GMEM 1.5 MiB usable/CCU 预算与 chip 校验；UBWC layout 计算与 A660 参数匹配。
- `rust/metal-plan/src/batch_builder.rs`（12923 行）：chip id 默认 A740 `707/739/788`，`set_chip_id 788`，A750-only 分支 `9632,9713-9762`；planner 多处按 A740/A750 写死。需 A660 资源/管线预算分支。
- `rust/metal-plan/src/lib.rs`（6313 行）：文档称 platform-agnostic for A740，但 `chip_id: ADRENO740_CHIP_ID` line 549 与测试硬编码 740；`resource.rs`、`render_pass.rs`、`sync.rs` 也需 A660 审查（尤其 residency/GMEM hazard、UBWC metadata、LRZ、VSC 限额）。
- `rust/backend-xnu-adreno/src/transport.rs:8-9,833-842`：导入 A740 常量并把 `chip_id=ADRENO740_CHIP_ID`、`gmem_bytes=ADRENO740_GMEM_BYTES`、`gmem_base=ADRENO740_GMEM_BASE`、hbb、swizzle、ubwc_version 写入 device info；`lib.rs:614` 检查 `is_supported_adreno_chip(dev_info.chip_id)`；`abi.rs:427-436` device info 字段固定。需改为设备实际上报（从内核 `gDeviceInfo`/IOCopy 取得 A660 值）并支持 660。
- `rust/native-metal-v2-ffi/src/lib.rs`（20171 行）：`chip_id/gmem_bytes` 默认 A740 `1729-1730`；`is_a750` 逻辑 `10280-10420`（LRZ slots 12MiB/8 vs 6MiB/12、VSC BO A750 82 MiB vs A740 8-64 MiB zeroed、slot stride `0x2900000`）；`active_slots 10916`；`0x0000_A740` marker `4329/4416`；device info 断言 `12834`。需引入 A660 分支，且 A660 的 LRZ/VSC BO/UBWC metadata 预算从内核/硬件事实重算，不能套 A740 默认。
- `objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm`（大文件）：A740 描述符常量；`nm_v2_compute_a740_pvtmem_layout` `1507-1532` 使用 A740 `num_sp_cores=6`（A660 `num_sp_cores`/`num_ccu=3` 需按 Mesa fd6）；chip 默认 A740、64B bindless 槽位处理需 A660 参数。需新增 A660 profile 与设备查询。
- `backend-linux-msm` 仅引用 ADRENO740，Linux 调试后端与 A660 无直接关系，可后置。

### 2.5 NativeMetal V2 A660 汇总

需要新增/改造：
1. 统一 chip profile 表（chip id、GMEM 大小/CCU 数/CCU carveout、tile_align、hbb、UBWC 版本/swizzle/macrotile、VSC pipes、LRZ/PVTEM/寄存器常量），在 schema、ABI、pm4、metal-plan、ffi、objc 之间共享；不要继续靠二元 `A750 ? ... : A740`。
2. `air-to-nir` gen6 支持与 A660 属性/ISA 审查。
3. A660 PM4 emitter/descriptor/UBWC/GMEM 资源规划；现有 `pm4-a740` 不能直接复用。
4. A660 device info 与 GMEM/VA 地址空间策略（与内核 SMMU/GPU context 对齐）。

---

## 3. 显示：GopFramebuffer 到 SM8350 DPU 7.0 的改动

根目录：`E:/hackios/mars-data/unixnu-a660-gap/GopFramebuffer`（HEAD `53f49cd`）；对照 `E:/hackios/UniXNU-sm8550-common/kits/Sm8550Platform/dpu/Sm8550Dpu9*.h`、`UniXNU-sheng/package/ShengDpu9Backend.cpp`、`E:/hackios/mars26/kernel/xnu/files/iokit/Kernel/MiniFramebuffer*.inc`、`mars.dts`。

### 3.1 可复用部分（SoC 无关）

- `NativeDpuBackend.h:1-374`：完整后端接口（capability bits、LayerDesc/UbwcInfo/VideoInfo/SurfaceKey/FetchLayout、ops：`start`、`canScanout`、`present`、`querySurfaceFences`、`activeScanoutKeys` 等），ABI v1，`kMaxLayers=4`；弱注册函数 `369-373`。这是 SM8350 后端应实现的接口。
- `NativeGOPPresenter.cpp`/`NativeMobileDisplay.cpp`：GOP handoff、`IOMobileFramebuffer` provider 接口、显示服务契约，基本 SoC 无关。
- `NativeLegacyDisplay.cpp` 中的状态机/辅助头：`NativeLatchSchedule.h`、`NativeTimedPresent.h`、`NativeScanReturn.h`、`NativeSnapshotPin.h`、`NativeGpuTrace.h`，以及 fence/display-watch/snapshot/latch 逻辑（如 `908-953`、`1028-1075`、`1592-1714`）可复用。它们通过 weak `native_adreno_*` 与 `NativeDpuBackendOps` 对接 GPU fence，与 SoC 无关。
- 启动参数协议（`gop-surface-fence`、`gop-direct-pipeline`、`gop-fence-irq`、`gop-hw-vblank`、`gop-vsync-pll`、`gop-latch-2stage`、`gop-timed-present`，`NativeLegacyDisplay.cpp:809-845,1592-1714`）与 `dpu-scanout>=2` 可作为 mars 调试入口；但具体 DPU 编程必须换后端。

### 3.2 主线里 SM8550/DPU9/sheng 写死的部分

- `NativeLegacyDisplay.cpp:758`：`kVig[2]={0x4000,0x6000}`、`kCtlFlush=0x15018`、`kBootIova=0xb8000000U`、`kBootStride=0x2fa0`（sheng splash 尺寸/地址）；`792` 硬编码 `IODeviceMemory::withRange(0xae01000,0x8f000)`（MDSS MDP 窗口）；`790` 依赖 `native_ufs_dpu_map`/`native_ufs_dpu_state`。
- `flip()` `908-953`：无后端时只写每 VIG `+0x14` iova、`+0x24` stride、CTL flush `0x3`（两管直扫）；UBWC active 时直接拒绝（`else if UBWC active refuses`）。不支持多图层、UBWC4 直扫、QSEED 缩放、DCS 命令模式。
- `directSlot` `1028-1075`：依赖 `native_ufs_dpu_map(slot,pages,count)` 与可选 `native_dpu_retain_ubwc_companion`；这些 UFS/loader 侧钩子在 mars 上需按 mars26 loader mailbox/CPU copy 路径重接。
- SM8550 DPU 9.0 kit（`Sm8550Dpu9*.h`、`ShengDpu9Backend.cpp`）：MDSS `0xae00000`、MDP `0xae01000`、VIG0..3 `0x4000+i*0x2000`、DMA0..5 `0x24000+i*0x2000`、CTL0..3 `0x15000`、INTF0..3 `0x34000..`、WB2 `0x65000`、QSEED4 `0x3002`、UBWC4 hbb 解码（`MDSS+0x58`）等。A660/SM8350 是 DPU 7.0：不能原样复制。

### 3.3 SM8350 DPU 7.0 实际拓扑与需求（mars.dts:23788-23980）

- MDSS `qcom,mdss_mdp@ae00000`，`reg = <0xae00000 0x84000 0xaeb0000 0x2008 0xaeac000 0x800>`；`sde-off=0x1000`、`sde-len=0x494`。
- CTL：6 个 `0x16000 0x17000 0x18000 0x19000 0x1a000 0x1b000`（size `0x1e8`），primary 用 CTL0。
- Mixer：6 个 `0x45000..0x4a000`（size `0x320`），2 个 display primary。
- SSPP：8 pipes，type `vig vig vig vig dma dma dma dma`，off `0x5000 0x7000 0x9000 0xb000 0x25000 0x27000 0x29000 0x2b000`（注意与 mars26 `MiniFramebufferFlip.inc:35-76` 的 vig0 `0x4000`/vig1 `0x6000` 等 MDP-relative 写法差 `0x1000`：SDM 绝对地址 vig0=MDSS+0x5000；mars26 用 `MDP+0x4000` 其中 `MDP=MDSS+0x1000`，等价）。
- INTF：4 个 `0x35000 0x36000 0x37000 0x38000`，类型 `dp dsi dsi dp`；tear-irq `0x36800`/`0x37800`。DSI0 在 mars26 `MiniFramebufferDCS.inc` 记为 `0xae94000`（另 DSI1 `0xae96000`），并注明 `0x390` 是 DSI 2.9 不是 SM8350 DSI 2.5。
- 缩放：`sde-qseed-sw-lib-rev="qseedv3lite"`、`sde-sspp-qseed-off=0xa00`、`sde-qseed-scalar-version=0x3000`；VIG CSC `0x1a00`、gamut/IGC `0x1d00`。
- UBWC：`sde-ubwc-version=0x400`、`sde-ubwc-swizzle=0x06`、`sde-ubwc-static=0x01`、`sde-macrotile-mode=0x01`；`sde-highest-bank-bit=<8 3 7 2>`；`sde-max-per-pipe-bw` 等。
- 其他：DSC `0x81000/0x82000`、WB `0x66000`、PP `0x6a000..0x6f000`、DSPP `0x55000..0x5b000`、dest scaler `0x61000`、CDM `0x7a200`、reg-dma `0x00/0x400`、secure SID mask `0x4000821`；时钟 `gcc_iface/gcc_bus/gcc_nrt_bus/iface_clk/core_clk/vsync_clk/lut_clk/rot_clk`；interconnect `sde-data-bus0/1`、`sde-reg-bus`。
- DPU 7.0 后端最少需要：CTL0 + LM0/1（或单 LM 对）配置、VIG/DMA SSPP 取数与 UBWC4 解码配置（swizzle 6、hbb16、macrotile）、QSEED3LITE 缩放（offset `0xa00`，非 QSEED4 `0x3002`）、INTF DSI 时序/tear check、DSI 命令模式面板（初始化、DCS 0x51 亮度、撕裂/vblank IRQ）、UBWC4 直扫（`NativeDpuBackendOps.canScanout` 支持 UBWC，而 legacy 拒绝 UBWC）、多图层（至少 2-4 层 + 缩放）与 fences。
- 可参考 mars26 已跑通实现：
  - `MiniFramebufferFlip.inc:35-76` 常量：MDSS `0xae00000`、MDP `0x1000`、`FLIP_CTL(n)=MDP+0x15000+0x1000*n`（等价 MDSS CTL0 `0x16000`）、`FLIP_LM(n)=MDP+0x44000+0x1000*n`（MDSS `0x45000`）、`FLIP_INTF(n)=MDP+0x34000+0x1000*n`（MDSS `0x35000`）、DISP_CC AHB `0x207c`、MDP Cbcr `0x200c`、GDSC `0x3000`、pipes `vig0 0x4000/vig1 0x6000/vig2 0x8000/vig3 0xa000/dma0 0x24000/dma1 0x26000/dma2 0x28000/dma3 0x2a000`（MDP-relative）；`FLIP_PIPES=8`。`flip_program` `300-320` 写源地址/stride + CTL_FLUSH/START；`flip_start` `359-443`；`l18r/copy` 等。
  - `MiniFramebufferDpuScale.inc`：QSEED3LITE offset `0xa00`、`OP_ENABLE` 等、`FLIP_QSEED3_PRELOAD_QSEED4`；实现 1320x2868 到 720+720x3200 缩放（CPU copy 到 slots）。
  - `MiniFramebufferDCS.inc`：DSI0 `0xae94000`、DSI PHY/DSI 版本注意、亮度 DCS `0x51`。
  - `docs/PROGRESS.md` §14（258-267）记录 DPU 硬件 flip 与 QSEED3LITE 缩放；§15（269-305）记录 coherent mapping/stride 修复与性能、触控手势后掉设备；§16（308-379）AIR 修复、UFS native hang、最终 fps。这些是 mars 真实硬件约束来源，但代码是 CPU 拷贝/简化验证路径，要重写为 `NativeDpuBackend` 后端以支持 GPU 生成的 UBWC4 帧直接扫描。
- DSI/面板：mars 面板走 DSI 命令模式（DCS），需面板时序/初始化/亮度/背光；mars26 `MiniFramebufferDCS.inc` 只有亮度 DCS 0x51 等少量命令，完整 init 序列需从 mars 原厂 DTS/驱动或 mars26 现有代码补；同时需要 DISP_CC/MMCX GDSC、MMSS 时钟与互连投票（mars.dts 的 clocks/interconnects）。

### 3.4 fence/协议复用评估

- `NativeDpuBackend` ops 的 `present`/`querySurfaceFences`/`activeScanoutKeys` 与 `Adreno740/NativeAdrenoPublish.cpp` 的 display watch/fence（`native_adreno_surface_fence`、`native_adreno_fences`、`native_adreno_both_rings_fences`、`native_adreno_ring_done_lockfree`、display handoff memory）组成 GPU-DPU fence 同步。A660 单环需让 `both_rings_fences` 返回同一 fence 或新增单环导出；其余协议可复用。
- `NativeLegacyDisplay` 的 latch/timed-present/snapshot 逻辑对 SM8350 可复用；新后端只需要提供 `canScanout`（linear + UBWC4 + format/align 校验）与 `present`（CTL/LM/SSPP/INTF/DSI 编程、vblank/tear IRQ、双缓冲切换）。

---

## 4. 平台/系统与构建可行性

### 4.1 `xnu-12377` 主线补丁与组件对 SM8350 的可用性

`E:/hackios/UniXNU/patches/xnu-12377` 共 94 个补丁，多数是平台无关修复：arm64 4K/16K 选项（`arm64-bcm2837-16k-option`、`native-4k-block-split`、`native-4k-bootstrap-capacity`、`native-4k-shared-region-slide`、`native-4k-user-abi`）、`native-pac-keys`、`native-pac-arm64-user-jop`、`non-apple-iommu-bootstrap`、`native-arm-pan`、`offline-*` 等。SM8350 可复用，但需注意：

- `UniXNU-sm8550-common/patches/xnu-12377/native-smp-secondary.patch` 把 `osfmk/arm64/start.s` 的 `#if HAS_CLUSTER || defined(BCM2837)` 改为 0xFFFF MPIDR mask，适配 SM8550 affinity1 cluster；SM8350 是多 cluster（4×A55 + 3×A77 + 1×X1）需按 Kryo 680 MPIDR 布局验证/扩展。
- `sheng-platform-power.patch` 在 `bsd_init` 调 `sheng_pmgr_run()`，A660 需对应 A660/mars 电源初始化替代。
- mars26 已验证 arm64e 内核在 mars 上的 PAC/tagging 问题：无 FEAT_PAuth 时需离线 arm64e→arm64/PAC 降级或关闭 kernel tagging（mars26 文档/K90 workaround）；主线 `ipados-27.0.1-24A446` 与 `macos-27.3` 是 arm64e profile，`ipados-17.7.11-21H461` 是 arm64 profile。NativeMetal V2 组件 `components.toml` 声明 `os_abi ipados-27.0.1/macos-27.3`，而 `ipados-17.7.11` arm64 可能不被 NativeMetal V2 支持；需确认 NativeMetal V2 是否可降到 17.7 ABI，否则必须解决 arm64e/PAC（离线改写系统库与内核、或用 arm64e profile 但内核 arm64 混合运行的限制）。
- 组件：
  - `ArmDTPlatform`、`ArmCpu`、`SoftwareAES`、`XnuPrelink`、`DarwinBoot`、`AppleKeyStoreState`/`AppleKeyStore`、`VerifiedRoot`、`VirtioMmioBlock`、`RamBlock`：通用，可复用；`E:/hackios/mars26` 已有对应平台代码（但基于 hakios 结构），需按主线组件接口重新接线。
  - `ArmSmmu4K`：通用但缺 §1.3 的 mask/alias/fault 修复。
  - `ShengUfs`：SM8550 专用；`UniXNU-odin/package/ufs/GccUfs.h` 已替换 SM8350 数值（stream id 0xE0、PHY 窗口、SMMU takeover）并改 22 行 `NativeUfs.cpp`，但 odin 依赖的 `qine233/UniXNU-sm8350-common` 已 404；mars26 记录 `ufs_native=1` 在 mars 上会挂（`PROGRESS.md §16`），当前应保留 loader mailbox/CPU 路径，UFS 原生驱动列为后续项。
  - `QcomGeniSpi`：通用控制器但 SM8350 GENI 拓扑/SE 序号/GPIO 与 SM8550 不同，需 DTS/board 配置。
  - `NativeHidInput`：主线 catalog 中不是现成组件；mars 触控是 STMicroelectronics FTS（`mars26/.../annibale_touch_mars.c`），不是 SM8550 的 Novatek；需新 HID/touch 驱动或从 mars26 移植 + IOHID 事件路径，按钮/电池 `annibale_buttons_mars.c`/`annibale_battery_mars.c` 可参考。
  - `GopFramebuffer`：见 §3。
- 其他 SM8350 基础：GPUCC/MMCC/CPUFreq（mars26 `annibale_cpufreq_mars.c` + EPSS）、EPSS/OSM、PMIC/regulator、USB DWC3、display clock/MMCX。SM8550 common 的 `Sm8550Gcc/Sm8550GeniUart/Sm8550QupDma/Sm8550VideoCc` 均 SM8550 专用，不可直接用。

### 4.2 SM8350 SoC 仓库可用性

- `UniXNU/UniXNU-sm8350-common` 与 `qine233/UniXNU-sm8350-common` 均 404（浅克隆失败），说明主线格式的 SM8350 SoC common 源未公开。
- `E:/hackios/mars-data/unixnu-a660-gap/UniXNU-venus`（`Sulee7z/UniXNU-venus`）：format-2 board，`os_profile ipados-17.7.11-21H461`，`soc_source="sm8350"`，本地 `../UniXNU-sm8350-common`，`feeds.toml` 明确写 SM8350 unpublished local dev source，无公共 remote；`package/Adreno660/` 含 A660 版 GpuPowerBoard/GpuPowerProbe/ZetaA660HwInit/ZetaGmu/ZetaGmuVotes/VenusMetalPublication。可作为 mars board 仓库骨架，但 SoC common 层需自建或从私有源取得。
- `UniXNU-odin`（`3364789753/UniXNU-odin`）：`feeds.toml` pin `qine233/UniXNU-sm8350-common` commit `7fffe9...`（现不可用）；有本地 ShengUfs fork、`OdinGpuPowerBoard.c`、`OdinGpuPm4.c`（type3/4/7 PM4 编解码、CP opcode/寄存器偏移规则）、`OdinGpuBinding.c`、`OdinUfsSmmu.c`、`OdinClocks.c`、`OdinDisplayBacklight.c`、touch 代码和 `FACTS.md`，是 SM8350 平台细节的重要参考。
- 因此要做 mars 主线移植，必须先新建/恢复 `UniXNU-sm8350-common`（DT `sm8350.dtsi`、board DTS、soc.toml、SoC kits：GCC/GPUCC/SMMU/PMIC/UART/SPI/display/电源）并从 mars.dts 与 mars26 代码提取；这是"零到一"的前置工作量，不是小改。

### 4.3 构建环境可行性

- 主线文档 `E:/hackios/UniXNU/docs/porting/requirements.md`：macOS Xcode；Linux 走 `scripts/linux/setup-toolchain.py`；依赖 Python 3.11+、git/make/cmake/ninja/unifdef/LLVM/lld/Rust 1.98.0+rust-src、mtools、dtc、fastboot、QEMU；外部输入 Mu-Silicium、IPSW、kernelcache、DTB、trust cache、data seed；另有 `soc-support.md`、`bring-up.md`、`building.md`、`device-repository.md`。
- `E:/hackios/UniXNU/scripts/linux/setup-toolchain.py`：固定 `LLVM_COMMIT=58c46bae...`、`CCTOOLS_PORT_REF=1030.6.3-ld64-956.6`、`LIBDISPATCH_REF=swift-6.4.0-RELEASE`、`BOOTSTRAP_CMDS_TAG=bootstrap_cmds-138`、`IIG_PORT_COMMIT=ea6d...`、`LZFSE_COMMIT=e634...`；从源码构建 AArch64 版 clang（含 `llvm-xnu-builtin-type.patch`）、cctools-port、mig、iig、lzfse 及 xcrun/plutil/codesign shims，依赖若干 apt 包，构建目录在 `$TMPDIR`/`/var/tmp`，占用数 GB、耗时较长。
- WSL Ubuntu 22.04：
  - 网络：可访问 GitHub 与 Apple? IPSW 下载需要网络/磁盘（数 GB）；需确认 Meta/UniXNU 仓库与 Rust 源可访问。
  - Python：Ubuntu 22.04 自带 Python 3.10，文档要求 3.11+，需装 3.11（deadsnakes 或源码/venv），其余 cmake/ninja/LLVM/lld/dtc/mtools 通过 apt 或 setup 脚本；内存/磁盘需 ≥16GB/数十 GB 用于 LLVM 构建。
  - Linux 路径仅支持内核/部分用户态构建；`--skip-setup`/seed-data-grow 等 macOS 专属步骤不可用；XNU 内核用 Linux clang/cctools 路径可行（K90/mars26 已有 Linux 构建先例，但 mars26 是在 Mac/Xcode 还是本地产出需核对）。
  - 结论：WSL 可行但需一次长时间工具链构建；macOS 192.168.0.110（Xcode 26.5 + iPhoneOS 26.5 SDK）更贴近主线文档，但主线 `ipados-26.5.2-23F84`/`27.0.1` profile 期望更新 SDK/版本，需确认 Xcode 26.5 是否够用或补 SDK/使用现有 mars26 构建方式。
- 外部仓库/输入清单（最小）：
  - UniXNU 本体 + submodules（Adreno740/nm 等按 `components.toml` pin；当前 NativeMetal pin 漂移需对齐）。
  - 新建 SM8350 SoC/board repo（board.toml/feeds.toml/soc.toml/DTS/SoC kits）或私有 `UniXNU-sm8350-common`（不公开）。
  - Adreno firmware：`a660_gmu.bin`（55256 B）、`a660_sqe.fw`、`a660_zap.mdt/.b02`（mars26 `userland/firmware-a660/` 已有副本；需核对来源/签名/hash pin）。
  - IPSW：按选定 profile（`ipados-17.7.11-21H461` arm64 或 `ipados-26.5.2-23F84`/`ipados-27.0.1-24A446` arm64e，需 iPhoneOS SDK/内核缓存/trust cache/data seed 匹配）。
  - DTB/DTB 提取（mars.dts / Mu-Silicium marsPkg）、trust cache、data seed、Mu-Silicium/UEFI loader 产物（mars26 已有）。
  - 构建工具链：LLVM（pin commit 或 Xcode clang）、cctools-port/ld64、Rust 1.98.0 + rust-src、Python 3.11+、cmake/ninja/unifdef/dtc/mtools、lzfse、mig/iig。

---

## 5. 分阶段最小上机路径与工作量估算

以下按"最短真机闭环"排序；每阶段均需有可回退的 `result: idle`/`product: xnuloader` 收尾能力，遵守设备安全约束。

### 阶段 0：可构建的 mars 主线基线（无 GPU 改动）

- 目标：UniXNU 主线构建链在宿主产出可启动 mars 的 XNU/loader/dtb，板级 SoC 仓库可编译。
- 工作：
  1. 决定 profile：arm64 `ipados-17.7.11`（回避 PAC，但需确认 NativeMetal V2 能否用 17.7 ABI）或 arm64e `27.0.1` + PAC 降级（参考 mars26 做法）；决定 UFS 先走 loader mailbox。
  2. 新建 `UniXNU-sm8350-common`/mars board：`board.toml`、`feeds.toml`、`soc.toml`、`sm8350.dtsi`/mars DTS（从 mars.dts 与 mars26 提取 GPU/GMU/SMMU/GPUCC/MDSS/DSI/UART/PMIC/EPSS/UFS 节点）、SoC kits（GCC/GPUCC/SMMU/GeniUart 等），参考 `UniXNU-venus`/`UniXNU-odin` 结构。
  3. 宿主工具链：WSL setup-toolchain 或 Mac Xcode；准备 IPSW/DTB/trust cache/data seed；把 mars26 已验证的 kernel xnu 配置（arm64/4K、无 PAC 或降级、SMP MPIDR）迁入 `xnu-12377` 补丁。
- 涉及文件：新 SoC/board repo、`patches/xnu-12377/*`（MPIDR/电源/arm64 选项）、构建脚本/pin。
- 复杂度：中高（平台胶水多、无公开 SM8350 common）；风险：arm64e PAC profile、UFS/显示早期启动、SoC 时钟/PMIC 依赖、设备树从闭源 DTS 反推遗漏。
- 复用：`UniXNU-venus` board 骨架、`UniXNU-odin` SM8350 UFS/时钟/PM4 片段、mars26 kernel 配置、mars.dts。

### 阶段 1：A660 内核 GPU probe / GMU / SMMU / CP bring-up（不渲染）

- 目标：mars 上 `Adreno660` IOKit 服务 publish，GMU HFI ready、GPU context、SMMU bank、SQE/ring mapping、CP init 成功，用户态能提交空 IB 并收到 fence。
- 工作：
  1. 从 Adreno740 派生 A660 平台 provider：芯片识别（`qcom,kgsl-3d0`）、2 窗 GMU + GPU 节点 RSCC/GPUCC、4 窗冷启动（ZetaGmu.c 流程、PDC AOP、RSCC 17 写、HFI v2 校验、TCM/CM3 偏移）、A660 firmware hash/size（55256 B）、A660 hwcg/protect/pwrup 表、a660Start 寄存器、GPUCC/GDCC/SMMU vote/CPU-GPU lock、时钟/电源。
  2. SMMU：ArmSmmu4K 加 mask SID + alias routes，free-slot fault 容忍；GMU/GPU context bringup 接受 routes（GMU slot2/3 SID 5/0x405；GPU slot0/4 SID 0/0x400、slot1/5 SID 1/0x401）；A660 32-bit GPU aperture / VM 配置（或验证 48-bit 可行）。
  3. Ring/CP：A6xx 单环模式、`CP_RB_CNTL` bit27 NO_UPDATE、4-word prologue、`CP_EVENT_WRITE7 CACHE_FLUSH_TS` fence、无 framed fence/BV/preemption、`CP_ME_INIT` 11-word + a660PwrupList、SQE 首 dword 跳过、`CP_SQE_INSTR_BASE`/`CP_SQE_CNTL`/secure mode/`CP_MEM_WRITE`；修复 `NativeAdrenoService.cpp` 调用 `NativeAdrenoGpuContextBringUp` 并置 `gpu_context_ready_`。
  4. ABI v2 Method 21 与单环导出兼容；用户态最小提交测试（无 NativeMetal，直接 ring IB/fence）。
- 复杂度：高（GMU 冷启动与 SMMU alias 风险高）；风险：GMU 固件/RSC/AOP 握手偏差导致 HFI 超时、SMMU fault/alias 缺失、单环与双环 fence/IRQ 语义、掉电/挂死恢复。已有证据：zeta 在旧栈上真机走到 publish + 2 轮提交；venus A660 走到 publish + 2 轮 4/4；mars26 在 iOS26 上 GMU/GPU/渲染工作。
- 复用：zeta `ZetaGmu.c`/`ZetaA660HwInit.h`/`GpuPowerProbe.cpp`/`NativeAdreno-a6xx-fence.patch`/`NativeAdreno-tbu-alias.patch`/`ArmSmmu4K-fault-slot.patch`；mars26 `annibale_a660.c` 数值；venus `Adreno660` 包。
- 产出：内核日志显示 GMU HFI v2 ready、GPU context ready、ring/fence 提交往返成功；无需屏幕。

### 阶段 2：NativeMetal V2 在 A660 上跑通三角形/像素（通过已有显示或回读）

- 目标：NativeMetal V2 bundle 接受 A660 设备，编译最简 shader，生成 PM4/descriptor/UBWC4 资源并通过 Method 21 提交，GPU 写出已知像素（先经 CPU 回读或 GOP 显示验证）。
- 工作：
  1. 统一 chip profile 与 A660 常量（chip 0x06060001、GMEM 1.5 MiB/3 CCU/tile_align 96/hbb16/VSC32/UBWC4 swizzle6/macrotile1、VA 策略）；schema/ABI/device info 由内核上报。
  2. `air-to-nir` 放开 gen6/A660：Mesa fd6 参数、`fd_dev_gen=6`、preamble/AIR 属性、IR3 A6xx ISA 审查；解决 mars `cc-artifacts` 中的 `has_fs_tex_prefetch` 等观察（注意当前 Mesa FD660 已能渲染，可作为 A660 IR 参考）。
  3. `pm4-a660`（或参数化 pm4-a740）：A660 GMEM/UBWC4 规划、descriptor packer（A6xx texture/sampler/image/SSBO、TILE6_3/UBWC metadata 需按 A6xx 验证）、emitter A6xx 分支（无 BV/preemption、CP_SET_DRAW_STATE、cache events、LRZ/VSC 限额、CCU=3）、`metal-plan` 资源/预算、`backend-xnu-adreno`/`native-metal-v2-ffi`/ObjC profile（PVTMEM/sp cores、LRZ slots、VSC BO、bindless 槽位）。
  4. 先用系统 Metal 最简 shader（或 NativeMetal 自带测试）提交清屏/三角形，回读 GPU 输出或走阶段 3 显示。
- 复杂度：很高（代码量大、A7xx 假设遍布 emitter/descriptor/ffi/objc）；风险：A6xx descriptor/UBWC/PM4 位域错误导致 GPU 挂死或画错、IR3 A6xx 指令/寄存器差异、A660 AIR 特性组合（texture prefetch/preamble/bindless 槽位）、GMEM 1.5 MiB 规划溢出。缓解：先用 Mesa FD660/AIR 已验证 shader 和资源布局做差分；先只支持最简 linear/UBWC4 RT + 单 shader。
- 复用：Mesa fd6（外部参考）、mars26 的 AIR 修复经验、NativeMetal 通用后端/ABI 代码；不能复用 `pm4-a740` 的 A7xx descriptor/emitter 主体。

### 阶段 3：GopFramebuffer + SM8350 DPU 7.0 后端直扫

- 目标：GopFramebuffer 通过 `NativeDpuBackend` 在 mars 面板显示 GPU 写出的 UBWC4/linear 帧，支持 fence 同步、vblank、可缩放图层。
- 工作：
  1. 新建 SM8350 `NativeDpuBackend` 实现：MMSS/DPU 7.0 寄存器拓扑（MDSS `0xae00000`、MDP `0xae01000`、6 CTL/6 LM/8 SSPP/4 INTF、INTF DSI0/1）、UBWC4 解码（swizzle 6、hbb16、macrotile）、QSEED3LITE `0xa00`、CTL/LM/SSPP 编程与 flush、INTF/DSI 时序、vblank/tear IRQ、DSI DCS 面板初始化/亮度/背光、DISP_CC/MMCX GDSC 与时钟/互连投票。
  2. 复用 GopFramebuffer 状态机（`NativeLegacyDisplay` latch/timed-present/snapshot/fence）与 `NativeDpuBackend` 接口；mars26 `MiniFramebufferFlip/DpuScale/DCS` 作为寄存器序列/面板命令参考，改成 GPU 帧直扫（不再 CPU copy；支持 UBWC4；`canScanout` 返回 UBWC 支持）。
  3. 与 `NativeAdrenoPublish.cpp` 的 display watch/surface fence/单环 fence 导出对接；验证 GPU 渲染与 DPU 翻页同步、无撕裂/无掉设备。
- 复杂度：高（面板/DSI/时钟与 DPU 寄存器多，mars26 只有简化路径且曾出现掉设备）；风险：DSI 命令模式/面板初始化时序、UBWC4 直扫字段错误导致绿屏/花屏、DPU 7.0 与 DPU 9.0 差异、DISP_CC/MMCX 掉电、vblank/tear 中断与 fence 竞态。缓解：先 linear 单层直扫 + CPU 填充，再切 GPU 帧/UBWC4，最后多图层+缩放。
- 复用：`GopFramebuffer/NativeDpuBackend.h`、`NativeGOPPresenter`、状态机辅助头、mars26 DPU/DCS 代码、mars.dts MDSS 参数。

### 阶段 4：合成器/桌面闭环

- 目标：NativeMetal V2 输出被 SpringBoard/compositor 作为显示帧消费，GPU/DPU/显示服务稳定运行，能留机观察。
- 工作：NativeMetal 后端与 GopFramebuffer 的显示/内存共享（graphics handles/IOKit AGXDevice）对接；Metal 合成（UI 纹理/图层、缩放/UBWC4 RT）；多客户端/对象预算/display watch 稳定性；触摸/输入/HID 与显示一起验证；电源/性能/发热与崩溃恢复（GPU hang 恢复、SCU/DPU 复位）。
- 复杂度：很高（系统集成）；风险：Metal/IOKit 共享内存与 fence 协议、compositor 多图层/GMEM 压力、arm64e/PAC 用户态、触摸/掉设备/重启、性能不达标。
- 复用：Adreno740 `NativeAdrenoPublish.cpp` IOKit glue、NativeMetal 后端架构、mars26 真机稳定性经验（`PROGRESS.md` §10-16）。

### 工作量粗估

| 阶段 | 主要文件/模块 | 量级（人周） | 最大风险 | mars 现有代码复用 |
|---|---|---|---|---|
| 0 基线/SoC repo | 新 SM8350 common/board、DTS、xnu patches、构建 | 3–5 | SM8350 common 私有缺失、arm64e/PAC、UFS 原生、时钟/PMIC/显示启动依赖 | 高（venus 骨架、odin 片段、mars26 配置、mars.dts） |
| 1 A660 内核 GPU | GMU 4 窗冷启动、GPUCC、SMMU alias、A6xx ring/CP/fence、Service 接线 | 4–6 | GMU/AOP/HFI 握手、SMMU TBU alias/32-bit VA、单环稳定性 | 很高（zeta/venus/mars26 已验证到 publish/提交） |
| 2 NativeMetal A660 | schema profile、air-to-nir gen6、pm4 A660/UBWC/descriptor/emitter、metal-plan/ffi/objc | 5–8 | A6xx descriptor/PM4/IR3 差异、GMEM 预算、调试需真机反复 | 中（通用 ABI/后端架构可复用，A7xx 主体需重写/分支） |
| 3 DPU7 直扫 | SM8350 NativeDpuBackend、DSI/DCS/背光、UBWC4/QSEED3LITE、fence | 3–5 | 面板初始化/时序、DPU 寄存器差异、掉设备 | 中（mars26 Flip/DpuScale/DCS 参考；Gop 状态机可复用） |
| 4 合成器/桌面 | Metal 合成、显示服务集成、输入/稳定性 | 3–5 | 共享内存/fence、GPU hang、系统稳定性 | 中（mars26 用户态/驱动经验、Publish glue） |
| **合计** | | **18–29 人周**（乐观并行/已有代码复用约 12–16 人周） | | |

注：量级基于当前主线代码结构与已存在 A660 证据估算，不含团队熟悉/设备往返成本；最大不确定在阶段 2 的 A6xx PM4/descriptor/IR3 与阶段 3 的 DPU 7.0 实际寄存器语义，需要真机分阶段验证，不能仅凭 A740 代码静态改写。

---

## 6. 证据缺口与需进一步确认项

1. `UniXNU-sm8350-common` 仅存在于 venus/odin 引用的私有 commit，公开 404；需确认是否有内部源可 pin，否则需新建并补齐整个 SM8350 SoC 层。
2. A660 48-bit GPU VA/GPU context 是否可行与 NativeMetal V2 地址空间契约需对齐；zeta 的 32-bit aperture 补丁与 NativeMetal 48-bit 假设冲突，必须选一。
3. A660 `CP_EVENT_WRITE7` 与 `CP_EVENT_WRITE EVENT_CACHE_FLUSH` 在 mars 固件上的实际编码差异（zeta A6xx fence 用 0x46/0x04，mars26 `annibale_a660.c` 用 `EVENT_CACHE_FLUSH` + `CP_SCRATCH_REG2`）；需真机验证 fence 完成/IRQ。
4. NativeMetal V2 的 A660 descriptor/UBWC4/IR3 属性（`has_fs_tex_prefetch`、preamble、bindless 槽位、`num_sp_cores`、PVTMEM、LRZ/VSC 预算）需对照 Mesa fd6 与真机 shader 编译结果确认；当前 `cc-artifact-notes.md` 记录的 artifacts 尚未根因定位。
5. SM8350 DPU 7.0 的 QSEED3LITE/UBWC4 直扫寄存器序列、多图层 blend、DSI 面板 init/DCS 亮度/背光、DISP_CC/MMCX 电源与互连投票需从 mars 原厂驱动/mars26 已验证序列和真机日志补齐；mars.dts 只给了拓扑与版本属性，不含完整寄存器编程。
6. 触摸/输入：mars FTS 触控与主线 `NativeHidInput` 缺失的 HID 事件/IOHIDFamily 接入尚需确认；UFS 原生驱动在 mars 上已知挂死，当前应维持 loader mailbox/CPU 路径。
7. 真机验证证据：zeta/venus 的 A660 成功记录来自旧栈/旧 zeta；转到 Adreno740 主线（NativeAdrenoABI v2、双环删除、NativeMetal 内存契约）后需重新做 GMU/CP/fence 真机验证。
