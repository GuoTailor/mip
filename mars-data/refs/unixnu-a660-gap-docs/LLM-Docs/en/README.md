# Docs Index

> **Language**: [简体中文](../README.md) | English

This repository stores development guides, architecture roadmaps, boot-arg references, verification reports, source audits, and milestone reviews for the `sheng` graphics, display, and virtual memory stack. The active mainline GPU architecture is **`NativeMetal`** (native `Metal → Adreno 740`), paired with the **16 KiB CPU + 4 KiB GPU SMMU hybrid page table** design and the **SM8550 DPU 9.0** display pipeline.

> [!IMPORTANT]
> Any PR to `UniXNU` touching the GPU or display stack must stay in `Draft` (never marked `Ready for Review`) until self-tested and passed by an Agent or human developer, and must update progress in this repository with cross-links between the code PR and the `LLM-Docs` PR. Read [CONTRIBUTING.md](CONTRIBUTING.md) before starting work or opening a PR (covers the PR `Draft` gate, pre-work search, file ownership, evidence separation, negative-result recording, sanitization, and pre-submission checks).

## `native-metal/` (Active Mainline GPU Architecture: Native `Metal → Adreno 740`)

- [native-metal/README.md](native-metal/README.md): Mainline native `Metal → Adreno 740` architecture overview, measured Adreno 740 hardware baselines and ceilings, 16 KiB CPU + 4 KiB SMMU hybrid page table summary, Rust + C++ PM4 split, 7 engineering contracts, roadmap, and 3-tier 120 Hz acceptance criteria
- [native-metal/HYBRID_PAGE_TABLE_AND_DPU.md](native-metal/HYBRID_PAGE_TABLE_AND_DPU.md): Snapdragon 16 KiB CPU + Adreno 4 KiB SMMU (`ArmSmmu4K`) hybrid page table architecture, optional 4 KiB CPU build profile, and SM8550 DPU 9.0 multi-layer composition, QSEED4, YUV/UBWC 4.0, bidirectional GPU/DPU sync, and 120 Hz pacing
- [native-metal/TODO_TRACKER.md](native-metal/TODO_TRACKER.md): Active `NativeMetal` progress, PR merge status, confirmed negative results, and verification report entry points
- [native-metal/SHENG_120FPS_ROADMAP.md](native-metal/SHENG_120FPS_ROADMAP.md): Remaining 15 proposals, 16 KiB page table and DPU 9.0 interactions, standalone prototype, and qualification gates for sustained `≥118 FPS` and native 3K `≥90 FPS` Minecraft on `sheng`
- [native-metal/MACOS_METAL_BUNDLE_CONTRACT.md](native-metal/MACOS_METAL_BUNDLE_CONTRACT.md): macOS 27.3 `arm64e` standalone Metal Bundle discovery and signing contract, private SPI list, kernel ABI, Vulkan-free shader compilation chain, and Rust PAC symbol remapping
- [native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md](native-metal/NATIVE_METAL_BRINGUP_REPORT_2026-11-30.md): `NativeAdrenoMetalV2` `bot-debug` bringup and `nm01–nm04a` 120 Hz optimization report, code-review closure, and local CDC video recording usage
- [native-metal/M2V_REFERENCE_BASELINE.md](native-metal/M2V_REFERENCE_BASELINE.md): Historical `m2v` measured performance, CPU breakdown, memory/BO footprint, app compatibility, and 120 Hz system pitfall baseline for `NativeMetal` regression comparison

### `native-metal/reviews/` (Milestone Reviews and Optimization Specs)

