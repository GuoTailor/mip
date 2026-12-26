# NativeMetal `nm03` 实机审计报告与 `nm04` 极限优化执行计划

> **Language**: 简体中文 | [English](../../en/native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md)

- **被测版本**：`nm03`（`NativeMetal@43ed43b1`，等价变基提交 `7d113aa`，`CDHash=b44af1f2...`，单轮 360 s `bot-debug` 实测）
- **对照基线**：[M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md)（`m52-final` / `m50`）与 `nm02`（`120c6f9`）

---

## 1. `nm03` 核心突破与独立视觉核验

### 已确认重大胜利
1. **`OPT-NM1` GMEM 内 `[[color(0)]]` 硅上大捷**：
   - `obs5_fetch_blend_heavy`：**`2.507 ms` P50**（`0` wrong px，`gmem=16/sys=0`），较 `nm02`（`4.618 ms`）快 **-45.7%**，较 `m2v`（`5.424 ms`）快 **`2.16×`（-53.8%）**！
   - `obs5_fetch_blend_order`：`26/29 PASS`（全部在 GMEM 执行，`gmem=29/sys=0`，仅 3 个同 draw 自重叠 `primitive_id` 差 `1/255`，错误像素数比 `m2v` 少 **7–10×**）。
2. **256 KiB 小缓冲 Slab 成效碾压**：
   - `[bo sizes] <=64K`：`985/5 MiB` → **`22/0 MiB`（`-97.8%`！）**；WS 存活 BO：`489` → **`95`（`-80.6%`！）**。
3. **`16 KiB` `NMV2NoCopyImportRoot` 去重成效显著**：
   - WS 存活导入：`74` → **`24`（`-68%`）**；`am`：`392` → **`154`（`-61%`）**；`trunc`：`2,177` → **`1,262`（`-42%`）**；`e1 fb`：`1,185` → **`539`（`-55%`）**；`WaitFence` 超时：`287` → **`96`（`-67%`）**。
4. **桌面局部与内存全面领先**：
   - `safari_scroll_multiwindow` `26.84 fps`（`fw 1.13 ms`，`-56%`）、`window_drag` `12.14 fps`（`P50 32.92 ms` 追平/略超 `m2v`）、`liquid_glass_drag` `22.14 fps`（`m2v` 的 `3.3×`）、`obs5_blur_chain_3k_window` `119.37 fps`、`[mfb lag] bin0` `70.20%`、Wired `1.25–1.58 GiB`（`0` swap）、BO Live `172 MiB`，`0` 故障 / panic / OODMEM / Seatbelt 拒绝 / `find` 拒绝。
5. **CDC `3048×2032` 独立视觉核验**：
   - `offwindow_t335s.png`、`offwindow_t350s.png`：实时 `Obs5Bench` 3K Blur（全屏 + 带边框窗口及背后桌面/小组件/Dock）100% 清晰无伪影。
   - `offwindow_t090s.png`：因 `clear_stale_icon_caches` 在新 SHA 首次启动成功清缓存并使登录延后 ~38s，抓拍落在暗屏登录态（Dock 与 `Data` 图标清晰，系统设置尚未打开）；下轮将首次 CDC 窗口调至 `t=130s` 完成 14+ 图标视觉验收。
6. **早期 `fence=236` `[gpu switch timeout]` 归因洗清**：
   - `#slot 27` `[gpu stall]` 实锤 `rptr == wptr == 0x101d`、`cntl = 0x341`（Ring 1 空闲切换），与 `nm02`（`fence=9065`）及 `m50`（`fence=1089`）为**完全相同的已知 `Adreno740@18384cb4` 空环切换偶发缺陷**，并非 `nm03` `OPT-NM1` 或持久 GMEM CCU 引入。

---

## 2. 四大剩余问题精确根因与 `nm04` 攻关计划

### P0-1：修复 `obs5_pass_fusion_matrix` 回退（`wrong=500`, `max_abs_err=0.875`）
- **精确像素归因**：`Obs5Bench.mm:1024-1146` 中 `linear=false` 为 `64×64` UBWC4 纹理 + `rw=31, rh=29` 渲染区，其 16×4 对齐 Tile 外缘像素数 **`32×32 - 31×29 = 125`**；`4` 组（`withDepth ∈ {F,T}` × `sep ∈ {0,1}`）× `125` = **`500` 像素**（或 `sep=0` `125` 像素 + `375` twin 字节差异），且 `|1.0 - 0.125| = 0.875`。
- **精确代码疑点**：
  1. `NativeMetal/cpp/pm4-a740/src/gmem_a740.cpp:2208` `emit_gmem_inter_pass_sync` 在 Pass 1–3 与 Pass 4（`sep=0` 连续 GMEM pass）之间省略了 `CCU_CLEAN_COLOR`/`CCU_INVALIDATE_COLOR`；
  2. `NativeMetal/cpp/pm4-a740/src/gmem_a740.cpp:1977-L2103`：`31×29` 非 16×4 对齐 UBWC4 上 Pass 4 进入 GMEM 后，`BLIT_EVENT_LOAD` + `CCU_RESOLVE_CLEAN` + `BLIT_EVENT_STORE`（`32×32`）对那 `125` 边界像素的 UBWC 元数据/载荷行为。
