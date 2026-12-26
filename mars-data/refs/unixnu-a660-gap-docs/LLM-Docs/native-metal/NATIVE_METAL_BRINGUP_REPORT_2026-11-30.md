# NativeMetal (`NativeAdrenoMetalV2`) `bot-debug` 点亮与 `nm01–nm04a` 120 Hz 优化报告

> **Language**: 简体中文 | [English](../en/native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)

本报告归档 `sheng`（Xiaomi Pad 6S Pro，SM8550-AB，Adreno 740 `chip_id=0x43050a01`，`3048×2032 @ 120 Hz`，macOS 27.3 `26C5035r`）平台将 `bot-debug` 切换至独立原生 `NativeAdrenoMetalV2.bundle`（零 `metal2vulkan-runtime`、零 Vulkan/Turnip 运行时、零 `libLLVM`、零静默回退）后，`nm01` 至 `nm04a` 四个实机迭代里程碑的架构进展、代码审查闭环、实机指标对标及本地 DEBUG CDC 视频录制工具说明。对标基线见 [M2V_REFERENCE_BASELINE.md](M2V_REFERENCE_BASELINE.md)，打包与沙盒契约见 [MACOS_METAL_BUNDLE_CONTRACT.md](MACOS_METAL_BUNDLE_CONTRACT.md)。

## 1. 适用基线与验证范围

- **进度状态**：已完成 `nm01–nm04a` 实机迭代，PR `#1`–`#18` 已合入 `UniXNU/NativeMetal` `feat/a740-bringup`（`e27eb32`）并推送变基后的 `nm01–nm04a`（`9cc52ae`）及离线测试路径清理提交（`87877ed`）；`nm04b` 暂停作为后续增量路线
- **验证结果**：
  - **构建**：通过（`arm64e` `NativeAdrenoMetalV2.bundle` 0 警告，Rust PAC 重写 `586 blr, 94 br, 0 x30 left`，`codesign --verify --strict` 通过；`bot-debug` `boot-abl-compat.img` 打包与自检通过）
  - **单测**：通过（`verify_schemas.py` 4 份 schema / 34 个结构体 0 隐式填充；`pm4_a740_test` ASan/UBSan + `-Wall -Wextra -Werror` 通过；`verify_rust_cpp_e2e.py` 7 条管线 Mesa `cffdump` 通过；`cargo test --workspace` 82/82 通过；macOS x86_64 ASan/UBSan ObjC++ 宿主回归测试通过）
  - **实机**：通过（自动化 360 s `bot-debug` / `Obs5Bench` / `P1DISP01` 与 3K CDC 视觉核验通过；手工真实应用回归，包括 Chrome 158 TestUFO 120 Hz、Safari 27.3、Flutter/LocalSend、Krita、System Settings 14+ 图标，当前版本待人工复验）
