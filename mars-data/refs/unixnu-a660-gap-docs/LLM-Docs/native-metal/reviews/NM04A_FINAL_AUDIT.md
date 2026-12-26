# NativeMetal (`NativeGPU`) `nm04a` 最终审计报告与战役阶段收官总结 (`846c4ae0`)

> **Language**: 简体中文 | [English](../../en/native-metal/reviews/NM04A_FINAL_AUDIT.md)
> **基线参照**：[M2V_REFERENCE_BASELINE.md](../M2V_REFERENCE_BASELINE.md)（`m2v` 最终冻结基线 `m52-final` 及各场景峰值）
> **实测版本**：`NativeMetal` `feat/a740-bringup @ 846c4ae0906b6d231c616dd7b6409ef47c123917`（`CDHash=07886dfb85dc3077511e1086253bd1219e7ace02`）
> **变基推送等价提交**：合并 PR `#1`–`#18`（`e27eb323`）后变基推送的同树等价提交为 `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b`（与 `846c4ae0` Git tree 0 字节差异，未重复实机），后续仅追加 1 笔离线测试工具路径清理提交 `87877edc491c869bff5288178ee4d6609bce562b`
> **实测条件**：单轮 360 s `bot-debug` 自动化回归（`sheng`，macOS 27.3 `26C5035r`，`180 slots`，`errors=0`，纯 RAM `fastboot boot`，CDC 截图时间点 `130s/335s/350s`）

---

## 1. 阶段结论（自动化单轮通过，遗留项已列明）

**结论：`nm04a`（`846c4ae0`）通过了本轮 360 s `bot-debug` 自动化纯度/安全/稳定性检查，并修复了 `obs5_pass_fusion_matrix` 回归；但仍存在 3 项明确未闭环边界：`obs5_fetch_blend_order` 仍有 `8,233` 错像素（26/29 子项通过）、3 项桌面交互场景低于 `m2v` 峰值、系统设置 14+ 图标及真实应用交互尚未人工复验。按既定阶段目标先冻结当前基线并推送，上述剩余项转入后续 `nm04b` / 人工验收。**

- **纯度与安全红线 100% 满足**：`backend_mode=native-v2`、`native_v2_no_m2v_verified=true`、`m2v_runtime=false`、`turnip_runtime=false`、`linked_dylibs` 仅包含 10 个 Apple 系统框架/动态库（零 `m2v`/Turnip/Vulkan/`libLLVM`）；`gpu-bundle-system=1`（`3D-0` 零 Seatbelt 放宽）；`UEFI #9` + `DarwinBoot #7` + `Adreno740@18384cb4` + `GopFramebuffer@96c18349`；纯 RAM `fastboot boot`（零 UFS 刷写）。
- **本轮 360 秒未观察到所列故障**：`BotDebugRunner PASS (0 failed checks)`，`0` GPU SMMU Fault、`0` Kernel Panic / SError、`0` `OODMEM`、`0` `nmv2-err`、`0` GPU/WebKit Seatbelt Deny、`0` `find` Deny、`0` 内存交换（`swap=0/0`）。
- **核心性能与正确性突破**：
  1. `obs5_pass_fusion_matrix` **100% 修复**（`nm03` `wrong=500` → **`wrong=0, max_abs_err=0.002, gmem=24/sys=0, fused=16`**）。
  2. `obs5_fetch_blend_heavy` **`2.474 / 2.497 / 2.502 ms`**（`0` 错像素，P99 达 `m2v` `5.890 ms` 的 **`2.35×` 加速**，并彻底消除 `nm03` 的 `9.21/9.46 ms` 长尾毛刺）。
  3. 桌面关键场景反超或持平 `m2v`：`window_fullscreen_cycle` **`22.61 fps`**（`+6%` FPS，P95 `-48%`）、`safari_drag_and_scroll` **`28.70 fps`**（`+32%` 峰值、`3×` `m52`）、`liquid_glass_drag` **`35.98 fps`**（**`5.3×`** `m2v`）、`window_drag` **`11.82 fps`**（`fw 5.10 ms` `-40%`、`0` slow jobs）。
  4. A740 `CP_SET_DRAW_STATE` + 不可变 RO 导入 + `PERF-2` 4 MiB PM4 Ring 在真机全面生效：WS IB1 大小 **`5/233/733 KiB → 4/171/396 KiB`（最大 `-46%`）**；`[obs3 ws]` `trunc` **`1,262 → 228（-82%）`**（`complete` 升至 **`98.27%`**）；`[mfb e1] fb` **`539 → 95（-82.4%）`**；Wired 内存 **`1,207/1,492/1,617 MiB`**（较 `m2v` 低 **~700–830 MiB**），BO 峰值 **`426 MiB`**（较 `m2v` `1,584 MiB` 低 **`3.7×`**）。

