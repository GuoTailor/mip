# GPU Progress Updates and LLM-Docs Maintenance Guidelines

> **Language**: [简体中文](../CONTRIBUTING.md) | English

These guidelines apply to the `UniXNU/LLM-Docs` repository and to all human developers and AI collaborators contributing GPU, display, or SMMU/page-table changes across the `UniXNU` organization. Covered repositories include, but are not limited to, mainline repositories `UniXNU/NativeMetal`, `UniXNU/Adreno740`, `UniXNU/ArmSmmu4K`, `UniXNU/GopFramebuffer`, `UniXNU/DarwinBoot`, `UniXNU/uefi-sheng`, `UniXNU/UniXNU-sheng`, `UniXNU/UniXNU`, and the deprecated legacy repository `UniXNU/AdrenoMetal`.

## 1. Pre-Work Search

Before writing code or opening a PR, search existing docs by symptom, component name, boot-arg, symbol, or exact error string:

- Active mainline `NativeMetal` architecture, progress, contracts, and local verification reports: [native-metal/README.md](native-metal/README.md), [native-metal/TODO_TRACKER.md](native-metal/TODO_TRACKER.md), [native-metal/MACOS_METAL_BUNDLE_CONTRACT.md](native-metal/MACOS_METAL_BUNDLE_CONTRACT.md), [reports/SHENG_MC120_OPTIMIZATION_REPORT.md](reports/SHENG_MC120_OPTIMIZATION_REPORT.md)
- 16 KiB CPU + 4 KiB GPU hybrid page table and SM8550 DPU 9.0 architecture: [native-metal/HYBRID_PAGE_TABLE_AND_DPU.md](native-metal/HYBRID_PAGE_TABLE_AND_DPU.md)
- Boot arguments, process environment variables, and rollback settings: [m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md)
- Legacy reference (deprecated `m2v/`, not recommended for new ports): [m2v/TODO_TRACKER.md](m2v/TODO_TRACKER.md), [m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](m2v/GPU_ARCHITECTURE_AND_ROADMAP.md), [m2v/GPU_DEVELOPMENT_GUIDE.md](m2v/GPU_DEVELOPMENT_GUIDE.md), [m2v/NATIVE_HOTPATH_ROADMAP.md](m2v/NATIVE_HOTPATH_ROADMAP.md)

When a related record is found, verify the applicable commit SHA, device model, OS build, and test conditions first. If the baseline has changed and requires re-testing or a different approach, explicitly document how the new record differs from prior conclusions.

## 2. `UniXNU` GPU PR and `LLM-Docs` Synchronization Rules

Whenever submitting a GPU or display-stack code PR to `UniXNU` (performance optimization, bug fix, feature, memory governance, boot-arg change, or cross-repo ABI update), follow the PR readiness gate and **update progress in `UniXNU/LLM-Docs` in lockstep** so subsequent contributors do not repeat failed attempts or duplicate work:

1. **Keep untested PRs in `Draft`; do not mark `Ready for Review`**: Any code or feature PR that has **not passed self-testing by an Agent or human developer** must be created and kept as `Draft`, and must not be created as a non-Draft PR or marked `Ready for Review`. Mark a PR `Ready for Review` only after completing scope-appropriate self-verification (build, relevant unit tests, and on-device testing when runtime/driver/hardware behavior is affected) and recording the executor, scope, and results truthfully in the PR description.
2. **Co-submit and cross-link**: Open or update the corresponding `LLM-Docs` PR alongside the GPU code PR. Link the `LLM-Docs` PR in the code PR description, and list all related code PR links in the `LLM-Docs` PR.
3. **Staged status updates**: Before the code PR merges, mark its status accurately as `In Progress`, `Pending Merge`, or `Blocked`. After the code PR merges, backfill the actual merge commit SHA, cross-repo status, final progress, and verification results in the `LLM-Docs` PR to close the loop.
4. **Record negative results and verification runs**: Work that yields significant negative results, blocker root causes, hardware/OS boundary confirmations, or on-device regression results must still be recorded in `LLM-Docs` even if no code is merged.
5. **Cross-repo PR template check**: Recommended checklist items to add to GPU-related `UniXNU` repository PR templates for reviewers to verify:
   - `- [ ] Self-tested and passed by an Agent or human developer for the affected scope (keep as Draft and do not mark Ready for Review until passing)`
   - `- [ ] Updated UniXNU/LLM-Docs progress and attached linked PR/commit URLs`