- **证据类型**：`构建/单测` + `单轮实机`（`nm01`、`nm02`、`nm03`、`nm04a` 四轮同配置串联对比，全部仅采用 RAM `fastboot boot` 与只读 TWRP 日志回拉，零 UFS 写入）
- **平台与依赖固定点**：
  - `NativeMetal`（分支 `feat/a740-bringup`）：
    - 实机测试原提交：`nm04a` `846c4ae0906b6d231c616dd7b6409ef47c123917`（前序 `nm03` `43ed43b1e8d235524a7324b7a0409b1f8c85b55e`、`nm02` `120c6f9a336753b675b8fbfa8105961d07f63c82`、`nm01` `f617c5318f78e98179fad24ac0764aa89794723b`）
    - 合并 PR `#1`–`#18`（`e27eb323b04fa9c914827677c4e6a0851dbb6392`）后变基推送的同树等价提交（四对提交 Git tree 逐字节一致，未对变基后 SHA 重复跑实机）：`nm04a` `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b`、`nm03` `7d113aac1da78a7890c2fb50a9bca6e556772ddc`、`nm02` `0f46e9e972c50dccd3ed41559b4fc52b114494d9`、`nm01` `ac2b5e3abef3a2b41d63bbc7a299d4aead5bfa0c`；推送顶端的 `87877edc491c869bff5288178ee4d6609bce562b` 仅修改离线测试工具 `cffdump`/`RNN_PATH` 解析（已通过全部离线 Schema / Rust 82/82 / E2E+`cffdump` 验证）
  - `Mesa` 静态编译器库提交：`85fda3b36405bcaea8bffc64aa4f2651dc90770d`（仅静态链接 `libnir.a`、`libfreedreno_ir3.a` 等编译器库，无 Vulkan/Turnip 运行时）
  - 固件与内核依赖：UEFI `4e782bdc`、DarwinBoot `98f528d`、`Adreno740` `18384cb`、`GopFramebuffer` `96c1834`、`UniXNU` `47657585`
  - 关键 `boot-args`：`gpu-bundle-system=1`（`3D-0` 系统路径零 Seatbelt 放宽）、`gpu-dcvs-min=8`、`vsync=120 vsync-fixed=1`、`ca-triple-buffer=1 ca-free-wakeup=1`、`phase1-obs=1`、`autoreset=360`
  - 动态链接审计：`linked_dylibs` 仅包含 10 项苹果系统库/框架（`libobjc`、`libz`、`Foundation`、`Metal`、`IOSurface`、`IOGPU`、`IOKit`、`libc++`、`libSystem`、`CoreFoundation`），`m2v_runtime=false`、`turnip_runtime=false`、`native_v2_no_m2v_verified=true`

## 2. `nm01 → nm04a` 里程碑演进

| 里程碑 | 实测 SHA / 变基推送等价 SHA（`feat/a740-bringup`） | 核心改动 | 实机关键结论 |
| --- | --- | --- | --- |
| `nm01` | `f617c5318f78e98179fad24ac0764aa89794723b` / `ac2b5e3abef3a2b41d63bbc7a299d4aead5bfa0c` | `bot-debug` 首次接入独立 `NativeAdrenoMetalV2.bundle`（Method 19 SubmitManifest、R2-1 status page、M6.2–M6.5 内存回收、9 项 Mesa NIR 优化、Switch 风格编码器去重） | 360 s 零故障、零 Seatbelt 拒绝通过，3K 窗口已稳 `119+ fps`，确认 Wired/BO 内存远低于 `m2v` |
| `nm02` | `120c6f9a336753b675b8fbfa8105961d07f63c82` / `0f46e9e972c50dccd3ed41559b4fc52b114494d9` | GMEM 绘制体抽离为片内 IB2、过滤 coherent import-RO manifest、内联 commit 与基于 status page 的 0-trap IB BO 池 | 消除 `unbound=827`（归 `0`），大幅缩减 IB1 拷贝与同步提交开销 |
| `nm03` | `43ed43b1e8d235524a7324b7a0409b1f8c85b55e` / `7d113aac1da78a7890c2fb50a9bca6e556772ddc` | `OPT-NM1` GMEM+IB2 原生 `[[color(0..7)]]` Framebuffer Fetch（基于非 bindless `SB6_FS_TEX` 槽 0–7）、16 KiB `newBufferWithBytesNoCopy:` 根去重、256 KiB slab、基础限额与 16B IOSurface 支持 | `obs5_fetch_blend_heavy` P50 由 `4.62 ms` 降至 `2.51 ms`（快过 `m2v` 2×），暴露 `obs5_pass_fusion_matrix` 未对齐 GMEM preload 边界回归（`wrong=500`） |
| `nm04a` | `846c4ae0906b6d231c616dd7b6409ef47c123917` / `9cc52aebfe88761726d0b4e37b3d7eb4735fc74b` | 四大支柱合入：① 未对齐 GMEM 按 X/Y 轴 `force_load` 与 MSAA resolve 精确矩形 `CP_BLIT` + `emit_gmem_inter_pass_sync` + Pre-VSC FB-fetch 保护；② 预编译不可变 PSO `CP_SET_DRAW_STATE` group 0（205 dw，FNV-1a+`memcmp` 去重，原子 fault-epoch 门控，开关 `NM_DISABLE_SDS=1`）；③ 4 MiB 常驻一致 `Pm4RingArena`（开关 `NM_V2_DISABLE_PM4_RING=1`）、不可变只读 `newBufferWithBytesNoCopy:` 严格 fail-closed 防护、64 KiB–2 MiB 自有 BO 池（16 MiB / 24 BO 上限，零初始化与 UBWC4 `0xFF` 标志重置）；④ `NM_PM4_EMIT_FLAG_NO_RELOC_TABLES`、原子可回滚 `nm_v2_batch_commit_draw_bundle` 与栈上 `passTextures[18]` | `obs5_pass_fusion_matrix` 100% 修复（`wrong=0`）；`obs5_fetch_blend_heavy` 全分位稳 `2.47–2.50 ms`（P99 `2.35×` 快于 `m2v`）；`window_fullscreen_cycle` 与 `safari_drag_and_scroll` 超越 `m2v`；`trunc` 降 `-82%`、`e1 fb` 降 `-82.4%`、WS IB1 最大值降 `-46%` |