---

## 2. `nm01` → `nm04a` 全程里程碑对比（vs `m2v` 基线）

### 2.1 自动化场景与 `Obs5Bench` 正确性/帧率

| 场景 / 指标 | `m2v` 基线（峰值 / `m52`） | `nm02` (`120c6f9`) | `nm03` (`43ed43b1`) | **`nm04a` (`846c4ae0`)** | 相对 `m2v` 判定 |
| --- | --- | --- | --- | --- | --- |
| `obs5_pass_fusion_matrix` | PASS (`0` wrong) | PASS (`0` wrong) | FAIL (`wrong=500`) | **PASS (`wrong=0`, `err=0.002`, `gmem=24/sys=0`, `fused=16`)** | **100% 修复** |
| `obs5_fetch_blend_heavy` (P50/P95/P99) | `5.424 / 5.800 / 5.890 ms` | `4.618 ms` (SYS) | `2.507 / 9.212 / 9.461 ms` | **`2.474 / 2.497 / 2.502 ms`** (`0` wrong, `gmem=16/sys=0`) | **大幅反超 (`2.35×` P99)** |
| `obs5_pass_fusion_plain_1k` (P50) | `0.372 ms` (`0` wrong) | `0.260 ms` | `0.264 ms` | **`0.249 ms`** (`0` wrong, `96` fused) | **反超 `-33%`** |
| `obs5_blur_chain_offscreen` (P50/P95/P99) | `2.256–2.334 ms` | `2.340 ms` | `2.349 ms` | **`2.373 / 2.410 / 2.429 ms`** (`0` wrong, `434` GMEM/UBWC) | 持平 (`+0.04 ms`) |
| `obs5_fetch_blend_order` | `68,869–93,445` wrong | `10,160` wrong | `9,181` wrong (`gmem=29`) | **`8,233` wrong** (`gmem=29/sys=0`, `26/29 PASS`) | **优于 `m2v` `8–11×`** |
| `optc_*_sentinel` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | **PASS (`0` wrong, `0/12,416` canary, `0` fault)** | **PASS** |
| `obs5_blur_chain_3k_window` | `119.44–119.66` (`m52`: `114.96`) | `119.37 fps` | `119.37 fps` | **`119.36 fps`** (`0.0%` dup, `P50 8.32/P99 9.07 ms`, `mono=True`) | **120 Hz PASS** |
| `obs5_blur_chain_3k_bordered` | `118.65–118.79` (`m52`: `113.64`) | `117.11 fps` | `117.04 fps` | **`117.15 fps`** (`0.3%` dup, `fw 2.74 ms`, `mono=True`) | 超越 `m52` |
| `window_fullscreen_cycle` | `20.93–21.29` (`P95 124 ms`) | `19.46 fps` | `8.86 fps` | **`22.61 fps`** (`P50 16.61 / P95 64.2 ms`, `fw 5.30 ms`) | **反超 (`+6%` FPS, `-48%` P95)** |
| `liquid_glass_drag` | `3.08–6.77` dist | `15.10 fps` | `22.14 fps` (`fw 9.47 ms`) | **`35.98 fps`** (`P50 25.0 / P95 43.7 ms`, `fw 6.03 ms`) | **反超 `5.3×`** |
| `safari_drag_and_scroll` | `21.76` (`m52`: `9.62`) | `16.43 fps` | `15.27 fps` | **`28.70 fps`** (`P50 33.3 / P95 58.4 ms`, `fb=0`) | **反超 `+32%` (`3×` `m52`)** |
| `safari_scroll_multiwindow` | `42.55` (`m52`: `18.86`) | `22.50 fps` | `26.84 fps` | **`29.14 fps`** (`1.9%` dup, `fw 1.48 ms`, `fb=0`) | 超越 `m52` (`+55%`)，低于峰值 |
| `window_drag` (3× Finder) | `11.64–12.23` (`P50 33.5–41.5`) | `12.01 fps` | `12.14 fps` (`fw 8.44 ms`) | **`11.82 fps`** (`fw 5.10 ms` `-40%`, **`0` slow jobs**, `fb=0`) | **持平 `m2v`** |
| `dock_minimize_cycle` | `17.08–21.69` | `12.25 fps` | `11.91 fps` | **`13.53 fps`** (`+14%`, `P95 321 ms`, `fw 3.52 ms`, `fb=27`) | 持续收窄（待未来 VSC） |
| `window_max_restore_tile` | `10.68–11.22` | `9.24 fps` | `8.53 fps` (`fw 8.41 ms`) | **`9.37 fps`** (`+10%`, `fw 5.91 ms` `-30%`, `fb=41`) | 接近 `m2v`（待未来 VSC） |

