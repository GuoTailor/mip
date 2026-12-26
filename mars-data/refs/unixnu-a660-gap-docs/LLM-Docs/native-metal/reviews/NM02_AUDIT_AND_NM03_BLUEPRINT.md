# NativeMetal `nm02` 实机审计报告与 `nm03` 极限优化蓝图

> **Language**: 简体中文 | [English](../../en/native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md)

- **被测版本**：`nm02`（`NativeMetal@120c6f9`，等价变基提交 `0f46e9e`，单轮 360 s `bot-debug` 实测）
- **对照基线**：[M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md)（`m52-final` / `m50-final-unified`）
- **安全红线**：`0` 故障、`0` panic、`0` OODMEM、`0` Seatbelt 拒绝、`0` `m2v`/Turnip/Vulkan/LLVM、纯 RAM `fastboot boot`；`UEFI #9` + `Adreno740@18384cb4` + `GopFramebuffer@96c18349` 完全对齐。

---

## 1. `nm02` 实测总览：已获收益 vs 剩余差距

### 已验证突破（vs `nm01` 与 `m52-final`）
- **`obs5_blur_chain_3k_window`**：`119.34 fps`（`0%` dup，`inline=3,822/3,822`），**`fw50 = 2.03 ms`**（较 `nm01` 的 `3.71 ms` 降 **-45%**，较 `m52` 的 `3.43 ms` 快 **-41%**）；`obs5_blur_chain_3k_bordered` 达 `117.39 fps`（`fw50 = 2.78 ms` vs `m52` `3.18 ms`）。
- **`obs5_pass_fusion_plain_1k`**：`0.24 ms` P50（较 `m52` `0.35 ms` 快 **-31%**）；`obs5_fetch_blend_heavy` `4.62 ms`（优于 `m52` `5.17 ms`）。
- **内存与 BO 占用全面碾压 `m52`**：Wired `1.20–1.62 GiB`（`0/0` swap），GPU BO Live/Peak/Idle = `179 / 322 / 2 MiB`（`m52` 为 `830 / 1,584 MiB`）。
- **双环抢占 + IB2 验证通过**：`1,907` 次干净抢占切换（`56 µs`，`nm01` 的 `3×`）；仅 1 次已知 A740 空环 `ring 1 -> ring 0` 切换超时自愈（`fence=9065`, `rptr==wptr==0x1030`, `restarts=1, failed=0`）。
- **CDC `3048×2032` 视觉核验**：`offwindow_t335s.png` / `offwindow_t350s.png` 桌面、小组件、Liquid Glass Dock 与 18 图标无瑕；`offwindow_t090s.png` 复现 **12 个系统设置 SF-symbol 图标前景空白**（见 §2.1）。

### 实机卡顿根因与 `nm02` vs `m52-final` 核心差距

| 指标 / 场景 | `m52-final` (`m2v`) | `nm02` (`120c6f9`) | 差异 | 已证根因定位 |
|---|---:|---:|---:|---|
| `control_center` `fw50` | `5.75 ms` | **`12.19 ms`** | **2.12× 慢** | `[[color(0)]]` 每 draw 插 barrier → 整 pass 退化 SYSMEM + CCU flush/WFI |
| `dock_minimize_cycle` fps / `fw50` | `17.08 fps` / `2.98 ms` | **`11.77 fps` / `4.92 ms`** | `-31%` fps / `+65%` fw | 同上 + `e1 fb=41`（vs `0`）+ `BO_ALLOC` 抖动 |
| `window_max_restore_tile` fps / `fw50` | `10.68 fps` / `4.75 ms` | **`7.26 fps` / `6.78 ms`** | `-32%` fps / `+43%` fw | 同上 + `e1 fb=53`（vs `0`） |
| `window_fullscreen_cycle` fps | `20.93 fps` | **`17.33 fps`** | `-17%` | 同上 + `e1 fb=24`（vs `0`） |
| 唯一 `[gpu slow]` (`>8ms` / `>16ms`) | `97` / `12` | **`264` / `20`** | **2.7× 多** | WS SYSMEM 退化 + 无 VSC 分块剔除 |
| `[gpu slow]` IB1 大小 (`p50` / `max`) | `45` / `152 KiB` | **`264` / `709 KiB`** | **5.9× 大** | SYSMEM 吃不到 IB2 + 全量 pipeline 状态重复发射 |
| `[obs3 ws]` `inc[5](trunc)` / `am` / `mc` | `0` / `0` / `63` | **`2,177` / `392` / `185`** | 严重回退 | `newBufferWithBytesNoCopy:` 零页去重，64+ 小 `impw` BO 撑爆 40 槽 |
| `[mfb e1] fb`（全局回退） | **`1`** (`0.01%`) | **`1,185`** (`12.7%`) | **1,185×** | 与 `trunc` **1:1 因果联动**（`Adreno740` 不完整 manifest 触发 E1 保守回退） |
| `[obs3 ws]` `ckib` / `[submit us] publish` | `447 MiB` / `0.017 ms` | **`5.87 GiB` / `0.055 ms`** | **13× 流量 / 3.2× 耗时** | `2,177` 次 `trunc` 触发全表清理 + `sskip=0` |
| `[bo memory]` `BO_ALLOC` / `<=64K` live | `975` / `324` | **`8,229` / `985`** | **8.4×** | `newBufferWithLength:` 与小纹理无 slab 子分配器（`BO_MAP+FREE` 消耗 `1.79 s`） |