Typo fixes or single-repo non-behavioral tweaks do not require a new report; update the relevant entry if applicable.

## 3. File Ownership and Update Locations

Maintain a single source of truth: active mainline `NativeMetal` progress belongs in `native-metal/TODO_TRACKER.md` and `native-metal/README.md`; the 16 KiB CPU + 4 KiB SMMU hybrid page table and SM8550 DPU 9.0 design belongs in `native-metal/HYBRID_PAGE_TABLE_AND_DPU.md`; active boot-args and `NativeMetal` process environment variables belong in `m2v/GPU_BOOT_ARGS_REFERENCE.md`; deprecated `m2v/` documents are kept for legacy reference only and must not be used for new ports. Other pages should use relative links rather than duplicating parallel tables. Every Chinese document at the repository root or subdirectory has a mirrored English edition under `en/` at the same relative path; keep both languages and their top language-switch links in sync.

| File | Scope and Update Trigger |
| --- | --- |
| `README.md` (`en/README.md`) | Repository index and guideline entry; update whenever documents are added, renamed, or removed (zero orphan files) |
| `CONTRIBUTING.md` (`en/CONTRIBUTING.md`) | Progress-update rules, PR `Draft` gate, and documentation maintenance guidelines |
| `native-metal/README.md` | Mainline native `Metal → Adreno 740` architecture, hardware baseline, phased roadmap, and acceptance criteria |
| `native-metal/HYBRID_PAGE_TABLE_AND_DPU.md` | Snapdragon 16 KiB CPU + Adreno 4 KiB SMMU (`ArmSmmu4K`) hybrid page table architecture, optional 4 KiB CPU build profile, and SM8550 DPU 9.0 display pipeline |
| `native-metal/TODO_TRACKER.md` | Mainline native driver progress, PR merge log, confirmed negative results, and follow-up optimization items |
| `native-metal/MACOS_METAL_BUNDLE_CONTRACT.md` | Native Metal Bundle discovery, signing, SPI, kernel ABI, and compilation/linking contract |
| `native-metal/SHENG_120FPS_ROADMAP.md` | Remaining proposals, standalone prototype, and qualification gates for sustained `≥118 FPS` and native 3K `≥90 FPS` Minecraft on `sheng` |
| `native-metal/NATIVE_METAL_BRINGUP_REPORT_<YYYY-MM-DD>.md` | Point-in-time mainline native driver bringup and hardware performance report snapshot |
| `native-metal/M2V_REFERENCE_BASELINE.md` | Historical `m2v` metrics, memory/BO footprint, app compatibility, and 120 Hz system pitfall baseline for `NativeMetal` comparison |
| `native-metal/reviews/*.md` | `NativeMetal` milestone audits, pruning specs, and the 120 Hz limit optimization playbook |
| `reports/SHENG_MC120_OPTIMIZATION_REPORT.md` | `sheng` Minecraft R1–R12 locally verified optimization report, four-repo commits, per-round comparisons, and negative results (pending upstream) |
| `reports/TestTodo.md` | `sheng` 8 GiB NativeGPU R1–R16 on-device snapshot, optimization checklist, and measured acceptance results |
| `reports/2PRs_TodoList.md` | Per-group host check, hardware validation, and upstream merge checklist for the 28 locally integrated PRs |
| `m2v/GPU_BOOT_ARGS_REFERENCE.md` | Parse sites, upstream defaults, local defaults, valid ranges, and verified rollback settings for shared kernel boot-args and process environment variables; label unmerged entries clearly without overwriting upstream defaults |
| `m2v/TODO_TRACKER.md` (Deprecated) | Archived `m2v` milestone status, blockers, and historical verification items |
| `m2v/GPU_ARCHITECTURE_AND_ROADMAP.md` (Deprecated) | Archived `m2v` architecture design, stage gates, and disproven/deferred design boundaries |
| `m2v/NATIVE_HOTPATH_ROADMAP.md` (Deprecated) | Archived `m2v` incremental hot-path native migration (N0–N4) roadmap, superseded by `NativeMetal` |
| `m2v/GPU_DEVELOPMENT_GUIDE.md` (Deprecated) | Archived `m2v` profiling, build/unit-test workflows, recurring review defects, and troubleshooting tables |
| `m2v/M2V_GPU_REPORT_<YYYY-MM-DD>.md` (Deprecated) | Archived `m2v` milestone summary and on-device verification snapshot; preserve as a historical snapshot |
| `m2v/GPU_SOURCE_AUDIT_<YYYY-MM-DD>.md` (Deprecated) | Archived cross-repo source audit and boundary verification snapshot |
| `m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md` (Deprecated) | Archived dependencies, verification evidence, and release gates for the Uke Genshin Impact upstream review series |

