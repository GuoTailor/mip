# NativeMetal 冗余遗留路径清理与 Switch iPadOS 架构极限优化规格（`nm04`）

> **Language**: 简体中文 | [English](../../en/native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md)

- **基线代码**：`NativeMetal@120c6f9`（等价变基提交 `0f46e9e`，涉及 `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm`、`NativeMetal/rust/native-metal-v2-ffi/src/lib.rs`、`NativeMetal/rust/metal-plan/src/batch_builder.rs`、`NativeMetal/cpp/pm4-a740/src/emitter.cpp`、`NativeMetal/rust/backend-xnu-adreno/src/lib.rs`）
- **上游对标**：Switch iPadOS `brunostjohn/ios-on-switch-lmao @ f2c3ef23`（`drivers/TegraGM20BMetal/{state_segment.h,take_pool.h,render_encoder.h,object_pool.h,use_memo.h,objc_layout.h,plan/plan_fusion.cpp,TegraGM20BMetalNoCopy.mm}`）与 Mesa Turnip `85fda3b36405`。

---

## 1. `NativeMetal` 现存 6 大冗余遗留路径清单（建议 `nm04` 彻底清理）

当前单个 WindowServer CommandBuffer（~80–120 个 RenderPass、~300 次 Draw）在 macOS `XnuAdreno` 热路径上被迫穿透 **4 层序列化/拷贝/加锁墙**，其中大部分源自早期 Stage-A Linux `harness-host` ↔ `runner-tablet` TCP RPC 与 `drm/msm` 遗留设计：

