# Docs 目录索引

> **Language**: 简体中文 | [English](en/README.md)

本目录存放 `sheng` 平台图形、显示与虚拟内存栈的开发指南、架构路线、参数参考、测试报告、源码审计与评审记录。当前主线 GPU 架构已全面切换为 **`NativeMetal`**（原生 `Metal → Adreno 740`），搭配 **16 KiB CPU + 4 KiB GPU SMMU 混合页表**与 **SM8550 DPU 9.0** 显示管线。

> [!IMPORTANT]
> 向 `UniXNU` 提交 GPU 或显示栈相关 PR 时，未经 Agent 或人类开发者自行测试通过的 PR 一律保持 `Draft`、禁止转为 `Ready for Review`；且必须同步更新本仓库进度并在代码 PR 与 `LLM-Docs` PR 中互链。开工前与提 PR 前请先阅读 [CONTRIBUTING.md](CONTRIBUTING.md)（包含 PR `Draft` 门禁、开发前检索、文件职责、证据分级、负结果记录、脱敏与提交检查清单）。

## `native-metal/` (主线 GPU 架构：原生 `Metal → Adreno 740`)

- [native-metal/README.md](native-metal/README.md)：主线原生 `Metal → Adreno 740` 架构总览、Adreno 740 硬件实测基线与上限、16 KiB CPU + 4 KiB SMMU 混合页表概览、Rust + C++ PM4 分工、7 项工程契约、实施路线与 120 Hz 三档验收标准
- [native-metal/HYBRID_PAGE_TABLE_AND_DPU.md](native-metal/HYBRID_PAGE_TABLE_AND_DPU.md)：Snapdragon 16 KiB CPU 页表 + Adreno 4 KiB SMMU（`ArmSmmu4K`）混合页表架构、可选 4 KiB CPU 编译配置，以及 SM8550 DPU 9.0 多层合成、QSEED4、YUV/UBWC 4.0、GPU/DPU 双向同步与 120 Hz 节拍架构
- [native-metal/TODO_TRACKER.md](native-metal/TODO_TRACKER.md)：`NativeMetal` 主线当前进度、PR 合并状态、已确认负结果与实测报告入口
- [native-metal/SHENG_120FPS_ROADMAP.md](native-metal/SHENG_120FPS_ROADMAP.md)：`sheng` Minecraft 持续 `≥118 FPS`、原生 3K `≥90 FPS` 的剩余 15 项提案、16 KiB 页表与 DPU 9.0 协同收益、独立原型与验收条件
- [native-metal/MACOS_METAL_BUNDLE_CONTRACT.md](native-metal/MACOS_METAL_BUNDLE_CONTRACT.md)：macOS 27.3 `arm64e` 原生 Metal Bundle 发现与签名契约、私有 SPI 清单、内核 ABI、无 Vulkan 着色器编译链与 Rust PAC 符号重映射
- [native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md)：`NativeAdrenoMetalV2` `bot-debug` 点亮与 `nm01–nm04a` 120 Hz 优化报告、代码审查闭环及本地 CDC 视频录制工具用法
- [native-metal/M2V_REFERENCE_BASELINE.md](native-metal/M2V_REFERENCE_BASELINE.md)：历史 `m2v` 阶段实测性能、CPU 拆解、内存/BO、应用兼容性与 120 Hz 系统避坑参考基线（`NativeMetal` 回归对照用）

### `native-metal/reviews/` (阶段评审与优化规格)

- [native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md](native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md)：`NativeMetal` 极限 120 Hz 优化手册（按 ROI 排序的 Tier 1–3 优化项与回归门禁）
- [native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md](native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md)：`nm02` 实机审计与 `nm03` 优化蓝图
- [native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md](native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md)：`nm03` 实机审计与 `nm04` 计划
- [native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md)：`nm04` 冗余裁剪与极限优化规格
- [native-metal/reviews/NM04A_FINAL_AUDIT.md](native-metal/reviews/NM04A_FINAL_AUDIT.md)：`nm04a` 终审结论与自动化视觉核验记录

## `reports/` (实机验收与整合清单)

- [reports/SHENG_MC120_OPTIMIZATION_REPORT.md](reports/SHENG_MC120_OPTIMIZATION_REPORT.md)：`sheng` Minecraft R1–R12 本地实机优化报告（四仓本地提交、静态与 `5.6 m/s` 动态森林结果、3K 测试、负结果与安全边界；待合入上游）
- [reports/TestTodo.md](reports/TestTodo.md)：此前 `sheng` 8 GiB NativeGPU R1–R16 实机快照与总验收清单（启动内存回收、系统内存压降、ShaderCache 门禁、120 Hz/Chrome 液态玻璃与历史 Minecraft R11–R16）
- [reports/2PRs_TodoList.md](reports/2PRs_TodoList.md)：28 PR 本地整合验收与上游合并逐组核对清单（基线 2026-12-02）

## `m2v/` (已弃用 / 历史参考：不建议新移植采用)

> [!WARNING]
> **`m2v/`（`metal2vulkan` + Turnip + `AdrenoMetal`）已弃用，仅作为历史参考归档，不建议新移植采用。** 所有新平台与持续开发请基于主线 **`NativeMetal`**（[native-metal/README.md](native-metal/README.md)）。其中 [m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md) 仍保留当前共享内核启动参数与 `NativeMetal` 环境变量的查阅入口。

- [m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md)：上游与本地集成版本的图形、显示、CPU/GPU 调频温控及调度启动参数、默认值、回退方式与 `NativeMetal` 进程环境变量参考
- [m2v/GPU_DEVELOPMENT_GUIDE.md](m2v/GPU_DEVELOPMENT_GUIDE.md)：历史 `m2v` 链路性能分析、8 GiB 内存治理、二次源码审查重点、跨平台构建验证、多仓合并顺序与常见故障定位指南
- [m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](m2v/GPU_ARCHITECTURE_AND_ROADMAP.md)：历史 P0–P3 与阶段二优化路线、门禁方法、C2 `CAMetalLayer` 三帧卡死根因、3 级直扫流水线、`3D-0` / `P0-B1` 与系统 120 Hz 解锁说明
- [m2v/NATIVE_HOTPATH_ROADMAP.md](m2v/NATIVE_HOTPATH_ROADMAP.md)：历史 `m2v` 链路渐进原生化路线（N0–N4，已被主线 `NativeMetal` 取代）
- [m2v/M2V_GPU_REPORT_2026-11-29.md](m2v/M2V_GPU_REPORT_2026-11-29.md)：历史 M1–M5.2 GPU 120 Hz 优化、M5–M8 专项修复、Post-`m52` 增量与 7 仓上游合并汇总报告
- [m2v/GPU_SOURCE_AUDIT_2026-11-29.md](m2v/GPU_SOURCE_AUDIT_2026-11-29.md)：历史 7 仓上游合并前源码审计记录与 Chrome 158 TestUFO 稀疏采样像素坐标验证
- [m2v/TODO_TRACKER.md](m2v/TODO_TRACKER.md)：历史 M1–M9、阶段四 N0–N4、内存回收与待实机验收项跟踪表
- [m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md](m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md)：历史 Uke 原神上游审查记录（独立正确性修复、复制优化及实验路径的依赖、验证与发布门禁）