## 4. Separate Progress Status from Verification Evidence

This structure applies to all new and updated progress entries; rewriting historical records solely for formatting is not required. Never use a single checkbox or status label to represent both "code merged" and "verified on real hardware."

| Dimension | Format |
| --- | --- |
| Progress status | `Todo`, `In Progress`, `Pending Merge`, `Blocked`, `Merged`, `Done` |
| Verification results | Itemize by actual scope (e.g., `Build`, `Unit Tests`, `Hardware`, each marked `Pass` / `Fail` / `Not Verified`) |
| Evidence type | `Design Inference`, `Source Review`, `Build/Unit Test`, `Single-Run Hardware`, `Interleaved A/B or Full Hardware Regression` |

Follow these rules when recording conclusions:

- Explicitly distinguish inference from measurement. Clearly mark unread code, unrun tests, or unverified hardware items; never report source review, build pass, or unit-test pass as hardware pass. Cite fixed commits and repo-relative locations for source claims; cite sanitized run summaries and measurement windows for hardware claims; mark unrecorded fields `Not Recorded`.
- Distinguish three public status labels: **Merged upstream** (with target branch and full merge SHA), **Hardware-verified locally / Pending upstream** (separating merge status from the verified build), and **Proposed / Not yet implemented** (design and promotion gates only, never described as an active runtime toggle).
- Attach applicability scope to performance and compatibility data: device model, OS version, repositories and commit SHAs, key boot-args, test scenarios, and metric definitions (such as `GopFramebuffer` `CTL_FLUSH` display-confirmed FPS and P50/P95/P99, visual verification results, and Wired/swap usage). Mark missing fields as `Not Recorded`.
- For multi-repo changes, list each `org/repo`, PR link, merge status (`Pending Merge` or PR head SHA before merge; backfill merge commit SHA after merge), and any remaining merge or verification steps.
- When code/dependency changes, cross-repo ABI/protocol changes, boot-arg/default changes, OS/hardware updates, test-methodology changes, or contradictory measurements invalidate a prior conclusion, preserve the historical baseline and mark it `Pending Re-Verification on Current Version`; after re-verification, link the superseding commit or new report.

## 5. Recording Negative Results and Known Boundaries

Failed experiments, performance regressions, reverted changes, deferred designs, and hardware/closed-source OS limits that inform future technical decisions must be recorded as reusable negative results:

- Put a one-line conclusion with a link in the progress tracker, and place detailed evidence in `native-metal/README.md`, `native-metal/TODO_TRACKER.md`, `m2v/GPU_ARCHITECTURE_AND_ROADMAP.md`, `m2v/GPU_DEVELOPMENT_GUIDE.md`, or the current report.
- Each negative result must include at minimum: goal and applicable code baseline, method and test conditions, observed results and evidence links, conclusion boundaries, and what changed conditions would justify retrying.
- Routine parameter tuning or inconclusive temporary experiments do not need archiving.

## 6. Writing, Sanitization, and Commit Conventions