## 3. `nm04a` 实机对比数据（对标 `nm03` 与 `m2v` 基线）

### 3.1 自动化场景与像素正确性（`P1DISP01` / `Obs5Bench`，360 s）

| 场景 | `m2v` 参考基线 | `nm01` (`f617c53`) | `nm02` (`120c6f9`) | `nm03` (`43ed43b`) | **`nm04a` (`846c4ae`)** | `nm04a` 对比结论 |
| --- | --- | --- | --- | --- | --- | --- |
| `obs5_pass_fusion_matrix` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | FAIL (`wrong=500`) | **PASS (`wrong=0`, `max_abs_err=0.002`, `gmem=24/sys=0`, `fused=16`)** | 100% 修复 |
| `obs5_fetch_blend_heavy` (P50/P95/P99) | `5.424 / 5.800 / 5.890 ms` | `4.532 / 4.570 / 4.588 ms` | `4.618 / 4.656 / 4.670 ms` | `2.507 / 9.212 / 9.461 ms` | **`2.474 / 2.497 / 2.502 ms`** (`0` wrong, `gmem=16/sys=0`) | P99 快 `2.35×` |
| `obs5_pass_fusion_plain_1k` (P50) | `0.372 ms` (`0` wrong) | `0.252 ms` | `0.245 ms` | `0.264 ms` | **`0.249 ms`** (`0` wrong, `96` fused; `P95 6.07 ms`) | P50 领先 `-33%` |
| `obs5_blur_chain_offscreen` (P50/P95/P99) | `2.256–2.334 ms` | `2.357 / 2.381 / 2.396 ms` | `2.358 / 2.402 / 2.411 ms` | `2.349 / 2.391 / 2.404 ms` | **`2.373 / 2.410 / 2.429 ms`** (`0` wrong, `434` GMEM/UBWC) | 持平（`+0.04–0.12 ms`） |
| `obs5_fetch_blend_order` | `68,869–93,445` wrong | `6,662` wrong | `7,608` wrong | `9,181` wrong (`gmem=29`) | **`8,233` wrong** (`gmem=29/sys=0`, 26/29 PASS) | 优于 `m2v` 8–11× |
| `optc_*_sentinel` | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | PASS (`0` wrong) | **PASS (`0` wrong, `0/12,416` canary, `0` fault)** | 通过 |
| `obs5_blur_chain_3k_window` | `119.44–119.66 fps` (`m52`: `114.96`) | `P50 8.34 / P95 9.07 ms` | `P50 8.34 / P95 9.07 ms` | `119.37 fps` | **`119.36 fps`** (`0.0%` dup, `P50 8.32 / P95 9.03 / P99 9.07 ms`, `mono=True`) | 120 Hz 达标 |
| `obs5_blur_chain_3k_bordered` | `118.65–118.79 fps` (`m52`: `113.64`) | `P50 8.37 / P95 9.07 ms` | `P50 8.36 / P95 9.07 ms` | `117.04 fps` | **`117.15 fps`** (`0.3%` dup, `fw 2.74 ms`, `mono=True`) | 超越 `m52` |
| `window_fullscreen_cycle` | `20.93–21.29 fps` (`P95 124 ms`) | `P50 16.86 / P95 308 ms` | `P50 16.60 / P95 142 ms` | `8.86 fps` (`P95 352 ms`) | **`22.61 fps`** (`span 29.78`, `P50 16.61 / P95 64.2 ms`, `fw 5.30 ms`) | 超越 `m2v`（`+6%` FPS，`-48%` P95） |
| `liquid_glass_drag` | `3.08–6.77 fps` dist | `P50 25.04 / P95 52.9 ms` | `P50 33.31 / P95 96.3 ms` | `22.14 fps` (`fw 9.47 ms`) | **`35.98 fps`** (`117/137`, `14.6%` dup, `P50 25.0 / P95 43.7 ms`, `fw 6.03 ms`) | 达 `m2v` `5.3×` |
| `safari_drag_and_scroll` | `21.76 fps` (`m52`: `9.62`) | `P50 33.35 / P95 117 ms` | `P50 33.60 / P95 94.6 ms` | `15.27 fps` | **`28.70 fps`** (`203/249`, `18.5%` dup, `P50 33.3 / P95 58.4 ms`, `fb=0`) | 超越 `m2v` `+32%` |
| `safari_scroll_multiwindow` | `42.55 fps` (`m52`: `18.86`) | `P50 33.34 / P95 43.9 ms` | `P50 33.36 / P95 42.1 ms` | `26.84 fps` | **`29.14 fps`** (`102/104`, `1.9%` dup, `fw 1.48 ms`, `fb=0`) | 超越 `m52`，仍待 `nm04b` |
| `window_drag` (3× Finder) | `11.64–12.23 fps` (`P50 33.5–41.5`) | `P50 41.60 / P95 58.8 ms` | `P50 33.55 / P95 58.6 ms` | `12.14 fps` (`fw 8.44 ms`) | **`11.82 fps`** (`fw 5.10 ms` `-40%`, `0` slow jobs, `fb=0`) | 持平 `m2v` |
| `dock_minimize_cycle` | `17.08–21.69 fps` (`P95 100–163`) | `P50 33.74 / P95 711 ms` | `P50 49.62 / P95 465 ms` | `11.91 fps` (`P95 393 ms`) | **`13.53 fps`** (`+14%`, `P95 321 ms`, `fw 3.52 ms`, `fb=27`) | 逼近 `m2v`（`-3.5`） |
| `window_max_restore_tile` | `10.68–11.22 fps` (`P95 238–331`) | `P50 33.65 / P95 867 ms` | `P50 42.14 / P95 668 ms` | `8.53 fps` (`fw 8.41 ms`) | **`9.37 fps`** (`+10%`, `P95 355 ms`, `fw 5.91 ms` `-30%`, `fb=41`) | 逼近 `m2v`（`-1.3`） |