---

## 2. 四大根因代码级证据与 `nm03` 执行蓝图

### P0-1：系统设置 12 个空白 SF-Symbol 图标（必须同时核验 NativeMetal 侧 + 上游 PR 配对）
1. **NativeMetal 根因（100% 匹配上游 `AdrenoMetal PR #74` `e0d8c3c`）**：
   - `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17671-L17672` 当前返回 **`32`**（`iosurfaceReadOnlyTextureAlignmentBytes` / `iosurfaceTextureAlignmentBytes`）。
   - CoreImage `CIMetalTextureCreateFromPaddedIOSurface` 与 IconFoundation 按 **16 字节**对齐 SF-Symbol 行步幅（如 `72×52` `bpr=288`、`36×26`/`38×38` `bpr=160` 及 `bpr % 32 == 16` 的 12 个设置图标），返回 `32` 会直接丢弃这些白色字形。
   - **修复**：两处改为返回 **`16`**（保持非 IOSurface 线性对齐 `64` 不变）。静态核查 `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:1023`、`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:18518` 与 shadow 上传/写回（`L3694`），均按 `<64B` 自动走 64B shadow；**须补跑 16/32/64B stride、非零偏移、尾行无 padding、双 plane、CPU/GPU 交替写入单测**。
2. **上游 `UniXNU` M5 图标缓存清理 PR 配对（`57accbdc` + `dee11203`）**：
   - `UniXNU` `scripts/build-boot-runtime.py:271-315` 的 `clear_stale_icon_caches` 通过哈希 `/System/Library/Extensions/NativeAdrenoMetal.bundle/Contents/Resources/gpu-build.json` 触发（若缺失则静默 `exit 0`），且 `icon_cache_job()` 仅在 `manual-session=1` 运行。
   - **核验要求**：① 确认 `nm03` 打包的 `NativeAdrenoMetal.bundle/Contents/Resources/gpu-build.json` 携带新 `nm03` commit SHA；② 持久 `/Data` 上运行自动化 `bot-debug` 时，需清掉 `nm01`/`nm02` 遗留的空白 `iconservices` 缓存（或先触发一次 `clear_stale_icon_caches`），再通过 `offwindow_t090s.png` 核验 14+ 图标前景完整。

### P0-2：根治 `trunc=2,177` / `e1 fb=1,185` / `am=392` / `publish 0.055 ms`
- **硬件时序铁证**：`slots.txt` 中 `t=344s` WS `imp175 = 23 BOs (79.7 MiB)` 时 `trunc/+fb = 0`；`t=346s` 暴增至 `87 BOs (80.6 MiB)`（**`+64` 个 BO 仅占 `+836 KiB` ≈ `13 KiB/BO`**），`trunc` 与 `e1 fb` 立即同步飙升（`+85 / +85`）；`t=352s` 回落至 `25 BOs` 后 `trunc` 与 `e1 fb` 立即归零。
- **代码位置**：`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17995-L18045`（`newBufferWithBytesNoCopy:` 每次独立 `BO_IMPORT` RW `3u`，导致同页多 BO 触发 `am=392`）、`NativeMetal/rust/native-metal-v2-ffi/src/lib.rs:5018`、`NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1226`。
- **修复方案与安全约束**：
  1. 先加轻量按来源（`noCopy` vs `IOSurface`）统计，确认 `+64` 小 BO 归属。
  2. 为 `newBufferWithBytesNoCopy:` 增加**按已验证 backing 身份（`vm_object_id` + 完整页范围 + 权限 + AS generation）复用的页级引用计数 import root**，每个 buffer 建轻量 view，严格保留各 buffer 的 `deallocator` 与 GPU fence 生命周期。
  3. **严禁**仅因 `!entry.is_write` 就从 manifest 省略 `impw` BO（GPU 读前必须清理 CPU 脏缓存）。
  4. **严禁**仅凭 `mach_vm_region` 当前权限将 host 页判为一致性 RO（无法排除其他可写别名 / remap / COW）。
  5. **严禁**超 40 项时静默裁切并谎报 `COMPLETE`（必须维持 incomplete + 全表维护回退）。