| # | 遗留冗余路径（精确 `file:line`） | 当前每帧/每 Draw 浪费 | 清理方案与收益 |
|---|---|---|---|
| **P1** | **Stage-A `drm/msm` 死代码：`bo_refs` / `relocs` / `fences` 全链路**（`NativeMetal/cpp/pm4-a740/src/emitter.cpp:354-L376`、`564`、`1038`、`3722-3724`） | `emitter.cpp` 为每个 CB 构建 CSR `reloc_offsets`/`reloc_sorted`、O(N²) `unique_bos`、`attach_refs_for()` 并执行 **3 次 `std::malloc` + `std::memcpy`**；但 macOS `XnuAdreno`（`NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:5143-L5208`）**读取次数 = `0`**，40 行后直接 `free`！ | 新增 `NM_PM4_EMIT_FLAG_NO_RELOC_TABLES`（macOS `XnuAdreno` 默认开启）：跳过 CSR reloc 建表、`unique_bos`、`attach_refs_for()` 及 3 组 `malloc+memcpy`，仅保留 `linux-msm` / 测试需要时开启。 |
| **P2** | **进程内伪 RPC 字节流序列化 + CRC32 + 7 次 FFI `malloc/memcpy` 反弹**（`NativeMetal/rust/metal-plan/src/batch_builder.rs:1530-L1540`、`NativeMetal/cpp/pm4-a740/src/emitter.cpp:3714-L3726`、`NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1509`） | `freeze_to_batch_inprocess()` 仍把全量指令/资源/reloc 打包成新 `Vec<u8>` 并计算完整 **CRC32** → C++ `nm_command_batch_validate_opts()` 重扫整块字节流 → GMEM 每个 pass 新建 `preamble_scratch`/`body_scratch` 堆 `IbWriter` → 末尾 `7× malloc+memcpy` 传回 Rust → Rust 再 `copy_nonoverlapping` 到 IB BO。 | ① 进程内路径引入**结构化切片直通 ABI**（`NmInProcessBatchView`：直接传 `commands`/`resources`/`payload` 指针，零 `Vec<u8>` 打包、零 CRC32）；② C++ emitter 复用每线程/每设备持久化 `preamble_scratch`/`body_scratch`；③ 直接写入 **`PERF-2` 持久 PM4 环形 Arena**（见 §2.2），彻底消除 `7× malloc+memcpy` 与 IB 二次拷贝。 |
| **P3** | **逐 Draw 5–10 次 Obj-C → Rust FFI `Mutex` 往返**（`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:16422-L17045`、`NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:3950`） | 单线程 Metal CB 每次 `_flushDrawState` 拆成 `bind_pipeline` + `set_fs_prefetch` + `set_viewport` + `set_blend_color` + `set_depth_bias` + `set_depth_stencil` + `set_graphics_bindless` + `set_graphics_constants` + `set_vertex_buffers` + `draw_primitives`，每次 FFI 都要锁一次 `b.plan.lock()`（`std::sync::Mutex`）。 | 合并为单次 **`nm_v2_batch_commit_draw_bundle(...)`**（按 dirty bitmask 一次性打包提交当次 draw 全部变更状态 + draw 参数，1 次 FFI、1 次锁）；同时用 `UseMemo` epoch 过滤器在 Obj-C 侧去重 `useResource:`，挡掉重复 `nm_v2_batch_use_resource` FFI 调用。 |
| **P4** | **每 Pass Obj-C 分配与 80+ 次 `objc_msgSend` 描述符读取**（`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:12291-L12340`） | 每个 RenderPass 均新建 `passTextures = [[NSMutableArray alloc] init]`、`[[NMV2RenderCommandEncoder alloc] init]`，并循环 8 个附件 + depth/stencil 发起 ~80 次 `objc_msgSend` 属性查询（WindowServer 100 pass/帧 = ~8,000 次消息派发 + 200 次堆分配）。 | ① 用栈固定数组 `id passTextures[18]` 替换 `NSMutableArray`（已在 `nm04a` 落地）；② ~~复用 `NMV2RenderCommandEncoder` / `Blit` / `Compute` Obj-C 实例~~（**已于 `nm04a` 审查中否决**：调用方在 ARC 下可能继续持有已 `endEncoding` 的 encoder，复用存在悬空/别名 UAF，见 [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)）；③ 引入 Switch `objc_layout.h` 启动期一次性反射 `MTLRenderPassDescriptorInternal` ivar 偏移（带安全 getter 回退）。 |
| **P5** | **`PERF-5` Compute/Blit 热路径加锁与可写 `setBytes:` 独立 BO 分配**（`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:16680-L16710`） | Compute/Blit 每 slot 多次 `NMV2_LOCK(_cmdBuf)` + `nm_v2_batch_use_resource`；且任何缺少反射或带可写标记的 `setVertexBytes:`/`setFragmentBytes:`/`setBytes:` 会直接 `nm_v2_alloc_transient_bo_ex` 分配独立 BO。 | Compute/Blit 合并为单次锁 + 批量 lease 注册；非跨 CB 持久化的可写 `setBytes:` 复用每 CB 独立 writable arena 切片（仅按 64B 隔离，免单独 `BO_ALLOC`）。 |
| **P6** | **每次 PSO 绑定发射 ~250–400 Dword 寄存器流 + 调试标记包检查**（`NativeMetal/cpp/pm4-a740/src/emitter.cpp:528-L583`、`NativeMetal/cpp/pm4-a740/src/sysmem_3d.cpp:1667`） | 即使绑定同一 PSO 仅改 `cullMode`/`fillMode`，或连续 pass 复用同一 WindowServer 合成 PSO，当前仍完整回放 `emit_render_pipeline_state`（250–400 dwords）；确认非诊断构建不发射多余 debug `CP_EVENT_WRITE7`。 | 短期（`nm03`）：`PassInnerState` 增量状态 diff（只改 `cull`/`winding`/`fill` 时仅写 2 个 `GRAS_SU_CNTL` 寄存器，省 300+ dwords）；中期（`nm04`）：对标 Switch `state_segment.h`，落地 A740 原生 **`CP_SET_DRAW_STATE`**（见 §2.1）。 |

---

## 2. Switch iPadOS × Mesa Turnip `nm04` 极限架构蓝图（按 ROI 排序）