### 2.2 内核通道、SDS IB1、Manifest、BO 与内存遥测

| 指标 | `m2v` 基线 | `nm02` | `nm03` | **`nm04a` (`846c4ae0`)** | 演进总结 |
| --- | --- | --- | --- | --- | --- |
| `[obs3 ws]` `trunc` / `complete` | `0` / `100%` | `2,177` / `80.8%` | `1,262` / `88.3%` | **`228` (`-82%`) / `98.27%`** (`unbound=0`) | 不可变 RO + 16K 根去重立功 |
| `[mfb e1] fb`（surface-fence 回退） | `1` | `1,185` | `539` | **`95` (`-82.4%`)**（`drag/cc/safari/obs5` 全为 `0`） | 大幅下降 |
| `publish` ms/sub / `impw` maint | `0.013–0.019` / `3.8 GiB` | `0.056` / `12.1 GiB` | `0.048` / `10.75 GiB` | **`0.040 ms/sub` / `9.26 GiB`** (`-17%`) | 持续改善 |
| WS `[gpu slow]` IB1 KiB (`min/p50/max`) | `45–48 KiB` | `5 / 238 / 740 KiB` | `5 / 233 / 733 KiB` | **`4 / 171 / 396 KiB`**（`p50 -27%`, **`max -46%`**） | `CP_SET_DRAW_STATE` 实测生效 |
| `[gpu jobs] >8ms` / `>16ms` / `>33ms` | `285 / 19 / 12` | `1,816 / 98 / 15` | `1,934 / 111 / 17` | **`1,578 (-18%) / 90 (-19%) / 11 (-35%)`** | 明显回落 |
| `BO_ALLOC` / `<=64K` BO 数 | `975` / `324` | `6,340` / `985` | `5,948` / `22` | **`5,817` / `21`**（`<=1M: 229/80 MiB`） | `<=64K` 维持 `-97.9%` |
| `VIG0+VIG1` 零拷贝 / `[mfb lag] bin0` | `100%` / `64.7–72.2%` | `100%` / `69.8%` | `100%` / `70.20%` | **`100%` (`10,058/10,058`, `ovl=0`) / `69.56%`** | **PASS** |
| `GetStatus` 陷阱次数 | `28–34` | `35` | `33` | **`43` (`12 µs` 总耗时)** | 保持 0-trap 状态页命中 |
| `Wired` (`start/pre/tear`) | `1,758 / 2,179 / 2,446 MiB` | `1,254 / 1,440 / 1,590` | `1,249 / 1,420 / 1,575` | **`1,207 / 1,492 / 1,617 MiB`** (`0/0` swap) | **远低于 `m2v` (-700~830 MiB)** |
| `BO` (`Live / Peak / Idle`) | `830 / 1,584 / 31 MiB` | `215 / 421 / 3` | `172 / 375 / 2` | **`226 / 426 / 11 MiB`** (`WS 153/311`) | **远低于 `m2v` (`3.7×` 更省)** |

> **关于 `fence=419` 抢占恢复的独立核查**：`slots.txt` 中 `[gpu stall] fence=419` 记录 `rptr == wptr == 0xced`、`restarts=1, failed=0, guilty=0, faults ended 0`，属于与 `m50 (fence=1089)`、`nm02 (fence=9065)`、`nm03 (fence=236)` 完全一致的已知 `Adreno740@18384cb4` 内核空闲 Ring 抢占切换超时特征，**非 `nm04a` 用户态缺陷**。

---

## 3. CDC `3048×2032` 单轮视觉检查

人工检视本轮 3 张原始 `3048×2032` CDC 截图：

1. **`t=130s` 桌面帧**：顶部菜单栏（`Finder` / 状态图标 / 居中刘海 / 时钟）、左侧日历/天气/照片圆角毛玻璃小组件、壁纸、`Data` 磁盘图标以及底部全部 18 个 Dock 图标均清晰，未见黑块、错位或色彩偏差。
2. **`t=335s` 动画帧**：捕捉到 **Chrome 窗口 Genie 最小化进入 Dock 的单帧画面**：新标签页、地址栏与按钮随贝塞尔曲面平滑收拢，底层毛玻璃小组件与壁纸合成未观察到撕裂或 UBWC 花屏（注：单帧截图仅反映该时刻视觉结果，不能单独作为 `CP_SET_DRAW_STATE` 与 PM4 Ring 全路径正确性的充分证明）。
3. **`t=350s` 桌面帧**：Chrome 激活态桌面（小组件毛玻璃变暗）+ 壁纸与 Dock，未见伪影。

