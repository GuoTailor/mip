# 28-PR Local Integration Verification and Upstream Merge TodoList

> **Language**: [简体中文](../../reports/2PRs_TodoList.md) | English

> - **Baseline Date**: 2026-12-02
> - **Scope**: All 28 PRs merged locally into `main` (2 already merged upstream, 12 ready-open PRs, 14 Draft PRs).
> - **Purpose**: Track host tests, hardware validation, and code review per feature group before deciding on upstream `UniXNU/*` merges.
> - **Hardware Safety Boundary**: On-device testing on `sheng` uses RAM `fastboot boot` and read-only TWRP `dd` only; flashing or erasing UFS and weakening Seatbelt are strictly prohibited.
> - **Checkbox Semantics**: Top-level static pre-checks reflect local commit ancestry and static checks only (not upstream merge or per-group hardware pass); host checks, hardware validation, and upstream merge status are tracked separately under each group.

## Local Integration Baseline

| Repository | Local Branch / Commit | Included PRs |
| --- | --- | --- |
| `UniXNU/metal2vulkan` | detached `edfe6cad9` | `#1` (merged on upstream `development`) |
| `UniXNU/AdrenoMetal` | `main@2e5843c` | `#79` (merged upstream), `#73`, `#80`, `#81`, `#82`, `#83` + refreshed `0096` context |
| `UniXNU/Ath12kWifi` | `main@c3b868e` | `#15` |
| `UniXNU/ShengHidInput` | `main@81b1b5b` | `#7` |
| `UniXNU/UniXNU-sheng` | `main@50ac105` | `#162`, `#163`, `#166`, `#167` + aligned submodule pins |
| `UniXNU/UniXNU` | `main@da28cb17` | `#320`, `#345`, `#339`, `#340`, `#341`, `#342`, `#343`, `#335`, `#336`, `#337`, `#338` + aligned pins |
| `UniXNU/LLM-Docs` | `main@548247d` | `#3`, `#4`, `#5`, `#6` |

Completed local static pre-checks:
- [x] 28/28 PR ancestry verified (`HEAD` contains every PR head commit, zero conflict markers, all trees clean)
- [x] `scripts/check-metal2vulkan-pin.py`: `PASS: 21 patches over upstream edfe6cad9d11`
- [x] `Ath12kWifi/tools/test-bank-profiles.py` (ASan/UBSan) passed
- [x] `components.toml`, `porting.toml`, and `scripts/data/gpu-metal-vulkan-inputs.json` syntax and local HEAD pin alignment passed

---

## 1. Already Merged Upstream (Regression Check Only)