### 架构 1（GPU 侧最大单点收益）：`OPT-NM2` (A740 硬件 VSC Visibility Stream Binning)
- **现状痛点**：即便 `OPT-NM1`（`nm03`）把 `[[color(0)]]` 拉回 GMEM + IB2，当前 `emitter.cpp` 仍**全程硬编码 `CP_SET_VISIBILITY_OVERRIDE = 1`（无 VSC Binning）**，导致 3048×2032 桌面（16–48 个 Tile）上 **每个 Tile 都把全屏 200+ 个 Draw 全部跑一遍 VS + 光栅裁剪**！
- **Turnip 85fda3b36405 精准落地设计**：
  - 设备级按需分配 1 组持久化 VSC BO（`prim_strm` + `draw_strm` + `vsc_size_buf`，复用 `tu_cmd_buffer.cc:2758` `update_vsc_pipe` 几何计算，32 pipe 覆盖 3048×2032 仅需 ~1–2 MiB）。
  - 仅对 **`total_tiles > 1 && draw_count >= N`（例如 `>= 8`）** 的 GMEM pass 启用 Binning Pass：
    1. 发射 `FD_VSC_BINNING_START` → `CP_SET_MARKER(RM6_BIN_VISIBILITY)` → 仅跑 Binning VS（或跳过 FS、`RB_RENDER_CNTL.BINNING_PASS=1`）回放 IB2 → `FD_VSC_BINNING_END`；
    2. 渲染 Tile 阶段设 `CP_SET_VISIBILITY_OVERRIDE = 0` + `CP_SET_BIN_DATA5` / `CP_SET_BIN_DATA5_OFFSET` 指向该 Tile 的 VSC stream，HW 自动剔除不落入当前 Tile 的所有窗口/图元！
    3. 小 pass（`draw_count < 8` 或 `total_tiles == 1`）保持 `CP_SET_VISIBILITY_OVERRIDE = 1`，避免小 pass binning 负收益。
  - **独立门禁**：严格验证 VSC stream overflow 回退（`VSC_OVERFLOW` 检查）、双环 Level-1 抢占兼容性（`CP_SET_MARKER` 边界与 `Adreno740` 抢占点匹配），以及 `window_drag` / `control_center` / `dock_minimize_cycle` / `window_max_restore_tile` 实测 A/B 增益。

### 架构 2（IB1 体积 × CPU 发射双杀）：Switch `state_segment.h` → A740 硬件 `CP_SET_DRAW_STATE`
- **Switch 原型**（`drivers/TegraGM20BMetal/state_segment.h:1-67`）：在 PSO 创建时一次性把不变的寄存器流写入追加式 GPU 常驻 `StateSegmentHeap`（按内容去重），绑定 PSO 时只需往主命令流写 2 条 push record（零 CPU 拷贝、零每帧重打包）。
- **A740 原生映射（比 Switch 更强！）**：Adreno 740 原生支持 **`CP_SET_DRAW_STATE`（SDS）**！
  - 每个 `NMV2RenderPipelineState` 在创建时把不变的 `SP_VS/PS_*`、`VPC_*`、`VFD_*`、`RB_MRT_*` 寄存器块一次性预编进设备级 append-only **64 KiB `StateSegment` BO**（对齐 `16B`，内容去重）。
  - Draw 时 IB1/IB2 仅写 **3 dword `CP_SET_DRAW_STATE` 指针**（从 350 dwords 暴降到 **3 dwords，-99% IB 体积！**），并且结合 `OPT-NM2` VSC Binning 时，GPU 仅对实际命中的 Tile 拉取 SDS！
  - 动态字段（`cullMode`/`frontFacingCw`/`fillMode`）独立 2-dword 增量写 `GRAS_SU_CNTL`，绝不触发全量 PSO 重编。

### 架构 3（`PERF-2` + 零拷贝直通）：持久相干 PM4 环形 Arena + 结构化直通发射
- **Switch 原型**（`take_pool.h` + commit `36cc3ba0` 命令段池化）：主命令流直接写进持久映射的环形 GPU 内存，按 0-trap status page 推进 tail 回收，提交只传 `(bo_handle, iova_offset, bytes)`。
- **NativeMetal 落地**：
  - 保留 `freeze_to_batch()` + CRC32 专供 Stage-A Linux `harness-host` / 离线验证；
  - macOS `XnuAdreno` 热路径直通 **Structured View → 持久 PM4 环形 Arena（单 BO 4–8 MiB 环，含 IB1 + 64B 对齐 IB2 尾区 + `OPT-NM1` 描述符尾区）**，**直接砍掉**：
    1. `serialize_command_batch_inprocess` 字节流分配与 CRC32；
    2. `nm_command_batch_validate_opts` 二次全量扫描；
    3. `7× std::malloc + std::memcpy` FFI 结果反弹；
    4. `backend-xnu-adreno` `copy_nonoverlapping` 与 per-submit IB BO 池查表。

