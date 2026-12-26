# Xiaomi Mi MIX 4 (odin, SM8350) — port inputs

Step 1 of [Port a device](https://unixnu.com/porting/steps). Every value below is either
stock-source evidence or an explicit missing input. Hardware addresses and partition
geometry must come from the target board; nothing here is inferred from a similar chip.

Status legend: `confirmed` = read from a source named in the row; `needs-device` = only
obtainable from the board; `needs-port` = work this port must write.

## Corrections

The board codename is **`odin`**, not `huanxian`. Evidence:
`MiCode/Xiaomi_Kernel_OpenSource` README row `odin-r-oss | MIX 4 | Android R |
LA.UM.9.14.r1-16700-LAHAINA.0`, and `odin-sm8350.dtsi` in the SM8350 device-tree tree.
Downstream SoC name is **`lahaina`**. Repositories, files and firmware paths in this port
follow that name.

## Sources of record used instead of the device

No device access was needed for the items marked `quoted` below. They come from the vendor
tree `Inkypen79/kernel_xiaomi_odin` branch `lineage-23.2` (LineageOS-maintained odin kernel,
Linux 5.4, base tag `LA.UM.9.14.r1-16700-LAHAINA.0`), path
`arch/arm64/boot/dts/vendor/qcom/`.

| Fact | Value | Citation |
| --- | --- | --- |
| Board model string | `Odin based on Qualcomm Technologies, Inc SM8350` | odin-sm8350-overlay.dts:7 |
| compatible | `qcom,lahaina-mtp`, `qcom,lahaina`, `qcom,mtp` | odin-sm8350-overlay.dts:8 |
| qcom,board-id | `<0x10008 0>` | odin-sm8350-overlay.dts:9 |
| xiaomi,board-id | `<0x7 0>` | odin-sm8350-overlay.dts:10 |
| CPU affinity | `0x0, 0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700` | lahaina.dtsi:63-207 |
| CPU compatible | all eight are `qcom,kryo` in the vendor tree | lahaina.dtsi:65 |
| freq-domain split | cpu0-3 domain 0, cpu4-6 domain 1, cpu7 domain 2 | lahaina.dtsi:69-207 |
| cpu-release-addr | `<0x0 0x90000000>` on every core | lahaina.dtsi:68 |
| GIC | `arm,gic-v3` at 0x17a00000 len 0x10000; GICR at 0x17a60000 len 0x100000; stride 0x20000; #interrupt-cells = **3**; PPI 9 | lahaina.dtsi interrupt-controller@17a00000 |
| cmd-db | 0x80860000 len 0x20000, `no-map` | lahaina.dtsi memory@80860000 |
| Touch controller | FocalTech `fts@0`, compatible `st,spi`, on `&qupv3_se11_spi`, `reg = <0x0>`, IRQ `<&tlmm 23 0x2008>`, 7 MHz SPI, avdd + `L2C`, panel `<&dsi_k8_42_02_0a_dsc_cmd>` | odin-sm8350.dtsi:81-112 |
| Touch wrapper | `xiaomi_touch`, compatible `xiaomi-touch` | odin-sm8350.dtsi:22-26 |
| Panel | `dsi_k8_42_02_0a_dsc_cmd` (DSC, command mode) | odin-sm8350.dtsi:94 |
| Display supplies | `display_prim_vddi`, `display_prim_vddd` | odin-sm8350.dtsi:36-46 |
| Hall sensor key | `hall_key` on `<&tlmm 80 GPIO_ACTIVE_LOW>` | odin-sm8350.dtsi:12-19 |
| Fingerprint | `goodix,fingerprint`, reset `<&tlmm 39>`, irq `<&tlmm 38>` | odin-sm8350.dtsi:28-32 (out of scope) |
| UFS host | `compatible = "qcom,ufshc"` present | lahaina.dtsi:3039 (address pending) |
| PIL framework | `qcom,pil-tz-generic` / `qcom,pil-tz-scm-pas` nodes, ADSP/SLPI/CDSP rpmsg + QRTR | lahaina.dtsi:2895, 4235-4300, 4408+ |
| SoC include chain | odin → odin-pinctrl + xiaomi-sm8350-common + odin-audio-overlay + camera/odin-sm8350-camera-sensor → lahaina-pmic-overlay + display/lahaina-sde-display-mtp + lahaina-thermal-overlay | odin-sm8350.dtsi:6-9, xiaomi-sm8350-common.dtsi:4-6 |

Two consequences worth noting. Xiaomi built odin on the **MTP** reference base with an
explicit `xiaomi,board-id`, so the platform-id problem that usually blocks BSP drivers is
mild here. And the vendor GIC declares **3-cell** interrupt specifiers while the SM8550 port
declares 4 — that has to be settled against `ArmCpu` before enabling anything, not by
copying the SM8550 value.


| Item | Value | Status | Source |
| --- | --- | --- | --- |
| Codename | `odin` | quoted | MiCode Xiaomi_Kernel_OpenSource README (`odin-r-oss`) |
| Models | 2106118C (CN) / 2106118C0? — verify | needs-device | `ro.product.device`, `ro.product.model` |
| SoC | Qualcomm SM8350-AC (Snapdragon 888 Plus) | confirmed | spec sheet |
| MSM/APQ variant | MSM (integrated X60 modem) | confirmed | 5G device |
| CPU layout | 1x Cortex-X1 (Kryo 680 Prime) + 3x Cortex-A78 (Gold) + 4x Cortex-A78 (Silver) | confirmed | downstream `kona` CPU nodes |
| CPU affinity ids (`reg`) | 0x0, 0x100 .. 0x700 | quoted | lahaina.dtsi:63-207 |
| ARM timer frequency | 19.2 MHz (XBL supplies it; vendor cpus node has no timebase-frequency) | needs-verify | Qualcomm convention, confirm on live DTB |
| GIC | arm,gic-v3 @0x17a00000 (+GICR @0x17a60000, stride 0x20000, 3 cells) | quoted | lahaina.dtsi |
| RAM | 8 GB / 12 GB LPDDR5 by SKU | confirmed | spec sheet |
| Memory base / reserved regions | REQUIRED | needs-device | `/proc/iomem`, `/memblock`, stock DT `/memory` + `reserved-memory` |
| Storage | UFS 3.1, 128/256/512 GB | confirmed | spec sheet |
| UFS controller clocks/phy | REQUIRED | needs-device | downstream `ufshc` node + `qcom,ufshc` props |
| SMMU | arm,mmu-500 (verify generation) | needs-device | `/proc/device-tree/` `iommu@*` compatible |

## Display, input, camera

| Item | Value | Status | Source |
| --- | --- | --- | --- |
| Panel | 6.86 in flexible OLED, 2560x1080, 120 Hz | confirmed | spec sheet |
| Panel driver IC + DSI timings | REQUIRED | needs-device | downstream `qcom,mdss_dsi_*` / panel dtsi |
| Backlight | PWM / DC toggle, PMIC channel REQUIRED | needs-device | panel dtsi `qcom,mdss_fb` + `qcom,bl-pmic` |
| Touch IC + bus | FocalTech `st,spi` on QUPv3 SE11 SPI, IRQ tlmm 23 | quoted | odin-sm8350.dtsi:81-112 |
| Under-panel front camera | present | confirmed | spec sheet — not in scope for this port |
| Fingerprint (ultrasonic) | present | confirmed | not in scope, no Darwin driver |

## Wireless, audio, power

| Item | Value | Status | Source |
| --- | --- | --- | --- |
| Wi-Fi chip | REQUIRED — SM8350 platforms ship WCN6855/6856 (ath11k), not WCN7850 (ath12k) | needs-device | `lspci`/`dmesg`, DT wifi node |
| Bluetooth | REQUIRED (uart/sdio + firmware path) | needs-device | DT + `/sys/firmware/devicetree` |
| Audio | ADSP + WCD codec + SmartPA model REQUIRED | needs-device | `qcom,audio-card` dts node |
| Battery / gauge | 4500 mAh, gauge and charger IC model REQUIRED | needs-device | `qcom,battery` dts, `/sys/class/power_supply` |
| Charging | 120 W proprietary — out of scope, basic charge only | needs-port decision | — |
| PMIC set | PM8350 / PM8350B / PMI632 + RPMh — verify | needs-device | `/proc/device-tree/` pmic nodes |
| Modem (X60) | out of scope for first milestone | needs-port decision | — |

## Software baselines

| Item | Value | Status | Source |
| --- | --- | --- | --- |
| Stock Android | Android 11 -> 12/13/14, MIUI 12.5 up | confirmed | spec sheet / OTA history |
| Kernel | Linux 5.4 (Kona GQI) | needs-device | `uname -r` |
| Firmware versions to pin | `aboot`, `aop`, `tz`, `hyp`, `wpss`, GPU ZAP | needs-device | `/proc/version`, firmware partitions |
| Boot image header version | REQUIRED | needs-device | `unpack_bootimg --info boot.img` |
| Partition geometry / `super` layout | REQUIRED | needs-device | `fastboot getvar all`, `/proc/partitions`, `lpdump` |
| AVB state | unlocked BL + vbmeta verification disabled | needs-device | `fastboot getvar unlocked` |

## Missing-input collection commands

Run these on the device with a working Android shell (adb over USB), and save raw output
into this repository under `facts/`. The DT extraction is the one that unblocks steps 5 and 6.

```sh
# 1. device identity and firmware state
adb shell getprop | grep -E 'product.(device|model|name)|bootloader|build.version'
adb shell cat /proc/device-tree/model /proc/device-tree/compatible
fastboot getvar product; fastboot getvar unlocked; fastboot getvar current-slot

# 2. full live devicetree -> dts (primary hardware evidence)
adb root
adb shell "dtc -I fs -O dts /proc/device-tree" > facts/live-dtb.dts
adb shell cat /proc/iomem > facts/iomem.txt
adb shell cat /proc/meminfo > facts/meminfo.txt
adb shell cat /sys/firmware/memblock/system.map > facts/memblock.txt

# 3. stock partition images for offline DTB/DTBO analysis (do not flash anything yet)
adb shell su -c 'dd if=/dev/block/bootdevice/by-name/dtbo of=/sdcard/dtbo.img'
adb shell su -c 'dd if=/dev/block/bootdevice/by-name/vendor_boot of=/sdcard/vendor_boot.img'
adb shell su -c 'dd if=/dev/block/bootdevice/by-name/boot of=/sdcard/boot.img'
lpdump > facts/super-layout.txt

# 4. peripherals
adb shell dmesg > facts/dmesg.txt
adb shell "ls -R /sys/bus/spi/devices /sys/bus/i2c/devices" > facts/buses.txt
adb shell cat /sys/class/power_supply/*/uevent > facts/power.txt
```

Then extract the panel, touch, Wi-Fi, UFS, SMMU and PMIC nodes from `facts/live-dtb.dts`
into `dts/odin.dts`, and record each substitution in `porting.toml`.

## Shared-support gaps for SM8350 (step 2 result)

The component catalog lists SM8550/`sheng` implementations only. For this board:

| Capability | Catalog entry | Verdict for SM8350 |
| --- | --- | --- |
| GIC + generic timer | `ArmCpu` | reuse, `hardware` scope is GICv3 |
| Device-tree platform expert | `ArmDTPlatform` | reuse |
| XNU loader | `DarwinBoot` | reuse (firmware scope) |
| GOP framebuffer | `GopFramebuffer` | reuse once firmware publishes GOP |
| PM4 encode / firmware HFI | `AdrenoPM4`, `AdrenoFirmware` | partial: PM4 kit covers packet type 4/7, A6xx paths and A660 layouts are `needs-port` |
| GPU kernel driver | `Adreno740` only | **needs-port**: A660 driver component |
| GPU platform ops | `Sm8550Platform` | **needs-port**: `Sm8350Platform` |
| Metal frontend | `AdrenoMetal` | reuse after a working A660 user-client ABI |
| SMMU | `ArmSmmu4K` | verify MMU generation on this board |
| UFS transport | `ShengUfs` (SM8550) | **needs-port**: SM8350 UFS component |
| Touch | `ShengNovatekTouch` (NT36532/SPI) | **needs-port**: after touch IC identification |
| Wi-Fi | `Ath12kWifi` (WCN7850/QCN9274) | **needs-port or new component**: SM8350 ships ath11k-class parts |
| SPI/I2C host | `QcomGeniSpi` | verify GENI revision on SM8350 |
| OS profile | `ipados-17.7.11-21H461` | first target; `arm64e` (26/27) deferred |

## Reserved memory, quoted from the vendor tree

`lahaina.dtsi` carries a placeholder `/memory` (`reg = <0 0 0 0>`, line 40) that XBL fills,
so DRAM size is still a device input. The reservations themselves are static
(`lahaina.dtsi:293-522`) and now live in `sm8350.dtsi`:

| Region | Base / size | Note |
| --- | --- | --- |
| hyp_mem | 0x80000000 / 0x600000 | first thing in DRAM, no-map |
| xbl_aop_mem | 0x80600000 / 0x260000 | |
| cmd_db | 0x80860000 / 0x20000 | `qcom,cmd-db` |
| xbl_uefi_log | 0x80880000 / 0x14000 | firmware log, useful for the QR exporter |
| smem_mem | 0x80900000 / 0x200000 | |
| cpucp_fw_mem | 0x80b00000 / 0x100000 | |
| cdsp_secure_heap | 0x80c00000 / 0x4600000 | |
| pil_camera / video / cvp | 0x85200000 / 0x85700000 / 0x85c00000, 0x500000 each | |
| pil_adsp | 0x86100000 / 0x3900000 | |
| pil_slpi | 0x89a00000 / 0x2f00000 | |
| pil_cdsp | 0x8c900000 / 0x1e00000 | |
| pil_ipa_fw / gsi | 0x8e700000 / 0x8e710000, 0x10000 + 0xa000 | |
| pil_gpu | 0x8e71a000 / 0x2000 | **a660_zap**, PAS id 13 |
| pil_spss | 0x8e800000 / 0x100000 | |
| pil_modem | 0x8f000000 / 0x10000000 | 256 MiB window, out of scope |
| removed_mem | 0xd8800000 / 0xa000000 | |
| cont_splash | 0xea600000 / 0x2300000 | `label = "cont_splash_region"` |

Panel geometry from the vendor panel file is **1080x2400** (not the 2560x1080 the marketing
sheet implies): timing@0 is 60 Hz with hfp 40 / hbp 20 / hs 10 / vbp 2000 / vfp 2704 /
clk 1100000000, and 90 Hz and 120 Hz timings only change vertical porch
(vbp 1000/vfp 1336 and vbp 500/vfp 652). Backlight is DCS-controlled, range 2..4095,
TE on `<&tlmm 82>`, reset on `<&tlmm 24>`, topology `<1 1 1>`, second DSI controller
disabled on this board.

Wi-Fi is `qcom,cnss-qca6490` (Wi-Fi 6, ath11k class) on pcie0, with wlan-en gpio 64,
bt-en gpio 65, sw-ctrl gpio 153; odin disables pcie1, and the tree oddly enables `wil6210`
under that disabled port. The Bluetooth node shares the tcs window but its UART parent is
not in these files.

## The arm-io window constraint (found by validation, not by reading docs)

`scripts/unixnu/devicetree.py` builds `/arm-io` from every node carrying `unixnu,adt-name`:
base = lowest translated register aligned down to 16 MiB, and **it refuses a zero base**.
On SM8350 four things sit in the first 16 MiB and therefore cannot be exported as-is:
ipcc 0x408000, the debug UART 0x98c000, GENI SE11 SPI 0xa8c000 (the touch bus) and the GPU
RDPM windows 0x634000/0x636000. The CoreSight trace window at 0x69000000 is exported-capable
but would stretch the map, so it is left out with the RDPM pair. PCIe and Wi-Fi follow the
sheng pattern instead: no exported register, resources owned by a runtime probe. Consequence
for planning: the touch driver needs either a translated child bus with `ranges` or a
platform-expert-supplied address — this is a design decision, not a data gap.

With everything enabled the window is base 0x1000000, size 0x17000000 (368 MiB) across
11 exported nodes, and ADT generation succeeds.

## TLMM, pins and stream ids (second extraction pass, files confirmed complete)

| Fact | Value | Citation |
| --- | --- | --- |
| TLMM node | `pinctrl@f000000`, reg 0x0F000000/0x1000000, irq GIC_SPI 208, 204 pins | lahaina.dtsi:2124-2128, pinctrl-lahaina.c:1975 |
| Per-pin register block | `REG_BASE 0x100000`, `REG_SIZE 0x1000` ⇒ CTL at base+0x1000*id, IO +4, INTR_CFG +8, INTR_STATUS +0xc | pinctrl-lahaina.c:20-21,40-44 |
| CTL fields | mux bits [5:2] (mux_bit 2, width derived from nfuncs=10), pull [1:0], drive [8:6], output-enable bit 9 | pinctrl-lahaina.c:45-52, pinctrl-msm.c:201,259-273 |
| Drive encoding | `(mA/2)-1`, even values 2..16 only | pinctrl-msm.c:415-421 |
| Interrupt config | enable bit 0, polarity bit 1, detection [3:2] (width 2, both edges), routing [7:5] with KPSS = 3 | pinctrl-lahaina.c:53-60, pinctrl-msm.c:1147-1180 |
| SPI bus function | `qup11`, mux value **1** (index in `{gpio, qup11, ...}`), groups gpio48..gpio51 | pinctrl-lahaina.c:1549,1249-1251,1678-1685 |
| SPI pins | gpio48/49/50 carry the bus at drive 6 mA; **gpio51 is the chip select**, split out by odin into `ts_cs_active`/`ts_cs_suspend`; odin's override uses bias-pull-down on the three bus pins | lahaina-pinctrl.dtsi:858-888, odin-pinctrl.dtsi:274-285,248-272 |
| Per-pin role labels | **not determinable** for 48/49/50 from vendor data; only CS is certain. Read the roles off the first working frame | — |
| Touch reset/irq | gpio22 reset, gpio23 irq (flags 0x2008); **active state is drive 8 mA with bias disabled**, suspend is 2 mA with pull-down | odin-sm8350.dtsi:87,98-102, xiaomi-sm8350-common.dtsi:318-331, odin-pinctrl.dtsi:202-230 |
| Wrapper stream id | `apps_smmu 0x43` on qupv3_1; `gpi_dma1` is 0x56 at 0xa00000/0x60000; the SE node itself has no iommus property | lahaina-qupv3.dtsi:427,434-454 |
| UFS stream id | `apps_smmu 0xE0` | lahaina.dtsi:3145 |
| Display stream ids | `smmu_sde_unsec_cb` 0x820 (mask 0x402), `smmu_sde_sec_cb` 0x821 (mask 0x400) | display/lahaina-sde.dtsi:175,184 |
| GPU SMMU | separate `kgsl_smmu@3da0000`; gfx CBs 0x0/0x1/0x2, GMU 0x5 with mask 0x400 | msm-arm-smmu-lahaina.dtsi:4-74, lahaina-gpu.dtsi:268-300 |
| apps SMMU | base 0x15000000/0x100000 + TCU 0x15182000/0x20, `#iommu-cells = <2>`, `#global-interrupts = <2>`, ten TBU children with `qcom,stream-id-range` blocks of 0x400 | msm-arm-smmu-lahaina.dtsi:76-88,227-342 |
| Display GPIOs | gpio24 panel reset, gpio42 vddio enable, gpio83 vddd enable, **gpio75 ESD error IRQ** (`mi,esd-err-irq-gpio`), gpio82 TE (mux `mdp_vsync` = 1, drive 2, pull-down) | odin-sm8350.dtsi:36-50,407, panel dtsi:705, xiaomi-sm8350-common.dtsi:286, lahaina-pinctrl.dtsi:3068-3092 |

Two corrections to the first pass: the touch pins' **active** drive strength is 8 mA (I had
recorded 2 mA, which is the suspend state), and TLMM is one 16 MiB block at 0x0f000000 rather
than three banks — the west/south/north names in the inherited UEFI map are regions inside it.

Now encoded as helpers in `package/OdinTouchBoard.h` (`tb_pin_ctl/io/intr_cfg`,
`tb_drv_field`, `tb_ctl_value`, `tb_intr_cfg`) and asserted by `package/OdinBoardTests.c`.

## FocalTech protocol, extracted from the driver that binds this board

The controller is FTM5 generation ("V521", built for `SALIXP`), not the classic FTS4 chip: the
opcodes are `0xFA`/`0xFB` for hardware-register write/read, `0xA6`/`0xA7` framebuffer,
`0xA8`/`0xA9` config and `0x87` FIFO read-all — `0xD7`/`0xD6` do not exist in this driver
(ftsHardware.h:204-217, ftsSoftware.h:56-76). Frames are `[op][address big-endian][payload]`,
with the address 4 bytes wide for registers and 2 for memory, and **every read carries one dummy
byte that is discarded** (ftsIO.c:650-661, 712-727). Chip identity must read `0x36 0x40`
(ftsHardware.h:27-43, fts.c:5443).

Board facts verified against this device tree: `fts,x-max = 10800`, `fts,y-max = 24000`,
`fts,support-super-resolution = <1>`, `fts,default-fw-name = "st_fts_k8.ftb"`,
`fts,thp-fw-name = "st_fts_k8_thp.ftb"`, `fts,tp-vendor = <0x38>`, `fts,tp-color = <0x32>`,
`fts,irq-flags = <0x2008>` (level-low, ONESHOT, threaded), reset pulse 10 ms low
(odin-sm8350.dtsi:100-114,170-171; ftsCore.c:109-113). Coordinates arrive in a **ten times panel
space** with no scaling division (fts.c:3914-3921), so the HID front end divides by ten; the
sensor matrix is not needed for touch.

The vendor controller path is FIFO/PIO: `drivers/spi/spi-geni-qcom.c` moves data with
`iowrite32_rep`/`ioread32_rep` and never touches the GPI DMA engine, so the `dmas` phandles in
the SE node are unused. That matches the glue's default (`use_dma = 0`, polled completion).