### 3.2 内核通道、SDS IB1、内存与稳定性

| 指标 | `m2v` 基线 | `nm03` (`43ed43b`) | **`nm04a` (`846c4ae`)** | 结论 |
| --- | --- | --- | --- | --- |
| `[obs3 ws]` `trunc` / 完整覆盖率 `comp` | `0` / `100%` | `1,262` / `88.3%` | **`228` (`-82%`) / `98.27%`** (`unbound=0`, `sskip=0`) | 显著改善 |
| `[mfb e1] fb`（Surface Fence 回退） | `1` | `539` | **`95` (`-82.4%`)**（`window_drag`/`cc`/`safari`/`obs5` 均为 `0`） | 显著改善 |
| `publish` 耗时 / `impw` 维护量 | `0.013–0.019 ms/sub` / `3.8 GiB` | `0.048 ms/sub` / `10.75 GiB` | **`0.040 ms/sub` / `9.26 GiB`** (`-17%`) | 持续改善 |
| WindowServer `[gpu slow]` IB1 大小（min/p50/max） | `45–48 KiB` | `5 / 233 / 733 KiB` | **`4 / 171 / 396 KiB`**（p50 `-27%`，max `-46%`） | SDS 生效 |
| `[gpu jobs] >8ms / >16ms / >33ms` | `285 / 19 / 12` | `1,934 / 111 / 17` | **`1,578 (-18%) / 90 (-19%) / 11 (-35%)`** | `>33ms` 优于 `m2v` |
| `Wired` 内存（起始 / 压测前 / 结束） | `1758 / 2179 / 2446 MiB` | `1249 / 1420 / 1575 MiB` | **`1207 / 1492 / 1617 MiB`**（swap `0 / 0`） | 低 `829 MiB` |
| BO 内存（Live / Peak / Idle） | `830 / 1584 / 31 MiB` | `172 / 375 / 2 MiB` | **`226 / 426 / 11 MiB`**（WS `153 / 311`） | 峰值低 `3.7×` |
| 直扫 `VIG0+VIG1` / `[mfb lag] bin0` | `100%` / `64.7–72.2%` | `100%` / `70.20%` | **`100%` (`10,058/10,058`, `ovl=0`) / `69.56%`** | 达标 |
| GPU Fault / Panic / OODMEM / Seatbelt 拒绝 | `0` | `0` | **`0` / `0` / `0` / `0`**（`BotDebugRunner PASS`，3/3 张 3K CDC 截图无瑕疵） | 稳定通过 |

