# Uke Genshin Impact Fixes and Optimizations Upstream Review

> **Language**: [简体中文](../../m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md) | English

> [!WARNING]
> **Deprecated / Legacy Reference (Not Recommended for New Ports)**: The `m2v` (`metal2vulkan` + Turnip + `AdrenoMetal`) GPU stack is deprecated and archived for historical reference only. Use mainline **`NativeMetal`** ([../native-metal/README.md](../native-metal/README.md)) for all new ports and active development.

| Dimension | Status |
| --- | --- |
| Platform | Xiaomi Pad 7 / SM7675 / Adreno 732, iPadOS 27.0.1 24A446 |
| Upstream Code Baseline | `UniXNU/AdrenoMetal` `a4f768f65f08cd7c1b1e33588a1d600774641049`; `UniXNU/UniXNU` `47657585ad2b357de7d544e7bd94057d0cef6c13` |
| Publication Status | All 4 groups published as `Draft` and cross-linked (see table below); ordered by `1 -> 2 -> 3 -> 4` dependencies, unmerged |
| Existing PR | [AdrenoMetal #79](https://github.com/UniXNU/AdrenoMetal/pull/79) independently addresses command-buffer public-monitor deadlocks and is not duplicated here |
| Evidence Convention | Host port regressions, integrated builds, and user device feedback are reported separately; native private-interface live call counts and bit-exact readbacks have not yet been captured |

## 1. Playability Fixes

| Item | Result |
| --- | --- |
| Root Cause & Behavior | Release FIFO reservations when discarding `Enqueued` command buffers; preserve Metal metadata for compressed sampled assets without requesting unsupported attachment usages; back split D32/S8 with combined scratch and snapshot reads per aspect |
| Commits | 3 `AdrenoMetal` commits paired with 2 `UniXNU` build/regression commits; pinned to `m2v` `development` `87a869f7` replaying existing patches `0001`–`0014` and `0090`–`0092` |
| Host Port | Clean upstream baseline on Linux `llvmpipe` + Khronos validation layers: 31 tests passed; 16 rounds of C-API bind/early-release/submit completion passed; 128-cycle uncommitted-reservation regression and follower advancement passed; validation watch passed |
| Hardware Basis | User confirmed overworld gameplay works on the Uke integrated fix build `a6523bc6d82e`; because that integrated build also carries iPadOS, video, and prior fixes, the upstream review branch must complete Apple-target qualification independently |
| Code Scope | Excludes temporary queue sampling, automatic GPU self-tests, default-on performance toggles, and native private ABIs |
| Follow-Up Gates | Apple-target compilation/signing and on-device regression on the exact upstream branch; align Metal final commit before `core` merge |

| Local Code HEAD | `UniXNU/AdrenoMetal` `e8a869150edf7c35b4687a9e39824a4491702d8a`; `UniXNU/UniXNU` `99fbf92748949e84c85b3ae21db360e67736d980` |

## 2. Copy Optimization and Native Feedback Control

Action/region clipping and adjacent passes within the same command buffer remain in an isolated commit. Other encoders, events, and pre-commit materialization match exact view identity; native feedback defaults to off. Fixed C-API workload reductions (`32 -> 22 -> 6` copies, `81,920 -> 59,392 -> 18,432 B`) were measured on the integrated host harness; on-device testing only has subjective user A/B feedback ("slightly smoother") without frame-time capture. On the clean upstream port, 32 regression tests pass with native feedback enabled; Apple-target qualification remains pending.

Local code HEAD: `UniXNU/AdrenoMetal` `378d1136a18179fc6e0849b4d25ee6a673ffc878`; `UniXNU/UniXNU` `41c611c384d28b87b1d6befb052f43339f92bb3b`. Cross-repo PRs are published and linked in the summary table below.

## 3. First-Use Shared Storage Candidate

The upstream draft keeps shared D32S8 storage opt-in via `m2v-ds-shared=1` or explicit value flags. Descriptors are fully validated up front, storage identity locks on first GPU/view/argument access, and public views retain parent descriptor grants. Integrated host 16-pass / 4-submit comparison: 28 copies for split attachments vs. 0 copies for both shared and normal combined attachments, bit-exact. On hardware, user testing of build C vs. B showed no noticeable subjective difference and hit rate / frame times were not measured. Clean upstream port passes 34 tests with opt-in enabled; not promoted to default.

Local code HEAD: `UniXNU/AdrenoMetal` `3075b87810b24c595dbed4a49ee40266f1d2ba53`; `UniXNU/UniXNU` `ccbf929299a425281a72234786c87539bab7c9d9`. Cross-repo PRs are published and linked in the summary table below.

## 4. Native Split-DS Interface Experimental Draft

Turnip private `query` / `begin` v1 targets independent optimal-tiled D32/S8, single-sample 2D textures with matching dimensions and single mip/layer, without resolves or advanced flags; `m2v` tracks layout/manifest/retirement for both images separately. Depth LRZ/UBWC and stencil FDL follow their respective origins, and private pairs do not participate in pass fusion yet. This cross-repo ABI requires companion Mesa patches while keeping standard Vulkan contracts unchanged.

The local upstream draft stays opt-in and removes automatic GPU probing during normal device creation (`split_ds::probe` runs only when explicitly invoked). Integrated build D received subjective user feedback as slightly smoother, but readable `private_begins` counters and bit-exact readbacks were not captured, and full-scene fallback coverage was not measured. The clean upstream port passes 35 fallback regressions. Host entry-contract checks and integrated `arm64e` signing do not substitute for native GPU bit-exact qualification. The Mesa patch applies cleanly via three-way merge against the recorded upstream sequence, but the upstream stack still requires build, LRZ/GMEM/BO, and on-device gates, so the companion `core` draft does not add this patch to the default compiler list yet.

This native experimental draft is for design feedback only and does not enter production defaults until the gates above are met.

Local code HEAD: `UniXNU/AdrenoMetal` `324f6e172721523b803d75d0d76a33b592441a01`; `UniXNU/UniXNU` `0f8cf85ccc4ceec4c562803bb772d1233e8b8c9a`. Cross-repo PRs are published and linked in the summary table below.

## Published Review Series

| Group | Scope | AdrenoMetal | UniXNU | LLM-Docs |
| --- | --- | --- | --- | --- |
| 1 | Correctness fixes | [#80](https://github.com/UniXNU/AdrenoMetal/pull/80) | [#335](https://github.com/UniXNU/UniXNU/pull/335) | [#3](https://github.com/UniXNU/LLM-Docs/pull/3) |
| 2 | Copy optimization | [#81](https://github.com/UniXNU/AdrenoMetal/pull/81) | [#336](https://github.com/UniXNU/UniXNU/pull/336) | [#4](https://github.com/UniXNU/LLM-Docs/pull/4) |
| 3 | Opt-in shared storage | [#82](https://github.com/UniXNU/AdrenoMetal/pull/82) | [#337](https://github.com/UniXNU/UniXNU/pull/337) | [#5](https://github.com/UniXNU/LLM-Docs/pull/5) |
| 4 | Native split-DS experiment | [#83](https://github.com/UniXNU/AdrenoMetal/pull/83) | [#338](https://github.com/UniXNU/UniXNU/pull/338) | [#6](https://github.com/UniXNU/LLM-Docs/pull/6) |

All PRs remain `Draft` (currently at Group 4). Later groups must merge their dependencies first and align final gitlinks; Apple-target CI and native GPU qualification follow the gates defined above.