- **Writing style**: Concise AOSP style with short, direct sentences; state what it is first, then how to use it. Maintain both Simplified Chinese (root paths) and English (`en/` mirror) in sync. Do not restate in prose what tables or code blocks already make clear; avoid vague disclaimers or non-actionable boilerplate; avoid em dashes (`U+2014` or HTML `mdash` entities) in prose.
- **Canonical identifiers**: Write repositories as `org/repo`, use full PR URLs, preserve full commit SHAs whenever possible (short SHAs only for display shorthand), and clearly distinguish development commits, PR heads, and merge commits. Keep paths, symbols, parameters, and exact error strings verbatim; define project-specific abbreviations on first use.
- **Executable commands**: Separate runnable commands from external parameters. When a command depends on external paths or environment configuration, explain the required environment variables before the code block and do not embed angle-bracket placeholders inside executable shell blocks.
- **Sanitization**: Never include personal usernames, local absolute paths, SSH hosts/ports/keys, device serial numbers, credentials, session transcripts, or personal workspace/tool/model identifiers unrelated to technical conclusions. Keep real device models, OS versions, repo-relative paths, and test conditions needed for reproduction.
- **Hardware safety**: Whenever documenting `sheng` on-device steps, explicitly restrict operations to RAM `fastboot boot` and read-only TWRP `dd`. Never introduce instructions that flash or erase UFS.
- **Commit subject**: Use `Docs: Capitalized complete sentence` (capitalize the first word, no trailing period).

## 7. Update Templates

Select applicable fields as needed:

### Progress and Issue Record Template

```markdown
### Task or Issue Name

- Status: Todo / In Progress / Pending Merge / Blocked / Merged / Done
- Verification: Build: Pass / Fail / Not Verified; Unit Tests: Pass / Fail / Not Verified; Hardware: Pass / Fail / Not Verified
- Baseline: org/repo, audited upstream SHA and full local HEAD commit SHA (or PR link), device / OS version, key boot-args
- Result: Observed behavior and metrics; unverified scope
- Evidence: Code PR, merge commit, test output, or relative report link
- Attempted (optional): Method, observations, boundaries, and conditions warranting re-test
- Next: Remaining dependencies, blockers, or verification criteria
```

### `UniXNU` GPU Code PR Cross-Link Template

```markdown
## LLM-Docs Progress Sync

- Linked Docs PR / Commit: Link to the corresponding UniXNU/LLM-Docs PR or merge commit
- Updated Files: List modified files (e.g., `native-metal/TODO_TRACKER.md`, `native-metal/README.md`, `native-metal/HYBRID_PAGE_TABLE_AND_DPU.md`, or `m2v/GPU_BOOT_ARGS_REFERENCE.md`, plus `en/` mirrors)
- Self-Test Status & Executor: Agent / Human (Pass / Incomplete; keep PR in `Draft` and do not mark `Ready for Review` until passing)
- Verified Scope: Build / Unit Tests / Hardware (specify device, OS version, and unverified items)
```

## 8. Pre-Submission Checklist

1. **PR `Draft` gate respected**: PRs that have not passed scope-appropriate self-testing by an Agent or human developer remain in `Draft` and are not marked `Ready for Review`.
2. **Status matches evidence**: Progress status and itemized verification results are separated; design inference, build pass, or unit-test pass are never reported as hardware pass.
3. **PR and cross-repo links complete**: GPU code PR and `LLM-Docs` PR are cross-linked; multi-repo dependencies list per-repo status and backfill merge SHAs once merged.
4. **Linked files and bilingual mirror in sync**: Added, modified, or **default-changed** kernel boot-args (including existing flags) and process environment variables are synced to `m2v/GPU_BOOT_ARGS_REFERENCE.md`; added or renamed documents are synced to `README.md` (zero orphan files); Chinese root docs and `en/` mirrors remain aligned.
5. **Links and sanitization pass**: All relative links resolve, commands are directly runnable, zero em dashes remain, and no local paths, device serial numbers, credentials, or extraneous tool identifiers are leaked.
