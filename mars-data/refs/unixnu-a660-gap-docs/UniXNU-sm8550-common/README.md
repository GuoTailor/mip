# UniXNU SM8550 Support

Shared Qualcomm SM8550 (Kalama) platform support for UniXNU: CPU topology, GICv3, UFS, Adreno 740 with NativeMetal, Iris VPU3, NativeIOA2Audio, SM8550 DPU 9.0 kits, ADSP/GPR/AudioReach/IPC primitives, GMU and SMMU integration, and XNU patches.

`soc.toml` selects `ArmCpu`, `ArmDTPlatform`, `Adreno740`, `NativeMetal`, `QcomIris`, and `NativeIOA2Audio` as the mainline SM8550 stack (`AdrenoMetal` is retained only as an optional deprecated fallback). Device repositories supply memory layout, peripherals, firmware, power policy, and packaging. `kits/Sm8550Platform/` preserves its existing `ShengGmu*` and `ShengGpuSmmu*` filenames and exported symbols for backwards compatibility.

Hardware descriptions use the SM8550 DTS at revision `42f3b40c702abbc37c3a04c95af008cd283aeaf3` of [sm8550-mainline](https://github.com/ianchb/sm8550-mainline).

## Contents

| Path | Contents |
| --- | --- |
| `soc.toml` | SoC profile and mainline component selection (`NativeMetal`, `QcomIris`, `NativeIOA2Audio`). |
| `configs/` | Kernel configuration fragments. |
| `dts/sm8550.dtsi` | Shared SM8550 hardware resources. |
| `patches/xnu/series` | Ordered SoC patches. |
| `kits/Sm8550Platform/` | GMU, command database, GPU/Apps SMMU, GCC, GENI UART, QUP DMA, and Video CC operations. |
| `kits/Sm8550Platform/dpu/` | SM8550 DPU 9.0 catalog, SSPP/LM/SmartDMA plane allocator, DSPP color processing, sync helpers, and host tests. |
| `kits/Sm8550Platform/ipc/` | Shared SM8550 MDT, SMEM, SMP2P, GLINK, QMP, RPMh, GPR, and parameterized AudioReach/APM primitives. |

## SM8550 DPU 9.0 Kit (`kits/Sm8550Platform/dpu/`)

- **`Sm8550Dpu9Catalog.h`**: Strict SM8550 DPU 9.0 register constants (MDSS `0x0ae00000`, MDP `0x0ae01000`, VIG0..3 `0x4000 + i*0x2000`, DMA0..5 `0x24000 + i*0x2000`, CTL0..3 `0x15000 + n*0x1000`, INTF_1 `0x35000`, INTF_2 `0x36000`, single `WB_2` `0x65000`, QSEED4 v3.2 `0x3002`, UBWC 4.0 with dynamic `MDSS+0x58` readback + FDT `highest_bank_bit`, SM8550 DISP_CC offsets).
- **`Sm8550Dpu9Planes.h`**: Parameterized multi-LM SSPP/LM resource allocator, SmartDMA v2.5 Multi-Rect (`kTimeMx`, `kParallel`), `FetchLayout::matches()` fast-flip optimizer, QSEED4 v3.2 scaling, NV12 (`420v`/`420f`) and P010 (`x420`/`xf20`) CSC10 programming, 10-bit `l10r` and FP16 `RGhA` encoding, and UBWC 4.0 per-pipe programming with error counters.
- **`Sm8550Dpu9Color.h`**: DSPP PCC v4.0 3x3 affine matrix, 257-entry GC gamma, IGC LUT encoding, Bayer PA/PP dither, and LM border/dim fill packing.
- **`Sm8550Dpu9Sync.h`**: Per-page 4 KiB SMMU leaf audit, `ProofCache`, `PageIndex`, `RecoveryDrain`, live-scanout producer write-wait coordinator, deferred lock-contention fence re-query, and VFP-scheduled DSI DCS helper.

Run the DPU 9.0 host unit tests:

```sh
clang++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -I kits/Sm8550Platform/dpu kits/Sm8550Platform/dpu/test_sm8550_dpu9.cpp -o /tmp/test_dpu9 && /tmp/test_dpu9
```

## SM8550 IPC & AudioReach Kit (`kits/Sm8550Platform/ipc/`)

Promotes reusable SM8550 subsystem primitives (`QcomMdt`, `QcomSmem`, `QcomSmp2p`, `QcomGlink`, `QcomQmp`, `QcomRpmh`, `Sm8550Gpr`, `Sm8550AudioReach`) so both I2S (6xCS35L43 on `sheng`) and MI2S/TDM (TFA9874 on `xigua`) boards share one GPR/APM engine without duplicating subsystem transport code.

## Platform Notes

`Sm8550GeniUart` selects UART14 sources from GPLL0-even, including 51.2 MHz for 3.2 Mbaud. `Sm8550Gcc` serializes shared votes and provides the apps-SMMU configuration lock used by touch, audio, and Bluetooth. `Sm8550QupDma` allocates an unused context bank and ASID, builds 4 KiB tables with `ArmSmmu4K`, and publishes the QUP stream after context readback.