- **门禁**：`obs5_pass_fusion_matrix` 恢复 **`wrong=0`**，并补 `31×29` UBWC4 GMEM FB-fetch + 连续 GMEM pass 回归测试。

### P0-2：根治 120 Hz 桌面动画卡顿（`>8ms = 1,934`，WS IB1 `p50=233 KiB / max=733 KiB`，`window_drag fw 8.44 ms`）
- **为什么 `nm03` `obs5_fetch_blend_heavy` 快 `-46%`，而 `window_drag` (`5.61→8.44 ms`) 与 `liquid_glass_drag` (`6.30→9.47 ms`) 反而慢 `+3 ms`？**
  - 在 `3048×2032` WindowServer（16–24 个 Tile、几十个分散的小 `[[color(0)]]` 图标/毛玻璃/阴影矩形）上，**无 VSC 分块剔除的 GMEM（`CP_SET_VISIBILITY_OVERRIDE=1`）把全部 Draw 与逐 Draw 的 `emit_a740_gmem_fb_fetch_barrier`（`WFI + CACHE_INVALIDATE7 + WFI`）在每个 Tile 重复回放 16–24 次**（如 20 个 draw × 24 tile = **480 次全管线停顿**！）。
- **`nm04` 组合拳（一击破局）**：
  1. **`OPT-NM2` A740 硬件 VSC Visibility Stream Binning**（对标 Turnip `tu_cmd_buffer.cc:2758`，设备级持久 VSC BO，门限 `total_tiles > 1 && draw_count >= 8`，完备 `VSC_OVERFLOW` 回退 + `CP_SET_MARKER` 抢占边界安全），让每个 Tile 只执行真正落入该 Tile 的 1–3 个 Draw！
  2. **A740 `CP_SET_DRAW_STATE`（Switch `state_segment.h`）**：PSO 创建时一次预编译不变寄存器流到 64 KiB 追加式 BO，每 Draw 绑定从 ~350 dwords 压至 **3 dwords（-99%）**，将 WS IB1 从 `233 KiB` 压至 `< 40 KiB`，并让 VSC 剔除的 Tile 零状态拉取！
  3. **多 Tile GMEM FB-fetch 成本启发式**：当 `total_tiles >= 8` 且未命中 VSC 或 `fb_fetch_barriers * total_tiles` 过高时避免盲目放大 `WFI` 次数。

### P0-3：彻底清零 `trunc=1,262 → 0` / `e1 fb=539 → 0` 并压降 `BO_ALLOC=5,948 → <1,500`
- **铁证（`slots.txt #slot 85`）**：WS 存活导入在 **`am = 0`（零页别名！）下仍高达 `218` 个 BO（`104 MiB`）**、`mc = 186 > 40`。对照 `m2v`（`AdrenoMetal b27440f` / `NativeMetalHostMapping.rs:97`），macOS WindowServer/CoreUI/字体大量传入 `PROT_READ` 只读 `mmap` 文件页给 `newBufferWithBytesNoCopy:`，而 `NativeMetal` 将它们全部按 `impw`（`3u`）导入！
- **只读导入安全边界**：通过 `mach_vm_region_recurse` 检查当前映射满足 **`(current & VM_PROT_WRITE) == 0 && (max_protection & VM_PROT_WRITE) == 0`**（仅能保证当前映射不可被 `mprotect` 改写，**不能单独证明底层共享 backing 不存在其他可写别名或跨映射缓存一致性**）。因此将其作为一致性 **`import ro`（`1u`）** 的必要非充分前提：还必须叠加导入后二次权限/对象核查（`postVmMatches && postImmutableRo`）、对缓冲及其派生纹理/视图全链路 fail-closed 拒绝写操作，并确保底层只读文件/资产映射在 GPU 使用生命周期内无外部可写别名与脏缓存写入；满足前提后可从 WS 40 槽 manifest 中移除 ~180 个只读资产 BO，大幅降低 `trunc`、`e1 fb` 与 `publish` 耗时。
- **`BO_ALLOC=5,948` 剩余热点**：`<=64K` 已降 `985 → 22`；剩余主力为 **`<=1M: 92/48 MiB`** 瞬态小/中纹理与缓冲（`64 KiB .. 2 MiB`）。新增有界空闲复用池（上限 `16 MiB`，内存压力/故障时回收），目标 `BO_ALLOC < 1,500`、BO Live `< 250 MiB`。

### P0-4：冗余遗留清理 + `PERF-2` 持久 PM4 环形 Arena（详参 [NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md)）
- 裁剪 macOS 热路径上完全未读的 Stage-A `drm/msm` `bo_refs`/`relocs`/`fences` 建表与 `3× malloc+memcpy`；
- 落地 **`PERF-2` 持久相干 PM4 环形 Arena** 与 Draw Bundle FFI（注：Obj-C encoder 实例池化在 `nm04a` 审查中因 ARC 生命周期风险被否决，见 [NM04A_FINAL_AUDIT.md](NM04A_FINAL_AUDIT.md)）。