### 架构 4（Frontend CPU 压榨）：栈上 `passTextures` + `objc_layout.h` + Draw Bundle FFI + `PassFusion` 扩展
- **~~`object_pool.h` / `TakePool` 池化 Obj-C encoder 实例~~（已于 `nm04a` 审查中否决）**：历史提案曾建议池化 `NMV2RenderCommandEncoder` / `Blit` / `Compute` Obj-C 对象，但因调用方在 ARC 下可能继续持有已结束的 encoder 导致悬空指针与状态别名 UAF，该方案已明确否决（详见 [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)）；仅落地安全的栈固定数组 `passTextures[18]` 替代 `NSMutableArray`。
- **`objc_layout.h`**：启动期通过 Obj-C runtime `ivar_getOffset` + 类型编码校验反射 `MTLRenderPassDescriptorInternal` / `MTLRenderPassColorAttachmentDescriptorInternal`（未知子类自动回退标准 getter），削减 WindowServer 每帧 ~8,000 次 `objc_msgSend`。
- **`nm_v2_batch_commit_draw_bundle` + `UseMemo`**：将每 Draw 5–10 次 FFI + `Mutex` 锁合并为 1 次批量提交；`UseMemo` 过滤重复 `useResource:`。
- **`TegraGM20BMetalPassFusion.h` + `DontCare` 扩展**：
  - 当相邻 GMEM pass 之间仅有只读纹理/常量更新、无写冲突且目标一致时允许融合（`Store -> Load` 合并），同时识别后续 pass `LoadAction::Clear` 或同 CB 内 `DontCare` 临时纹理，跳过无用 DDR `BLIT_EVENT_STORE`（对标 `m2v` `m47_dontcare` 省下的 `87.7 GB` 写回！）。

---

## 3. 建议推进节奏与门禁标准

| 轮次 | 核心目标 | 验收硬指标（对比 `m52-final`） |
|---|---|---|
| **`nm03`（代码迭代已结束；列示验收目标未全部达标，详见 [NM03_AUDIT_AND_NM04_PLAN.md](NM03_AUDIT_AND_NM04_PLAN.md)）** | `NM02` 审计 P0-1..P0-5（16B 图标 + `initLimits`、16K noCopy 页去重、256K Slab、Phase A 增量状态 + **`OPT-NM1` GMEM `[[color(0)]]`**） | 目标：系统设置 14+ 图标 100% 完整；`trunc=0`, `e1 fb<=1`, `am=0`, `BO_ALLOC<1,500`, `control_center fw50 <= 5.5 ms`, `obs5_fetch_blend_* wrong=0`, 0 故障（实测 `trunc=1,262`、`e1 fb=539`、`obs5_pass_fusion_matrix wrong=500`，图标待人工复验） |
| **`nm04`（本规格主攻）** | **遗留清理 P1–P5**（删 `drm/msm` reloc/bo_refs 死代码、`PERF-2` 持久 PM4 环、Draw Bundle FFI、栈 `passTextures[18]`、`PERF-5`；Obj-C encoder 池化已否决）+ **`CP_SET_DRAW_STATE` (`StateSegment`)** + **`OPT-NM2` A740 HW VSC Binning**（已拆分为 `nm04a` 清理+PM4环+SDS / `nm04b` VSC 独立 A/B） | 全部桌面场景（`window_drag`、`dock_minimize_cycle`、`window_max_restore_tile`、`window_fullscreen_cycle`、`control_center`、`safari_*`）**全面追平或超越 `m52-final`**，WS IB1 `p50 < 40 KiB`，`[gpu slow] < 80`，Wired `< 1.7 GiB`，BO Live `< 250 MiB` |
| **`nm05`（全量实机冲刺）** | `PassFusion` + `DontCare` 写回消除 + 手动真机全应用验收（Chrome 158 TestUFO 120 Hz + Bing、Safari、Flutter LocalSend、Krita 5、Settings 图标、`Macintosh` 动态壁纸、实时拖窗与红绿灯缩放手感） | **零视觉缺陷 + 100% 单项追平或碾压 `M2V_REFERENCE_BASELINE.md`** |
