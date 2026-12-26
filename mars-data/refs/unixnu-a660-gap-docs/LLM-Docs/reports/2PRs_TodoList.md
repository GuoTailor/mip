# 28 PR 本地整合验收与上游合并 TodoList

> **Language**: 简体中文 | [English](../en/reports/2PRs_TodoList.md)

> - **基线日期**：2026-12-02
> - **适用范围**：已完整合并到本地 `main` 的 28 个 PR（含 2 个已合入上游、12 个正式 Open PR、14 个 Draft PR）。
> - **用途**：按功能组逐项完成主机自检、实机测试与代码复核，再逐组确认是否合并到上游 `UniXNU/*`。
> - **硬件安全边界**：`sheng` 实机测试仅使用 RAM `fastboot boot` 与只读 TWRP `dd`，严禁刷写或擦写 UFS，严禁削弱 Seatbelt。
> - **复选框语义**：本清单中顶部「已通过的本地静态预检」仅表示本地 commit ancestry / 静态检查结果，不代表已合入上游或已通过逐组实机验收；各分组内主机验证、实机测试与上游合入状态分别独立勾选。

## 本地整合基线

| 仓库 | 本地分支 / 提交 | 已包含 PR |
| --- | --- | --- |
| `UniXNU/metal2vulkan` | detached `edfe6cad9` | `#1`（上游 `development` 已合入） |
| `UniXNU/AdrenoMetal` | `main@2e5843c` | `#79`（上游已合入）、`#73`、`#80`、`#81`、`#82`、`#83` + `0096` 上下文刷新 |
| `UniXNU/Ath12kWifi` | `main@c3b868e` | `#15` |
| `UniXNU/ShengHidInput` | `main@81b1b5b` | `#7` |
| `UniXNU/UniXNU-sheng` | `main@50ac105` | `#162`、`#163`、`#166`、`#167` + 子模块 pin 对齐 |
| `UniXNU/UniXNU` | `main@da28cb17` | `#320`、`#345`、`#339`、`#340`、`#341`、`#342`、`#343`、`#335`、`#336`、`#337`、`#338` + pin 对齐 |
| `UniXNU/LLM-Docs` | `main@548247d` | `#3`、`#4`、`#5`、`#6` |

已通过的本地静态预检：
- [x] 28/28 PR commit ancestry 验证（全部为对应仓库本地 `HEAD` 祖先，零冲突残留，工作区全部 clean）
- [x] `scripts/check-metal2vulkan-pin.py`：`PASS: 21 patches over upstream edfe6cad9d11`
- [x] `Ath12kWifi/tools/test-bank-profiles.py`（ASan/UBSan）通过
- [x] `components.toml`、`porting.toml`、`scripts/data/gpu-metal-vulkan-inputs.json` 语法与本地 HEAD 一致性通过

---

## 一、已合入上游（仅回归核对，无需再合）