- [x] **[metal2vulkan #1](https://github.com/UniXNU/metal2vulkan/pull/1)**: Pipeline cache sharing and argument buffer layout lookup (merged on `development@edfe6cad9`)
- [x] **[AdrenoMetal #79](https://github.com/UniXNU/AdrenoMetal/pull/79)**: Command buffer monitor deadlock fix (merged on `main@1b96b83c`)
  - [ ] Hardware regression: verify Phigros and concurrent macOS desktop command buffer scheduling run without deadlocks

---

## 2. Independent Fast-Track Group

### 2.1 Device Catalog Missing `evidence` Key Fix
- **PR**: [UniXNU #320](https://github.com/UniXNU/UniXNU/pull/320) (Open)
- **Host Verification**:
  - [ ] `python3 -m py_compile scripts/porting-record.py`
  - [ ] `python3 scripts/sync-devices.py --render` (confirm `planned` areas without an `evidence` key no longer fail with `KeyError`)
- **Merge Decision**: [ ] Approved for upstream merge

### 2.2 macOS CEF 16 KiB `dyld` Image Alignment (Required for NetEase Cloud Music)
- **PR**: [UniXNU #345](https://github.com/UniXNU/UniXNU/pull/345) (Open)
- **Notes**: Opt-in via `dyld-align16k=1`; aligns verified 26C5035r dyld image allocations to 16 KiB while keeping system page size at 4 KiB.
- **Build & Hardware Verification**:
  - [ ] Confirm `macos-dyld-16k-image-alignment.patch` applies cleanly on locked XNU during full image build
  - [ ] Default off (no `dyld-align16k=1`): verify normal boot and standard apps have zero regressions
  - [ ] Opt-in `dyld-align16k=1`: verify `sysctl hw.pagesize kern.bootargs`, launch NetEase Cloud Music, confirm visible window, persistent CEF Renderer, and no new crash reports
  - [ ] Verify login and audio playback functionality
- **Merge Decision**: [ ] Approved for upstream merge

### 2.3 Ath12k Wi-Fi Wake Bank-Profile Guard
- **PR**: [Ath12kWifi #15](https://github.com/UniXNU/Ath12kWifi/pull/15) (Open) → Docs [UniXNU #343](https://github.com/UniXNU/UniXNU/pull/343) (Open)
- **Merge Order**: `Ath12kWifi #15` → update `UniXNU-sheng` submodule & `UniXNU` `components.toml` → `UniXNU #343`
- **Host & Hardware Verification**:
  - [x] `Ath12kWifi/tools/test-bank-profiles.py` (ASan/UBSan) passed
  - [ ] Repeated sleep/wake and Wi-Fi toggle (`en0` teardown) on hardware with no NULL-dereference panic and clean DHCP rejoin
- **Merge Decision**: [ ] Approved for ordered upstream merge

---

## 3. `sheng` Platform Hardware Group (Submodule → Device → Core)

### 3.1 Xiaomi 120W MiPPS Fast Charging
- **PR**: [UniXNU-sheng #166](https://github.com/UniXNU/UniXNU-sheng/pull/166) (Open) + Docs [UniXNU #341](https://github.com/UniXNU/UniXNU/pull/341) (Open)
- **Host Verification**:
  - [ ] Run `UniXNU-sheng` `check-charger-auth-host.py` and `check-battery-host.py`
- **Hardware Verification**:
  - [ ] Connect Xiaomi 120W charger, inspect `sysctl -n kern.unixnu_charger_diag`: confirm `svid=0x2717` negotiation, dual charge pumps active, zero persistent auth errors/timeouts
  - [ ] Test unplug/replug switching between standard PD and Xiaomi MiPPS, plus post-wake charging state refresh
  - [ ] Confirm battery percentage and temperature reporting remain intact
- **Merge Decision**: [ ] Approved for upstream merge

### 3.2 CPU Frequency Scaling, Boost, and Memory Bandwidth Voting
- **PR**: [UniXNU-sheng #167](https://github.com/UniXNU/UniXNU-sheng/pull/167) (Open, latest `1fc51c9a`) + Core [UniXNU #342](https://github.com/UniXNU/UniXNU/pull/342) (Open)
- **Host & Review Checks**:
  - [ ] Rerun `UniXNU-sheng` `scripts/check-cpufreq-snapshot-host.py` and `scripts/decode-cpufreq-lut.py` against latest `1fc51c9a` (thermal snapshot lock, LMh clear bit, shared TCS BCM completion)
  - [ ] Verify `scripts/build-sheng-source-storage.py` hashes `CpuFreqSnapshot.h`
- **Hardware Verification**:
  - [ ] Inspect `sysctl -n kern.unixnu_cpufreq` and `kern.unixnu_cpufreq_lut` (ABI v2 decode, thermal snapshot freshness, L3/BCM status rows)
  - [ ] Run single-core and multi-core load tests: confirm `cpufreq-boost=1` scaling, thermal/LMh guardrails, E-core floor, and MC0/SH0 memory votes remain stable without watchdog resets
  - [ ] Confirm frequency and thermal sampling recover after sleep/wake
- **Merge Decision**: [ ] Approved for upstream merge

### 3.3 Stock Audio / Dolby DAP Speaker Processing and Volume Curve
- **PR**: [UniXNU-sheng #162](https://github.com/UniXNU/UniXNU-sheng/pull/162) (Open) + Docs [UniXNU #339](https://github.com/UniXNU/UniXNU/pull/339) (Open)
- **Host Verification**:
  - [ ] Run `UniXNU-sheng` host audio test suite: `check-audio-{enhancement,client,command,stream,lifecycle,stock}-host.py` and `check-stock-{build,import}-host.py`
  - [ ] Confirm fallback empty descriptor builds cleanly when stock audio blobs are absent
- **Hardware Verification**:
  - [ ] Test speaker playback across all 16 macOS volume steps (`-51..0 dB`, exact mute at 0, fine low-volume steps) with no volume pumping or distortion
  - [ ] Open/close read-only diagnostic clients during playback and confirm active audio streams are not interrupted
  - [ ] Confirm speaker playback recovers cleanly after sleep/wake
- **Merge Decision**: [ ] Approved for upstream merge

### 3.4 Xiaomi Focus Pen (`M80p`) Integration
- **PR**: [ShengHidInput #7](https://github.com/UniXNU/ShengHidInput/pull/7) (Open) → [UniXNU-sheng #163](https://github.com/UniXNU/UniXNU-sheng/pull/163) (Open) → [UniXNU #340](https://github.com/UniXNU/UniXNU/pull/340) (Open)
- **Merge Order**: `ShengHidInput #7` → align `UniXNU-sheng #163` `drivers/ShengHidInput` gitlink & merge → align `UniXNU` `components.toml` & merge `UniXNU #340`
- **Host Verification**:
  - [ ] Run `UniXNU-sheng`: `check-focus-pen-host.py`, `check-pen-addon-host.py`, `check-pen-port-host.py`, and `package/tests/pen_pressure_cache.cpp`
  - [ ] Verify `UniXNU` `scripts/build-boot-runtime.py` Focus Pen addon signing and executable trust hashes
- **Hardware Verification**:
  - [ ] Test physical magnetic dock pairing/reconnect, dock status capsule, and battery reporting
  - [ ] Test 13-bit pen pressure drawing and continuous dragging with no WindowServer drag stutter
  - [ ] Inspect `sysctl -n kern.unixnu_pen_ble_state` and `kern.unixnu_pen_motion`
  - [ ] Test 3-key actions (including air-click shortcuts) and confirm zero regression for touch/Bluetooth when no pen is attached
- **Merge Decision**: [ ] Approved for ordered upstream merge

---

## 4. `m2v` / iPadOS & Genshin Draft Series (Complete Gates Before Promoting)

### 4.1 iPadOS Shader Cache and HDR Argument Encoding
- **PR**: [AdrenoMetal #73](https://github.com/UniXNU/AdrenoMetal/pull/73) (Draft)
- **Prerequisite**: `metal2vulkan #1` (`edfe6cad9`) is merged; `UniXNU` `scripts/data/gpu-metal-vulkan-inputs.json` translator pin must be updated upstream before merging `#73` (already aligned locally).
- **Build & Hardware Verification**:
  - [ ] Verify both macOS 27.3 `arm64e` and iPadOS 27 `arm64e` build and sign cleanly
  - [ ] macOS hardware: confirm desktop and standard Metal apps have no regressions (`#if TARGET_OS_OSX` stderr handling + `#84` worker start callback intact)
  - [ ] iPadOS hardware (when tested): confirm BackBoard rendering, shader cache sharing, and ImageIO HDR thumbnail conversion
- **Merge Decision**: [ ] Mark Ready and merge upstream after validation

### 4.2 Genshin Group 1: Render Correctness Fixes
- **PR**: [AdrenoMetal #80](https://github.com/UniXNU/AdrenoMetal/pull/80) → [UniXNU #335](https://github.com/UniXNU/UniXNU/pull/335) → [LLM-Docs #3](https://github.com/UniXNU/LLM-Docs/pull/3) (Draft)
- **Build & Hardware Verification**:
  - [ ] Confirm patches `0090–0092` and `scripts/test-adreno-separate-depth-stencil-cabi.py` pass on host and Apple target builds
  - [ ] Launch Genshin on hardware: verify no abandoned-CB queue stalls, no black render backgrounds, normal open-world rendering
  - [ ] Confirm desktop / Chrome / regular apps have no visual or frame-time regressions
- **Merge Decision**: [ ] Merge upstream in Metal → core (gitlink aligned) → Docs (conflicts resolved) order

### 4.3 Genshin Group 2: Separate Depth/Stencil Transfer Pruning
- **PR**: [AdrenoMetal #81](https://github.com/UniXNU/AdrenoMetal/pull/81) → [UniXNU #336](https://github.com/UniXNU/UniXNU/pull/336) → [LLM-Docs #4](https://github.com/UniXNU/LLM-Docs/pull/4) (Draft)
- **Prerequisite**: Rebase/retarget after Group 1 merges
- **Verification**:
  - [ ] Run `scripts/test-adreno-depth-stencil-compare.py`
  - [ ] Hardware A/B in Genshin (default vs native feedback enabled): verify visual correctness and record frame times
- **Merge Decision**: [ ] Merge upstream in order after validation

### 4.4 Genshin Group 3: Opt-In Shared Depth/Stencil Storage
- **PR**: [AdrenoMetal #82](https://github.com/UniXNU/AdrenoMetal/pull/82) → [UniXNU #337](https://github.com/UniXNU/UniXNU/pull/337) → [LLM-Docs #5](https://github.com/UniXNU/LLM-Docs/pull/5) (Draft)
- **Prerequisite**: Rebase/retarget after Group 2 merges
- **Verification**:
  - [ ] Run `scripts/test-adreno-shared-depth-stencil.py`
  - [ ] Default off (no `m2v-ds-shared=1`): verify parity with Group 2
  - [ ] Opt-in `m2v-ds-shared=1` (`NATIVE_METAL_DS_SHARED=1`): measure shared storage hit rate, visual correctness, frame time, and absence of resource leaks
- **Merge Decision**: [ ] Merge upstream in order after validation

### 4.5 Genshin Group 4: Native Split Depth/Stencil Prototype (Opt-In, Mesa Patch Unenabled)
- **PR**: [AdrenoMetal #83](https://github.com/UniXNU/AdrenoMetal/pull/83) → [UniXNU #338](https://github.com/UniXNU/UniXNU/pull/338) → [LLM-Docs #6](https://github.com/UniXNU/LLM-Docs/pull/6) (Experimental Draft)
- **Prerequisite**: Rebase/retarget after Group 3 merges; refresh `0096-consumer-worker-start.patch` context after `0095` (already done locally)
- **Verification**:
  - [ ] Run `scripts/test-turnip-native-split-ds.py` to confirm fallback contract and zero automatic GPU probe on default device open
  - [ ] Confirm `patches/mesa/turnip-native-split-depth-stencil.patch` stays staged without affecting default Turnip builds
  - [ ] If promoting prototype: complete GPU self-check, `private_begins` call rate, bitwise verification, and LRZ/GMEM/BO gates
- **Merge Decision**: [ ] Keep as experimental Draft or merge only after all gates pass

---

## 5. Recommended Upstream Merge Sequence

1. **Fast-track standalone fixes**: `UniXNU #320` → `UniXNU #345` → `Ath12kWifi #15` + `UniXNU #343`
2. **`sheng` platform hardware features (submodule → device → core)**:
   - `UniXNU-sheng #166` + `UniXNU #341` (MiPPS fast charging)
   - `UniXNU-sheng #167` + `UniXNU #342` (CPU frequency & memory votes; rerun host tests on `1fc51c9a` first)
   - `UniXNU-sheng #162` + `UniXNU #339` (stock DAP audio)
   - `ShengHidInput #7` → `UniXNU-sheng #163` → `UniXNU #340` (Focus Pen)
   - Align `Ath12kWifi` and `ShengHidInput` revisions in `UniXNU` `components.toml`
3. **GPU / Genshin series (after Apple target & hardware gates)**:
   - Update `UniXNU` `metal2vulkan` pin to `edfe6cad9` → merge `AdrenoMetal #73`
   - Merge Groups `1 → 2 → 3 → 4`: `AdrenoMetal (#80→#83)` → `UniXNU (#335→#338)` (aligning `drivers/AdrenoMetal` gitlink & `components.toml` per group, refreshing `0096` on `#83`) → `LLM-Docs (#3→#6)` (preserving existing `main` entries and adding English mirrors)
4. **Secondary Review Gate**: Complete independent secondary code review and record hardware verification results before merging any core GPU, kernel, driver, or runtime PR upstream.