Implemented and host-tested in `package/FtsProtocol.{h,c}`: hardware register and memory reads
with the dummy-byte rule, FIFO event read with the remaining count in byte 7, `spi4_mode_set`
(five writes in the vendor's order), interrupt clear as the exact raw frame
`{0xFA,20,00,00,29,02}`, system reset (`0x81` boot-from-flash, `0x01` hold M3), controller-ready
wait (matched on the whole byte, see the bring-up section below), sys-info read (208 bytes at
framebuffer address 0), `setScanMode` (`{0xA0,mode,settings}`, two bytes in low power), `.ftb` header validation
with the target-chip check and section arithmetic, the CX/config start-word derivation from the
page counts at offset 280, CRC-8 polynomial 0x9B, and the super-resolution point decode.

```sh
cc -std=c11 -Wall -Wextra -Werror -o /tmp/fts-protocol-tests package/FtsProtocol.c package/FtsProtocolTests.c
fts protocol: all checks passed    # 30+ assertions on exact byte frames, refusals and limits
```

Implemented since, in the same file, as the ten-step burn path: `fts_hold_m3`, `fts_flash_unlock`,
`fts_flash_erase_unlock`, `fts_flash_power_guards`, `fts_flash_set_page_mask`,
`fts_flash_erase_page`, `fts_flash_wait_ready` (200 × 50 ms on the busy bit of the status pair),
`fts_flash_stage` (32-byte DMA chunks at the staging address), `fts_flash_program` (word count
encoded as `bytes/4 - 1`) and `fts_flash_burn_section` wiring them in the vendor's order. Every
frame is asserted byte for byte by `package/FtsProtocolTests.c`.

Still open on the firmware-update path: the `.ftb` image itself, which lives only on the vendor
firmware partition, and whether this panel needs an update at all on first bring-up.

## ACPI cross-check against a real SM8350 firmware table

`Project-Silicium/Silicium-ACPI` @ `2d465ad77c25de908f0ec7bdfcb57f865b61233c` carries the ACPI tables
the vendor firmware of a *sibling SM8350 unit* (venus, Mi 11) exposes, decompiled to 926 KB of ASL.
That is a second, independent source for the same silicon, so the register map this port derived from
the vendor device tree was compared against it.

Confirmed by both sources: UFS host `0x1d84000`, apps SMMU `0x15000000/0x100000`, kgsl SMMU
`0x3da0000`, debug UART `0x98c000`, display `0xae00000`, and the graphics windows `0x3d00000`,
`0x3d60000`, `0x3d90000`, `0x3de0000`. The last one is a fact with consequences: **the GPU clock
controller lives at `0x3d90000` inside the graphics device's window**, not in the GCC's, which is why
`OG_GPU_CX_GDSC`/`OG_GPU_GX_GDSC` (`0x3d9106c`, `0x3d9100c`) cannot be reached through a GCC mapping.

Two differences worth naming rather than smoothing over:

- **ACPI merges, the device tree separates.** One `UFS0` window of `0x1c000` covers host, ICE and
  HWKM; one `0x100000` window covers a GENI wrapper's serial engines, including SE11 at `0xa8c000`.
  So the ADT (which inherits the device tree's per-function tuples) and the ACPI tables can only be
  compared on *coverage*, never on equality.
- **The GPIO device is declared at `0xf100000`.** This port puts the pinctrl *node* at `0xf000000`
  (from the DTS) with the per-pin register block at `REG_BASE 0x100000` - which lands on exactly that
  address. So the earlier correction "SM8350 TLMM is 0xf000000, not the SM8550 0xf100000" needs
  re-reading against the node/pin-block distinction before the firmware's pin programming is enabled.
  `tb_tlmm_ctl()` is offset-based and `OdinBoardTests.c` asserts only the arithmetic shape for precisely
  this reason. odin's own dumped table settles it.

The manifest shape came from the same comparison: `odin/AcpiTables.inf` is a *submodule* file listing
`DSDT.aml`, `Common/SSDT.aml` and `Lahaina/{APIC,FACP,GTDT}.aml` with a `FILE_GUID` every device in
that repository shares - so the SM8350 SoC tables already exist, and only odin's own DSDT is missing.
It has to be dumped from this unit's firmware; the procedure and the checks are in
`uefi-odin/ACPI/README.md`.

## GPU: the packet type was settled before any code was written

The plan had assumed the A660 needed PM4 **type-3** packets, because the catalog's `AdrenoPM4`
component covers only type 4 and 7. Reading the vendor driver says otherwise: every CP command in
`adreno_a6xx.c` is built with `cp_type7_packet` (CP_ME_INIT at line 1008, CP_SET_PSEUDO_REGISTER at
1120, CP_CONTEXT_SWITCH_YIELD at 1133, CP_SET_MARKER at 1255), and the encodings in
`adreno_pm4types.h:176-203` are:

- type 3: `CP_TYPE3_PKT | ((count-1) << 16) | ((opcode & 0xFF) << 8)`, and the driver's own
  `pkt_is_type3` requires the reserved bits `[7:1]` and bit 15 to be zero (`pkt & 0x80FE == 0`);
- type 4: an 18-bit register index plus `count` and **odd parity** bits;
- type 7 (what a6xx uses): `count` in bits[14:0] with `parity(count)` at bit 15, `opcode` in
  bits[22:16] with `parity(opcode)` at bit 23.

So the catalog's coverage is right for this generation, and writing a type-3 path would have been
dead code. What the builder must not skip, from the same file: `count` is the payload size
**excluding** the header; every 64-bit GPU address is written through `cp_gpuaddr` as a low/high
word pair; and address-writing packets are bracketed by `cp_protected_mode(0)` / `(1)`. CP_ME_INIT's
field count is derived from an ordinal mask, so the payload length is computed, not literal.

## PM4 builder, implemented and tested

`package/OdinGpuPm4.{h,c}` is the encoding layer for the graphics command stream, transcribed
from `drivers/gpu/msm/adreno_pm4types.h` and the packet sequences in `adreno_a6xx.c` of the
pinned vendor tree. Ten suites now run with `sh package/run-tests.sh`; `gpu-pm4` covers:

- the odd-parity table (`0x9669` nibble fold), checked against a popcount oracle, because a
  hand-written bit count agrees everywhere except the values these field widths produce;
- type-7 header fields, including that **`count` excludes the header**, that bits [27:24] must
  read zero, and that a memory packet counts the address dwords it will emit
  (`cp_mem_packet(opcode, size, num_mem)`), which is why an indirect-buffer packet is declared
  with size 2 + 1;
- the two-word low/high split for every 64-bit GPU address, and protection as a *tracked
  window*: the driver turns protection off, writes addresses, and turns it back on, so
  `os_finish` refuses a stream that ends with the window open - ending with the CP protected is
  the normal resting state, which is the opposite of the first draft of this file;
- `CP_ME_INIT`, whose declared payload is the constant 11 while the vendor's own mask writes ten
  fields into a zero-allocated 12-dword buffer. The builder keeps the declaration and pads,
  and the test asserts field positions, the padding word and the refusal when a mask would need
  more than the declaration allows.

One finding worth keeping because it looks like a bug in the vendor header: `CP_REG` encodes its
block as `0x4 << 16`, which **is** bit 18 of the register-index field, while `cp_type4_packet`
masks that field to 18 bits and `pkt_is_type4` reads it back as 19 bits and recomputes parity
over what it read. The encoder therefore drops the block and the validator's parity no longer
matches what was written. Nothing on this generation needs the type-4 path - the GMU owns
graphics registers - so `op_type4_enc()` refuses an index with bit 18 set instead of picking a
winner, and the test shows the reader accepting a hand-built 19-bit packet the writer cannot
produce.

```sh
cc -std=c11 -Wall -Wextra -Werror -I package -o /tmp/pm4-tests package/OdinGpuPm4.c package/OdinGpuPm4Tests.c
gpu-pm4: all checks passed   # encodings, refusals, protected-window balance, ME_INIT padding
```

## Brightness transport, corrected against the vendor driver

The display guide's third stage is the brightness transport, and the first thing the port had to
do was stop guessing about it. `package/OdinDisplayBacklight.{h,c}` is the result, with
`techpack/display/msm/dsi/dsi_panel.c` (5236 lines) and `drivers/gpu/drm/drm_mipi_dsi.c` as the
sources.

Three facts changed the shape of the code:

- **the level is not scaled.** `dsi_panel_update_backlight` bounds it at `0xffff` and hands it to
  `mipi_dsi_dcs_set_display_brightness` as-is (dsi_panel.c:562-588). The board's range is 2..4095
  (xiaomi-sm8350-common.dtsi:282-286, now read first-hand: TE gpio 82 and reset gpio 24 came out
  of `[R]` into `[V]` with it). An earlier `db_backlight_to_dcs()` in `OdinDisplayBoard.h` claimed
  DCS 0x51 is 8-bit and compressed 2..4095 into 0..255 - quietly discarding 3840 of the panel's
  levels. It is gone, replaced by `db_backlight_wire_level()`.
- **this panel inverts DBV.** `qcom,mdss-dsi-bl-inverted-dbv` is set (panel dtsi:39) and the driver
  exchanges the level's two bytes when it is (dsi_panel.c:583-584). The DRM helper then writes the
  payload low byte first (drm_mipi_dsi.c:1057-1061). The two rules cancel, so **the level appears
  big-endian on the link**: 100 leaves as `51 00 64`, `0x0F2C` as `51 0F 2C`. A port that knows
  only one of them sends a packet that looks entirely plausible and is wrong - 100 would be
  `51 64 00`, i.e. level 100 at the other end of the range.
- **two holds happen before the transport is touched.** An unchanged level is recorded and dropped
  (dsi_panel.c:659-661). And `qcom,bl-update-flag = "delay_until_first_frame"` (panel dtsi:40,
  parsed at :2567) means the *first* change waits until a frame has been queued - on a command-mode
  panel that is the difference between the first frames arriving at the right level or the wrong
  one. Both are modelled as state, with counters, because both are about real packets.

Also settled from the same reading: odin's panel sets no `qcom,bl-dsc-cmd-state`, so the driver's
default keeps the brightness write in high-speed mode; the LP-mode path exists in the layer because
it is a panel property, not a constant. The `mi,HBM` and clone bands (1..2047, threshold 2047,
clone 8191 at panel dtsi:684-701) are recorded but **not** modelled - their consumers are Xiaomi
extras outside `dsi_panel.c`, so a level above the board's maximum is refused rather than assigned
to a band by guesswork. The demura and dc-vi follow-up writes (dsi_panel.c:588-592) and the AOD
0x51 hold are open for the same reason.

```sh
cc -std=c11 -Wall -Wextra -Werror -I package -o /tmp/bl-tests package/OdinDisplayBacklight.c package/OdinDisplayBacklightTests.c
display-backlight: all checks passed   # eleven suites in total, sh package/run-tests.sh
```

## Power rails: what feeds each subsystem, and in what order

XNU has no regulator framework, so the board's supply properties cannot be read the way a Linux
driver reads them - they have to be *known*. `package/OdinPowerBoard.{h,c}` is that knowledge,
transcribed from three files of the pinned vendor tree, with the row-to-line mapping asserted by
`package/OdinPowerBoardTests.c`.

| consumer | signal | rail | declared on this board |
| --- | --- | --- | --- |
| storage | `vcc` | pm8350_l7 | 2504000..2950000 uV, 800000 uA (xiaomi-sm8350-common.dtsi:124-126) |
| storage | `vccq` | pm8350_l9 | 900000 uA, **no level declared** (:131-132) |
| storage | `vccq-parent` | **pm8350_s12** | 210000 uA (:137-138) |
| display | entry 0 `vddio` | display_prim_vddi | fixed, tlmm **42**, regulator-boot-on, 1800000 uV, 60700/80 uA (odin-sm8350.dtsi:37-41) |
| display | entry 1 `vddd` | display_prim_vddd | fixed, tlmm **83**, boot-on, same levels (odin-sm8350.dtsi:45-49) |
| display | entry 2 `avdd` | L13C | 3000000 uV, 10000/0 uA |
| input | `vdd` | L2C | no level or load declared in these files (odin-sm8350.dtsi:93) |
| input | `avdd` | touch_avddsource_vreg | fixed, tlmm **132**, 3008000 uV, boot-on **and always-on** (:81-85, :55-58) |

Three things in that table are worth stopping at:

- **`vccq` has a parent supply.** `qcom,vccq-parent-supply = <&pm8350_s12>` is not visible from
  the UFS controller node, and `opb_enable()` refuses pm8350_l9 until pm8350_s12 is up - and the
  subsystem gate re-checks the parent rather than trusting a bit a caller may have set.
- **the panel's supplies are an ordered list**, not a set: vddio, then vddd, then avdd, each with
  a two-millisecond sleep before off and after on. Those numbers are the driver's own pacing.
- **two fixed rails are `regulator-boot-on`**, so a warm handoff from vendor firmware already has
  them enabled. The state model starts from that, which is what makes `opb_can_enable_panel()`
  report only `L13C` as missing instead of demanding GPIO writes that already happened.

Undeclared values stay undeclared: `vccq`'s level and `L2C`'s level and load are recorded as
zeros, and no gate treats a zero as a default. The note is repeated in `dts/sm8350.dtsi` beside
the UFS node, since that is where someone enabling storage will look.

Still open in this area: no PMIC *access* path exists for SM8350 here (this layer says what to
raise, not how to write the PMIC), and battery, charger and suspend/resume are not inventoried.

```sh
cc -std=c11 -Wall -Wextra -Werror -I package -o /tmp/power-tests package/OdinPowerBoard.c package/OdinPowerBoardTests.c
power-board: all checks passed   # twelve suites in total
```

## Release preflight, and the eight-core gap it exposed

`scripts/package.sh --check` was run for the first time on this board. Two things came out of it.

**The board is structurally sound.** On a scratch copy with `board.example` lifted, the release
path resolves its dependencies, identifies the OS profile's remote IPSW
(`iPad_Pro_HFR_17.7.11_21H461_Restore.ipsw`), accepts `odin_defconfig` as the kernel
configuration, and enumerates the patch series - 60 patches in the order arch, SoC, OS, device -
then stops before building. The committed board refuses with an explicit message instead:

```
unixnu: ... UniXNU-odin is an EXAMPLE device repository (example = true in board.toml);
copy it and fill in a real board
```

That refusal is the tooling's own statement of what is missing, and it is the accurate one:
`Binaries/odin` and `odin/DSDT.aml` are still unmeasured. The storage geometry, the DRAM size and
the root volume UUID were measured afterwards (see "Device measurements"). Nothing in the chain is
broken; the inputs are incomplete. The deps step left
the profile's build inputs on the host (`out/ipsw/21H461/`: the 46 MB decompressed kernelcache,
`DeviceTree.j120ap.im4p`, two trustcaches), so prelink and payload have their inputs.

**The eight-core gap.** Enumerating the series made it visible that nothing raised XNU's CPU
limit for this SoC: the pinned source reserves `MAX_CPUS 4` in the target block
(`pexpert/pexpert/arm64/board_config.h:137`) and takes the CPU number from Affinity0 unless
`HAS_CLUSTER` is set (`osfmk/arm64/start.s:146`), while SM8350 has eight cores numbered in
**Affinity1** - the vendor cpu nodes carry reg 0x0, 0x100, ... 0x700, which this feed's own
`dts/sm8350.dtsi` repeats. Without the correction XNU would reject the secondary cores.
`UniXNU-sm8350-common` now carries `patches/xnu/native-smp-secondary.patch` in its series,
generated from the fetched feed and verified with `patch -p1 --dry-run`; `MAX_CPU_CLUSTERS` is
left at the base value because that is what the SM8550 port leaves it at, and nothing here claims
more than that.

```sh
cd ../UniXNU && python3.13 ./unixnu fetch -D ../UniXNU-odin            # ssh rewrite, see above
cp -R ../UniXNU-odin ../UniXNU-odin-probe                               # scratch, example lifted
(cd ../UniXNU-odin-probe && bash scripts/package.sh --os ipados-17.7.11-21H461 --check)
# == check done: 60 patches, configuration odin_defconfig, OS ipados-17.7.11-21H461
```

## GPU power and clock observation, staged and gated

`package/OdinGpuPowerBoard.{h,c}` follows the SM8550 port's `GpuPowerBoard.h` pattern - staged,
read-only, each stage running only if the previous one showed its prerequisite on - because reading
a graphics block whose clock or rail is off does not return an error on this hardware, it can hang
the bus and reset the machine. The tests assert the negative property directly: with the GCC AHB
branch off, the number of reads issued to GPUCC, the Adreno SMMU and the graphics window is zero.

Stages: GCC AHB branch -> CX domain (then its GMU and SMMU-vote branches) -> GX domain (then its
GMU branch) -> `RBBM_STATUS`, only with GX up -> the SMMU's identity, last fault and the gfx
stream's own mapping, scanned only inside global space 0 (the SMR and S2CR arrays), which is where
the SM8550 probe found its abort on the first group-1 read.

Offsets are SM8350's own, from `gpucc-lahaina.c` and the device tree, and the SM8550 comparison is
the reason this file exists rather than being a copy:

| register | SM8550 | SM8350 |
| --- | --- | --- |
| `gpu_cc_ahb` | 0x911c | **0x1078** |
| `gpu_cc_cx_gmu` | 0x913c | **0x1098** |
| `hlos1_vote_gpu_smmu` | 0x7000 | **0x5000** |
| CX / GX GDSC | 0x9108 / 0x905c, in the clock driver | **0x106c / 0x100c, and not in the clock driver at all** |
| GCC `gpu_cfg_ahb` | 0x71004 | 0x71004 (the one that carries over) |

The GDSC row is a structural difference, not a numeric one: `gpucc-lahaina.c` declares no
`struct gdsc` at all, because on SM8350 the power domains are `qcom,gdsc` nodes in the device tree
with absolute addresses (0x3d9106c, 0x3d9100c) - which is what `dts/sm8350.dtsi` already carries.

The GPU source-clock votes *are* read, and only because they were checked first:
`gcc_gpu_gpll0_clk_src` is `enable_reg = 0x52000, enable_mask = BIT(15)` and
`gcc_gpu_gpll0_div_clk_src` is BIT(16) (gcc-lahaina.c:2248-2270) — the same word and the same bits
the SM8550 port uses, so this is one case where the generations agree. Two lines below them,
`gcc_gpu_memnoc_gfx_clk` sits at 0x7100c where SM8550 has 0x71010, and `gcc_gpu_snoc_dvm_gfx_clk`
matches at 0x71018: agreement in one place is not evidence of agreement in the next. An unverified
bit stays unread, because a bit decoded through the wrong mask looks exactly like one decoded
through the right one.

```sh
cc -std=c11 -Wall -Wextra -Werror -I package -o /tmp/gpub-tests package/OdinGpuPowerBoard.c package/OdinGpuPowerBoardTests.c
gpu-power-board: all checks passed   # thirteen suites: sh package/run-tests.sh
```

## Wi-Fi's open question closed, and a device the port had not listed

The record carried "wil6210 enabled under a disabled PCIe root (contradiction noted, unresolved)".
The two files say it plainly once they are read against each other: the family overlay enables the
WiGig device (`xiaomi-sm8350-common.dtsi:204-206`, with `qcom,wireless-fw-name = "idt9412.bin"` - a
WiGig image - on the node just above), and the odin overlay disables the root port it hangs off
(`odin-sm8350.dtsi:708-714`, `&pcie1` and `&pcie1_msi` both `disabled`). It is not a contradiction
but a family file serving two SKUs: on this unit the WiGig node is dead, and the WLAN that matters
is the QCA6490 on `pcie0`.

Same read, new finding: **`&qupv3_se2_spi` is enabled on odin** with `ir-spi@0`, compatible
`ir-spi-led`, `spi-max-frequency = <19200000>` (`odin-sm8350.dtsi:716-725`). A consumer-IR receiver
owns serial engine 2 and its pin group, so SE2 is not free for anything this port wants to add, and
the touch engine's placement on SE11 is a deliberate non-collision rather than luck.


## Device measurements (2026-11-05, unit 11b5d7c3)

The unprivileged Android shell is walled by SELinux: dmesg, `/proc/partitions`, `/proc/cmdline`,
the device tree and block sysfs are all denied, and `adb root` is refused on a user build, so these
were read from a one-shot `fastboot boot` of TWRP 3.7.0 (`twrp-3.7.0_11-0-odinx.img`) that writes
no partition. `facts/` holds the raw output and is git-ignored.

| Fact | Value | Source |
| --- | --- | --- |
| Product / SKU | odin / odin, model 2106118C | `getprop` |
| Build | `Xiaomi/missi/missi:17/CP2A.260605.016/...:user`, verifiedbootstate orange, flash.locked 1 | `getprop` |
| HW | hwversion 7.9.0, cpuid 0x740e2934, hwlevel MP | cmdline |
| Slot | `_a`, slot-count 2 | cmdline, fastboot |
| eUFS part | Samsung KLUEG8UHDC-B0E1, rev 0200 | `sys/class/scsi_device/*/device` |
| UFS logical block | 4096 B on LUN sda (erase-block-size 0x1000) | `queue/logical_block_size` |
| userdata | sda33: start 23740416, size 471015384 in 512-B sectors -> first_lba 2967552, last_lba 61844474 in 4096-B LBAs | sysfs, GPT entry 61 |
| userdata cross-check | `partition-size:userdata` 0x38263FB000 = 241159876608 B = 58876923 x 4096 | fastboot |
| super | GPT entry 56, LBAs 698368..2926591 (2228224 x 4096 = 8.5 GiB) | GPT dump |
| boot_a | sde12, 393216 sectors = 192 MiB, sha256 `e0c67f73...4fa6889` | sysfs, `dd` |
| boot image header | `header_version = 3` (u32 at offset 40); kernel_addr, tags_addr and page_size are zero or junk, because v3 keeps the kernel, cmdline and page size in vendor_boot | `facts/boot_a.img` |
| DRAM | reg `<0x0 0x80000000 0x0 0x39700000 0x0 0xc0000000 0x1 0xc0000000>`, ddr_device_type 0x08 | applied DT |
| DRAM size | 7.897 GiB of a full 8 GiB window (hole 0x6900000 at 0xB9700000..0xC0000000); MemTotal 7378824 kB | DT, `/proc/meminfo` |
| Panel | `qcom,mdss_dsi_k8_42_02_0a_dsc_cmd`, mi,panel-id `<0x4b38 0x420200>`, oled_panel_id K8_0A | applied DT, cmdline |
| Board DTB | model "Odin based on Qualcomm Technologies, Inc SM8350", compatible `qcom,lahaina-mtp`, `qcom,lahaina`, `qcom,mtp` | applied DT |
| Root volume UUID | 04769D26-2CA0-4825-B443-E2E5F88300F2, volume `DawnUpdate21H461.J120J121J207J208OS`, role System | `diskutil apfs list disk23` on IPSW member `044-76040-038.dmg` |

The applied DT also carries the complete k8 panel node (timings, DCS sequences, TE/ESD GPIOs), so
the panel XML set can be generated from `facts/odin-fdt.dts` instead of the vendor dtsi alone.

### Vendor UEFI volume (2026-11-06, same unit)

`fastboot boot` of the same recovery gave a byte-exact read of `xbl_a` (`facts/xbl_a.img`,
sha256 `14ef0bd648b68f476a6cc4aed49453e5476c1375017da9e8d2940e03ef225264`, 8 MiB). The whole
UEFI is in it, and the earlier assumption that it sits in `abl` is wrong:

| Fact | Value | Source |
| --- | --- | --- |
| XBL layout | ELF, 15 program headers, one EDK II FFS2 volume at 0x93000, 2564096 bytes | UEFI header walk, `UEFIExtract` |
| Volume contents | SEC core, DXE core, 2 nested FV images, 91 DXE drivers, 51 freeform files | `UEFIExtract` dump |
| Nested volumes | GUID-defined sections with GUID `e91f301d-79be-5343-91c2-d23bc959ae0c`, gzip payload | section headers |
| ABL | 2 MiB, one 196608-byte FV holding a single LZMA-compressed `LinuxLoader` - no DXE driver, no panel XML | `facts/abl_a.img` |
| Drivers present | `UFSDxe`, `DisplayDxe`, `EnvDxe`, `I2CDxe`, `GpiDxe`, `SPIDxe`, `PILDxe`, `TzDxeLA`, `QcomChargerDxeLA`, `HALIOMMUDxe`, `ClockDxe`, `ICBDxe`, ... | `facts/xbl-fv/fv_outer.bin.dump` |
| odin panel description | `Panel_K8_42_02_0a_amoled_dsc_cmd.xml`, FFS GUID `6FF4EF1B-166B-4D80-B27D-4A31E6D3B298` | freeform file in the volume |
| Raw config files | `uefipil.cfg` 21E9BDD9-, `QcomChargerCfg.cfg` 45FE4B7C-, `BATTERY.PROVISION` F780C779-, `SecParti.cfg` A1E235DE- | same GUIDs as the venus package's `RAW.inc`, byte for byte |
| Generated binaries | 94 AArch64 modules with `.inf`/`.depex` wrappers, 51 raw files, written to `Binaries/odin` | `scripts/import-odin-uefi.py` |

Two k8 descriptions exist in the image and they disagree. The freeform file in the volume - the
one `DisplayDxe` reads - matches this board's device tree exactly: vertical porch 2000/2704,
DSC slice 1080x12, one slice per packet, profile 8, 60 Hz, 1100000000 bit-clock, 4 lanes. The
other, a single-line copy in the ELF's data area, carries slice height 40, profile 4 and porches
20/8, which no odin timing uses. The volume copy is the authority and is what the FDF points at.

### Recovery kernel log and the vendor firmware blobs (2026-11-06, same unit)

The same one-shot recovery boot yields a real kernel log (`facts/dmesg-recovery.txt`, 3391 lines),
which the production shell never allows. Three open inputs closed with it:

| Item | Evidence |
| --- | --- |
| Touch driver on this board | `[ FTS ] fts_probe: driver spi ver: 5.2.4.1`, `SPI interface...`, and an input device registered at `/devices/platform/soc/a8c000.spi/spi_master/spi2/spi2.0/input/input3` - the SE11 window, the SPI master index and a working frame path, observed rather than transcribed |
| Touch firmware identity | `parse_dt:fw_name: st_fts_k8.ftb`, `limit_name: stm_fts_production_limits.csv`, `tp vendor: 56`, `tp color: 50`, `fod-lx:4180 fod ly:16810 fod size:2420/2410` |
| Wi-Fi and Bluetooth SKU | this unit's applied device tree has `wlan: qcom,cnss-qca6490@b0000000` with `compatible = "qcom,cnss-qca6490"` and `bluetooth: bt_qca6490`, so the chip is QCA6490, not `wil6210`; `cnss_wlan_region` is reserved in the same tree |

`st_fts_k8.ftb` was pulled read-only from the mounted vendor image: 124072 bytes, SHA-256
`dedfe0fd65d0801d2d7a557f6d87d01fa1fe6d341494a565f28fa623d5144c79`, with
`stm_fts_production_limits.csv` (25982 bytes) beside it. Both live in `facts/`, which is ignored.

Parsed through `package/FtsProtocol.c`, the real header reads:

| Field | Value | Check |
| --- | --- | --- |
| signature | `0xAA55AA55` | accepted |
| format version | 1 | accepted |
| target chip bytes | `0x36 0x40` | equals `FTS_DCHIP_ID_0/1`, so the chip ids this port took from `ftsHardware.h` describe this board's own image |
| section sizes | code 120404, panel config 3600, CX 0, image config 0 | sum 124004 = file size - 64 header - 4 trailing CRC, so `fts_ftb_check`'s payload arithmetic matches the file |
| page counts at 280 | bytes `44, 1, 2, 1` | CX base 46080 words (0xB400), config base 48128 words (0xBC00) |

Those page counts exposed a defect of the same class as the ready-event one: the port read them as
four 32-bit fields, so the code count came out as `0x0102012C` and the CX base landed hundreds of
thousands of pages past the real one. `ftsFlash.c:512-516` indexes them as single bytes with
`index++`, and the fallback to the fixed bases triggers when **any** of the four is zero, not when
their sum is. Both rules are now implemented and pinned by the suite.

## Firmware preflight and the Mu checkout inputs (2026-11-06)

`docs/porting/packaging.md` describes the firmware step as download → extract → generate → check, and
`docs/porting/uefi-firmware.md` shows the Mu-Silicium layout the build reads. Both are now satisfied
for odin. The chain runs on this host without an archive and each entry exits 0:

| Preflight entry | What it did here |
| --- | --- |
| `scripts/download-odin-firmware.py` | `board.toml [firmware.image] is unset; this unit's facts/ dump already matches proprietary-files.txt (2 pinned input(s)), so the archive is not needed` |
| `scripts/extract-odin-firmware.py --delete-archive` | `board.toml [firmware.image] is unset and facts/ already matches proprietary-files.txt: nothing to extract from an archive` |
| `scripts/import-odin-uefi.py` | re-sliced the volume at 0x93000 from `facts/xbl_a.img`: 94 AArch64 modules, 51 raw files, `Binaries/odin already matches` |
| `scripts/check-odin-firmware.py` | re-hashed `Binaries/odin` against `manifest.json`, resolved every `DXE.inc`/`APRIORI.inc` INF, compared `Resources/Configs/odin.toml` with the board's own `MemoryMapLib` rows: `all checks passed` |

The two archive scripts are the sheng mechanism (`concurrent.futures` over 8 MiB ranges, an ETag
pin, a per-range SHA-256 in `*.tgz.ranges.json`, MD5 then SHA-256 over the whole body, then a
streaming tar that keeps only `xbl*/uefi*/abl/aop*/devcfg/hyp/tz/dtbo/boot/vendor_boot/init_boot`
plus the small flash scripts and `md5sum.xml`/`partition.xml`/`android-info.txt`, deletes the archive
and records `porting-inputs.json`). Two differences are odin's own:

| Rule | Reason |
| --- | --- |
| MD5 is the mandatory check, SHA-256 optional | Xiaomi publishes one MD5 per MIX 4 fastboot package and no SHA-256; when only the MD5 is pinned the script prints the measured SHA-256 to record before the extraction deletes the archive |
| unset `[firmware.image]` skips if `facts/` already matches, otherwise refuses | the alternative is a guessed URL, and the Mi MIX 4 line is China-only (`CNXM`), so no archive was confirmed from the CDN for the revision this unit runs (newest stable for the line: `OS1.0.8.0.UKMCNXM`, Android 14) |

`scripts/odin_firmware_inputs.py` holds that second rule in one place; it was probed with synthetic
boards so the skip is only claimed when every required full-length digest matches (missing file,
wrong digest and optional-only pins each report False).

| File added to `uefi-odin` | Provenance | SHA-256 | Read by |
| --- | --- | --- | --- |
| `BootShim/BootShim.S` | vendored byte-for-byte from `UniXNU/uefi-sheng@66421cb7bb5694843aec8de1ca3d1de4c20cca38` | `e3c053fe31bda28780c048b7144cdd407576234bd344bcc2f405f6a985aeb552` | `scripts/unixnu/bootimg.py` compiles it and asserts `_Payload` is the last shim byte |
| `Resources/Scripts/mkbootimg.py` | same, byte-for-byte | `55037fd1a6d6cd861add76c2083d5d4321373bf714acae3f6a40deb004c27d47` | `cli.need_uefi` uses its presence to decide whether a directory is a Mu-Silicium checkout |
| `Resources/Configs/odin.toml` | authored here from the board's own `MemoryMapLib` rows | - | `[uefi_fd] base = 0x9FD00000 size = 0x00200000`, `[boot_image] header_version = 1` |

Consumed through UniXNU's own code rather than asserted: the shim is 192 bytes with `ARMd` at offset
56, and the boot-image header it produces carries size `0x2000c0` at `0x9fd00000` - the exact FD
length `[uefi_fd] size` demands, since `bootimg build` refuses any other.

`board.toml [firmware]` now declares the checkout: four submodules (`Common/Mu`,
`Common/Mu_OEM_Sample`, `Silicium-ACPI`, the pinned openssl tree - not `Binaries`, because odin is
absent from `Project-Silicium/Device-Binaries` and its modules come from the importer), the inherited
`Resources/MuPatches/Gic-Spurious.patch`, and twelve `PACKAGES_PATH` entries. Two later corrections,
both in "The first EDK II build" below: the preflight is six entries now, and that patch is not in the
checkout, so `[firmware] patches` is empty.

One host constraint the build inherits: every one of these scripts, and UniXNU's own TOML loader,
needs `python3` ≥ 3.11 for `tomllib`. This Mac resolves plain `python3` to Apple's 3.9 build, so the
build has to run with a `python3` that points at `/opt/homebrew/bin/python3.13` first in `PATH`.

## The authored DSDT, and the two errors its checker found (2026-11-06)

`odin/DSDT.aml` cannot be dumped (measured above), so `uefi-odin/ACPI/Platforms/Xiaomi/odin/DSDT.asl`
was written from this unit's applied device tree and compiled with `iasl -sa`. `scripts/check-odin-dsdt.py`
is the part that makes it a fact rather than a guess: it recompiles the source, refuses a committed
`.aml` that differs by a byte, decompiles and recompiles again to prove the round trip, and rejects
any register window or interrupt that `facts/odin-fdt.dts` does not state.

| Check | Result |
| --- | --- |
| `iasl -sa DSDT.asl` | 0 Errors, 0 Warnings, 1189 bytes |
| devices | 16: 8 `ACPI0007` CPUs (the tree declares exactly 8 `device_type = "cpu"` nodes) plus UFS0, MMU0, MMU1, UARD, URS0, URS1, GPU0, GIO0 |
| windows and interrupts | 18 memory windows and 5 interrupts, every one matched to a node's `reg`/`interrupts` tuple, with the single documented exception below |
| decompile and recompile | reproduces the same bytes |
| first draft | **failed twice on the SPI-to-ACPI conversion**: `0x164` was written as `0x194` (correct `0x184`) and `0xd0` as `0x100` (correct `0xf0`). The rule is SPI plus the 32 interrupt offset, which UFS confirms independently: tree `0x109` gives `0x129`, and the published MTP table carries `0x00000129` for the same controller |
| the one exception | `GIO0` at `0x0F100000/0x00300000`. The tree names the node `pinctrl@f000000` with `reg = <0xf000000 0x1000000>`; the pin registers begin at the vendor driver's `REG_BASE` `0x100000` inside it, and both published SM8350 tables declare exactly that pin block. Node view and pin view, one block |

Two more claims the tree corrected while drafting, both recorded in the table's own comments:

| Claim | What this unit's tree says |
| --- | --- |
| the first GENI wrapper sits at `0x0a600000` (as the published tables state) | `0xa600000` is the DWC3 controller (`androidboot.usbcontroller=a600000.dwc3`); `qupv3_0_geni_se@9c0000` is the wrapper's own window and its engines live at `0x980000..0x99c000`, so the table declares `0x9c0000/0x2000` and the console engine separately |
| the GPU clock controller is inside the graphics device | `qcom,kgsl-3d0` claims `isense_cntl` `0x3d8b000/0x2000` and `rscc` `0x3de0000/0x10000`; `0x3d90000/0x9000` belongs to a separate node, `clock_gpucc: qcom,gpucc@3d90000`. The clock controller is deliberately not declared at all, because this board has no ACPI driver for it and the votes go in from `package/OdinGpuPower.c` |

`check-odin-dsdt.py --require` is the fifth entry of `[firmware] preflight`; run without `--require`
it prints `skipped` and exits 0 on a machine that has neither acpica nor `facts/`, because the
committed `.aml` builds regardless.

## The vendored checkout files, compared with upstream Mu-Silicium (2026-11-06)

`uefi-odin` carries three files the Mu-Silicium layout puts outside the board package. Both variants
of that question are now measured against `Project-Silicium/Mu-Silicium` as it stands today:

| File | Upstream | What this port uses | Consequence |
| --- | --- | --- | --- |
| `BootShim/BootShim.S` | sha256 `0f412999b77f8daa884d0a26b3875306b1387c9e40cd599caadb060c252075a4` | `e3c053fe31bda28780c048b7144cdd407576234bd344bcc2f405f6a985aeb552` (from `UniXNU/uefi-sheng@66421cb7…`), **different** | the fork's shim is the stricter one: it walks the FD range with `dc cvac`, then `ic iallu` with `dsb sy`/`isb` before `br x5`, and it reports the ARM64 header's Image Size as `FD_SIZE + (_Payload - _Head)` rather than `FD_SIZE` alone. Odin keeps the fork's copy, because that is the shim a SM8xxx board actually boots with, so a real checkout must be overwritten with it, not taken as-is |
| `Resources/Scripts/mkbootimg.py` | sha256 `55037fd1a6d6cd861add76c2083d5d4321373bf714acae3f6a40deb004c27d47` | the same value, **identical bytes** | the vendored copy is a no-op against upstream, which is the cheapest confirmation that the packer this board's `[boot_image]` keys are written for is the packer the checkout ships |
| `Resources/Configs/odin.toml` | upstream has no `odin.toml`; its `venus.toml` reads `base = 0x9FD00000`, `size = 0x200000`, `kernel_compression = "gzip"`, `append_dtb = true`, `header_version = 1` | odin's own file, derived from this board's `MemoryMapLib` rows (`FD Reserved 0x9FC00000/0x100000`, `UEFI FD 0x9FD00000/0x200000`) | the values agree with the sibling SM8350 board's, and that is a cross-check rather than a copy: they were taken from odin's own map first. It also corrects the earlier note in this file that said venus's config "is the shape only, not its values" |

## The eight cores, read from this unit (2026-11-06)

`facts/odin-fdt.dts` names every core `qcom,kryo`, which says nothing about the cores themselves, and
the SoC feed's `sm8350.dtsi` had filled that gap with a guess: seven `arm,cortex-a78` plus one
`arm,cortex-x1`, with no capacity or frequency-domain information. The applied tree carries both
fields, so the split is measurable rather than inferable:

| Affinity | `capacity-dmips-mhz` | `qcom,freq-domain` | `dynamic-power-coefficient` | Cluster |
| --- | --- | --- | --- | --- |
| `0x0`, `0x100`, `0x200`, `0x300` | `0x400` | `<0x03 0x00 0x04>` | `0x64` | 4x Cortex-A55 (silver) |
| `0x400`, `0x500`, `0x600` | `0x79a` | `<0x03 0x01 0x04>` | `0x1f3` | 3x Cortex-A78 (gold) |
| `0x700` | `0x800` | `<0x03 0x02 0x04>` | `0x2f8` | 1x Cortex-X1 (prime) |

That is the documented SM8350 layout, and it is the layout the eight `cpu@` unit addresses in the feed
already used, so `dts/sm8350.dtsi` now states the three compatibles and repeats the capacities and
domains the tree gives. Two consequences worth recording: the previous version claimed four more A78s
than the silicon has, and a kernel that sees eight identical cores has nothing with which to keep a
thread off the prime - `capacity-dmips-mhz` is the only per-core number the tree offers. Pin:
`UniXNU-sm8350-common@7fffe977373f39ed0d06e9fd4fbf56688704c7e1` (tag `v0.3.1`), recorded in
`feeds.toml` and rewritten by `unixnu fetch` into `unixnu.lock`.

## The first EDK II build of odin's firmware volume, and the boot image (2026-11-06)

Command, against a real checkout rather than the board-only overlay:

```sh
cd UniXNU && ./unixnu firmware -D ../UniXNU-odin --uefi ../Mu-Silicium -j 8
cd UniXNU && ./unixnu bootimg -D ../UniXNU-odin --uefi ../Mu-Silicium \
  --dtb out/odin/ipados-17.7.11-21H461/odin/tree/build/odin/odin.dtb
```

| Output | Value |
| --- | --- |
| `Build/odinPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd` | 2,097,152 bytes = `0x200000`, exactly `[uefi_fd] size`, sha256 `4562fe592a4a841cba3d30d4bb73f7896241a41bad1248a6e3631d93a289bb46` |
| modules | 165 `Building ...` lines, `FVMAIN.Fv` 0x897000 packed as LZMA `FVMAIN_COMPACT.Fv` inside the FD |
| the authored table | `DSDT.aml`'s 1189 bytes occur verbatim in `FVMAIN.Fv` at offset 6918624, so `RuleOverride = ACPITABLE odin/AcpiTables.inf` really consumed this board's table; they do not occur in the FD itself because that FV is compressed |
| `boot/boot.img` | 1,134,592 bytes, sha256 `d845308eb99cc5af11a8247f8cee39c787daa1220251b943be71d7432cef356e` |
| `boot/boot.json` | header v1, `kernel_address 0x8000`, `tags_address 0x1e00000`, shim 192 bytes, `dtb_sha256 87cb01d8…`, empty ramdisk, `hardware_tested = false` |
| DTB | 6,955 bytes, compiled by the new sixth preflight entry `scripts/build-odin-dtb.py`, 0 dtc warnings |

Four things the build corrected, none of them visible from the board repository alone:

| Finding | Evidence | Fix |
| --- | --- | --- |
| The preflight scripts resolved the board root from `__file__`, which is the *device* repository only when run in place. The build driver copies `scripts/` into the build tree and runs them there, so the first real run died on `proprietary-files.txt: No such file or directory` inside `tree/` | traceback in `logs/firmware-preflight.log` | every script now takes its root from `$UNIXNU_DEVICE`, falling back to `parents[1]`; `import-odin-uefi.py`'s `../uefi-odin` default moved from `ROOT` to `ROOT.parent` to match |
| `Silicon/Silicium/SiliciumPkg/SiliciumPkg.dsc.inc:13` puts `-D ENABLE_SECUREBOOT=$(ENABLE_SECUREBOOT)` into every CLANGPDB compile. Left undefined, the expansion is the bare word `ENABLE_SECUREBOOT=`, which GNU make reads as an assignment prefix and hoists off the recipe line - leaving `-D -D` and clang's `no such file or directory: 'ENABLE_SECUREBOOT='` on the first module | `cc_resp.txt` of `SiliciumPkg/Library/MemoryInitPeiLib` shows `-D CLANG -D -D __DEPRECATED_AARCH64_4K_RUNTIME_GRANULARITY`; the working modules show `-D ENABLE_SECUREBOOT=0` | `[firmware.defines] ENABLE_SECUREBOOT = 0`, which is upstream's own default in `build_active_devices.sh` and the value the shared include's `!if (ENABLE_SECUREBOOT) == 0` branch expects on an unmodified vendor XBL |
| `[bootimg] dtb` had no producer, although `docs/porting/packaging.md` says a firmware preflight script builds it | `bootimg: device tree (--dtb) not found: None` | `scripts/build-odin-dtb.py` added as the sixth preflight entry; it finds the SoC feed by matching `feeds.toml`'s pin against `git rev-parse HEAD` in `../UniXNU/out/feeds/UniXNU-sm8350-common-*` or the sibling clone, compiles `device:dts/odin.dts` with `[device_tree] include_dirs`, and refuses any dtc warning |
| `board.toml` inherited `Resources/MuPatches/Gic-Spurious.patch` from the sibling records, but that file is not in the Mu tree | `ls Resources/MuPatches/` gives Auth-Service, Boot-Manager, Timer, Usb-Bus only; `find` over the checkout and a public search turn up no `Gic-Spurious.patch` | `[firmware] patches = []` with the reason recorded, so the build is not gated on a file that does not exist; the behaviour it carries (masking an acknowledged level interrupt with no handler, which otherwise re-fires and starves the CPU) is listed as a gap |

`[board] example` is now `false`. It was a placeholder lock, and every input it was holding is
measured: the memory map from this unit's `xbl_a`, the userdata geometry from `/sys/class/block/sda33`
and `fastboot getvar`, the root volume UUID from the APFS volume of the selected IPSW, and the DSDT
from the applied tree of unit 11b5d7c3. The platform seed stays out of the repository: it is a
`--unique-chip-id` argument per run.

Host prerequisites the build added to this machine, because the Mu checkout does not work without them:

| Need | What worked here |
| --- | --- |
| EDK II Python tooling (`pip-requirements.txt`) | `pip3.13 install --user --break-system-packages -r Mu-Silicium/pip-requirements.txt`. `python3 -m venv` fails at `ensurepip` on this Homebrew interpreter, so the user site is the only route tried that completes |
| The four `[firmware] submodules` | shallow clones over SSH: `mu_plus` and `mu_oem_sample` at the pins in the index, `Silicium-ACPI` at `f50bc115…`, openssl at the pinned `67b5686b…`, and `Mu_Basecore` at `64f4789…` fetched into its existing git dir. HTTPS clones time out on this network, so `unixnu fetch` and `git submodule update` both need `url.git@github.com:.insteadOf https://github.com/` |
| The ACPI overlay | `cp -R uefi-odin/ACPI/Platforms/Xiaomi/odin Silicium-ACPI/Platforms/Xiaomi/`, which is what `odin.dsc:95`'s `odin/AcpiTables.inf` resolves through `{uefi}/Silicium-ACPI/Platforms/Xiaomi`; `check-odin-dsdt.py` now prefers the installed copy over the authored one so a stale overlay is caught |

## The first `fastboot boot` of odin's firmware, on unit 11b5d7c3 (2026-11-06)

Every run below is a one-shot temp boot: nothing was written to any partition, and the phone is back in
Android now. The ABL's answer and where it came back to are the only host-side observations available.

| Image | Bytes | ABL answer | State ~20 s later |
| --- | --- | --- | --- |
| FD only, empty ramdisk (`header_version 1`, gzip shim+FD, DTB) | 1,134,592 | `Sending OKAY`, `Booting OKAY` | back in fastboot |
| FD + 192 MiB payload volume | 202,461,184 | `Sending OKAY`, then `Booting ERROR: usb_read failed` / `FAILED (Status read failed)` | back in fastboot |
| FD + 80 MiB payload volume, panic screen patched in | 85,020,672 | `Sending OKAY` (1.9 s), `Booting OKAY` | back in fastboot |
| control: the same TWRP image that produced every measurement in this file | 201,326,592 | `FAILED (remote: 'Failed to load/authenticate boot image: Load Error')`, twice | stays in fastboot |

What the four rows fix:

| Finding | Evidence | Consequence |
| --- | --- | --- |
| ~~The temp-boot staging buffer is the boot partition's size~~ **withdrawn the same day**: `fastboot getvar max-download-size` answers 805306368, so 768 MiB is downloadable and the 202 MB refusal was not a staging limit | the three runs above, plus `max-download-size: 805306368` read from this ABL | `[payload] size_mib = 80` stays, but for the reason that survives: a boot image has to fit the partition it can be flashed to, 85,020,672 bytes demonstrably loads on this unit and 202,461,184 does not, and the payload's content is 51,937,280 bytes of kernel plus the ADT and config - `payload.build()` refuses a volume smaller than its files, so the number is not a guess about fit |
| The board is reached, and stops before it can be seen | all three of our images leave fastboot and come back inside ~20 s | recorded as a stop, not as a reason: this unit's debug console is `qcom,qup_uart@98c000` on internal pins, not USB, so nothing the firmware or XNU prints is reachable from the host. `panic_screen = true` was set for exactly that reason - `[payload] panic_screen` makes the payload step patch the panic screen into a copy of the kernel (`patch-xnu-entry-probe.py --panic-screen --no-reset`), so a kernel stop shows on the panel instead of silently resetting |
| The read-only root route this file was built from is closed by the current ROM | the TWRP 3.7.0 image that yielded the GPT, the applied DT and `xbl_a` now fails authentication on this HyperOS/Android 17 build, reproducibly | it also blocks the one host-side artifact that could tell "UEFI ran and found no OS" from "the jump never reached SEC": `uefivarstore` (`sde60`) would carry DarwinBoot's boot entry for the `ODIN` volume if Mu's BDS had reached it. Reading it needs root, and root needs either this temp boot or a partition write |

| The ROM lives in **slot b**, while every image in `facts/` is a `_a` dump | `fastboot getvar current-slot` reads `b` and `slot-count` reads `2` | `facts/boot_a.img` is not a restore image for the running system, so any recovery of the owner's ROM has to come from their own package rather than from this repository's dumps |
| The normal boot path now fails the same way the root route does | after the three temp boots, `fastboot continue` answers `Resuming boot FAILED (remote: 'Failed to load image from partition: Load Error')`, `set_active b` is accepted and a following `fastboot reboot` lands back in fastboot within 15 s | this is the A/B logic refusing to load `boot_b`, the standard symptom of a slot whose boot was marked unbootable after failed attempts; the section below states what undoes it |

## The partition write, and the rollback (2026-11-06, owner-authorized)

`fastboot boot` leaves the A/B bookkeeping alone, so the owner asked for the real thing: write the image
to the boot partition and boot it. Done, and undone.

| Step | Command | Result |
| --- | --- | --- |
| Before | `getvar slot-retry-count:a` / `:b`, `getvar current-slot` | 6 and 5, current slot **a** - both slots `slot-successful: no`, so the counter, not the content, is what had been pushing the phone back into fastboot |
| Write | `fastboot flash boot_a /tmp/odin-payload-boot.img` (85020672 bytes) | `Sending OKAY`, `Writing OKAY` in 2.1 s |
| Boot | `fastboot reboot` | straight back to fastboot - the panel showed no menu, no logo change and no panic screen at all |
| Rollback | `fastboot flash boot_a facts/boot_a.img`, `fastboot set_active a`, `fastboot reboot` | the stock partition hash-matches the dump taken from this unit (`e0c67f73dc5742398f80195754b0a5b9a1df3fdcb50b79903ba09c6934fa6889`), and Android finished booting again: `sys.boot_completed = 1`, `ro.build.version.release = 17` |
| After | `getvar` re-read, `adb shell su -c id` | the device is the owner's daily phone again; there is no root on this ROM (`su: inaccessible or not found`), so `uefivarstore` stays unreadable |

Three things this settles:

- **The image is loaded and executed, and it does not get as far as drawing anything.** A firmware volume
  that reached BDS would sit at a menu; one that reached XNU would show either the boot log on the panel or
  the patched panic screen, and `[payload] panic_screen = true` plus `--no-reset` means that copy of the
  kernel deliberately does not reset. Returning to fastboot without any of those says the stop is before
  the first framebuffer write - in SEC/PEI or in the shim itself - rather than at "no operating system".
- **`facts/boot_a.img` is a working rollback for slot a**, byte-exact, and it was needed within one
  session. That is the reason the dump exists, and it is now the documented first step of any
  partition-write experiment on this unit.
- The A/B counters explain the earlier surprises: the TWRP `Load Error` and the `fastboot continue`
  failure were the slot bookkeeping, not the image format - the same TWRP image that produced every
  measurement in this file was refused only after several boot attempts, and a stock restore plus
  `set_active` brought the phone back with no other change.

What the next device run needs is a way to see the stop: the panel for a panic screen or a menu, or the
board's `qcom,qup_uart@98c000` debug UART on internal test points. Neither is available from this host,
so firmware correctness work continues on the host until one of them is.

**Both of those last sentences are now superseded.** The stop has a cause (section below), and the board
does keep a host-readable firmware log - it was in `facts/` all along under the name `logfs`.

## The logfs channel, and the two DTB defects (2026-11-06, unit 11b5d7c3)


The owner booted TWRP again, which restores the root route the paragraph above said was closed. That
route produced the single most useful artifact this port has: `/dev/block/by-name/logfs` (`sda13`) is a
MSDOS FAT volume holding `UefiLog0.txt` .. `UefiLog4.txt`, 65536 bytes each, **one boot per file**,
rotated oldest to newest. It is the vendor UEFI's own console log, written by ABL, and it survives into
whichever OS boots next - so a boot that produces no panel output and no USB output still leaves a full
trace behind. Read it with:

```sh
adb shell 'mkdir -p /dev/logfs && mount -t vfat /dev/block/sda13 /dev/logfs'
adb pull /dev/logfs/UefiLog1.txt
```

Every boot in this section is a one-shot `fastboot boot` of an FD-only image - no partition was written
to reach these results, and the retry counters confirm it (`A/B retry count NOT decremented`).

| Attempt | Appended DTB | Last ABL lines before it went back to fastboot | Reading |
| --- | --- | --- | --- |
| `boot_a` image as packed on 2026-11-06 morning | this port's own `dts/odin.dts` tree, 6955 B, 53 nodes, `qcom,board-id = <0x10008 0>`, **no `qcom,msm-id`** | `Decompressing kernel image total time: 253 ms` / `No match found for Soc Dtb type` / `Error: Appended Soc Device Tree blob not found` | the handoff never happened. ABL decompressed `gzip(BootShim + FD)` fine, then rejected the image on its device tree and returned to fastboot in ~2 s |
| same, plus `qcom,msm-id = <0x19f 0x20001 0x1c8 0x20001 0x1f5 0x20001>` (this unit's applied tree, `facts/odin-fdt.dts:6`) | 7003 B, 53 nodes | `ApplyOverlay: ufdt apply overlay failed` / `Error: Dtb overlay failed` | the SoC-type check is now satisfied; ABL moved on to applying the `dtbo_a` overlays onto our blob and failed, because a 53-node hand-written tree has no `/__symbols__` node for the overlay fixups to resolve |
| same FD, DTB replaced by the vendor's base SoC tree | `qcom,lahaina` V2.1 base DTB, 476052 B, 3043 nodes, `/__symbols__` present, `qcom,msm-id = <415 131073 456 131073 501 131073>` | `Apply Overlay total time: 2494 ms` / `Update Device Tree total time: 50 ms` / `Shutting Down UEFI Boot Services: 10449 ms` / `Start EBS [10449]` | **the firmware is handed control.** ABL ran ExitBootServices and jumped the entry point, which is the first time this port's FD has been executed on hardware |

So the boot image's device tree is not a detail this port can author, and the earlier framing - "the
firmware volume is what matters, the DTB is a formality" - was wrong twice over:

| Requirement | Evidence | Consequence |
| --- | --- | --- |
| The appended blob must be an **SoC-level** tree, carrying `qcom,msm-id` for this chip | the first row above; the values 415/456/501 at version `0x20001` are also what `facts/odin-fdt.dts:6` shows for this unit, and the vendor base DTB in `vendor_boot_a` agrees | `dts/odin.dts` now carries `qcom,msm-id` (documented, quoted from the unit), and the value doubles as the confirmation that this unit is the V2.1 silicon |
| It must be **overlay-capable**: the same `/__symbols__` node the vendor's base tree has | the second and third rows; ABL applies `dtbo_a` (`androidboot.dtbo_idx = 26`) onto whatever the boot image appends | `[bootimg] dtb` cannot be produced from this port's own dts. It has to be the vendor base SoC DTB, which is a vendor blob: `scripts/build-odin-dtb.py` must extract it from the pinned official package (`vendor_boot.img`, at `0x1ca000` of this unit's `vendor_boot_a`) rather than compile a substitute. Until that producer change lands, the packer needs `--dtb` pointed at the extracted blob |
| Nothing in the boot image's device tree is read by this port's firmware | the FD is a UEFI firmware volume with its own ACPI tables; the tree exists to satisfy the vendor loader | `dts/odin.dts` stays the source of the ADT/DSDT cross-checks it already feeds, and stops pretending to be the boot image's device tree |

The same logs settle four inputs this file had listed as unmeasured:

| Fact | Value, straight from the vendor UEFI's log | Where it lands |
| --- | --- | --- |
| Installed DRAM | `Rank 0 size = 8192 MB, Rank 1 size = 0 MB`; `Total Installed RAM : 8192 MB (0x0200000000)`; `Total Available RAM : 8087 MB (0x01F9700000)` as `0x80000000 + 0x39700000` and `0xC0000000 + 0x1C0000000` | the last firmware-only input in the `MemoryMapLib` header comment; DRAM ends at `0x280000000` and the 105 MB gap below `0xC0000000` is XBL's reservation, not missing memory. `dts/odin.dts` `memory@80000000` |
| LPDDR5 grade and speed | `LP5 DDR detected`, `DDR Frequency, 1555 MHz`, `Current DDR Freq = 1709 MHz`, `Max enabled DDR Freq = 3196 MHz` | recorded, unused by the firmware |
| Framebuffer | `DisplayDxe: pFrameBufferBase = 0xEA600000`, `uFrameBufferSize = 10368000` (= 1080 x 2400 x 4) | confirms the `Display Reserved` row of `MemoryMapLib` and the panel geometry; the splash is live at the moment ABL jumps |
| Panel part, in the vendor firmware's own words | `DisplayDex: MDPPLATFORM_PANEL_K8_CSOT_NT37701_FHD_PLUS_DSC_CMD`, `androidboot.oled_panel_id=K8_0A` | the K8 name in this file now has a display-driver IC: Novatek NT37701 on a CSOT cell, DSC command mode |

One more signal comes out of the same files, and it is the one that will grade the next runs:
`pureason` is the PMIC power-on reason the vendor loader prints and re-publishes in the cmdline
(`bootinfo.pureason`). `40011` accompanies a normal handoff into a working kernel (TWRP, twice), `800001`
accompanies the Android boot, and the attempt that reached `Start EBS` reports `40001`. The stop that
follows a handoff therefore has a code, which is a second instrument to read alongside the trace file.

### The payload boot: the phone stopped coming back (2026-11-06, 04:12)

The same FD, the same vendor base DTB, and this time the 80 MiB payload volume as the ramdisk
(`boot.img` 85,491,712 bytes, `download:05188000`), one-shot `fastboot boot` - nothing written to any
partition. It behaved differently from every boot before it:

| Run | USB after the handoff | Host can reach it again |
| --- | --- | --- |
| FD only, no payload, trace driver in | enumerated as `Xiaomi Mi MIX 4` for ~3 min, then a cold boot that went back to fastboot | yes, by itself |
| FD + payload volume | **absent from the USB bus entirely**, no enumeration at 1 s resolution for 45 s, no fastboot, no adb | no |

Two readings fit, and they are not distinguishable from this host: the firmware reached
ExitBootServices and handed off to XNU, which then either panicked onto the patched panic screen
(`--panic-screen --no-reset` deliberately does not reset) or is running with no USB driver at all; or
the firmware hung with its USB function down. What tips it towards the first is that the boot before
it, with the same firmware and no payload, did bring USB up and did return - the payload volume
changed the behaviour, which is what a handoff does.

Either way the instrument already recorded the answer, and it is sitting on the device:
`UNIXNU.TXT` on logfs (the trace driver writes on `BeforeExitBootServices`, so a handoff leaves the
whole buffer behind) and the firmware's own flush of the vendor `ULogDxe` buffer into the next
`UefiLogN.txt`, which is the full DEBUG stream. Both need a mount, which needs recovery.

**Recovery is a physical action, so it is written down rather than guessed at.** Hold power for
10-15 s until the phone reboots; it comes back into ABL fastboot (`boot_a` still holds TWRP, nothing
of the owner's ROM was touched). Then:

```sh
fastboot flash boot_a facts/boot_a.img && fastboot set_active a && fastboot reboot   # owner's ROM
fastboot boot ~/Downloads/twrp-3.7.0_11-0-odinx.img                                  # or straight to root
adb shell 'mkdir -p /dev/logfs && mount -t vfat /dev/block/sda13 /dev/logfs'
adb pull /dev/logfs/UNIXNU.TXT          # the firmware's own trace, if there is one
```

### The two kernel instruments do not fit in the same padding

`patch-xnu-entry-probe.py` offers exactly two ways for a stopped kernel to say so, and this kernel copy
carries room for one of them:

| Setting | Result on the 2026-11-06 kernel copy |
| --- | --- |
| `panic_screen = true` alone | patches (this is what the hung run above used, together with `--no-reset`) |
| `entry_probe_reset_delay` alone | patches: stage 1/2 bars plus a stage 3 reset N seconds after the MMU is on |
| both | refused: with the stage 3 cave claimed, the panic screen compiles to `0xa1f` bytes at `0xfffffff0073f0620` while the shared padding ends at `0xfffffff0073f0ff0`, and the script exits rather than half-covering `panic()` |

So the board now takes the timed reset and drops the panic screen. It is not a preference between two
equally good instruments: a panel cannot be read from this host, a hang cannot be recovered from this
host, and a boot that resets itself after six seconds at a known kernel site can be both measured and
repeated. `panic_screen = true` with no reset delay is still the right setting for a run with someone
beside the phone, and the board comment says so.

### Device state as of now


The phone is **hung at the payload boot above** - no USB, no fastboot, no adb - and only the physical
power-button hold brings it back. `current-slot` is **a**, `slot-retry-count:a` read 6, and `boot_a`
still holds TWRP rather than the owner's stock boot, because the one-shot route to recovery is refused
by this ROM's authentication (`Failed to load/authenticate boot image: Load Error`) while a flashed
`boot_a` boots it fine. Nothing of the owner's system partition was written; restoring
`facts/boot_a.img` and rebooting returns the phone to normal, and that restore is the first thing to
do once the device is reachable again.

Two things the FD-only run ruled out, both recorded here because they change the instrument design:

| Observation | Evidence | Consequence |
| --- | --- | --- |
| The variable sink is not usable on this board | the vendor's own BDS banner says `INFO: UEFI NV tables are enabled as VOLATILE!`, and a fresh 512 KiB read of `uefivarstore` (`sde60`) after the run still holds only the 14 stock variables, with no `OdinBringupTrace` and no ASCII of the trace buffer anywhere in it | a second-stage UEFI's `SetVariable` does not reach flash here, so the logfs file is the only persistent sink and the trace has to survive without a fallback |
| The trace driver never dispatched (or never found a volume) in the FD-only run | no `UNIXNU.TXT` on the mounted logfs volume after that boot, while the five `UefiLogN.txt` files are present and current | the next build moves it earlier - `Include/APRIORI.inc` rather than the end of `Include/DXE.inc`, since the storage stack it depends on is itself inside APRIORI - and stops treating a late dispatch as the same measurement |

`hardware_tested` stays `false` in `boot.json` and `payload.json`: what is proven is that ABL hands
control to the firmware volume, and that adding the payload volume changes what the boot does next.
Neither is yet a claim about XNU running.



## The required firmware integration was missing four modules (2026-11-06)

`docs/porting/uefi-firmware` ("Required integration") lists six modules a board's firmware volume has
to carry, and names the two library mappings it needs. Compared against `odin.dsc`, `odin.fdf`,
`Include/APRIORI.inc` and `Include/DXE.inc`:

| Module | In this FD before today | |
| --- | --- | --- |
| `MdeModulePkg/Universal/Disk/DiskIoDxe` | yes | |
| `FatPkg/EnhancedFatDxe` (+ `PartitionDxe`, `EnglishDxe` collation) | yes | |
| `UniXNUPkg/Application/UniXNU` - boot menu and configuration reader | **no** | the entry in `unixnu.toml` nobody could read |
| `UniXNUPkg/Driver/UniXNUDxe` - firmware boot-option registration | **no** | which is also why a variable dump showed no ODIN entry |
| `UniXNUPkg/Driver/UniXNURamDiskDxe` - publish the FDT initrd as Block Io | **no** | the payload volume was invisible: the boot image's ramdisk is never a UFS partition |
| `DarwinBootPkg/Driver/DarwinBoot` - the XNU loader | **no** | no Mach-O reader existed at all |

The last one was checked rather than assumed: a case-insensitive search for `darwinboot`, `macho` and
`kernel.macho` across `Silicon/Silicium/SiliciumPkg`, `Platforms/Xiaomi/odinPkg`, `Common/Mu` and the
whole checkout returns nothing, and the built `FVMAIN.Fv` had no such string either. So the board was
running `loader = "firmware"` - the setting that says the firmware itself boots the Mach-O - with a
firmware volume that could not. That is the reason the payload run could not have reached XNU, and the
no-USB hold it left behind is consistent with a BDS that mounted a new FAT volume and found nothing in
it it was allowed to start.

The fix is the documented one, placed the way the proven board places it. `UniXNU/uefi-sheng` was
cloned to `@main` and read: `sheng.dsc:112-123` lists the same four INFs under `[Components]` plus
`UniXNULib|UniXNUPkg/Library/UniXNULib/UniXNULib.inf` and `FdtLib|MdePkg/...BaseFdtLib.inf` under
`[LibraryClasses]`, its `Include/DXE.inc:47-50` puts `UniXNURamDiskDxe` and `DarwinBoot` **before**
`DiskIoDxe`/`PartitionDxe`/`Fat` with the comment that a driver loaded off a volume is refused by this
build's image verification - so DarwinBoot has to be compiled in - and `sheng.fdf:95-97` carries the
application and the registrar next to the SMBIOS tables. `odin.dsc`, `odin.fdf` and `APRIORI.inc` now
mirror exactly that; `HobLib` and `FdtLib` needed no new mapping because `SiliciumPkg.dsc.inc:184,322`
already provides them, which is also why sheng's board DSC only adds `UniXNULib`.

Build after the change: four new modules compiled (`UniXNUPkg/Application/UniXNU`,
`UniXNUPkg/Driver/UniXNUDxe`, `UniXNUPkg/Driver/UniXNURamDiskDxe`, `DarwinBootPkg/Driver/DarwinBoot`),
`FVMAIN.Fv` now contains `unixnu.toml %a`, and the FD is still exactly `0x200000` bytes - the size
`[uefi_fd]` asserts and `bootimg` checks. Repacked: payload boot.img 85,524,480 bytes, FD-only
1,638,400 bytes. **Neither has been booted yet**: the unit is still in the held state recorded above,
and it needs a power-key hold before the next measurement. Nothing here claims an XNU handoff until the
trace file or a `DARWINBOOT: command line:` observation says so.

*Two claims in that paragraph did not survive the measurement described in the next section:* only two
of the four modules were actually in the volume, and compiling a module is not the same as shipping it.

## An APRIORI entry does not put a module in the volume, and SEC never saved x0 (2026-11-06)

Reading the FD for the bytes a module can only come from, rather than trusting the `Building ...` lines:

| Check | Result before this section | Result now |
| --- | --- | --- |
| `FV/Ffs/` directories | `UniXNU`, `UniXNUDxe`, `Sec`, `DiskIoDxe`, `Fat` present; **no `UniXNURamDiskDxe`, no `DarwinBoot`, no `OdinBringupLog` in `FVMAIN.inf`** | all three in `FVMAIN.inf` |
| `FVMAIN.Fv` searched for each module's `FILE_GUID` as EDK II stores it (`<IHH` + 8 raw bytes) | `UniXNURamDiskDxe` 0, `DarwinBoot` 0 | 2 and 2 (FFS header plus UI/name) |
| `FVMAIN.Fv` for the strings only those binaries carry | `UNIXNURAMDISK` 0, `DarwinBoot` 0 | 7 and 4 |
| FD size | `0x200000` | `0x200000`, `FVMAIN.Fv` taken `0x8ce380` → `0x908c70` |

The cause is a rule the build never states: `[FV.*]` content is the `INF` lines of that FV (and of the
`DXE.inc`/`RAW.inc` it includes), while `APRIORI DXE { INF ... }` only *orders the dispatch* of files
the volume already lists - and this build's GenFds drops an APRIORI-only entry without a word. `UniXNU`
and `UniXNUDxe` were in `odin.fdf` proper, so they shipped; the ramdisk driver and the loader were put
in `APRIORI.inc` only, so the FD still had no path from the ramdisk to a Mach-O. sheng's placement is
`Include/DXE.inc:47-50`, in front of `DiskIoDxe`/`Fat` - `uefi-odin` now lists all three there, and the
`APRIORI.inc` entries stay, for dispatch order, with the rule written next to them.

The second half of the handoff was missing in the firmware tree itself, in code this board shares with
every other Silicium board: `UniXNURamDiskDxe` reads `/chosen linux,initrd-start|end` from the FDT whose
physical address arrives in **x0**, published from a GUID HOB `0xDAEE82E6-8090-4E72-BFB9-78C13CD4E359`.
`grep -rni EntryArg` over `Silicon/Silicium`, `Common/Mu` and `Common/Mu_OEM_Sample` returns nothing, and
`SiliciumPkg.dec [Guids]` declares only the token space - so upstream Mu-Silicium's SEC discards x0 and
the driver can only print `no entry argument HOB`. The chain does reach SEC: `BootShim.S` copies the FD
and jumps with `br x5` without touching x0, and ABL's LinuxLoader leaves the *applied* tree there (the
same convention the vendor kernel uses), so the value is present and simply never stored.

`uefi-sheng@66421cb` is the proven implementation of the missing link, and its `Silicon/Silicium` tree is
otherwise **byte-identical** to this checkout's (`Exception.S`, `Sec.h`, `ArchSec.c` diff clean), which is
what makes the delta reviewable: `ModuleEntryPoint.S` stores x0 into a `.quad` slot in the entry section,
`Sec.c` publishes it with `BuildGuidDataHob` after `PlatformPeim ()`, and the FD/stack maintenance changed
from `InvalidateDataCacheRange` to `WriteBackInvalidateDataCacheRange` - without that, a plain invalidate
of the region the slot lives in can discard the value before it is read. `SecCleanInvalidateDataCacheAll`
(Helper.S, set/way clean+invalidate of every level to LoC) and the `msr SPSel, #1` at entry come along,
because both are about state ABL leaves behind rather than about sheng's own debugging. What was *not*
taken: sheng's per-constructor `DEBUG` calls, `CheckHobList()` and the split constructor list - those
print to a serial port this board cannot read and hardcode a constructor order.

The change is five hunks over the shared tree, and `[firmware] patches` cannot carry it: `firmware.py`
applies those to the **edk2** checkout (`git -C edk2 apply`), while these files belong to the Mu-Silicium
checkout. So it ships as `uefi-odin/Resources/Patches/Sec-EntryArg.patch` and a seventh preflight entry,
`scripts/apply-odin-sec-patch.py`, which reads `$UNIXNU_UEFI`, is idempotent (`apply --reverse --check`
first), refuses a checkout whose SEC no longer matches the patch's pinned revision `f971025b5` instead of
half-applying, and after applying re-reads the four anchors the driver depends on - the `str x0, [x1]`,
the `BuildGuidDataHob` call, the `[Guids]` entry in `Sec.inf` and the declaration in `SiliciumPkg.dec`.

Verified against the rebuild, not against the source: `SILICIUM_UEFI.fd` at offset `0xcb78` carries the
HOB GUID's 16 bytes - the SEC image is the uncompressed part of the FD, and that offset is exactly
`gSiliciumEntryArgHobGuid`'s address in `Sec.map` - and the same GUID occurs twice inside `FVMAIN.Fv`,
once in `UniXNURamDiskDxe`'s own static copy and once in the bring-up trace driver that now reads the
same HOB. `Sec.map` lists `SecCleanInvalidateDataCacheAll` at `0x75000` and `gSecEntryArg0` at `0x790b8`.

### The memory the payload sits in, and how the first run is made to say so

Publishing the initrd address raises the next question: is that memory the DXE allocator also free to
hand out? The answer from the sources is no, and it is a property of the memory map, not of a
reservation odin forgot to copy:

| Where the answer comes from | Measured |
| --- | --- |
| `MemoryInitPei.c:97` - a map entry becomes a memory **allocation** HOB only when its resource type is `EFI_RESOURCE_SYSTEM_MEMORY` or its type is `EfiRuntimeServicesData` | so free memory is exactly what the map says it is |
| `MemoryMapLib.c`, the `Conv` (EfiConventionalMemory) entries in odin's map | **two**: `DXE Heap` 0x9B800000 + 0x03C00000 (60 MiB) and `DBI Dump` 0xE1A00000 + 0x00F00000 (15 MiB) |
| Newer boards' `{"Kernel", 0xA8000000, 0x10000000, Reserv}` rows | present in sheng, garnet, ingres, marble, nuwa, onyx; **absent in venus**, the SM8350 board odin's map was copied from entry by entry, and absent here too - those boards give DXE a DRAM-wide view and need the carve-out, this generation does not |
| `PcdSystemMemorySize` | **never set** for this board (`odin.dsc:45` sets only the base, `ArmPkg.dec:256` defaults both to 0), so a PCD range test would report the opposite of the truth |

So the 80 MiB ramdisk cannot be allocated over, unless ABL staged it inside those two windows - which
is now something the firmware reports rather than something this file assumes. The trace driver reads
the entry-arg HOB at entry and writes one line:

```
fdt handoff: dtb=0x… size=… chosen=yes initrd=0x…-0x… map=reserved fd=clear
memory map: N descriptors, M MiB free
```

`map=` is the answer to the question above, computed by walking `GetMemoryMap`: `FREE-MEMORY` means the
payload is in memory the allocator owns and the run must not be trusted, `reserved` means a descriptor
covers it, `not-in-map` means the range is outside everything the firmware was told about. `fd=` checks
the one overlap that is fatal by construction - a ramdisk under the firmware volume is overwritten by
BootShim's own copy. The driver's entry line no longer prints `sysmem=0x80000000+0x0`, which was the
unset PCD, not the platform.

Repacked after the rebuild, both staged for the next device session (since superseded by the v9 pair,
which adds the GIC patch below): payload image
`/tmp/odin-payload-v8.img` 85,536,768 bytes (sha256 `272cfd5918fbd6da7e92de83e65411565666b132af734d3f28e20b65a9a3076a`,
ramdisk 83,886,080 = the whole `[payload] size_mib = 80`), FD-only `/tmp/odin-fd-v8.img` 1,650,688 bytes
(sha256 `235b5178e0adb9f73afda79e94b0346163b061b771e0110e023dea3964837d0d`), FD sha256
`e8ba59ce2e58739556802536b29d94700d1769119aaad03033f7f1c03ee0cca5`, DTB sha256 `48cc079c…`. *The sentence
that followed was wrong and is corrected here rather than left standing:* it claimed both images were
"under the 85,020,672-byte size this unit has already been shown to accept and boot from". 85,536,768 is
**above** 85,020,672 by 516,096 bytes - the arithmetic was never checked - and 85,020,672 is not a size
this unit booted from either: it is the one `fastboot boot` that answered `Booting OKAY`, and that boot
produced no visible firmware run at all (the section above: the payload was stopped before BDS because
`DarwinBoot` was not in the volume). What is actually established about size is the pair of measurements
in the table at the top of this file, and the reason `[payload] size_mib` is 80 stays the payload volume
needing to hold `kernel.macho` while the image stays near the size the unit is known to accept. The
payload image's kernel copy still carries the stage probe with `--reset-delay 6` and no panic
screen, which is what makes the run end by itself.

## The GIC spurious-interrupt patch was public after all (2026-11-06)

The record in this file, in `board.toml` and in `porting.toml` said Mu-Silicium ships only four
`Resources/MuPatches/*.patch` files and "no public copy of Gic-Spurious.patch could be found", so
`[firmware] patches` stayed empty rather than pointing at a file that would fail `git apply --check`.
The search was run against the firmware tree alone. `UniXNU/uefi-sheng` carries it:

```
Resources/MuPatches/{Auth-Service, AsmMacroLib, Boot-Manager, Timer, Usb-Bus, Gic-Spurious}.patch
```

so the sibling SM8350 board has the same four plus two more, and `shengPkg/PORTING.md:36` states what
it is for: "masks interrupts with an unregistered handler, including IPCC INTID `0x105`". The patch
adds, in the no-handler branch of `GicV3IrqInterruptHandler`, a `GicV3DisableInterruptSource` before
the end-of-interrupt, and then reports a source that refuses to mask. Without it, a level interrupt
that fires with nobody registered is acknowledged and re-fires forever on the same CPU.

That is not hypothetical here: the DSDT declares five SPIs (UFS, two UARTs, GPU, GPIO), the IPCC block
is `qcom,ipcc@408000` in this unit's own tree, and the firmware brings GPIO and PMIC level interrupts
up before their drivers can register a handler.

Odin now carries the file byte for byte (`sha256
62d09395b43bd998b8f84da293ae0d7aba4aa1f27ec9c539ab89efdc1d24464e`) in `uefi-odin/Resources/MuPatches`,
and `board.toml` sets `patches = ["Resources/MuPatches/Gic-Spurious.patch"]`. This is also the first
use of that key, and it behaves the way the driver documents: `[firmware] patches` resolves
`uefi / patch` and applies it to the **edk2** checkout, which is correct here because the target file,
`ArmPkg/Drivers/ArmGicDxe/GicV3/ArmGicV3Dxe.c`, lives in Mu_Basecore - it applies cleanly at the pinned
`8f10084c`, and both functions it calls are in that file at lines 366 and 395. The build log shows the
apply, `mu_basecore` is left with an empty `git status` afterwards, and the rebuilt `FVMAIN.Fv` carries
`Spurious GIC interrupt` and `cannot be masked` once each. FD size unchanged at `0x200000`.

Repacked: `/tmp/odin-payload-v9.img` 85,536,768 bytes (sha256
`5ab3167b83d5ec9ef39bb960bde1aef4507a3a850959323711753a956f3af4c1`), `/tmp/odin-fd-v9.img` 1,650,688
(`040c8bb8402c3966c58c86296bdd22993e78abb8070cc206569188d96cf0ce33`), FD `8f774244bdc32012…`. The v8
pair is retired.

What the withdrawal of that claim is worth as a lesson: an absence proved by searching one repository
is not an absence in the ecosystem, and `patches = []` was written as though it were settled. The
correction is in the same places the claim was.

### What the host tooling can and cannot verify for a kernel-side component (2026-11-06)

*Withdrawn the same day, two sections below: the gate this section describes does not exist. The
compile records it says are absent are present in the assembled device tree, three driver archives were
already built for odin from them, and the unmodified SM8550 storage driver builds there too. Kept as
written because the FileNotFoundError it quotes is real and its cause - which copy of
`build-arm-driver.py` was run from where - is the lesson.*

`docs/porting/drivers.md` #3 makes board drivers a device-repository thing: sources under `package/`,
recipe under `scripts/`, and the command (or `component:<ID>`) placed in `[kernel] archives`. The
reference recipe is `scripts/build-arm-driver.py`, and running it for an existing component shows the
gate immediately:

```sh
cd UniXNU && python3 scripts/build-arm-driver.py RamBlock
# FileNotFoundError: …/UniXNU/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/
#   iokit/DEVELOPMENT/IOPlatformExpert.cpo.json
```

So driver archives compile against **XNU source-build compile records** (`ios-obj`), and this port's
kernel step produces a patched prelinked cache instead - `kernel.json` reports `native_sha256` and
`original_sha256`, `abi_qualified = false`, `runtime_qualified = false`, and there is no `ios-obj` tree
under `UniXNU/build`. Consequences, stated plainly:

- A native UFS or native Adreno **component** cannot be compiled or linked for `ipados-17.7.11-21H461`
  on this machine, so tasks #15 and #13 stop at the host-tested register and transport models in
  `package/OdinUfs*.{c,h}` and `package/OdinGpu*.{c,h}`. Those models are where the SM8350 facts are
  pinned; they are not the driver, and are not claimed as one.
- The board's own selection already says so rather than pretending: `[components] include` lists five
  SoC-neutral components (`ArmDTPlatform`, `ArmCpu`, `SoftwareAES`, `XnuPrelink`, `DarwinBoot`),
  `[kernel]` has **no** `archives` key, and the feed's `configs/sm8350.config` reads "Nothing is
  enabled here until an SM8350-scoped implementation exists".
- QEMU is the documented pre-hardware route (`docs/porting/bring-up.md`, `scripts/qemu-entry/make-dt.py`,
  `gdb-stop.py`), but `qemu-system-aarch64` is not installed here, and the generator "describes QEMU and
  uses QEMU values only" - so it would re-verify platform-generic entry, which is not the unknown on
  this board, at the cost of several hundred MB of host dependencies. Not installed.

What is left is therefore ordered and small: the device run of the images built today (the instruments
now exist to make that run answer something), and a decision about the OS storage path - a source-build
OS profile, or no root mount. `payload.py` refuses to build a payload that claims `native-ufs-root=1`
without a Data seed, which is the same gate seen from the other side.

*The second half of that paragraph was the wrong premise, and the correction is the next-but-one
section: the profile odin already selects is the one the driver catalog is ABI-qualified for, its source
build and compile records exist in the tree, and what is missing is odin's own constants inside a storage
component. The `payload.py` refusal stands - a Data seed is still needed, and that needs the device.*

### The next device session, in order

Rewritten at 08:30 after the run above: steps 2 and 3 of the previous version are replaced, because
stock recovery is root and `logfs` mounts from it, and because one no partition write is needed to
read the instruments back.

1. When the unit reappears, the log read is the first action, before any new boot: from recovery
   `mount -o ro /dev/block/by-name/logfs`, `ls` for `UNIXNU.TXT`, pull whatever is there, then
   `sha256sum /dev/block/by-name/boot_a` and compare with `e0c67f73…` to confirm the owner's partition
   is still itself. If only adb-in-Android is available instead, reboot to recovery with
   `adb reboot recovery`.
2. `python3.13 scripts/read-boot-trace.py parse <directory>` on what came back - the classifier
   already handles `fdt handoff:`, the `no entry HOB` cause and `map=FREE-MEMORY`.
3. If there is still no `UNIXNU.TXT` after a v10 boot, the FD's trace driver is not reaching the
   volume, so the next boot is the FD-only image (`/tmp/odin-fd-v10.img`, 1,650,688 bytes) to
   separate "DXE stalled before the storage stack" from "the payload volume never mounted" - and only
   then `fastboot flash boot_a <recovery>` as the last resort, with `facts/boot_a.img` ready to
   restore and `set_active a` afterwards.
4. Leave the phone able to boot its own system: `fastboot reboot` (or let recovery do it), and check
   `getprop sys.boot_completed` is `1` when Android is up. `boot_a` is untouched by every step above
   except step 3's last resort.

### The chain from ABL to XNU, link by link, read in the sources (2026-11-06)

The static half of the handoff, end to end, with the file and line each link comes from. Nothing here
is inferred from a boot - the boot is what is still missing - but every link now has a place where it
is either produced or refused:

| # | Link | Where it is carried | What says it is the right shape |
| --- | --- | --- | --- |
| 1 | ABL leaves the *applied* device tree (base + dtbo) in x0 | `facts/odin-fdt.dts`, `androidboot.dtbo_idx=26` | the SoC DTB section above: with the vendor base tree the vendor log reaches `Apply Overlay total time` then `Start EBS` |
| 2 | BootShim keeps x0 while copying the FD and jumping | `uefi-odin/BootShim/BootShim.S` (`mov x20, x0` … `br x5`, byte-identical to sheng) | no instruction between entry and `br x5` writes x0 |
| 3 | SEC stores x0 and publishes it as a HOB | `Resources/Patches/Sec-EntryArg.patch` | `Sec.map` has `gSecEntryArg0` at `0x790b8`; the HOB GUID's 16 bytes sit in the FD at `0xcb78` |
| 4 | `UniXNURamDiskDxe` reads `/chosen linux,initrd-start/end` and installs Block Io | `UniXNU/package/UniXNUPkg/Driver/UniXNURamDiskDxe/UniXNURamDiskDxe.c`, `[Depex] TRUE` | its static `mEntryArgHobGuid` equals the HOB GUID; the driver's FILE_GUID counts twice in `FVMAIN.Fv` |
| 5 | Fat binds that volume and produces SimpleFileSystem | `FatPkg/EnhancedFatDxe` + `DiskIoDxe`, both in the FV | the trace driver picks the volume by proving it owns `UEFILOG0.TXT`, so a mounted logfs is visible as `fs=` counts |
| 6 | The menu reads `EFI/UniXNU/unixnu.toml` on it | `UniXNULib/Config.c:1555` enumerates every SimpleFileSystem handle; path from `PcdUniXNUConfigPath`, whose `UniXNUPkg.dec:45` default is exactly `\EFI\UniXNU\unixnu.toml`; `payload.py:243` writes the file to that path | neither board overrides the PCD, so payload layout and reader agree by construction |
| 7 | `loader = "firmware"` means the in-FD loader is called | `payload.py:222` emits **no** `[[driver]] path = "Payloads/DarwinBoot.efi"` line for that setting, so the caller must find a protocol | `UniXNULib/Boot.c:58` does `LocateProtocol (&gUniXNULoaderProtocolGuid)`, and refuses with `xnu: no loader protocol installed; UniXNU does not provide one` |
| 8 | DarwinBoot produces that protocol, at the right revision | `DarwinBootPkg/Driver/DarwinBoot.inf` `[Protocols] gUniXNULoaderProtocolGuid ## PRODUCES`; `DarwinBoot.c:842` `mLoader = { UNIXNU_LOADER_REVISION, Boot }` | both sides include `UniXNUPkg/Include/Protocol/UniXNULoader.h`, where `UNIXNU_LOADER_REVISION` is `0x00020000`, so the revision check at `Boot.c:64` cannot fail from a header fork; DarwinBoot has no `[Depex]`, so it dispatches in the DXE phase like `UniXNURamDiskDxe` |
| 9 | The request carries kernel, DT and initrd as far as XNU | `UniXNULoader.h` `UNIXNU_LOADER_BOOT_REQUEST`: `Volume`, `KernelPath`, `BootArgs`, `DeviceTree`, `Ramdisk`, kext tail | `payload.py` writes `path = "Payloads/kernel.macho"` and, with a Data seed, `initrd = "Payloads/scratch-data.img"` - the fields that fill that struct |

What is *not* closed by this table, and is the reason it is written down: every row is a shape check,
not an observation. Rows 1-3 have been seen working on the unit (the vendor log), rows 4-9 have never
run anywhere on this hardware, and each of them can still fail for a reason a source cannot show - a
descriptor the map disagrees with, a FAT volume ABL staged where the map says it may be allocated, a
kext list this profile does not want. That is what `fdt handoff:` and the stage trace are for, and what
`scripts/read-boot-trace.py` turns into a verdict.

### The unattended round closed with the unit still unreachable (2026-11-06, 04:20-06:21)

Two watchers polled `fastboot devices` and `adb devices` for `11b5d7c3` across the whole round - one
ending 05:5x and a second running to 06:21:57 - and neither ever saw the board. That is the expected
state after a payload boot that produced no USB: the recovery is a physical 10-15 s power-key hold, so
no host-side work can unblock it, and nothing was claimed beyond what the FD-only run already proved.

What the round did instead, all of it host-verified and pushed: the two FV/SEC defects above, the GIC
patch recovered from the wrong absence claim, the `fdt handoff:` and `memory map:` lines the first
future run will read, `scripts/read-boot-trace.py` as the single command for that run, the nine-link
chain table, and the archive gate recorded where a future reader will hit it.

The open fork is a decision, not a task: `ipados-17.7.11-21H461` is a patched-prelinked-cache profile,
which cannot carry a driver archive at all (no `ios-obj` compile records), so root mount needs either a
source-build OS profile - the route the docs mark as not qualified for historical iOS 17 results - or
an explicit acceptance that odin boots as far as kernel entry and no further. Everything before that
line is ready; the images are staged and the instruments are in the firmware.

*Written at 06:21 on the strength of one FileNotFoundError, and retracted at 08:00 by the last section of
this file: the `ios-obj` records exist, three driver archives were already built from them for this board,
and the SM8550 storage driver builds in the same tree. So this is not a fork in the road - what is left is
odin's hardware constants inside a storage component, plus the device to qualify it on.*

## The manual copies became preflight entry one, and the FD hash turned out to mean nothing (2026-11-06, 07:00-07:35)

`--uefi ../Mu-Silicium` is not a checkout this board owns, so every odin firmware file had to be put
into it by hand, and the instruction lived in three places: `Platforms/Xiaomi/odinPkg`,
`Resources/Configs/odin.toml`, `BootShim/BootShim.S`, `Resources/Scripts/mkbootimg.py` and
`cp -R ACPI/Platforms/Xiaomi/odin → Silicium-ACPI/Platforms/Xiaomi/` (which is where `odin.dsc:95`
resolves `odin/AcpiTables.inf`). A machine that had never done them failed with messages about missing
files that did not name this step, and the failure looked like a firmware bug.

`scripts/sync-odin-uefi.py` is that step now, as entry one of eight. It takes its manifest from the
overlay's own Git index (`git -C uefi-odin ls-files -z`) filtered to the prefixes that belong in a
firmware tree - `BootShim/`, `Resources/Configs|Scripts|Patches|MuPatches/`, `Platforms/Xiaomi/`,
`ACPI/Platforms/` - and maps `ACPI/Platforms/` to `Silicium-ACPI/Platforms/`. Two details are the point
of the design rather than decoration:

- The whitelist exists because the overlay repository also tracks `README.md`, `ACPI/README.md` and
  `.gitignore` - 25 tracked files, of which 22 belong in a firmware tree - and installing those three
  would overwrite the checkout's own notes with this board's. The first version of the script listed
  all 25, which is how the filter got written.
- Nothing outside those prefixes is touched: `Binaries/odin` is `import-odin-uefi.py`'s output (generated
  from the vendor volume, never committed) and `Silicon/Silicium` is `apply-odin-sec-patch.py`'s, which
  runs later in the same list - so entry one can never undo the SEC handoff.

It refuses a target that is not the firmware checkout (`$UNIXNU_UEFI` without
`Silicon/Silicium/SiliciumPkg/Sec`), compares by bytes instead of by name, installs nothing under
`--check` and exits 1 on drift, and after installing re-reads every destination rather than trusting
the copy. Measured against the real tree: `all 22 overlay files installed`; drift injected by deleting
`Resources/Patches/Sec-EntryArg.patch` and appending `# drift` to `Include/RAW.inc` reported exactly
those two and exit 1; the install run then said `22 overlay files in ../Mu-Silicium, 2 installed, 20
already current`, the re-check was clean and `grep -c drift` on the file was 0.

The same shape as `read-boot-trace.py`: the logic is asserted on the host, so a regression is a failed
suite rather than a broken firmware build. `--self-test` builds a throwaway overlay/checkout pair in a
temporary directory and checks thirteen things - the refusal, the manifest being the Git index filtered
by prefix, drift listing all six uninstalled files, `--check` writing nothing and exiting 1, install
copying six, `ACPI/Platforms` landing in `Silicium-ACPI/Platforms`, `README.md`/`.gitignore` **not**
installed, a second install being a no-op, a clean `--check` afterwards, a locally edited file being
caught byte for byte and repaired, and a file newly added to the overlay being picked up without
editing this script. It is suite 15 (`uefi-sync`) of `package/run-tests.sh`, which is now 15 green
lines.

## Why an FD sha256 is not a content check (2026-11-06)

The eight-entry build produced a different FD, and there was nothing in the tree to explain it: the
checkout held exactly the overlay's 22 files before the build (`--check`: `all 22 overlay files
installed`) and still does after it (`0 installed, 22 already current`), so the inputs were the v9
build's inputs.
Comparing the FD extracted from `/tmp/odin-fd-v9.img` with the new one:

| Measurement | Value |
| --- | --- |
| FD size | both `0x200000` |
| differing bytes | 1,058,661 of 2,097,152 |
| first differing byte | `0x7a010`; before it the two are identical |
| 256-byte windows sampled from the old FD | `0x0`, `0x40000`, `0x80000` found at the same offset; `0xc0000`, `0x100000`, `0x140000`, `0x180000` found **nowhere** in the new FD |
| `find Build/odinPkg/DEBUG_CLANGPDB -name '*.efi' -newermt …` | 160 modules newer, **0** older - the whole tree relinked |
| build date string in the FD | `Nov  5 2026` at `0xab68` in both, so that one module was not recompiled |
| `FVMAIN.Fv` size | `0x908c70` → `0x90b000` |

So a relink of the same sources moves content around inside the volume, and "the FD changed" carries no
information on its own. What does carry information, and what was re-run against the new build before
any image was repacked: the `FV/Ffs/` directories (`75CA63AD…UniXNURamDiskDxe`, `1B64AF87…DarwinBoot`,
`6E2F6B4E…OdinBringupLog`, `9B665204…UniXNU`, `29B950CF…UniXNUDxe`) with one `EFI_FILE_NAME` line each
in `FVMAIN.inf`; in `FVMAIN.Fv` the entry-arg HOB GUID twice, `UNIXNURAMDISK` 7, `DarwinBoot` 4,
`fdt handoff:` 3, `memory map:` 1, `FREE-MEMORY` 1, `Spurious GIC interrupt` 1, `cannot be masked` 1,
`unixnu.toml %a` 1; the HOB GUID once in the FD at `0xcb78`, which is `gSiliciumEntryArgHobGuid`'s
address in `Sec.map` (`SecCleanInvalidateDataCacheAll` `0x75000`, `gSecEntryArg0` `0x790b8`); and the
checkout's SEC still carrying the four patch anchors with `apply-odin-sec-patch.py --check-only`
reporting `already applied`. Hashes are still recorded below, as identifiers of the bytes that go to
the unit - just not as evidence.

Repacked from that build: `/tmp/odin-payload-v10.img` 85,536,768 bytes (sha256
`860d63a4f044415dd016a6e02d1a45b2cd6946549106cba7cd986c3077714a2f`, `boot.json` kernel sha256
`6cfe4697…`, ramdisk 83,886,080, `shim_bytes` 192, `header_version` 1) and `/tmp/odin-fd-v10.img`
1,650,688 (`673a93a16104faa75bf503857128a5e5c729c946e5d5e4e84fa95d852dd78f2e`); FD
`59d21101570fbce32a8af2427331552810d776903425c6b72e4129df9966d917`, DTB `48cc079c…` unchanged from v8,
which is itself the reproducibility counter-example: `build-odin-dtb.py` runs dtc over the same sources
every build and the digest is stable, so the FD's movement is the EDK II link, not the board's inputs.
The v9 pair is retired.

The size note that goes with them, because the earlier claim in this file was wrong: the payload image
is 85,536,768 bytes, 516,096 **above** the largest size this unit has ever answered `Booting OKAY` to
(85,020,672, recorded in the table at the top of this file). That gap is the FD's own growth
gzip-compressed inside the kernel section, not a change of policy. It is not a proven limit either -
`max-download-size` reads 805,306,368, and the failure at 202,461,184 was a `fastboot boot`, which
writes no partition, so "too big for the partition" explains a flash and does not explain that
`Booting` break. So if the next one-shot boot dies mid-`Booting` the first move is `size_mib = 78`,
before any suspicion of the firmware content, and the second is that the FD-only image (`--ramdisk
none`, 1,650,688 bytes) is the one this unit has booted before.

`fastboot devices` and `adb devices` were checked again at the end of this step (07:35): still nothing.
The unit needs the physical power-key hold, so the v10 pair stays staged.

## There was no ABI wall: the driver archives build, and one already does (2026-11-06, 07:40-08:00)

The section above, `board.toml`, `porting.toml` and README's two `CONFIG_XNU_*` gate rows all say that a
driver archive cannot be compiled here because `build-arm-driver.py` needs XNU **source-build** compile
records and "this port's kernel step produces a patched prelinked cache instead". That is wrong in its
middle step and wrong in its conclusion, and the correction moves odin's remaining work from a decision
to a port.

What is actually on disk, from the kernel step that ran at 02:04-02:06 this morning:

| Check | Result |
| --- | --- |
| `logs/kernel-bootstrap.log`, `logs/kernel.log` | 40,829,817 and 117,395 bytes - a real XNU source build ran for odin (`kernel.py` line 1: "build from the patched Apple source, then prelink against the original kernelcache") |
| `tree/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/` | 528 MB, 123 `*.cpo.json` records, `mach.development.bcm2837.unstripped.noctf` present |
| the record the builder wants: `iokit/DEVELOPMENT/IOPlatformExpert.cpo.json` | **exists**, 10,011 bytes |
| archives already built for odin | `libArmCpu.a` 258,152, `libArmDTPlatform.a` 194,552, `libSoftwareAES.a` 207,584 bytes, each logged `-Werror build and arm64-apple-ios17.0 object audit passed` |
| `logs/prelink.log` | "Experimental candidate: 51937280 bytes; **executable bytes unchanged**; runtime unqualified" |

The last two rows are the whole story. Driver archives are built - three of them, for this board, today -
and the prelinked candidate's executable bytes did not change because **no storage or GPU component was
selected**, not because one could not be. `kernel.json`'s `abi_qualified = false` /
`runtime_qualified = false` describes the patched cache's own qualification, and I read it as a gate on
compiling components; nothing in `kernel.py` makes that connection.

Where the FileNotFoundError came from: `build-arm-driver.py` resolves `ROOT = Path(__file__).parents[1]`
and reads `ROOT/build/xnu/ios-obj/...`. The repro I recorded was `cd UniXNU && python3
scripts/build-arm-driver.py RamBlock`, whose ROOT is the shared repository - and `UniXNU/build` does not
exist at all. The same file is also assembled into the device tree, where ROOT *is* the tree that holds
the records; that is the copy the kernel step runs (`build_archives()` runs the recipe with
`cwd=ctx.tree`). Same script, two locations, one of them working.

Then the check that settles it: the SM8550 storage driver, unmodified, built inside odin's tree.

```sh
cd UniXNU/out/odin/ipados-17.7.11-21H461/odin/tree
git clone git@github.com:UniXNU/ShengUfs.git        # checkout 99d8bcd3, the pinned revision
rsync -a --exclude .git --exclude tests … drivers/ShengUfs/
# its two declared dependencies, at their pinned revisions:
#   kits/VerifiedRoot   974f043d…   (supplies verified_root.h)
#   drivers/VirtioMmioBlock 4e1013eb…
UNIXNU_XNU_ARCH=arm64 UNIXNU_IOS_VERSION=17.0 UNIXNU_DEVICE=$PWD/../../../../../UniXNU-odin \
  python3.13 scripts/build-arm-driver.py ShengUfs
# ShengUfs: -Werror build and arm64-apple-ios17.0 object audit passed
```

`build/sheng-ufs/libShengUfs.a` is 514,112 bytes with a 510,296-byte arm64 `NativeUfs.o`, and the builder's
own flags prove the dependency contract: for `component == 'NativeUfs'` it adds `-I build/storage-abi/include`,
`-I kits/VerifiedRoot/include`, `-I drivers/VirtioMmioBlock`, `-DNATIVE_VERIFIED_BLOCK=1`,
`-DNATIVE_VERIFIED_BLOCK_MULTI_POLICY=1` and `-mgeneral-regs-only`. `ShengUfs` and `Adreno740` both carry
`os_abi = ['ipados-17.7.11-21H461']` in `components.toml` - the profile odin selects - so the catalog
already considers this kernel ABI buildable for a board driver.

So the honest statement of the remaining work, in place of the wall:

- The port is **constants and policy, not infrastructure**: SM8550 host/PHY bases (`0x01d84000/0x3000`),
  GCC branch ids, apps-SMMU stream `0x60` and the sheng userdata geometry in `NativeUfs.cpp` (44
  address literals), `GccUfs.h` (16), `SmmuTakeover.h` (20), `RootCommands.h` (33), `RootLayout.h` (7).
  odin's own values for each of those are already pinned and host-tested in `package/OdinUfs*.{c,h}`,
  `dts/` and `[userdata]` - which is what makes this a review-and-substitute task.
- Doing it does not need the device, but *qualifying* it does: a storage driver that has only ever
  compiled is a lower record level than the docs' "block reads / root / persistence" milestones, and
  `payload.py` still refuses a payload that claims `native-ufs-root=1` without a Data seed.
- The unit has been unreachable the whole time, so nothing here was booted; and the archive above was
  built from the **SM8550** source, deliberately, to prove the mechanism. It is not odin's driver and it
  is not in any image: `board.toml` still selects five components and has no `[kernel] archives` key, and
  `/tmp/odin-payload-v10.img` is byte-for-byte the image built before this section (sha256
  `860d63a4f044415d…`, re-read after the experiment). The three copied component directories and
  `build/sheng-ufs/` were then deleted from the generated tree, so nothing SM8550-shaped is left where a
  later build could read it as odin's; repeating the measurement is three clones and one command.

## The substitution table the UFS port actually needs (2026-11-06, 08:10-08:25)

Once the archive gate fell, the storage port became a concrete question: which of the reference
driver's constants are architecture and which are SoC. Read from `ShengUfs@99d8bcd3` against
`package/OdinClocks.h` and `package/OdinUfsBoard.h`, the answer is now pinned as
`package/OdinUfsGcc.h` with a host suite over it (`ufs-gcc`, suite 16).

| Branch | SM8550 enable (`GccUfs.h`) | SM8350 enable (`OdinClocks.h`) | |
| --- | --- | --- | --- |
| phy GDSC | `0x77004` | `0x77004` | same, and both are BCR + 4 |
| axi | `0x77018` | `0x77010` | |
| ahb | `0x77024` | `0x77018` | **the same offset means the other branch** |
| tx_symbol0 | `0x77028` | `0x7701c` | |
| rx_symbol0 | `0x7702c` | `0x77020` | |
| unipro_core | `0x77068` | `0x7705c` | |
| ice_core | `0x77074` | `0x77064` | |
| rx_symbol1 | `0x770cc` | `0x770b8` | |
| aggre axi | `0x770e4` | `0x770cc` | **and `0x770cc` is rx_symbol1 on SM8550** |
| phy_aux | `0x770b0` | none obtained | not on the bring-up path, so it is 0 and named |
| mem-phy GDSC | `0x9e000` | no such domain | refused rather than written blind |

Two branch-enable offsets collide across generations (`0x77018`, `0x770cc`), and one SM8550
branch-enable offset is an SM8350 **RCG** register: `0x77024` is `gcc_ufs_phy_ahb_clk`'s enable there
and `gcc_ufs_phy_axi_rcg_clk`'s clock register here (`OG_UFS_PHY_AXI_RCG`, asserted in the suite).
So the mistake this table prevents is not only programming the wrong clock - the wrong register is a
different *kind* of block, and both read back a value that looks enabled. The suite asserts the
count, each pair, and the RCG overlap separately, so a citation that turns out wrong fails by name.

What is architecture and carries over unchanged: the UFSHCI offsets (`0x30` HCS, `0x34`, `0x58`
doorbell, `0x50`/`0x54` request-list base, `0x60` run/stop, `0x38..0x48` UIC), the transfer buffer
geometry (`4096` UCD, `+512` response, `+1024` PRDT, `8192` data, `131072` data max, hence 32 blocks
per command), the SMMUv2 layout (`0x800` stream-match, `0xc00` context-bank, `0x1000`/`0x1800` CB
registers) and the host window itself, `0x01d84000/0x3000` on both. Those are already transcribed in
`OdinUfsBoard.h` and the transport suites, which is why the port's open part is this table plus the
board policy (PHY window `0x01d87000/0xe10`, stream `0xE0` not `0x60`, userdata geometry from the
device's own GPT).

That is the whole remaining substance of task #15, and it is bounded: substitute these twelve numbers,
keep the driver's own gates, then build it through the tree's `build-arm-driver.py` the way the SM8550
source was just built. The qualification steps after that - known-block reads, root, persistence - are
device steps and the unit is still unreachable; a driver that has only ever compiled sits below those
milestones and will not be selected into an image until it has been read back.

## odin has a storage driver that compiles, and it is not in any image (2026-11-06, 07:55-08:15)

Following the table above through the route `docs/porting/drivers.md` #3 describes - hardware sources
under `package/`, recipe under `scripts/`, `component:<ID>` or the script command in
`[kernel] archives` - produced odin's first kernel-side driver object:

```sh
UNIXNU_TREE=UniXNU/out/odin/ipados-17.7.11-21H461/odin/tree python3.13 scripts/build-odin-ufs.py --clean
# OdinUfs: -Werror build and arm64-apple-ios17.0 object audit passed, 513400 bytes
```

The fork is deliberately small enough to review in one pass, and `package/ufs/README.md` states it
file by file: `GccUfs.h` replaced with odin's values, `NativeUfs.cpp` changed in 22 lines, and
**everything else byte-identical to `ShengUfs@99d8bcd3`** (verified with `cmp` against a fresh clone,
not from memory - `RootCommands.h`, `SmmuTakeover.h`, `RootLayout.h`, `RootQueue.h`,
`RootDiagnostics.h`, `RootPublication.h`, `RootTransportLayout.h`, `RootWindowRead.h`,
`TransferPoll.h`, `Info.plist`, `LICENSE`). The 22 lines are exactly the SoC-bound sites the table
predicted, and no others turned up:

| Site | SM8550 as written | odin |
| --- | --- | --- |
| `smmuBypassStream (0x60, …)` in the adopt path | literal stream | `NATIVE_UFS_STREAM` = `0xE0` |
| the probe=7 stream match `((smr ^ 0x60U) …)` and its `"sid0x60"` report | literal, and the number baked into the text | macro, and the value printed |
| `mapPhys (0x15000000ULL, …)` twice | apps-SMMU base | `UFS_APPS_SMMU_BASE` (same address on both, but now it is a name with a citation) |
| `mapPhys (GCC_BASE + 0x9e000, …)` and `read32 (memPhy, 0)` | SM8550's ufs_mem_phy GDSC window | refused: SM8350 has no such domain, so nothing is mapped and `memGdsc` reports 0 |
| `read32 (gcc, GCC_UFS_PHY_PHY_AUX_ENABLE - 0x77000)` | `0x770b0` | refused: no odin value obtained |
| sheng's `Hardware 2026-10-17` SMMU observations in the comments | read as if they were this board's | marked as that unit's, with odin's own reading named as outstanding |

The recipe does not stop at "it compiled", because a driver that kept sheng's stream id would compile
and audit identically. It reads the values back out of the artifact: `nm --defined-only` must show
`__ZN9NativeUfs10gMetaClassE` and `__ZN9NativeUfs12adoptAndReadEj`, and a `-dM -E` pass over the same
include path must report `NATIVE_UFS_STREAM 0xE0u`, `GCC_UFS_PHY_AXI_ENABLE 0x77010u`,
`GCC_UFS_PHY_AHB_ENABLE 0x77018u`, `UFS_HC_BASE 0x01d84000ULL`, `UFS_PHY_BASE 0x01d87000ULL` and both
refused values as `0u`. That check earned its place immediately: the first version asserted
`org.blu-sharky.NativeUfs`, which is an `Info.plist` string and was never in the object.

What is *not* done, and is the reason this is a compile and not a driver yet:

- It is **not selected**. `[kernel] archives` stays unset and `[components] include` stays at its five
  entries, so `kernel.macho` and both v10 images are unchanged (`/tmp/odin-payload-v10.img` still
  `860d63a4f044415d…`). Enabling it would put an unexercised storage driver that calls `panic()` on a
  stalled request list into the image the owner's phone boots.
- The build needs `kits/VerifiedRoot@974f043d` and `drivers/VirtioMmioBlock@4e1013eb` present in the
  tree as compile inputs; the recipe refuses with that named instead of producing a partial object.
  Selecting the component properly is a `[components]` decision, not a manual copy, and it is recorded
  as outstanding.
- `Info.plist` still carries sheng's `org.blu-sharky.NativeUfs` / `NativeUfs` identity. One UFS driver
  per kernel makes that survivable, but the matching rules for a board driver's personality are not
  something this port should discover by booting; it is listed as an open item rather than renamed on
  a hunch.
- The milestones after compilation - registers readable, DMA and commands, known-block reads, root,
  persistence - are device milestones. `package/OdinUfsTransport.c` already models the command and
  completion paths against odin's own host tests, and the driver inherits that transport logic, but
  inheriting a model is not the same as the controller answering.

## The unit came back, the log volume reads without touching a partition, and one payload boot returned on its own (2026-11-06, 08:16-08:29)

| Time | Observation |
| --- | --- |
| 08:16:39 | the watcher saw `11b5d7c3 fastboot` - the held state from 04:20 was over, without any host action |
| 08:18 | `fastboot devices` showed it as **recovery**, and `adb devices -l` gave `product:odin model:Mi_MIX_4`; `adb shell id` is `uid=0(root) … context=u:r:su:s0` |
| 08:20 | `mount -o ro /dev/block/by-name/logfs /dev/logfs_ro` in stock recovery lists `UefiLog0..4.txt`, 65,536 bytes each, and **no `UNIXNU.TXT`**; all five pulled to `facts/boot-trace/20261106-082027/` (`facts/` is gitignored) |
| 08:20 | `read-boot-trace.py parse` on them: one boot's log reaches `Apply Overlay total time: 399 ms`, both reach `Start EBS [4605]` / `[5183]`, **neither has a `ReadyToBoot` line**, no `UNIXNU.TXT` |
| 08:21:07 | `adb reboot bootloader` → `11b5d7c3 fastboot`; `getvar product` = `odin`, `current-slot` = `a`, `slot-successful:a` = `no`, `slot-retry-count:a` = `3` |
| 08:25 | `fastboot boot /tmp/odin-payload-v10.img` (85,536,768 bytes): `Sending OKAY [1.939s]`, `Booting OKAY [0.169s]`, nothing written to any partition |
| 08:26:30 | **the unit answered by itself**, in recovery with adb - no power-key hold, which is what the 04:20 round needed |
| 08:27-08:29 | the mount attempt after that boot failed with `adb: no devices/emulators found`; the unit then left both channels, and a 45-minute watcher was started |

Two things follow, and one measurement is still owed.

**The readback channel does not need a partition write.** Step 3 of the session plan told the next
reader to flash a recovery into `boot_a` because `fastboot boot` of TWRP is refused by ROM
authentication. Stock recovery - already in this phone - is root, and `logfs` mounts read-only from
it, so the instrumented volume is reachable with `adb shell mount -o ro`, `adb pull`, and
`read-boot-trace.py parse`. That retires the only step in the plan that wrote a partition for
observation. It has now been exercised for real: five files pulled, classified, and the classifier's
"if ABL reached Start EBS, the stop is inside DXE" branch is what these logs actually say.

**The v10 payload boot ended without human recovery.** The 04:20 round's run needed a physical
power-key hold; this one came back into recovery on its own within about a minute, which is what the
`entry_probe_reset_delay = 6` build is for. Falling into recovery rather than into Android is
consistent with the A/B counters read at 08:21 (`slot-successful:a = no`, retry-count 3, since 6 at
the earlier measurement): the one-shot boot ages the counter, and ABL sends the unit to recovery.
Nothing on `boot_a` changed - it is still the owner's stock image - so a normal boot of the phone is
not affected by these runs beyond that counter.

**What is still owed.** The `UNIXNU.TXT` *after* the v10 boot was not read: the unit was in recovery
for about ninety seconds and USB dropped before the mount completed, and it has not reappeared since.
So the v10 firmware's own report - whether `OdinBringupLog` dispatched, what `fdt handoff:` said about
the device tree and the initrd range, whether the log volume mounted at all - is still unmeasured, and
the pre-08:20 logs are from the earlier images, which had no instruments and no `DarwinBoot` in the
volume. The next sighting of the unit gets the log read as its first action; nothing about the FD or
the driver work above is claimed as device-confirmed on the strength of this boot.

## The archive the kernel link actually reads is named by the build script, not by the board (2026-11-06, 08:33)

`docs/porting/drivers.md` #3 step 4 says the recipe "must produce the archive named by the link
configuration", and the link configuration is `scripts/build-xnu-4k-baseline.sh`, which hardcodes one
path per driver slot:

```sh
if [ "${XNU_NATIVE_UFS:-0}" = 1 ]; then
  UFS_ARCHIVE=$ROOT/build/sheng-ufs/libShengUfs.a
  test -f "$UFS_ARCHIVE"
  KERNEL_EXTRA_ARCHIVES="$KERNEL_EXTRA_ARCHIVES -Wl,-force_load,$UFS_ARCHIVE"
```

The slot is per driver, not per board, and the same shape holds for `XNU_NATIVE_ADRENO`
(`build/adreno740/libAdreno740.a`) and `XNU_ARMCPU` (`build/armcpu/libArmCpu.a`). So a board driver
that writes only its own tidy path is a driver nothing links, and the build still prints that it
passed. `build-odin-ufs.py` now installs to the slot path as well as to `build/odin-ufs/`, verifies
the two are byte-identical, does it **after** the board-value read-back so a build that fails that
check never reaches the link path, and deletes both copies under `--clean`. Current artifact:
`4b10ad446f132b96fb102454ea6a37075d2f6bffb41c44ab0a2ade1be0803090`, 513,400 bytes, at both paths.

> Superseded at 09:20 by the section further down: once `ShengUfs` is a selected component whose
> source `feeds.toml` pins to `package/ufs`, the catalog recipe writes that slot itself, so the
> board script stopped installing - two writers of one link path is how a stale archive survives.
> The rest of this paragraph still holds: the slot is named by the build script, not by the board.

Nothing links it yet, and that is the choice: `CONFIG_XNU_NATIVE_UFS` stays "not set" in
`configs/odin_defconfig` and `[kernel] archives` stays absent until the driver has read a known block
back. What enabling it takes is now named rather than guessed, and one of the four is already done:
`CONFIG_XNU_BUILD_ARCHIVES=y` is on for odin already (resolved in
`out/odin/ipados-17.7.11-21H461/odin/.config` line 1, from the arch profile's
`UniXNU/profiles/arch/arm64/configs/common.config` line 1, pulled in by
`[kernel] config_fragments = ["arch:configs/common.config", …]`, not from
`configs/odin_defconfig`) - which is also why `logs/component-ArmCpu.log` and its two siblings exist.
What is left is the recipe command in `[kernel] archives`, `CONFIG_XNU_NATIVE_UFS=y`, and
and `VerifiedRoot`/`VirtioMmioBlock` as selected components - which is now how it works, and was
measured rather than assumed: adding them to `[components] include` and re-running
`./unixnu tree -D ../UniXNU-odin --os ipados-17.7.11-21H461` assembled `kits/VerifiedRoot/include/
verified_root.h` and `drivers/VirtioMmioBlock/` into the tree from the shared repository's own `base`
modules (`status` lists both as `base`, not `git pinned`), after deleting the hand-copied directories
first. The recipe then builds from a tree it did not prepare by hand, in both shapes it can be invoked
in: as `tree/scripts/build-odin-ufs.py` with `cwd=tree` and `$UNIXNU_DEVICE` set, which is what
`build_archives()` does, and from the device repository with no environment at all, where the tree is
found by globbing `UniXNU/out/*/*/odin/tree` rather than by hardcoding an OS profile.

## What the catalog GPU driver would actually do on odin (2026-11-06, 08:50)

The unit stayed off USB, so the GPU inventory went first - it is the one area whose blocker had been
described as "the addresses differ" without ever being checked against the driver. Read the driver
first-hand (`UniXNU/drivers/Adreno740` at `a9a2cbb43b89d672e2921e19721a6438b738b17f`, 30 `.cpp` and 31
headers) and the answer is different from what was assumed, in both directions.

Addresses are not the blocker. The driver takes every window from the device tree rather than from a
constant: `NativeAdrenoService.cpp` parses the provider's `reg` (`NativeAdrenoBoard::parseReg`,
`#address-cells`/`#size-cells` honored, `count < 2` refused), and the GMU half reads its bases from a
`NativeAdrenoGmuService` node - `gmu_windows[index].base = node->windowAddress(index)` - with the
comment "the GMU node publishes its bases so no DT phandle resolution is needed". So a board with the
right names and the right window list needs no address change at all.

Names and the GMU layer are. Three facts, each from a file rather than from inference:

- both probe filters are substring tests over the raw `compatible` block - `advertisesAdreno()` looks
  for `"qcom,adreno"` (line 105) and `advertisesGmu()` for `"qcom,adreno-gmu"` (line 25) - and this
  board's a6xx nodes carry `compatible = "qcom,kgsl-3d0"` and `compatible = "qcom,gpu-gmu"`. Both fail
  both needles, which is the safe direction of failure.
- the unsafe direction is the third graphics node. `"qcom,adreno"` is a substring of
  `"qcom,adreno-smmu"`, which this port's own `sm8350.dtsi` publishes on `iommu@3da0000` with exactly
  two windows - the count the driver's `count < 2` check asks for. Bind that and `maps_[0]` is the SMMU
  global block, `RBBM_STATUS` at 0x840 sits well inside its 128 KiB, and nothing faults. A driver for
  this board has to match compatible *elements*, not bytes.
- the window shapes genuinely differ, so the a7xx list cannot be reused. An applied a7xx tree
  (`Mu-Silicium/Resources/DTBs/gts9wifi.dts:2540-2543`) gives the gmu node three windows - `gmu`
  0x3d6a000/0x35000, `rscc` 0x3d50000/0x10000, `gmu_pdc` 0xb280000/0x10000 - and the driver binds its
  five-window adapter only when the node publishes three or more. On this unit's applied tree
  (`facts/live-dtb.dts`, `qcom,gmu@3d69000`) the same node has two: `kgsl_gmu_reg` 0x3d6a000/**0x34000**
  and `kgsl_gmu_pdc_cfg` **0xb290000**/0x10000, because RSCC belongs to the GPU node at a6xx
  (`rscc` is window index 2 of `qcom,kgsl-3d0@3d00000`, 0x3de0000/0x10000). Hand the CM3 loader the
  a7xx list and it maps an RSCC the node does not have, at the wrong base.
- the sheng coupling is narrower than it looked and still decisive: 6 of 61 files mention `Sheng` and
  3 include `ShengGmu.h` (`NativeAdrenoService.cpp`, `NativeAdrenoGmuConfig.h`,
  `NativeAdrenoGmuPlatform.h`), and `ShengGmu.h` is not anywhere in this workspace - it lives in
  `Sm8550Platform` (`kits/Sm8550Platform`, `UniXNU-sm8550-common.git`, `source_files = ShengGmu.c,
  ShengGpuSmmu.c, ShengGmuCommandDb.c`), which the catalog lists as this driver's first dependency and
  which odin does not select. The GPU service, client, ring, memory, context and command paths - the
  other 24 translation units - do not name sheng at all.

That is now a test rather than a note: `package/OdinGpuBinding.{h,c}` plus
`package/OdinGpuBindingTests.c`, suite `gpu-binding` (seventeen suites in `run-tests.sh`). It pins the
seven a6xx GPU windows and the two GMU windows with names and sizes, exports the four this port actually
publishes - the last three stay out for the `arm-io` 16 MiB alignment reason already written in
`sm8350.dtsi` - asserts both a7xx needles refuse this board's GPU and GMU compatibles, asserts the
substring rule *accepts* the SMMU block while an element matcher refuses it, and asserts the two
generations disagree about where RSCC lives, how big the GMU block is and which PDC base is right.

Two stale names went out of the overlay with it. The DSDT's GPU0 preamble said the register block is
addressed as `OG_GPU_BASE` - the macro is `OGP_GPU_BASE` - and that "the votes are written directly by
`package/OdinGpuPower.c` at 0x3d90000", a file that does not exist. What exists is
`package/OdinGpuPowerBoard.h`, which names GPUCC as one of its own five windows (`OGP_W_GPUCC`) and
waits for a caller that has mapped it, so the reason GPUCC is not declared under another device's id is
now stated as "nothing maps it yet" instead of citing a file. Comment-only: `check-odin-dsdt.py
--require` still reports 16 devices, 18 register windows and 5 interrupts verified, and recompiling the
table reproduces it byte for byte; `sync-odin-uefi.py` named exactly `DSDT.asl` as the drifted file and
installed 1 of 22.

What this changes in the plan: the odin GPU route is its own a6xx component, not `Adreno740` with its
two needles edited - the catalog's own `AGENTS.md` says to preserve runtime classes, bundle names and
exported symbols of a catalog component, and the cold start underneath those three files is a7xx HFI
while a6xx GMU bring-up is a different sequence (`a6xx_gmu.c`). What carries over unchanged is the
mechanism this port already proved for storage: one board recipe, one link slot
(`build/adreno740/libAdreno740.a`, named by `build-xnu-4k-baseline.sh` for `XNU_NATIVE_ADRENO`), and
read-back of the board values before the archive is installed. Nothing is selected for GPU: the three
nodes are `status = "disabled"` in `sm8350.dtsi`, no GPU archive exists, and the GX domain has still
never been brought up on this port.

## The storage driver is selected the way the docs select it, and the identity question was already answered on paper (2026-11-06, 09:05-09:25)

The last host-side item blocking storage selection was written as "the inherited
`org.blu-sharky.NativeUfs` bundle identity, whose matching rules this port should not discover by
booting". It did not need booting, and it did not need guessing: the rule is in the docs, and it says
the opposite of what the note implied.

- `docs/porting/migration.md:162-163` - "Keep the source filenames, runtime classes, bundle IDs,
  plugin filenames, exported symbols, and protocol IDs recorded in `runtime_identifiers`", and the
  catalog records exactly those three for the component:
  `ShengUfs.runtime_identifiers = ["NativeUfs", "NativeUfs.cpp", "org.blu-sharky.NativeUfs"]`
  (`components.toml:137,141`). So the `Info.plist` still carrying sheng's bundle identifier is the
  requirement being met, not a defect waiting to be fixed. Renaming it would be the porting error.
- `docs/porting/ufs.md` names the official implementation as ShengUfs "with runtime class `NativeUfs`"
  and its Configuration section says to select "the matching storage component in the complete
  `[components] include` array", because "the component source is pinned in the device repository".
- `docs/porting/device-repository.md` closes it: "Board driver submodules belong to the device
  repository. sheng pins ShengUfs, ShengHidInput, ShengNovatekTouch and ShengPreflight there."

So the fork went in under the catalog identity rather than beside it. `feeds.toml` now carries a
`[[source]] kind = "driver" name = "ShengUfs" local = "package/ufs"` entry (relative paths resolve from
the file that contains them, and `unixnu fetch` is not involved for a local module), and
`board.toml [components] include` gained the eighth name. Measured, not assumed:

```
tree/drivers/ShengUfs -> /Users/.../UniXNU-odin/package/ufs     (a link, so identity is by construction)
status --json: {"name": "ShengUfs", "origin": "local (feeds)", "local": true,
                "revision": "a09bc3ae29363a2aa12c8203d1955b35bd87bfb4", "pin": null}
```

Two things fell out of that which are worth keeping because they change how this board is built.

`[kernel] archives` being absent does not mean "nothing is built". `archive_plan()` in
`scripts/unixnu/kernel.py:126-129` treats a missing `component:` entry as implicit and adds every
selected component whose catalog spec has a `build` at `build_stage = "kernel"` - which is the real
explanation for `logs/component-ArmCpu.log` and its two siblings, and it means the board recipe never
had to be named anywhere.

> Wrong, and corrected about twenty minutes later by the pipeline rather than by reading: the board's
> absent array does not reach that implicit branch at all, because `ctx.board` is already merged with
> `profiles/arch/arm64/profile.toml`, which supplies an **explicit** eight-entry `archives` list
> containing `component:ArmDTPlatform`, `component:ArmCpu` and `component:SoftwareAES`. Those three
> logs came from the profile's list. `explicit = True` then means "everything selected with a
> kernel-stage recipe must have a position", so the moment ShengUfs, RamBlock and VirtioMmioBlock were
> selected the kernel step refused with `[kernel] archives needs component entries for: RamBlock,
> ShengUfs, VirtioMmioBlock` - which also says something about how recently anyone had run a kernel
> build on this board. The fix and what the build then did are in the next section. Running the catalog recipe on the pinned source now builds odin's driver
exactly as the pipeline would: `ShengUfs: -Werror build and arm64-apple-ios17.0 object audit passed`,
513,480-byte `build/sheng-ufs/libShengUfs.a` holding `NativeUfs.o`, 54 `NativeUfs` symbols with
`__ZN9NativeUfs10gMetaClassE` and `__ZN9NativeUfs12adoptAndReadEj` both defined.

And the board recipe stopped installing into that path. Its slot copy existed because
`docs/porting/drivers.md` step 4 warns that an archive nothing links is a driver that is never in the
kernel - true when only `build-odin-ufs.py` could produce odin's object. Once the component is
selected, the pipeline writes the same path from the same file, so keeping the second writer would
only mean two digests and two naming conventions for one link slot. `build-odin-ufs.py` is now the
standalone check: compile, audit, and read the board values back (`0xE0`, AXI `0x77010`, AHB
`0x77018`, `0x01d84000ULL`, `0x01d87000ULL`, the two unobtained registers as `0u`).

One more honesty note, from the same run: rebuilding unchanged source through the same recipe changed
`build/odin-ufs/libOdinUfs.a` from `130b09aa…` to `007aa5f0…`, because `ar` records timestamps. So the
archive digest identifies a build instance, exactly like the firmware FD's does, and is not a content
check - which is why the value read-back, not the digest, is what the recipe trusts.

What did not change: `CONFIG_XNU_NATIVE_UFS` is still unset, `native-ufs-root=1` is still absent, the
payload's Data seed is still absent, and both v10 images are still byte-identical to the ones that
were booted at 08:25. Selection here means "this is what a build produces", and the kernel still does
not force-load the driver until the unit reads a known block back.

## The Data window is not a board number, and the enablement list is now a list rather than a guess (2026-11-06, 09:25-09:45)

Enabling storage was described as "two edits plus the Data seed". The seed was never named, so it was
read out of the driver instead of copied from another device's record, and three things came out.

**The driver's argument surface, from its own source.** `package/ufs/NativeUfs.cpp` parses eleven boot
arguments, no more: `native-ufs-probe`, `native-ufs-root`, `native-ufs-diagnostics`,
`native-ufs-stats-delay` and seven sheng-prefixed policy ones (`sheng-log`, `sheng-log-reserve`,
`sheng-data-persist`, `sheng-dpu`, `sheng-dpu-scanout`, `sheng-wifi`, `sheng-wifi-attr`). So
`native-ufs-stream=0xe0` and `native-ufs-smmu-takeover=1`, which other device records in
`docs/.vitepress/device-records/` pass for their UFS bring-up, are **not read by this implementation**
- `grep -r "native-ufs-stream" package/ufs` is empty. Copying those records verbatim would have added
arguments that do nothing while the stream id actually came from the compiled constant `0xE0`. The
same rule the identity question turned on applies to their names: they are `runtime_identifiers`-class
identifiers of the official component, so they stay spelled `sheng-*`.

**The store's address is computed, not configured.** `native_ufs_store_open` (`:1283-1310`) derives it
from the GPT it parsed: `reserve = <MiB> * 256` four-KiB blocks with `sheng-log-reserve` defaulting to
1024 and anything above 16384 falling back to that default, then
`first = userdata_last + 1 - reserve - blocks`, refused as `size` when the request does not fit above
the reserve, as `overlaps the root image` when what remains below it is smaller than the root image
plus 1024 blocks. The log is fixed geometry (`:1468-1487`): the last 32 MiB of the partition
(`kLogReserveBlocks = 8192`) with a 256 MiB export region below it (`kExportBlocks = 65536`), opened as
**one** write window of 73728 blocks - and if the reserve cannot hold both it refuses as
`reserve too small for the log`. The code also says the reserve is a lifetime value: "a different value
moves the store: the old one is read as blank".

Transcribed into the host transport as `ut_place()` and asserted against this unit's measured geometry
in suite `ufs-transport` (`package/OdinUfsTransport.c`, `package/OdinUfsTransportTests.c`), with
`first_lba = 2967552`, `last_lba = 61844474` (58,876,923 blocks):

| value | 4096-byte LBA | size |
| --- | --- | --- |
| Data store, 4 GiB request | 60533755 | 1048576 blocks |
| reserve above it (1024 MiB) | 61582331 .. 61844474 | 262144 blocks |
| log region (last 32 MiB) | 61836283 | 8192 blocks |
| log write window (export + log) | 61770747 | 73728 blocks |
| unused gap between store and window | 61582331 .. 61770746 | 188416 blocks (736 MiB) |

**The size does not come from the board either.** `native_ufs_store_open` has no caller inside the
driver - it is one of five weak-imported exports (`store_open/store_read/store_write/store_sync/
store_gpt_check`) that `drivers/RamBlock/NativeRamBlock.cpp:89-96` calls, and it sizes the store from
its own RAM disk (`(isBig ? big.bytes : sparse.bytes) / 4096`). So "the Data seed" is not a
`board.toml` number: it is RamBlock being selected and linked, plus whatever `--data-ramdisk`
(`payload.check_data_input`, required with `CONFIG_XNU_OWNER_DATA_MOUNT`) the owner Data volume needs.
`RamBlock` is catalog-selected (`scope = "storage"`, no dependencies, recipe
`build-arm-driver.py RamBlock` -> `build/ram-block/libRamBlock.a`) and it links only under
`XNU_NATIVE_RAM_BLOCK=1` (`build-xnu-4k-baseline.sh:207,719`), so selecting it changes what builds and
not what boots, exactly like ShengUfs did above.

Enablement is therefore a named list, all of it host-verifiable except the milestones: `[components]
include` gains `RamBlock`; `CONFIG_XNU_NATIVE_UFS=y` plus `CONFIG_XNU_NATIVE_RAM_BLOCK=y`; the kernel
arguments `native-ufs-root=1` and `sheng-data-persist=1` (or `=2`, the level that asks the driver for
its own write window) and `sheng-log=1` only once a log channel is wanted; the Data seed supplied
through `--data-ramdisk`; and one fixed `sheng-log-reserve` chosen before the first write and never
changed afterwards, because the store's address depends on it. Nothing in that list has been applied:
the two v10 images still hash `860d63a4…` and `673a93a1…`.

> Superseded at 09:55 by the section below, which turned those flags on instead of reasoning about
> them: the list is real, but "host-verifiable" was not - the link refused seven symbols, so
> enablement is a chain with two open ends (a root verified-root policy bundle and a boot-progress
> provider) and the milestones sit behind it, not beside it.

## RamBlock is the Data side, and its contract with odin's storage archive closes symbol by symbol (2026-11-06, 09:45-10:00)

`docs/porting/drivers.md` #2 lists the storage family as "ShengUfs, RamBlock, VirtioMmioBlock,
VerifiedRoot", and the previous section showed why the second of those is not optional for odin: the
Data store's size and its open call come from RamBlock, not from the board. It is now selected - the
ninth name in `[components] include` - and measured rather than assumed:

- the tree gained `drivers/RamBlock` (catalog checkout at `4be2d7eb05ef5a98126c91e0302c149140c0e3e1`)
  plus `drivers/NativeRamBlock`, which is the `legacy_name` alias the resolution rules add, not a
  second component.
- the catalog recipe builds it against this kernel's records: `RamBlock: -Werror build and
  arm64-apple-ios17.0 object audit passed`, `build/ram-block/libRamBlock.a` 301,472 bytes with
  `NativeRamBlock.o` inside.
- the contract between the two archives is now checked, not hoped for. `nm -u` on RamBlock asks for
  six `native_ufs_store_*` names (`mode`, `open`, `read`, `write`, `sync`, `gpt_check`); `nm
  --defined-only` on odin's `libShengUfs.a` defines exactly those six, and the difference is empty.
  That matters because the imports are `weak_import`: a missing one does not fail the link, it fails
  the `if (... && &native_ufs_store_open && ...)` test at `NativeRamBlock.cpp:89`, and the store
  silently never opens.

Two link gates were read out of `build-xnu-4k-baseline.sh` instead of inferred, because both decide
whether an enablement edit would even be honest:

- `XNU_NATIVE_RAM_BLOCK=1` is refused unless `XNU_NATIVE_AES=1` (or `XNU_SOURCE_STORAGE=1`) at lines
  214-219. Odin already resolves `CONFIG_XNU_NATIVE_AES=y` (`.config` line 6), so that precondition is
  met today and needs no new component.
- `XNU_OWNER_DATA_MOUNT` is read at line 418 with a default of 0 and only becomes a `-D` flag for
  `kern_exec.o` (line 507) - it is a mount-path switch, not a driver switch.

And one thing that does *not* exist here: the sibling record for another board says
"point `CONFIG_XNU_NATIVE_UFS_ARCHIVE` at build/luming-ufs/libLumingUfs.a", which reads as if the
native-UFS archive path were configurable. It is not, in this pinned tree - line 639 hardcodes
`UFS_ARCHIVE=$ROOT/build/sheng-ufs/libShengUfs.a`, and `grep -rn NATIVE_UFS_ARCHIVE` over `scripts/`
and the docs returns nothing (the 21 `_ARCHIVE=` assignments in that script cover other drivers). So
the pipeline writing precisely that path, which is what the last section measured, is not a workaround
- it is the only contract this build honors, and copying that record's config line would have been a
second no-op alongside the two no-op boot arguments.

Nothing was enabled: `CONFIG_XNU_NATIVE_RAM_BLOCK` and `CONFIG_XNU_OWNER_DATA_MOUNT` do not appear in
odin's resolved `.config` at all, `CONFIG_XNU_NATIVE_UFS` is still "not set", no `--data-ramdisk` was
passed, and the two v10 images were re-hashed after all of this and still read `860d63a4…` and
`673a93a1…`. Selecting a component changes what the build produces; the link flags are what change
what the phone boots, and those are still waiting on a known-block read.

## What actually happens when odin's storage driver is linked into the kernel (2026-11-06, 09:55-10:15)

Every previous section stopped one step short of the thing itself: the driver compiles, the archive
lands in the slot, the flags stay off. So the flags were turned on **as an experiment** - defconfig
copied aside, `kernel/kernel.macho` and `kernel/kernel.json` snapshotted with their digests - and the
kernel was built. Three results, none of them what the record claimed.

**1. `unixnu build kernel` refused before compiling anything.**

```
unixnu: [kernel] archives needs component entries for: RamBlock, ShengUfs, VirtioMmioBlock
```

The section above explained the missing entries as "absent means implicit, everything selected gets
built". Wrong. `ctx.board` is already merged with `profiles/arch/arm64/profile.toml`, whose
`archives` list names `component:ArmDTPlatform`, `component:ArmCpu` and `component:SoftwareAES`
explicitly - `explicit = True`, so every selected kernel-stage component must have a position, and
the three storage names had none. `board.toml` now states the arch profile's eight entries verbatim
with `component:VirtioMmioBlock`, `component:ShengUfs`, `component:RamBlock` appended, which is what
docs/porting/drivers.md step 5 means by "arrays replace inherited arrays". Two consequences worth
saying plainly: `VirtioMmioBlock` had been selected since the morning and nothing had noticed,
because no kernel build had run since; and copying the profile's list means odin's plan can drift
from a future arch profile silently - the only guard is a link that misses an archive.

Why those three names and not four: `required` is every selected spec with a `build` at
`build_stage = "kernel"`, and dependencies are pulled in the same way, so `VirtioMmioBlock` needed a
position because `components.toml` gives it one and lists it as `ShengUfs`'s first dependency, while
`VerifiedRoot` did not, because its spec is `build_stage = "embedded"` with `build = []` and it
contributes only `kits/VerifiedRoot/include/verified_root.h` to the compile.

What the plan does *not* do, and this is the part the last section's "changes what builds, not what
boots" was resting on without citing: `build_archives()` (`scripts/unixnu/kernel.py:140-167`) runs the ordered recipes
and then only checks that any `*_ARCHIVE` value in `xnu_env` exists on disk - it never hands an
archive to the link. Every `-force_load` sits behind its own flag in the baseline script
(`:638-643` native-UFS, `:688-693` virtio-block, `:719-746` RAM block), so a plan entry is inert until
the corresponding `CONFIG_` line is set. That is a code path, not a digest comparison, and it matters
here because kernel digests move with every build (`4fc100be…` below is that effect), so byte equality
could not have proven this on its own.

**2. The link then failed on the driver's own imports, and the list is the finding.**

```
  "_verified_root_key", "_verified_root_policies", "_verified_root_policy_count",
  "_vr_open", "_vr_verify_block", "_vr_xnu_crypto"   referenced from libShengUfs.a[2](NativeUfs.o)
  "_boot_progress_poll"                              referenced from libShengUfs.a[2](NativeUfs.o)
ld: symbol(s) not found for architecture arm64
```

`nm -m` puts the two groups in different categories: the six `vr_*`/`verified_root_*` are strong
`(undefined) external`, while `boot_progress_poll` is `(undefined) weak external` - and the kernel
link refuses the weak one too, so "it is declared weak, so it will bind to null" is not how this link
behaves. Both groups have named providers, and neither provider is odin's today:

- `build-verified-root-probe.py` compiles `kits/VerifiedRoot/src/verified_root.c` and
  `adapters/xnu_crypto.c` into `build/verified-root-xnu/libVerifiedRootProbe.a`, which the baseline
  script force-loads when `XNU_VERIFIED_ROOT_PROBE=1`. Adding it to the plan and setting the flag got
  further and stopped one level down: the builder reads
  `build/verified-root-systemos/verification.json` - the verified-root **policy bundle for the
  selected root volume**, which is a payload/userdata product. So the crypto half of the storage path
  is gated on having a root policy, i.e. on the same root work that is still ahead.
- `boot_progress_poll` has no provider in this checkout at all. The kernel patch
  `patches/xnu/zzz-boot-progress.patch` only *declares* the API behind
  `#if XNU_BOOT_PROGRESS`; the definitions belong to the device repository, and the sibling records
  list them as board files (`paths = ["package/BootProgress.c", "scripts/build-boot-progress.py", …]`
  in the ishtar and sheng records). `grep` across this workspace finds no `build-boot-progress.py`,
  and the flag that would use it requires three more (`XNU_NATIVE_UFS=1`,
  `XNU_OWNER_ROOT_AUDIT=1`, `XNU_SOURCE_CORECRYPTO14=1`, `build-xnu-4k-baseline.sh:82-88`). odin does
  not have a progress writer and is not going to invent one in the dark: what it does have with a
  panel nobody can read is a reason to keep the boot returning on its own, which is exactly the trade
  already recorded in `[payload]`.

The chain, measured rather than described, is therefore:

```
CONFIG_XNU_NATIVE_UFS=y ─┬─ libVerifiedRootProbe.a ─ build-verified-root-probe.py
                         │    └─ requires XNU_SOURCE_CORECRYPTO14=1 and CRYPTO_BOOTSTRAP="prelinked"  (both already set)
                         │        └─ requires build/verified-root-systemos/verification.json          (root policy: not built yet)
                         │            └─ needs CONFIG_XNU_VERIFIED_ROOT_PROBE=y, OWNER_ROOT_AUDIT=y,
                         │               OWNER_ROOT_TRUST=y (which needs NATIVE_VIRTIO_BLOCK=y), BOOT_PROGRESS=y
                         └─ libBootProgress.a ─ scripts/build-boot-progress.py + package/BootProgress.c
                                                   (a device-repository file odin does not have)
CONFIG_XNU_NATIVE_RAM_BLOCK=y ─ requires XNU_NATIVE_AES=y (already set) and the RamBlock archive (built)
```

**3. The reverted state builds, and the bytes are the bytes that were booted.** After restoring
`configs/odin_defconfig` (which needed `./unixnu defconfig odin_defconfig` re-run - editing the file
alone does not touch the resolved `.config`, another trap worth naming) the same command completed and
printed `kernel/kernel.macho sha256 4fc100be…`. That is the same image content rebuilt an hour later,
not the artifact the v10 payloads were packaged from: kernel digests move with build timestamps, like
the archives' and the FD's. The recorded bytes were therefore restored from the snapshot and
re-verified - `14d587cdfe65d49a7860dc36bb7119c4291ce510cade384408cdb66007a10e3f` for `kernel.macho`
and `a12496ad…` for `kernel.json` - so the tree once again holds the kernel that is inside
`/tmp/odin-payload-v10.img` (`860d63a4…`) and `/tmp/odin-fd-v10.img` (`673a93a1…`), both re-hashed
here and unchanged.

What this changes in the plan: "enablement is two edits plus a seed" is withdrawn. Enablement is a
chain, its two ends are a verified-root policy bundle and a boot-progress provider, and the driver
cannot enter a kernel until both are closed - which also means the device milestones listed above are
gated behind them, since `native-ufs-probe` and `native-ufs-diagnostics` are code inside the driver
that is not yet linkable. The two ends differ in kind: the policy bundle is built from the selected
root image, which is on this machine, so it is host work; the progress provider is a device-repository
file this port does not have, and odin has no readable panel to write one for, so its shape has to be
decided against the observation channel rather than guessed.

## Still required, and why nothing was invented for them


- ~~GCC register offsets~~ closed by the clock layer above; ~~the eUFS branch family~~ closed by
  the storage family correction below, and the transport that needed it is now written.
- ~~Userdata geometry~~ closed by the 2026-11-05 measurement: `first_lba = 2967552`,
  `last_lba = 61844474`, `lba_bytes = 4096`, now in `board.toml`. The partition starts at byte
  12147647488 and spans 241159876608 B (224.57 GiB). Absolute LBAs: valid only while this GPT is
  unchanged, so re-read them after any repartition.
- ~~Root volume UUID~~ closed: `04769D26-2CA0-4825-B443-E2E5F88300F2`, the single System volume of
  `044-76040-038.dmg` inside `iPad_Pro_HFR_17.7.11_21H461_Restore.ipsw`. The ADT generator now
  publishes `/chosen/root-matching` with that UUID; the image is file-derived, so nothing here
  needs the device.
- **Flash burn sequence**: the erase/DMA loop, and the `.ftb` image itself, which lives only on
  the vendor firmware partition.
- **Panel orientation for touch**: no rotation property is set on this board, so it stays a
  measurement rather than an assumed constant.
- **TLMM base for the pin programming**: node `0xf000000` versus the sibling firmware's GPIO device at
  `0xf100000` (see the ACPI cross-check). Re-read `pinctrl-lahaina.c`'s register base against that
  distinction, or settle it from odin's own dumped DSDT, before `tb_pin_ctl()` is used on hardware.
- ~~`odin/DSDT.aml`~~ closed on 2026-11-06 by authoring it, because this unit cannot supply it by
  dumping: Android boots the board from the device tree (`androidboot.dtbo_idx=26`, `dtb_idx=0`),
  `/sys/firmware/acpi/tables` does not exist even under root adb, and a byte search of
  `facts/xbl_a.img` finds zero occurrences of `DSDT`, `APIC`, `FACP`, `GTDT`, `IORT`, `MCFG`, `PPTT`
  or `DBG2`; the GPT has no `sdt`, `acpi` or `toolsfv` partition either. The table was therefore
  written from this unit's own applied device tree and cross-checked descriptor by descriptor
  against it (see the section above), on the published `DSDT_Minimal.asl` shape for the CPU block.
  Nothing was copied from venus, which would have described devices this board does not have.
- ~~Vendor DXE drivers and the panel XML set~~ closed by the 2026-11-06 XBL read: `scripts/import-odin-uefi.py`
  now generates `Binaries/odin` - 94 AArch64 modules plus 51 raw files, including this board's
  `Panel_K8_42_02_0a_amoled_dsc_cmd.xml` - from the volume inside `xbl_a`, with the stock GUIDs.
  The bytes stay outside Git; the FDF entries in `uefi-odin` were rewritten to point at them.
  The firmware side then needed only the ACPI table, which is covered by the authored-DSDT section
  below, so what remains before a build is a Mu-Silicium checkout placed around `odinPkg`.
- ~~Mu-Silicium checkout inputs~~ closed on the board side by the 2026-11-06 work above: `uefi-odin`
  now carries `BootShim/BootShim.S`, `Resources/Configs/odin.toml` (`base = 0x9FD00000`,
  `size = 0x00200000`, `header_version = 1`) and `Resources/Scripts/mkbootimg.py`, and `board.toml`
  declares `submodules`, `patches` and the twelve package paths. What is left is mechanical: the Mu
  tree itself has to be placed around `Platforms/Xiaomi/odinPkg` before a build. `header_version = 1`
  rather than venus's shape because this unit's stock `boot_a` is version 3 while the bundled
  `mkbootimg.py` needs a separate `--dtb` for anything above 1, so only 0 and 1 are usable.
- ~~DRAM size~~ closed by the 2026-11-05 measurement: an 8 GiB SKU. The applied DT splits it into
  `0x80000000+0x39700000` and `0xC0000000+0x1C0000000` around a 0x6900000 hole; the ADT takes one
  contiguous range, which is the full 8 GiB window starting at 0x80000000.
- **Modem PIL versus DXE heap**: recorded in `uefi-odin` as an open conflict.

## Verification actually run

The whole host suite is one command; it builds and runs every suite in `package/`:

```sh
sh package/run-tests.sh
# board-facts touch-bus fts-protocol clocks reservations touch-report touch-pipeline display-bl
# gpu-pm4 gpu-binding power-board gpu-power ufs-transport ufs-smmu ufs-gcc boot-trace uefi-sync
#   ... all checks passed        (exit 0, seventeen suites)
```

```sh
dtc -I dts -O dtb -i ../UniXNU-sm8350-common/dts -o /tmp/board.dtb dts/odin.dts
  # 0 errors and 0 warnings, after renaming gmu@3d69000 to gmu@3d6a000 - the vendor's unit address
  # disagrees with its own reg (lahaina-gpu.dtsi:285-289) - and giving the bluetooth node the unit
  # address its reg already carried. The window is what a driver maps, so nodes are named after it.
scripts/make-adt.py --dtb /tmp/board.dtb --os-profile profiles/os/ipados-17.7.11-21H461/profile.toml \
  --board ../UniXNU-odin/board.toml --unique-chip-id 0x0102030405060708 --output /tmp/odin.adt
  # the seed must be a 64-bit value: a 128-bit hex string is refused with
  # "Platform identity requires a nonzero u64 seed and u32 chip ID"
  # measured again after the node-name fix below, with the same seed:
  #   board as committed (gic only): 13792 bytes
  #   all 11 exported nodes enabled: 16912 bytes
  #   arm-io window: the lowest exported register is ufshc 0x1d84000, so the base aligns down to
  #   0x1000000; the highest end is the GIC redistributor at 0x17b60000, a raw span of 0x16b60000
  #   which the generator rounds up to 0x17000000. Non-zero base, as the constraint requires.
python3 scripts/porting-record.py check --device ../UniXNU-odin                       # 13 areas

./unixnu fetch -D ../UniXNU-odin
  # https git fails on this host with "Error in the HTTP2 framing layer"; the feed resolves with
  # a per-invocation rewrite, which touches no configuration file:
  GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0='url.git@github.com:.insteadOf' \
    GIT_CONFIG_VALUE_0='https://github.com/' ./unixnu fetch -D ../UniXNU-odin
```

## GCC clock layer, implemented and tested

`package/OdinClocks.{h,c}` programs the SM8350 clock controller from the quoted register model:
GCC at **0x100000 size 0x1f0000** (`qcom,gcc@100000`, compatible `qcom,lahaina-gcc`), RCG2 with
`CMD 0x0 / CFG 0x4 / M 0x8 / N 0xc / D 0x10` and `CMD_UPDATE` polled clear, branch CFG with
`BIT(31)` meaning "still halted", the shared vote words at 0x52000-0x52018, and GDSCs as bare DT
nodes where clearing `SW_COLLAPSE` is the enable and `PWR_ON` is the status.

Two things this generation does **not** have, which an SM8550-derived port would silently get
wrong: the later `CMD_SRC 0x1c4 / CFG_SRC 0x1c8` RCG layout, and any `GCC_*_GDSC` dt-binding id
(the power domains are `qcom,gdsc` nodes addressed directly, at `block BCR + 4`).

The SE11 clock is branch CFG `0x1839c` with vote bit 25 in `0x52008`, RCG `0x183a0`, and —
the trap worth naming — the table's third column is `h`, while the register holds `2h-1`.
Encoding it wrong shifts every derived CFG value, so the tests assert the numbers the vendor
driver writes for the same entries: 7.3728 MHz gives `CFG 0x102601, M 0x0180, N 0xC476,
D 0xC2F6`, the XO entry gives `CFG 0x100001` with no M/N/D writes, and UFS AXI gives
`0x100617 / 0x100607 / 0x100107 / 0x100103` for 25/75/150/300 MHz. A 7 MHz SPI request rounds
**up** to 7.3728 MHz under the driver's CEIL policy; there is no exact 7 MHz table entry.

The board gate is now open: `tb_inputs_complete()` returns true, so the touch bus glue reads the
engine instead of refusing, which the bus tests confirm.

```sh
cc -std=c11 -Wall -Wextra -Werror -o /tmp/odin-clock-tests package/OdinClocks.c package/OdinClocksTests.c
odin clocks: all checks passed        # rate rounding, encodings, sequence order, timeouts, HW-owned domain refusal
```

## Storage family correction (task: confirm the eUFS branch family)

`ufshc@1d84000` requests **`GCC_UFS_PHY_*`** — AXI, AGGRE_UFS_PHY_AXI, AHB, UNIPRO_CORE, ICE_CORE,
plus the TX/RX lane symbol branches — with `freq-table-hz` 75000000/300000000 and
`phys = <&ufsphy_mem>` (`lahaina.dtsi:3038-3080`). The `GCC_UFS_CARD_*` family at 0x75xxx belongs
to an external slot and must not be used for this board. The PHY branches use the self-contained
form (enable and status in the same CFG word, `BIT(0)`, with `BIT(1)` as the hardware-controlled
twin) at 0x77010 AXI, 0x77018 AHB, 0x7705c UNIPRO, 0x77064 ICE, 0x770cc aggregate, RCGs at 0x77024
(mnd 8), 0x7706c and 0x77084 (mnd 0), reset BCR 0x77000 and power domain 0x77004 — the domain
sits at BCR + 4, the same relation the extraction found for the other GCC blocks. Implemented as
`og_ufs_phy_enable()` in `package/OdinClocks.c` and covered by the clock test suite.

## UFS transport and SMMU takeover, implemented and tested

The reviewed contract for this subsystem is UniXNU/ShengUfs at
`e2b32cc429e8cf1501161c1d8c517f8994ceb9b2`, whose `GccUfs.h` is an **SM8550** transcription.
Comparing it against this board is the whole porting question here, and the answer is mixed:

| Item | SM8550 (sheng) | SM8350 (odin) | carries over? |
| --- | --- | --- | --- |
| host window | 0x01d84000/0x3000 | 0x01d84000/0x3000 | **yes**, same controller IP |
| power domain | GDSC 0x77004 | GDSC 0x77004 | **yes** |
| apps SMMU base | 0x15000000 (0xd0000 mapped) | 0x15000000/0x100000 | **yes** |
| UFS PHY window | 0x01d80000/0x2000 | 0x01d87000/0xe10 | **no** |
| stream id | 0x60, hardcoded in the driver | 0xE0 | **no** |
| SMMU compatible | arm,mmu-500 | qcom,qsmmu-v500 | **no** |
| AXI / AHB / UNIPRO branch | 0x77018 / 0x77024 / 0x77068 | 0x77010 / 0x77018 / 0x7705c | **no** |

`0x77018` is AXI on one generation and AHB on the other. That single coincidence is why the clock
offsets are cited per generation instead of inherited, and why `OdinBoardTests.c` asserts that the
SM8550 PHY address never appears in this board's header.

Three layers, all host-tested:

- `package/OdinUfsBoard.h` — windows, interrupt, lanes, stream id, the UFSHCI register offsets the
  reference reads (0x00/0x08/0x20/0x24/0x30/0x34/0x38/0x50/0x54/0x58/0x60/0x78), the DMA transport
  layout (UCD at 4096, response at +512, PRDT at +1024, data at 8192, 131072 maximum, so 32 blocks
  per command) and the geometry gates.
- `package/OdinUfsTransport.{h,c}` — adoption (`mask interrupts, stop the firmware's list, settle
  translation, publish the new base, clear stale status, run, wait for `HCS` bit1`), the UTRD word
  packing, the command/query UPIU builders, the response header checks 1-7, autosense decode, and
  the store/log window policy that is the only path allowed to send data to the device.
- `package/OdinUfsSmmu.{h,c}` — the SMMUv2 bypass planner with the two refusals that the SM8350
  generation cannot live with fixed.

Two properties were kept deliberately, because they are what protects the medium:

1. **Quarantine instead of recovery.** A timeout or a fatal interrupt bit (`IS & 0x71880`) marks the
   host poisoned and leaves the buffer allocated. No cancel, no reset, no retry: the controller may
   still own that memory with the doorbell back at zero, so every later call refuses instead.
2. **Geometry before writes.** The transport refuses a write until a window has been opened from
   measured numbers, re-checks the range at submit time, restricts writes to LUN 0, and never lets
   the two windows overlap. A board whose GPT has not been read cannot write at all, which is the
   state this repository is in.

### The two planner deviations, and the device evidence for them

Upstream refuses (a) to look below the eight highest context banks and (b) to accept an exclusive
mapping of our own stream onto a bank it did not choose. The sibling SM7475 port hit both on real
hardware and records the residue as `slot=2 bank=74 smr=800000e0 s2cr=2 id2=5111`: firmware had
already written a stream-match entry for **0xE0** — the same id odin uses — onto a bank of its own
choosing. `OdinUfsSmmu.c` therefore keeps every refusal and every reason string, scans all banks,
and adds `US_MODE_TAKEOVER`, which resets that bank to a clean bypass context (SCTLR, then CBAR,
then VA64, then the AArch64 format, then the stream) only after proving no other valid stream
points at it. `OdinUfsSmmuTests.c` reproduces that device state in a mock register file and asserts
both the old refusal and the new six-write takeover order. It also asserts the stronger case the
reference does *not* refuse: a translating mapping of a *different* stream on the candidate bank
is treated as bank-busy here, which is deviation three.


## Board-fact artifacts written from this evidence

`package/OdinTouchBoard.h`, `package/OdinDisplayBoard.h`, `package/OdinUfsBoard.h` and the host
test `package/OdinBoardTests.c` carry the constants above with per-value verification marks and
guards that refuse to run while required inputs are missing.

```sh
cc -std=c11 -Wall -Wextra -Werror -o /tmp/odin-board-tests package/OdinBoardTests.c && /tmp/odin-board-tests
# odin board facts: all checks passed
```

Verified first-hand by this port (read out of the vendor files, quoted with line numbers):
panel 1080x2400 with full 60 Hz porch set and the DSC block (`display/dsi-panel-k8-42-02-0a-dsc-cmd.dtsi`,
1901 lines), splash 0xea600000/0x2300000 (`lahaina.dtsi:484-487`), TLMM base **0xf000000**
(`lahaina.dtsi:2124`, *not* the SM8550 0xf100000), ipcc 0x408000 (`:2135`), debug UART
0x98c000 from the vendor `bootargs` earlycon (`:37`), SE11 SPI 0xa8c000/0x4000 with
GIC_SPI 356, clock names and GPI DMA (`lahaina-qupv3.dtsi:570-589`), wrapper qupv3_1
@0xac0000 (`:420`), ufshc windows (`lahaina.dtsi:3038-3059`), Adreno chipid 0x06060000 and
GMU (`lahaina-gpu.dtsi`), touch GPIOs 22/23 with 2 mA drive (`odin-pinctrl.dtsi:202-226`).

Reported by the extraction pass but **not yet reproduced line by line** by this port, and
therefore marked `[R]` in the headers: the SDE/DSI controller windows
(`display/lahaina-sde-common.dtsi`), the 90/120 Hz porch values, the backlight range and TE
gpio, `apps_smmu`/`kgsl_smmu` details, the PCIe window list and the QCA6490 supply/GPIO
table. Two files were fetched truncated during this work (`lahaina-qupv3.dtsi` came down as
53 lines before the correct 1079-line read), which is why nothing is promoted from `[R]`
without a direct read.

## Transport decision for input, from the arm-io constraint

The kernel cannot be handed SE11 SPI 0xa8c000, the debug UART 0x98c000 or ipcc 0x408000
through `/arm-io`, because the window base aligns down to 16 MiB and must stay non-zero.
The reference port already solves this shape of problem: `ShengNovatekTouch` builds at stage
`embedded` (firmware side) while `ShengHidInput` (kernel side) only consumes a coherent
contact frame through an IOHIDDevice. So for odin:

- the **FocalTech protocol runs in `uefi-odin`**, which owns the GENI SE directly;
- a kernel-side HID front-end consumes the frame buffer the firmware fills;
- the catalog has no FocalTech component at all, so `FtsProtocol` (identification, firmware
  download, frame read) is new work in both stages, and `ShengNovatekTouch` cannot be reused
  beyond its transport-callback contract.

Resolved since that decision was written: the SPI pin numbers (gpio48/49/50 with CS on gpio51,
from the `qupv3_se11_spi_active` group and the odin override), the GCC base with the S3 vote bit and
halt offsets, and the TLMM layout for this generation (per-pin block, `mux` in bits[5:2]). Still
open: the sensor matrix geometry behind the `fts,*` filter arrays, which only changes the
*x/y-max* sanity limits, and the measured orientation.

## Touch bring-up order, verified against the vendor driver

`drivers/input/touchscreen/fts_spi/` in the pinned vendor tree was read directly for the sequence,
because the order is the part no single primitive carries:

| Step | Source | What it fixes |
| --- | --- | --- |
| interrupts down, reset line low 10 ms, high | ftsCore.c:93-110 | the reset is not a register write when a GPIO exists |
| poll the FIFO for the ready event, whole-byte `0x03` | ftsCore.c:119-121, 237 | see the bug below |
| on a *failed* reset only: SPI4 mode, `msleep(1)`, chip id up to 3 tries with `msleep(10)` | fts.c:5425-5450 | the chip id is the "is anything attached" probe, not a first step |
| identity match after a failed reset means panel present, firmware absent | fts.c:5438-5447 | that is the flash-burn path, and the `.ftb` is still missing here |
| healthy reset: read the 208-byte system information block | fts.c:5451-5462 | no chip id read at all on this path |
| `setScanMode(ACTIVE, 0x01)` = `{0xA0,0x00,0x01}`, `0x00` to stop, low power is a 2-byte frame | ftsCore.c:338-355, ftsSoftware.h:86-89 | the sensing enable/disable |
| batch: walk `remaining + 1` records, stop at `EVT_ID_NOEVENT`, dispatch on `byte >> 4` | fts.c:4836-4855 | which handler a byte reaches |
| an unsolicited `0x03` mid-wait means the IC reset itself | ftsCore.c:237-243 | the pipeline must re-bring-up, not re-poll |

**The bug this caught.** The protocol layer had been matching the ready event with
`(events[0] >> 4) == 0x03`, i.e. accepting the byte `0x30`. The high nibble is the *dispatch index*
(fts.c:4849), while the id itself is the whole byte (ftsCore.c:237). `0x30` is a leave-point event,
so a successful reset would have been reported as a timeout - and `0x03`, the only byte that means
ready, would never have matched. `FtsProtocol.c` now compares the byte, and `FtsProtocolTests.c`
asserts both directions: the real byte is accepted, the shifted one is not.

While wiring the pipeline, two more defects of the same class came out: a bus failure inside the
ready poll was being reported as a timeout (which hides a broken serial engine behind a reset that
merely looks slow), and the pipeline could start sensing on a controller that had never announced
itself. Both are now refused, and asserted.

```sh
cc -std=c11 -Wall -Wextra -Werror -I package -o /tmp/otp-tests \
   package/OdinTouchPipeline.c package/FtsProtocol.c package/OdinTouchReport.c package/OdinTouchPipelineTests.c
touch-pipeline: all checks passed   # raw FIFO bytes in, contacts out, 10-contact ceiling, id reuse, palm mask
```

## Decisions recorded

- First OS target is `ipados-17.7.11-21H461`, the only profile every needed component lists
  in `os_abi`, and the profile the existing SM8350 ports (`haydn`) run.
- No `UniXNU-sm8350-common` exists upstream, so this port creates it
  (`../UniXNU-sm8350-common`) rather than borrowing SM8550 resources.
- Out of scope for the first milestone: cellular modem, camera pipeline, fingerprint,
  NFC, 120 W charging. Recorded as limits in `porting.toml`.