- [x] **[metal2vulkan #1](https://github.com/UniXNU/metal2vulkan/pull/1)**：Pipeline Cache 共享与参数布局查询（已合入 `development@edfe6cad9`）
- [x] **[AdrenoMetal #79](https://github.com/UniXNU/AdrenoMetal/pull/79)**：Phigros 命令缓冲死锁修复（已合入 `main@1b96b83c`）
  - [ ] 实机补测：Phigros 及 macOS 桌面高并发命令缓冲调度无死锁/卡死回归

---

## 二、独立快合组（低耦合、可优先合入上游）

### 2.1 设备目录 evidence 缺失修复
- **PR**：[UniXNU #320](https://github.com/UniXNU/UniXNU/pull/320)（Open）
- **主机验证**：
  - [ ] `python3 -m py_compile scripts/porting-record.py`
  - [ ] `python3 scripts/sync-devices.py --render`（确认缺失 `evidence` 的 `planned` 区域不再触发 `KeyError`）
- **合并结论**：[ ] 通过并合入上游

### 2.2 macOS CEF 16 KiB dyld 映像对齐（网易云音乐必需）
- **PR**：[UniXNU #345](https://github.com/UniXNU/UniXNU/pull/345)（Open）
- **说明**：`dyld-align16k=1` 默认关闭，仅在 26C5035r 校验通过的 dyld 调用点按 16 KiB 对齐，系统页大小保持 4 KiB。
- **构建与实机验证**：
  - [ ] 完整镜像构建时确认 `macos-dyld-16k-image-alignment.patch` 在锁定 XNU 基线上干净应用
  - [ ] 默认关闭（不传 `dyld-align16k=1`）：系统启动与常规应用无回归
  - [ ] 开启 `dyld-align16k=1`：`sysctl hw.pagesize kern.bootargs` 核对，打开网易云音乐，确认窗口正常显示、CEF Renderer 稳定存活且无新增崩溃报告
  - [ ] 附带验证音频播放与登录流程是否正常
- **合并结论**：[ ] 通过并合入上游

### 2.3 Ath12k Wi-Fi 唤醒 bank-profile 保护
- **PR**：[Ath12kWifi #15](https://github.com/UniXNU/Ath12kWifi/pull/15)（Open）→ 配套文档 [UniXNU #343](https://github.com/UniXNU/UniXNU/pull/343)（Open）
- **依赖顺序**：先合 `Ath12kWifi #15` → 更新 `UniXNU-sheng` 子模块与 `UniXNU` `components.toml` → 合 `UniXNU #343`
- **主机与实机验证**：
  - [x] `Ath12kWifi/tools/test-bank-profiles.py`（ASan/UBSan）通过
  - [ ] 实机多次休眠/唤醒与开关 Wi-Fi（`en0` close/teardown），确认无 NULL 解引用 panic，唤醒后 DHCP 重连正常
- **合并结论**：[ ] 通过并按顺序合入上游

---

## 三、sheng 平台硬件特性组（按子模块 → 设备仓 → 主仓推进）

### 3.1 小米 120W MiPPS 快充
- **PR**：[UniXNU-sheng #166](https://github.com/UniXNU/UniXNU-sheng/pull/166)（Open）+ 配套文档 [UniXNU #341](https://github.com/UniXNU/UniXNU/pull/341)（Open）
- **主机验证**：
  - [ ] 运行 `UniXNU-sheng` `check-charger-auth-host.py`（PDO2 → HostRole → SVID 顺序、重试与诊断节流）与 `check-battery-host.py`
- **实机验证**：
  - [ ] 接入小米 120W 充电器，检查 `sysctl -n kern.unixnu_charger_diag`：确认 `svid=0x2717` 协商成功、双电荷泵开启、无持续 auth errors/timeouts
  - [ ] 拔插切换普通 PD / 小米 MiPPS 充电器，以及休眠唤醒后充电状态刷新正常
  - [ ] 确认未破坏电池电量/温度上报
- **合并结论**：[ ] 通过并合入上游

### 3.2 CPU 调频、Boost 与内存带宽投票
- **PR**：[UniXNU-sheng #167](https://github.com/UniXNU/UniXNU-sheng/pull/167)（Open，最新 `1fc51c9a`）+ 配套核心 [UniXNU #342](https://github.com/UniXNU/UniXNU/pull/342)（Open）
- **主机与代码复核**：
  - [ ] 重跑 `UniXNU-sheng` `scripts/check-cpufreq-snapshot-host.py` 与 `scripts/decode-cpufreq-lut.py`（针对最新 `1fc51c9a`，确认热快照锁、LMh 清中断位、共享 TCS BCM 完成确认无回归）
  - [ ] 复核 `scripts/build-sheng-source-storage.py` 对 `CpuFreqSnapshot.h` 哈希跟踪生效
- **实机验证**：
  - [ ] 检查 `sysctl -n kern.unixnu_cpufreq` 与 `kern.unixnu_cpufreq_lut`（ABI v2 解码正常，热快照新鲜度与 L3/BCM 状态输出正常）
  - [ ] 压测单核/多核负载：确认 `cpufreq-boost=1` 升频、温控/LMh 降频门禁、E 核频率下限与 MC0/SH0 内存带宽投票稳定，无看门狗复位或异常卡死
  - [ ] 验证休眠唤醒后频率与温控采样恢复正常
- **合并结论**：[ ] 通过并合入上游

### 3.3 原厂音频 / 杜比 DAP 扬声器处理与音量曲线
- **PR**：[UniXNU-sheng #162](https://github.com/UniXNU/UniXNU-sheng/pull/162)（Open）+ 配套文档 [UniXNU #339](https://github.com/UniXNU/UniXNU/pull/339)（Open）
- **主机验证**：
  - [ ] 运行 `UniXNU-sheng` 音频主机测试套件：`check-audio-{enhancement,client,command,stream,lifecycle,stock}-host.py`、`check-stock-{build,import}-host.py`
  - [ ] 验证未提供原厂音频包时默认空描述符保持旧播放路径可构建
- **实机验证**：
  - [ ] 扬声器连续播放与不同音量档位切换（macOS 16 档 `-51..0 dB`、0 档精确静音、低音量细调），确认无音量呼吸/抽吸（pumping）与破音
  - [ ] 音频播放期间打开/关闭诊断只读客户端，确认不会误停正在播放的音频流
  - [ ] 休眠唤醒后扬声器播放恢复正常
- **合并结论**：[ ] 通过并合入上游

### 3.4 小米焦点触控笔（M80p）全链路集成
- **PR**：[ShengHidInput #7](https://github.com/UniXNU/ShengHidInput/pull/7)（Open）→ [UniXNU-sheng #163](https://github.com/UniXNU/UniXNU-sheng/pull/163)（Open）→ [UniXNU #340](https://github.com/UniXNU/UniXNU/pull/340)（Open）
- **依赖顺序**：先合 `ShengHidInput #7` → 对齐 `UniXNU-sheng #163` 的 `drivers/ShengHidInput` gitlink 并合入 → 对齐 `UniXNU` `components.toml` 并合入 `UniXNU #340`
- **主机验证**：
  - [ ] 运行 `UniXNU-sheng`：`check-focus-pen-host.py`、`check-pen-addon-host.py`、`check-pen-port-host.py` 与 `package/tests/pen_pressure_cache.cpp`
  - [ ] 验证 `UniXNU` `scripts/build-boot-runtime.py` 集成焦点笔 addon 后的签名与可执行信任哈希
- **实机验证**：
  - [ ] 物理磁吸配对与重连，检查吸附状态胶囊显示与电池状态
  - [ ] 书写压感（13-bit）与连续拖动测试：确认无 WindowServer 拖动卡顿
  - [ ] 核对 `sysctl -n kern.unixnu_pen_ble_state` 与 `kern.unixnu_pen_motion`
  - [ ] 验证三键动作（含悬空按键快捷方式）及无触控笔连接时的常规触屏/蓝牙无回归
- **合并结论**：[ ] 通过并按顺序合入上游

---

## 四、m2v / iPadOS 与原神 Draft 系列（需补齐验收后再转正合入）

### 4.1 iPadOS Shader Cache 与 HDR 参数编码
- **PR**：[AdrenoMetal #73](https://github.com/UniXNU/AdrenoMetal/pull/73)（Draft）
- **前置依赖**：`metal2vulkan #1` 已合入 `development@edfe6cad9`；上游合入 `#73` 前需先在 `UniXNU` 升级 `scripts/data/gpu-metal-vulkan-inputs.json` translator pin 到含 `#1` 的提交（本地已完成对齐）。
- **构建与实机验证**：
  - [ ] macOS 27.3 `arm64e` 与 iPadOS 27 `arm64e` 双目标编译与签名通过
  - [ ] macOS 实机：桌面与常规 Metal 应用无回归（确认 `#if TARGET_OS_OSX` 下 stderr 重定向与 `#84` worker start 回调均正常）
  - [ ] iPadOS 实机（若测）：BackBoard 渲染正常、Shader Cache 共享与 ImageIO HDR 缩略图转换验收通过
- **合并结论**：[ ] 达到验收后转 Ready 并合入上游

### 4.2 原神第 1 组：正确性修复
- **PR**：[AdrenoMetal #80](https://github.com/UniXNU/AdrenoMetal/pull/80) → [UniXNU #335](https://github.com/UniXNU/UniXNU/pull/335) → [LLM-Docs #3](https://github.com/UniXNU/LLM-Docs/pull/3)（均 Draft）
- **构建与实机验证**：
  - [ ] 确认 `0090–0092` 补丁及 `scripts/test-adreno-separate-depth-stencil-cabi.py` 在 Apple 目标与主机回归均通过
  - [ ] 实机启动原神：确认无未提交命令缓冲导致的队列卡死、无黑色渲染背景、大世界渲染与基础交互正常
  - [ ] 确认桌面 / Chrome / 常规应用无渲染或性能回归
- **合并结论**：[ ] 通过后按 Metal → core（对齐 gitlink）→ Docs（解冲突）合入上游

### 4.3 原神第 2 组：分离深度/模板复制优化
- **PR**：[AdrenoMetal #81](https://github.com/UniXNU/AdrenoMetal/pull/81) → [UniXNU #336](https://github.com/UniXNU/UniXNU/pull/336) → [LLM-Docs #4](https://github.com/UniXNU/LLM-Docs/pull/4)（均 Draft）
- **前置依赖**：第 1 组合并完成后重定位
- **验证项**：
  - [ ] 运行 `scripts/test-adreno-depth-stencil-compare.py`（验证裁剪与同 CB 相邻 pass 保留）
  - [ ] 实机原神对照测试（默认关闭 native feedback 与开启对照）：确认画面无花屏/伪影，并记录帧时间对比
- **合并结论**：[ ] 通过后按顺序合入上游

### 4.4 原神第 3 组：可选共用深度/模板存储（opt-in）
- **PR**：[AdrenoMetal #82](https://github.com/UniXNU/AdrenoMetal/pull/82) → [UniXNU #337](https://github.com/UniXNU/UniXNU/pull/337) → [LLM-Docs #5](https://github.com/UniXNU/LLM-Docs/pull/5)（均 Draft）
- **前置依赖**：第 2 组合并完成后重定位
- **验证项**：
  - [ ] 运行 `scripts/test-adreno-shared-depth-stencil.py`
  - [ ] 默认关闭（不设 `m2v-ds-shared=1`）：确认行为与第 2 组一致
  - [ ] 开启 `m2v-ds-shared=1`（`NATIVE_METAL_DS_SHARED=1`）：实机记录共用存储命中率、画面正确性与帧时间，确认无内存/句柄泄漏
- **合并结论**：[ ] 通过后按顺序合入上游

### 4.5 原神第 4 组：原生分离深度/模板实验（opt-in，未启用 Mesa 补丁）
- **PR**：[AdrenoMetal #83](https://github.com/UniXNU/AdrenoMetal/pull/83) → [UniXNU #338](https://github.com/UniXNU/UniXNU/pull/338) → [LLM-Docs #6](https://github.com/UniXNU/LLM-Docs/pull/6)（均实验 Draft）
- **前置依赖**：第 3 组合并完成后重定位；注意本组合入后上游须同步刷新 `0096-consumer-worker-start.patch` 上下文（本地已完成）
- **验证项**：
  - [ ] 运行 `scripts/test-turnip-native-split-ds.py` 确认 fallback 契约通过且默认路径不自动执行 GPU probe
  - [ ] 确认 `patches/mesa/turnip-native-split-depth-stencil.patch` 仅暂存、未影响默认 Turnip 构建
  - [ ] 若评估转正实验路径：补齐 GPU 自检、实际 `private_begins` 调用率、逐位结果与 LRZ/GMEM/BO 完整门禁
- **合并结论**：[ ] 仅在门禁齐备后决定是否合入上游（或继续保持实验 Draft）

---

## 五、上游合并总顺序与注意事项

1. **优先合并独立低风险项**：`UniXNU #320` → `UniXNU #345` → `Ath12kWifi #15` + `UniXNU #343`
2. **合并 sheng 平台特性（先驱动子模块、再设备仓、再主仓）**：
   - `UniXNU-sheng #166` + `UniXNU #341`（快充）
   - `UniXNU-sheng #167` + `UniXNU #342`（CPU 调频与内存带宽，合前补跑 `1fc51c9a` 主机单测）
   - `UniXNU-sheng #162` + `UniXNU #339`（原厂 DAP 音频）
   - `ShengHidInput #7` → `UniXNU-sheng #163` → `UniXNU #340`（焦点触控笔）
   - 合并后在 `UniXNU` 统一对齐 `components.toml` 中的 `Ath12kWifi` / `ShengHidInput` revision
3. **按顺序合并 GPU / 原神系列（需实机与 Apple 目标验收通过）**：
   - 先在 `UniXNU` 升级 `metal2vulkan` pin 至 `edfe6cad9` → 合 `AdrenoMetal #73`
   - 按 `1 → 2 → 3 → 4` 逐组推进：`AdrenoMetal (#80→#83)` → `UniXNU (#335→#338)`（每组合并后对齐 `drivers/AdrenoMetal` gitlink 与 `components.toml`；合 `#83` 时同步刷新 `0096` 补丁上下文）→ `LLM-Docs (#3→#6)`（保留既有 `main` 记录并补齐英文对等页）
4. **核心代码二次审查门禁**：涉及内核、驱动、GPU/运行时改动在合入上游前均须完成独立二次代码审查与实机回归记录回填。