> **说明**：自动化脚本在 `t=130s` 未自动打开系统设置窗口，因此 14+ 个系统设置 SF-symbol 图标的肉眼终验留待手动桌面验收（对应底层 `16 B` IOSurface 对齐修复 + `clear_stale_icon_caches` + 新 `gpu-build.json` 已合入 `nm03`/`nm04a` 并通过源码、单测与打包校验）。

---

## 4. 代码审查拦截与修复记录

在 `nm02`–`nm04a` 合入与打包前的内部代码审查记录中，共记录并修复了以下 **8 项高优先级问题与 7 项中低优先级加固**（均为合入前代码审查及静态核查记录，相关保护逻辑已在对应提交及单测中落地）：

- **`nm02` 审计与 `nm03` 架构蓝图**：确立 `OPT-NM1`（GMEM+IB2 `[[color(0)]]`）、`16 KiB` `NMV2NoCopyImportRoot` 根去重、`256 KiB` 小缓冲 Slab 与 16 B IOSurface 修复（对齐上游 `AdrenoMetal PR #74`）。
- **`nm03` 合入前审查（5 P0 + 4 P1/P2）**：拦截不支持的 GMEM FB-fetch 误落入、`NMV2NoCopyImportRoot` 兄弟 `_deallocator` UAF、回收 Slab `memset` 缺 `mark_cpu_written`、分层 SYSMEM FB-fetch 静默丢层及 `nm_v2_fill_base_limits` 空指针减法 UB。
- **`nm04a` 方案前置审查与 Diff 审查（3 P0 + 3 P1 + SDS 寄存器静态核对）**：
  - 前置审查否决了 `NMV2RenderCommandEncoder` ObjC 对象在 `endEncoding` 回收（避免调用方在 ARC 下继续持有已结束 encoder 引发悬空/别名 UAF）、确认 `setBytes:` 已走 `NMV2DataArena` 避免重复改造、确立 A740 `CP_SET_DRAW_STATE` 延迟执行寄存器归属与 `DISABLE_ALL_GROUPS` 边界规则。
  - Diff 审查拦截并修复：P0-1（`_isGpuRo` 在无反射或 `useResource:Write` 时静默降级为 Read，升级为全链路包括 buffer 派生 texture/view 的 fail-closed）、P0-2（SDS 条目先插入 `_sdsDedup` 后执行 `mark_cpu_written` 的并发可见性竞态）、P0-3（非对齐 MSAA resolve 目标边缘未保护，改走精确矩形 `CP_BLIT`）、P1-4（故障恢复后旧 PSO SDS 按原子 epoch 回退）、P1-5（`CommandPlan::run_transactional` 事务化回滚 Draw Bundle）、P1-6（导入后二次 `postImmutableRo` 校验）。
  - 对 `cpp/pm4-a740/src/*.cpp` 中不可变 SDS 列表与 bind 后动态内联写寄存器的静态交叉检查显示，当前纳入 SDS group 0 的 72 个寄存器在已审查路径中未与动态内联写入重叠。

---

## 5. 后续可选演进 Backlog（当前暂停）

若未来继续推进 `nm04b` 及极限优化，优先路线已沉淀在 [NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md)：

1. **`OPT-NM2` A740 硬件 VSC Visibility Stream Binning**（独立 A/B）：针对最后 3 个略低于 `m2v` 峰值的桌面场景（`dock_minimize_cycle` `13.53` vs `17.08`、`window_max_restore_tile` `9.37` vs `10.68`、`safari_scroll_multiwindow` `29.14` vs `42.55`）与 `[gpu jobs] >8ms` (`1,578`)。
2. **剩余 `trunc=228` / `obs3 ws` `sskip=0` 与 `<=1M` BO 池容量调优**：进一步把 `publish` 从 `0.040 ms/sub` 压至 `<0.02 ms/sub`、`BO_ALLOC` 从 `5,817` 压至 `<1,500`。
3. **手动真机应用终验**：系统设置 14+ SF-symbol 图标、Chrome 158 TestUFO 120 Hz + Bing、Safari、Flutter LocalSend、Krita 5 及 `Macintosh` 动态壁纸。