> 注：`[gpu recovery]` 出现与前序各轮相同的内核空闲环假超时恢复记录（`fence=419`，`5 KiB`，`rptr==wptr==0xced`，`restarts=1`，`failed=0`），未引起 fault、画面异常或测试失败，归属内核侧空闲环监控特征而非 `nm04a` 回归。

## 4. `nm04a` 代码审查与关键正确性闭环

`nm04a` 合入前完成了独立代码与架构审查（详细终审与逐项门禁档案见 [reviews/NM04A_FINAL_AUDIT.md](reviews/NM04A_FINAL_AUDIT.md) 及 [reviews/](reviews/)），所有 6 项高优先级阻断与隐患均已关闭并通过 ASan/UBSan 回归测试：

1. **不可变只读缓冲与派生纹理严格 fail-closed**：`newBufferWithBytesNoCopy:` 映射为 GPU 只读（`_isGpuRo`）时，其派生的线性纹理与子视图同时继承 `_gpuReadOnly` 与 `_isImmutableGpuRo`；在 Render/Compute 绑定（含无反射 `!hasRefl` 管线）、Render/Compute `useResource:Write`、Render Pass Color/Resolve/Depth/Stencil 附件、`copyFromTexture:toTexture:`、`copyFromBuffer:toTexture:` 与 `generateMipmapsForTexture:` 全部返回 `NM_V2_ERR_INVALID_ARG`；`replaceRegion:` 对 `_isImmutableGpuRo` 安全空返避免 `PROT_READ` 触发 `SIGSEGV`，同时保留 `getBytes:` 只读回读能力。
2. **SDS 去重发布顺序**：`_uploadPsoDrawStateWords:` 两条路径均先释放锁执行 `nm_v2_resource_mark_cpu_written` 与 `memory_order_release` 栅栏，再在 epoch 未变且未关闭条件下写入 `_sdsDedup`，杜绝并发线程在缓存可见前命中并提交未刷新段。
3. **未对齐 MSAA Resolve 边缘像素保护**：`gmem_a740.cpp` 增加 `resolve_unaligned_spill` 检测，当 16×4 对齐后的 resolve 范围溢出 `render_width`/`render_height` 且 resolve 目标更大时强制走精确矩形 `CP_BLIT` resolve，避免 16×4 快速路径覆盖目标边缘像素。
4. **PSO SDS 故障纪元门控**：新增原子 `_smallBufEpochAtomic` 与 `pso->_sdsEpoch`，设备 fault 清理 slab 后递增纪元，旧 PSO 在绘制时自动跳过陈旧 SDS 并无缝回退到内联发射，不保留过期 BO。
5. **DrawBundle 原子事务回滚**：`ResourceLeaseSet` 新增零热路径分配的事务撤销日志，`CommandPlan::run_transactional` 包装 `nm_v2_batch_commit_draw_bundle`，中段报错时原子回滚 `ops` 与 `explicit_leases`。
6. **导入后只读属性二次校验**：在 `newBufferWithBytesNoCopy:` 导入后复核 `postVmMatches && postImmutableRo`，发现 VM 权限变化立即销毁 RO BO 并重导入为私有 RW BO。