### P0-3：压降 `BO_ALLOC=8,229`（`<=64K: 985 live`）→ `<1,500`
- 核实确认：CB 临时 data/desc arena（`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:7302`, `10924`）**已有池化**；8.4× 分配风暴来自普通 `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17964` 及小纹理分配。
- **修复方案（借鉴 Switch iPadOS / `NativeMetalBufferArena`）**：
  - 为普通 `<=64 KiB` owned buffer 引入按 storage/cache 属性分组的**有界 slab 子分配器**，返回独立 offset/length view；
  - slice **必须同时满足 Obj-C 对象释放且最后使用它的 GPU fence 完成（0-trap status page 退休）**后才可复用；保留 `contents`/同步/heap/错误回滚语义；
  - 完全空闲 slab 进有界空闲池，内存压力/设备故障/AS 代次变化时清空；大纹理与 no-copy 导入保持独立分配。目标：`BO_ALLOC < 1,500`，BO live `< 300 MiB`。

### P0-4：解锁桌面动画 120 Hz 流畅度（消除 `control_center 12.19 ms` 与 `264–709 KiB` IB1）
- **根因**：`NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:17014` 每次 `[[color(0)]]` draw 插入 `nm_v2_batch_barrier` → `NativeMetal/rust/metal-plan/src/batch_builder.rs:2071-L2104` 与 `NativeMetal/cpp/pm4-a740/src/emitter.cpp:1709` 将全部 FB-fetch pass（`obs5_fetch_blend_*` `0` GMEM / `45` SYSMEM，以及控制中心、Dock、Liquid Glass、缩放合成）退化为 **SYSMEM**，绕过 IB2（`emitter.cpp:1186`）并引发逐 draw `CCU_FLUSH + WFI + UCHE_INVALIDATE`；同时 `emitter.cpp:528` 每次 pipeline 绑定均发射全量状态。
- **分阶段实施顺序**：
  1. **Phase A（`nm03` 立即可做）**：增加轻量 pass 模式 / fallback 原因 / IB1 packet 分类统计；引入 Switch 风格跨 draw/encoder 安全状态与 descriptor 去重（`UseMemo` epoch 租约去重、跳过重复 `emit_render_pipeline_state` / 动态状态）。
  2. **Phase B（`nm03`/`nm04` 核心收益：`OPT-NM1` GMEM 内 `[[color(0)]]`）**：实现 A740 GMEM 内 `TILE6_2` + `GMEM_BASE` 帧缓冲读取（对标 Turnip `tu6_emit_input_attachments`），使控制中心/Dock/Liquid Glass 留在 **GMEM + IB2** 且免逐 draw CCU flush/WFI（保留非 FB 通用 barrier 与 UAV 同步；先过 `obs5_fetch_blend_order/heavy` 像素精确门禁）。
  3. **Phase C（`nm04`/`nm05`：`OPT-NM2` A740 硬件 VSC Binning）**：在 GMEM FB-fetch 像素稳定后单独 A/B，严格验证 VSC 容量、overflow、双环抢占与小 draw 开销。

### P0-5：`nm02` P2 安全加固（顺手合入 `nm03`）
1. `NativeMetal/objc/NativeAdrenoMetalV2/NativeAdrenoMetalV2.mm:9970`：封闭延迟注册 shadow root 与 inline `[cb commit]` 竞态窗口。
2. `NativeMetal/rust/backend-xnu-adreno/src/lib.rs:1315`：拒绝偏移重叠（`|a - b| < 4`）的 IB1/IB2 patch。
