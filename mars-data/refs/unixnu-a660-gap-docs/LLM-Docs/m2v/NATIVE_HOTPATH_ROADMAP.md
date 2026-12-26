# `m2v` 链路高 ROI 渐进原生化路线（N0–N4）

> **Language**: 简体中文 | [English](../en/m2v/NATIVE_HOTPATH_ROADMAP.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

本文档记录 `sheng`（Xiaomi Pad 6S Pro，SM8550-AB，Adreno 740，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）上历史 **`AdrenoMetal → metal2vulkan → Turnip (mesa-work) → Adreno740 → GopFramebuffer`** 路线的渐进原生化方案（现已被主线 `NativeMetal` 取代，仅供归档参考）。

- **边界约束**：不改动独立维护的 `NativeAdrenoMetalV2` 仓库；不做推倒重写的全量替换，仅将性能收益最高、边界清晰的热路径分阶段替换为原生直通执行。
- **当前状态**：`规划中 / 待启动`；`构建：未验证`、`单测：未验证`、`实机：未验证`（`证据类型：46 分钟实机基线观测 + 架构设计`）。
- **硬件安全限制**：`sheng` 仅使用 RAM `fastboot boot` 与只读 TWRP `dd`，禁止刷写或擦写 UFS。

## 1. 基线热点与口径校正

以下热点来自 46 分钟混合负载（桌面交互、台前调度、Chrome）实机诊断快照（`dbg-main-2dbb8de852` / `latest.txt`），用于指导改造排序，**不直接作为原型收益承诺**：

| 维度 | 46 分钟实机观测 | 口径与工程含义 |
| --- | --- | --- |
| **WindowServer 绘制结构** | `44,390` CB、`1,202,149` Render pass、`3,420,732` draw、`1,980` Compute、仅 `12` Blit；Top 5 `DF` 全为 `BGRA8Unorm (p80) <- BGRA8Unorm (s80)` 2D 绘制（合计 `2,265,442` 次 = `66.2%`） | Blit/Copy 占比极低，不应作为首刀；`p80/s80` 同格式/blend 不代表 shader 与绑定布局相同，不能硬写单一 2D 合成器 |
| **CPU 录制 vs GPU 执行** | `H frame-gpu` `88.4%` 帧 `<8 ms`（`commit-to-complete` 均值 `3.93 ms`），但 `[gpu jobs] >8ms=2195, >16ms=89, longest=123ms`（部分慢帧 IB 仅 `15–28 KiB`）；`H frame-enc` `33.1%` 帧（`14,674` 帧）耗时 `4–16+ ms`，`J scheduled wait` `13.37 s`，`RT2 submit` `7.40 s` | 热路径存在 **4 层序列化/状态机税**：`NativeBridgeMetalFrontend.mm` (`EncodeBatch`/`gEncodeThread`) → 逐条 `nmb_*` FFI (`NativeMetalObjects.h/.rs`) → `m2v` render log 与 lowering thread → 逐条 `vkCmd*` / `VkDescriptorSet` → Turnip 状态机 → PM4 |
| **SYSMEM 占比** | `RM gmem 10,468` vs `sys auto 1,042,533` + `other 263,485`（`99.2%` SYSMEM） | `tu_cmd_buffer.cc` `use_sysmem_rendering()` 中，`sys auto` 来自 `select(10)`（autotune 对少量 draw 小 pass 偏 SYSMEM），`other` 来自 `select(3)`（含 `tu_pass_has_no_linear_height4_pad_attachment()` 及 feedback/non-fb barrier）；`RM` 面积计数不等同原始 DRAM 带宽，少量 draw 强切 GMEM 可能更慢 |
| **BO / 映射与内存** | `[vm map]` `20,930` 次 / `8.98 s`，`[vm unmap]` `20,479` 次 / `11.64 s`（max `15.9 ms`）；`[bo memory]` live `264 MiB` / peak `1,272 MiB`；`RT2 allocate` `13,516` 次 / `15.67 s`；`[gpu pool]` 未启用（`no range 3956`） | `20.6 s` 为 46 分钟累计值，不可直接等同单帧掉帧时长；Wired 目标（`~1.0–1.4 GiB` 空闲）须拆清 `m2v` block、Turnip BO cache、ring、import 映射与内核 wired 各自占比 |
| **Shader 编译** | 46 分钟仅创建 `535` 个 pipeline（总计 `9.0 s`，max `115 ms`，`translate 245` 次） | 冷启动与新页面首次加载的潜在瓶颈；仅凭累计数据不能排除稳态影响，`AIR → NIR` 排在稳态执行优化之后 |
| **呈现同步** | `[mfb e1]` `q=37673`、`sw=83.2 s`、`gw=81.7 s`、`irq=26870`、`tfb=23272`；`[mfb lag]` 正 lag 占 `53.67%` | `[mfb lag]` 不直接等同真实掉帧率，`sw/gw` 与 `irq/tfb` 需按单帧关联 trace 单独排查，不与 BO 改造绑定 |

### 明确不优先做的方向

1. **不做 Blit/Copy 原生快路径当第一刀**：桌面 46 分钟仅 `12` 次 Blit。
2. **不把 `p80/s80` 直接写死成单一 2D 合成器**：无法覆盖 shader 与资源布局差异，维护成本失控。
3. **不优先改用户态 doorbell / 直写 `wptr`**：`[submit us]` 均耗约 `97 us`，收益远低于录制、pass 融合与映射治理，且安全/抢占/复位风险高。
4. **不在第一阶段同时更换 shader 编译 ABI**：先保 `m2v` `AIR → SPIR-V` 与 Turnip `SPIR-V → NIR → IR3`，把工程火力集中在热路径。

## 2. 目标架构：冷热分离 + 同进程共置原生执行器

不另起炉灶在 Rust/ObjC++ 重写整套硬件底座，而是**将原生执行器共置在同进程自建的 Turnip Darwin 库（`mesa-work` / `libvulkan_freedreno.dylib`）内**，通过 `tu_darwin_metal_*` 消费前端产出的紧凑 POD 命令流，并直接复用 `tu_bo`、GPU VA、`fdl6_layout`、IR3 编译产物、`a7xx` PM4 辅助函数与 `tu_knl_darwin.cc` Method 19 提交/恢复：

```text
冷路径（管线创建）：
  Metal AIR ─→ m2v (AIR→SPIR-V) ─→ Turnip (SPIR-V→NIR→IR3 + 持久化缓存) ─→ tu_pipeline

热路径（每帧命令）：
  AdrenoMetal ObjC++ (NativeBridgeMetalFrontend.mm 紧凑 POD 命令流 + 资源强引用)
    ├─ [N1–N2 阶段]  ──→ 批量跨 FFI (nmb_render_encode_batch) ─→ m2v 去重/Pass融合 ─→ Turnip ─→ PM4
    └─ [N4 原生切片] ──→ 完整受支持 Render Pass ─→ Turnip Darwin 原生执行器 (tu_darwin_metal_*) ─→ 直出 PM4
                        未覆盖特性按整 CB / 完整 Pass 边界回退 m2v/Vulkan 路径

共享底座：同一 tu_bo / GPU VA / 统一提交仲裁器 / fence / Method 19 Manifest / SurfaceGenTable
```

### 五项不可违反的工程契约

1. **统一提交仲裁器（顺序红线）**：原生提交路径与 `m2v` 异步 lowering thread 必须经过同一队列提交仲裁器进入 `Adreno740` Method 19，保证同一 Metal command queue 的提交顺序与事件依赖，并共享 fence 与缓存可见性；不同 queue 按显式同步和 Metal 语义处理，不强行全局串行化。
2. **录制时 Metal 语义保真与整段回退**：ObjC++ POD 批次必须对 `setBytes:` 按值拷贝、在每次 draw 快照动态状态、由 CB 强引用保活所有资源至最终 fence，且在错误/取消时确定性释放。遇到不支持特性必须在**执行前按整 CB 或完整 pass 回退**，禁止原生执行一半再重放。
3. **版本化 `MetalPipelineLayout`（先换执行器，后换绑定 ABI）**：IR3 访存方式由翻译后的 set/binding、dynamic offset、push constant、viewport Y-flip 与深度范围共同决定。N4 首版由原生执行器直接在持久映射的 descriptor ring 中按 `tu_pipeline` 期望布局填表（绕开 `VkDescriptorSet`/`VkDescriptorPool` 对象抖动），待稳定后再迭代 translator/IR3 bindless ABI。
4. **GMEM 与 `no_linear_height4_pad` 边界**：禁止直接删除 `no_linear_height4_pad` 的 GMEM 限制；须先验证 A740 load/store/clear/resolve 对未补齐末尾行的真实访存范围，确认不越界或采用尾部/受限 shadow 处理。对外部消费的 IOSurface 必须保证最终 store 与跨进程/显示可见性。
5. **独立回滚开关**：必须拆分为独立开关，避免单一总开关掩盖回归：
   - 前端批量录制与跨 FFI（建议 `m2v-cmd-batch=0/1`）
   - Turnip 原生 2D 执行器（建议 `m2v-native-2d=0/1`）
   - 同 CB Pass 融合与 GMEM 策略（独立开关）
   - BO 复用 / 稳定 GPU VA（独立开关）
   - 呈现同步改动（独立开关）
   - 设备故障/GPU 复位后必须能完整恢复至既有 `m2v/Turnip` 路径。

## 3. TOP 4 高 ROI 原生化推进路线（N0 → N4）

各阶段共享版本化契约与观测口径，可并行开发，并须独立 A/B 验收。

### N0：基线拆解与契约冻结（前置准备，不改执行行为）

- **目标**：补齐单帧/单 CB 关联证据与内存归因，冻结 N1–N4 共用接口，避免盲改。
- **代码落点**：
  - `AdrenoMetal/NativeBridgeMetalFrontend.mm`：统计每个 CB 的命令类型、pass/draw 分布、可批量命中率与回退原因。
  - `AdrenoMetal/bridge/`：核对现有 `0005-runtime-opt-fe-state-dedup.patch` 边界；冻结版本化 POD 命令格式与管线反射/binding 版本。
  - `mesa-work/src/freedreno/vulkan/` 与 `Adreno740/`：核对 `tu_darwin_metal_*` 扩展边界、Method 19 提交排序与 fence 契约。
- **验收门禁**：拿到窗口拖动、台前调度、控制中心、Chrome 四类场景下的关联 trace（每 CB 的 draw/pass/CPU/GPU/上屏）及空闲/桌面/Chrome 三档 Wired 拆分基线（`m2v` block、Turnip BO cache、命令/descriptor ring、import 映射、内核 wired）。

### N1（第一刀）：前端 POD 批量命令流 + 批量跨 FFI + 状态去重

- **目标**：在不替换硬件渲染器的前提下，优先砍掉 342 万 draw 上的逐条 ObjC++ 闭包分发、逐条 `nmb_*` FFI 与重复状态设置，并沉淀 N2/N4 共用的紧凑 POD 命令流。
- **跳过层**：逐条 ObjC++ 闭包分发与逐条 ObjC++ → Rust FFI 调用。
- **保留层**：`m2v` runtime、Vulkan 命令录制、descriptor 与 Turnip PM4（确保收益可独立归因）。
- **代码落点**：
  - `AdrenoMetal/NativeBridgeMetalFrontend.mm`：在现有 `EncodeBatch` 上，将连续高频 render 命令（pipeline、buffer/offset、texture、sampler、`setBytes:` 值拷贝、viewport/scissor、draw/drawIndexed）写入紧凑 POD 批次，资源由 CB 保活；遇到未覆盖命令自动 flush 并走原路径。
  - `AdrenoMetal/bridge/NativeMetalObjects.h` 与 `NativeMetalObjects.rs`：新增版本化批量入口（如 `nmb_render_encode_batch`），单次 FFI 接收整批记录并按原顺序驱动 `m2v`。
  - `m2v` `render_encoder.rs`（核对 `0005` 补丁后）：补齐同 encoder 内语义等价绑定去重；严格区分 offset、动态状态与读→写权限升级，禁止仅比较资源指针。
- **开关与验收门禁**：
  - 独立开关 `m2v-cmd-batch=0/1` 同包交错 A/B。
  - 宿主单测覆盖：`setBytes:` 拷贝独立性、动态 offset、读→写升级、encoder 边界、commit 顺序、错误/取消释放。
  - 实机指标：两条路径像素与错误语义一致；分别记录调用线程 CPU、编码线程 CPU/等待、FFI 次数、台前调度与 Chrome 各自批量命中率、`H frame-enc` P95 及上屏 P95/P99。

### N2：批量命令上的 Pass 融合 + 合格大面积 Pass GMEM

- **目标**：在 N1 批量命令流上继续压缩 120 万碎 pass 和 295 万 barrier，减少中间 store/load；GPU 尖峰须先关联 trace 归因。
- **代码落点**：
  - `m2v` pass fusion 路径（衔接 `0002`/`0006`/`0007`/`0009` 补丁）与 `mesa-work/src/freedreno/vulkan/tu_cmd_buffer.cc`、`tu_autotune.cc`。
- **实施要点**：
  - 基于 N1 批量命令识别同附件、依赖安全的相邻 pass 并合并，随后再评估 GMEM/SYSMEM，不盲目全局强切 GMEM。
  - 针对 `other`（26 万次）逐项验证 feedback、non-fb barrier 与 `no_linear_height4_pad` 的真实硬件边界；对带外部消费者的 IOSurface 严格保留最终可见性。
- **验收门禁**：以候选 pass 的 **GPU 时间、真实 DRAM 流量和上屏 P95/P99** 为验收核心，而非单纯追求 GMEM 占比；同包开关 A/B + CDC 视觉零回归。

### N3（可与 N1/N2 并行）：BO 分桶复用 + 稳定 GPU VA + 压力感知淘汰

- **目标**：降低反复 BO 分配与 `vm map/unmap`（累计 `20.6 s`，单次最大 `15.9 ms`）的尾延迟，并在驻留复用与 Wired 目标（空闲 `~1.0–1.4 GiB`）之间建立受控上限。
- **前置协同**：基于本地待合并的 `Adreno740` `preflight()` `O(1)` 物理页索引及 `AdrenoMetal` 进程分级 Turnip BO cache 上限 / `gHeldImports` 空闲淘汰结果继续演进。
- **代码落点**：
  - `mesa-work/src/freedreno/vulkan/tu_knl_darwin.cc`：按大小与类型分桶的 BO 复用、按 fence 延迟回收、稳定 GPU VA 池、驻留硬上限与内存压力淘汰联动。
  - `Adreno740/`：评估并按需启用/调优内核级 GPU pool 与批量页表/导入页维护，保守处理非一致 `import rw`（不以未变化 seed 替代完整所有权证明）。
- **呈现同步独立支线**：`GopFramebuffer/NativeLegacyDisplay.cpp` 的 `[mfb e1]`（`sw`/`gw`/`irq`/`tfb`）按单帧关联 trace 独立排查并设独立开关，不与 BO 改造耦合。
- **验收门禁**：关联慢帧确认 `map/unmap` 次数与尾延迟下降；对比空闲、台前调度、Chrome 三档 Wired 峰值与 0 swap；长时间运行与设备复位零 fault。

### N4（高杠杆终极切片）：Turnip 内部原生 2D 合成执行器直出 PM4

- **目标**：在 N0 冻结最小契约后并行开发原型；接管真实负载须先通过跨路径提交、资源与同步门禁。对满足能力表的完整 Render Pass 彻底绕开 `m2v` runtime、`vkCmd*` 与 `VkDescriptorSet`，由 Turnip 内部原生执行器直接发射 A740 PM4。
- **代码落点**：
  - `AdrenoMetal/NativeBridgeMetalFrontend.mm`：扩展 N1 POD 命令流与能力判定，支持整 CB / 完整 Pass 路由与执行前回退。
  - `mesa-work/src/freedreno/vulkan/`：新增 Darwin Metal 原生执行器（`tu_darwin_metal_*`）、版本化 `MetalPipelineLayout`、持久 descriptor ring 写入与 PM4 发射。
  - `mesa-work/src/freedreno/vulkan/tu_knl_darwin.cc`：接入原生与 `m2v/Vulkan` 双路径统一提交仲裁器。
- **分批覆盖顺序（按能力路由，不按进程名强切）**：
  1. **N4.1 独立测试切片**：BGRA8 纹理绘制 quad、viewport/scissor、常见 alpha blend、load/store、IOSurface 输入与同步，验证原生/Turnip CB 同队列交错、像素一致、资源释放与故障恢复。
  2. **N4.2 桌面合成热路径接管**：覆盖 WindowServer 满足能力表的合成 CB，与 `GopFramebuffer` 呈现交接完成全链路验证（拖动、缩放、台前调度、控制中心、sleep/wake）。
  3. **N4.3 Chrome 与复杂合成扩展**：按 Chrome/Dawn trace 逐步补齐 FP16、blur 链、多格式 IOSurface、fragment feedback 与高频 compute，并同步推进持久化 IR3/pipeline 缓存与后续 `AIR → NIR` 独立评估。

## 4. 本轮复核：新增并行优化与验证门禁

下列计时来自同一混合负载快照，统计范围不同且可能重叠，不能相加成总节省时间。收益以 A/B 的场景帧时间、CPU/GPU 时间及 Wired 实测为准；首次实现不预设提升比例。

| 项目与归属 | 基线和预期收益 | 实施边界与独立回滚 |
| --- | --- | --- |
| **N1 - 缩短调度链** | `scheduled wait` 44,383 次、13.371 s、最大 12 ms。次数接近 44,390 个 CB 不代表逐个匹配或均因两级队列阻塞。分别采样入队、唤醒、lowering、scheduled 回调与锁等待，评估 POD 单消费者或合并任务队列，减少跨线程尾延迟。 | 先证明 `waitUntilScheduled`、handler、错误传播、同 queue 顺序和资源生命周期等价；跨 queue 只保留必要依赖。单独开关 `m2v-single-consumer=0/1`，不改调用方的等待语义。 |
| **N3 - 外部导入与 VA 复用** | `persistent=16151`、当前 `alive=44`，不能据此判断同一对象的重复导入率。`import full 12383/5.79 s`、`fast 3768/1.00 s`、`unmap asid 7112/5.76 s`；记录身份重用和 fence 才能估算潜在收益。 | 在 `NativeBridgeMetalFrontend.mm` 的导入缓存、`NativeMetalObjects.rs` / runtime 导入及 `tu_knl_darwin.cc` 分层核对命中与所有权。身份需包含 backing/plane/范围、权限、格式布局与代次；禁止只凭 IOSurface ID 或虚拟地址复用。持有 backing、写入/别名可见性、最后 fence、压力淘汰、进程退出和复位均须验证。独立开关 `m2v-import-reuse=0/1`。 |
| **N3 - allocator / setBytes 环** | `RT2 allocate` 13,516 次 / 15.67 s、block 分配 11.38 GB，TUC 820/2357 命中；`RT2 copy` 841.8 MB **来源尚未拆分**，不能直接归因于 `setBytes:`。先按大小、寿命、进程、上传来源计数；复用 block 并探索每 CB 持久映射上传环，目标是降低分配和复制尾延迟。 | 对齐、按值快照、非一致内存 clean、wrap 与 fence 回收、跨 CB 保活、内存压力和 reset 必须闭合；限制总 Wired。分别用 `m2v-block-reuse=0/1`、`m2v-upload-ring=0/1` 回滚，保留压力淘汰。 |
| **N3 - 可写导入一致性** | `[maint]` map/submit/complete 分别为 38,677,576 / 87,983,140 / 53,300,596 KiB，合计约 **171.62 GiB（184.28 GB）**；submit 中 `import rw` 为 87,983,140 KiB。`publish` 3.86 s / 5.69 s 含其他工作，维护数值与耗时不可直接归因到单帧。 | `coherence on` 只证明探针及适用域，不证明所有可写 IOSurface、CPU 别名、跨进程及 DPU 一致；历史可写一致映射曾触发 hang。先做影子审计和受控专用分配的 CPU↔GPU 双向、别名、压力、sleep/wake 与 reset 测试，再对明确所有权和消费者的非扫描中间表面尝试。切换域时处理脏缓存和别名；DPU clean 的必要性与位置也须实测，不能假设仅 present 时 clean 足够。默认保留原维护，独立实验开关 `gpu-import-coherent-exp=0/1`。`[walk]` 失败保持页表 clean，不据 CPU/GPU 数据一致性关闭页表维护。 |
| **N2 - Vulkan 绑定与布局** | 342 万 draw 不等同 descriptor 分配次数。统计分配/更新次数和 CPU 时间后，评估持久 descriptor pool、push descriptor 或 descriptor buffer；先查询当前构建的扩展、feature、限制及现有 m2v 接线。 | 验证参数缓冲、动态偏移、descriptor 写入可见性、in-flight 生命周期与回退；扩展存在不代表现有 translator 布局可直接使用。分别开关、维持 fallback。私有 RT 对照 UBWC/tiled 与线性；共享 IOSurface 需核对格式、元数据、DPU/CPU 能力及跨进程协议，shadow 的复制成本纳入帧时间。禁止移除未补齐行的 GMEM 保护。 |
| **N0/N2 - GPU 长尾与稳定性** | 61,082 个计时 job 中 `>8 ms=2195`、`>100 ms=6`，有一次 hang/restart；慢任务中也有 72 KiB IB。IB 大小不能证明带宽或 shader 是根因。按 fence/CB 关联 pass、GPU 时间戳、抢占、ring、频率/温度、页错误、内存与显示 deadline，比较正常与慢样本。 | 先定位 stall、抢占与 watchdog，再选择 GMEM、调度或 DCVS 修改。`fence wait timeouts=1055` 需区分轮询超时与最终失败；`irq` 与 `tfb` 不能直接相加计算比例。观测开关与每项行为改动独立，追踪时间戳开销。 |
| **N0/N4 - 缓存与现有能力** | 管线 `T pipeline n=535 / 9.029 s` 是另一组指标；`RT2 pipelines=537`，不可混为一谈。冷启动、首次 Chrome 页面分别测持久 pipeline/IR3 cache 命中与墙钟时间。 | 缓存 key 覆盖 GPU、驱动、编译器、translator、布局 ABI 和特性版本；损坏或不匹配时重新编译。核对已接入的 `0090–0096` 内容、实际 pin 与调用点，再定义 feedback / depth-stencil / cache ABI；不得按编号推断能力已可用。开关与缓存清除机制独立。 |

**并行关系**：N0 先冻结版本化 POD、资源与同步的最小契约；随后 N1、N2 的依赖分析、N3 内存/一致性审计、呈现同步追踪及 N4.1 小切片可并行。N4.1 不必等待 N2/N3 全部完成，但接入真实 WindowServer 前，必须完成同 queue 顺序、跨路径资源/缓存可见性、fence、复位与整段回退验证。N4.2/4.3 按能力与实测覆盖逐步扩大。

**保留与后置**：不全局启用可写一致映射、不强行把所有 pass 切 GMEM、不按 `p80/s80` 猜 shader；不把低 Blit 数量视为所有上传复制都少。空提交、冗余等待、ARC/锁和多 queue 优先级先采样再改，禁止未经依赖证明删除 fence；Compute blur 按真实耗时和正确性决定是否提前。`mfb e1 z=9838` 的语义及现有 fence 路径需读当前实现后确认。

## 5. 关联文档

- 历史优化与系统机制：[GPU_ARCHITECTURE_AND_ROADMAP.md](GPU_ARCHITECTURE_AND_ROADMAP.md)
- 当前里程碑进度与回归项：[TODO_TRACKER.md](TODO_TRACKER.md)
- 启动参数与 `=0` 回退开关：[GPU_BOOT_ARGS_REFERENCE.md](GPU_BOOT_ARGS_REFERENCE.md)
- 开发、排障与内存治理指南：[GPU_DEVELOPMENT_GUIDE.md](GPU_DEVELOPMENT_GUIDE.md)