- [native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md](native-metal/reviews/LIMIT_OPTIMIZATION_PLAYBOOK.md): `NativeMetal` 120 Hz limit optimization playbook (ROI-prioritized Tier 1–3 backlog and regression gates)
- [native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md](native-metal/reviews/NM02_AUDIT_AND_NM03_BLUEPRINT.md): `nm02` hardware audit and `nm03` optimization blueprint
- [native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md](native-metal/reviews/NM03_AUDIT_AND_NM04_PLAN.md): `nm03` hardware audit and `nm04` plan
- [native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md](native-metal/reviews/NM04_PRUNING_AND_SWITCH_LIMIT_SPEC.md): `nm04` redundancy pruning and limit optimization spec
- [native-metal/reviews/NM04A_FINAL_AUDIT.md](native-metal/reviews/NM04A_FINAL_AUDIT.md): `nm04a` final audit and automated visual verification record

## `reports/` (On-Device Verification and Integration Checklists)

- [reports/SHENG_MC120_OPTIMIZATION_REPORT.md](reports/SHENG_MC120_OPTIMIZATION_REPORT.md): `sheng` Minecraft R1–R12 locally verified optimization report (four-repo commits, static and `5.6 m/s` dynamic forest measurements, 3K tests, negative results, and safety boundaries; pending upstream)
- [reports/TestTodo.md](reports/TestTodo.md): Earlier `sheng` 8 GiB NativeGPU R1–R16 on-device snapshot and acceptance checklist (boot memory reclamation, system memory reduction, ShaderCache gate, 120 Hz/Chrome liquid-glass, and historical Minecraft R11–R16)
- [reports/2PRs_TodoList.md](reports/2PRs_TodoList.md): Per-group verification and upstream merge checklist for the 28 locally integrated PRs (baseline 2026-12-02)

## `m2v/` (Deprecated / Legacy Reference: Not Recommended for New Ports)

> [!WARNING]
> **`m2v/` (`metal2vulkan` + Turnip + `AdrenoMetal`) is deprecated and archived for legacy reference only. Do not use it for new ports.** All active development and new bringups use the mainline **`NativeMetal`** architecture ([native-metal/README.md](native-metal/README.md)). [m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md) remains indexed here as a shared reference for kernel boot arguments and `NativeMetal` environment variables.

- [m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md): Upstream and locally integrated graphics, display, CPU/GPU DVFS/thermal, and scheduler boot-args, defaults, rollback behavior, and `NativeMetal` process environment variables
- [m2v/GPU_DEVELOPMENT_GUIDE.md](m2v/GPU_DEVELOPMENT_GUIDE.md): Legacy `m2v` performance analysis, 8 GiB memory governance, second-pass source review focus areas, cross-platform build checks, multi-repo merge order, and common troubleshooting
- [m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](m2v/GPU_ARCHITECTURE_AND_ROADMAP.md): Legacy P0–P3 and Phase 2 optimization roadmap, gating methodology, C2 `CAMetalLayer` 3-frame stall root cause, 3-stage direct-scanout pipeline, `3D-0` / `P0-B1`, and system-wide 120 Hz unlock
- [m2v/NATIVE_HOTPATH_ROADMAP.md](m2v/NATIVE_HOTPATH_ROADMAP.md): Legacy `m2v` incremental hot-path native migration roadmap (N0–N4, superseded by mainline `NativeMetal`)
- [m2v/M2V_GPU_REPORT_2026-11-29.md](m2v/M2V_GPU_REPORT_2026-11-29.md): Legacy consolidated report covering M1–M5.2 GPU 120 Hz optimization, M5–M8 targeted fixes, post-`m52` increments, and the 7-repo upstream merge
- [m2v/GPU_SOURCE_AUDIT_2026-11-29.md](m2v/GPU_SOURCE_AUDIT_2026-11-29.md): Legacy pre-merge source audit across 7 repositories and Chrome 158 TestUFO sparse-sampling pixel-coordinate proof
- [m2v/TODO_TRACKER.md](m2v/TODO_TRACKER.md): Legacy progress tracker for M1–M9, Phase 4 N0–N4 hot-path migration, boot memory reclamation, and pending hardware checks
- [m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md](m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md): Legacy Uke Genshin Impact upstream review: dependencies, verification, and publication gates for correctness fixes, copy optimization, and experimental split-DS paths