## 5. 后续优化方向（`nm04b` 预留）

当前 15 项自动化场景中，仅余 3 项桌面交互场景略低于 `m2v` 峰值：`dock_minimize_cycle`（`13.53` vs `17.08 fps`）、`window_max_restore_tile`（`9.37` vs `10.68 fps`）、`safari_scroll_multiwindow`（`29.14` vs `42.55 fps`），以及 `control_center` `fw50`（`10.52` vs `5.75 ms`）与 `[gpu jobs] >8ms`（`1,578` 次，WS IB1 `171–396 KiB`）。对应后续增量计划：

- **`OPT-NM2`（A740 硬件 VSC 可见性流分箱）**：在多 tile GMEM 渲染前引入 VSC binning pass，剔除空 tile 重复提交与着色器执行，直接压缩 `>8ms` 长作业与动画帧时间。
- **自有 BO 池命中率与 `obs3 ws` `sskip`**：排查 `BO_ALLOC=5,817`（`<=1M` 中仍有未命中尺寸档位）与剩余 `trunc=228` / `e1 fb=95`，以及 `publish` `0.040 ms/sub`（`sskip=0`）的维护开销。
- **手工真实应用回归**：在后续合入验证阶段补齐 Chrome 158 TestUFO 120 Hz + 网页、Safari 27.3、Flutter/LocalSend、Krita 及 System Settings 14+ 图标的人工验收。

## 6. 外部主机 DEBUG CDC 录屏工具使用说明（`record.py`）

> 说明：`record.py` 为主机侧独立调试脚本（未纳入本 `UniXNU/LLM-Docs` 仓库），以下仅记录其协议复用方式与实测约束，供具备同款 DEBUG CDC 工具链的开发者参考。

为方便在不重新刷写或重编设备镜像的前提下通过 USB 串口连续记录 `sheng` 桌面交互画面，主机脚本 `record.py` 复用现有 DEBUG CDC `S`（`762×508` 预览）与 `F`（`3048×2032` 原生帧）抓帧协议（无需设备端改动）：

- **帧率与带宽边界**：由于 DEBUG CDC 逐帧回传未压缩 BGRX 数据，实际采样帧率受 USB 串口带宽与设备端帧搬运限制，仅适合低帧率功能/交互留档，**并非 120 Hz 完整逐帧采集**。脚本按帧记录单调时钟时间戳并以 CFR 节奏实时流式送入 `ffmpeg`（默认预览输出 `20 fps` 容器、`--full` 输出 `4 fps` 容器，可用 `--fps` 覆盖，按真实耗时重复帧以保持播放时长一致），输出 H.264 `yuv420p` `+faststart` `.mp4`（原子临时文件替换）。
- **设备发现**：与 `screenshot.py` 保持一致，自动识别 VID/PID `0x1209:0x316d`、协议标识 `sheng-debug-cdc` 的单个 CDC 设备，支持 `--port` 与 `--usb-location`。
- **优雅收尾与容错**：支持 `--duration <秒>` 定时录制及 `Ctrl-C`（`SIGINT`/`SIGTERM`）优雅写完 `moov` 原子后退出（`ffmpeg` 置于独立会话防止中断损坏文件）；自动丢弃偶发校验失败或超时帧并继续录制，同时在 `stderr` 实时输出帧数、丢帧、平均帧率与吞吐统计。

运行前需确保主机已安装 `ffmpeg`（`/usr/bin/ffmpeg`）与 `pyserial`，并在脚本所在目录执行：

```bash
# 默认 762x508 预览模式，录制 15 秒
./record.py demo.mp4 --duration 15

# 持续录制直至按 Ctrl-C 优雅结束
./record.py interactive.mp4

# 原生 3048x2032 清晰度模式
./record.py native_3k.mp4 --full --duration 20
```
