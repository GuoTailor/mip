# mars's speakers: the two CS35L41 (static analysis)

Xiaomi 11 Pro (mars, SM8350) drives its two speaker amplifiers — a pair of Cirrus CS35L41 — from the
audio DSP's tertiary TDM interface, over a hardware I2C serial engine. This document maps the
hardware as the phone's own device tree has it, the contract the stock Linux driver, firmware and
mixer paths keep, and the design the hackios port follows. It is the product of static analysis
only: nothing in the kernel, the board file or the tools has been changed, nothing has been built,
and nothing has been run on the phone. Where a claim is marked

* **[from the sources]** — read out of `mars-data/mars.dts`, Xiaomi's `Xiaomi_Kernel_OpenSource`
  (`techpack/audio`, `sound/soc`, `drivers/clk`, `drivers/pinctrl`) or the phone's vendor
  `vendor/etc` mixer files, and quoted with the file and the function or node it came from;
* **[inferred]** — follows from those sources but is not written in them as such;
* **[needs the phone]** — cannot be settled without the device: it belongs on the verification
  ladder in "What to check on the phone" below.

References without a path are under `E:\hackios\Xiaomi_Kernel_OpenSource\`; `mars.dts` is
`E:\hackios\mars-data\mars.dts`; the board files are in `hakios-xnu-kernel/`.

---

## 1. The hardware, as the device tree has it [from the sources]

### 1.1 The two amplifiers

Both sit on the same I2C bus, QUPv3 wrapper 1 serial engine 8 (`i2c@a80000`, mars.dts 18518):

| node | address | prefix | role | IRQ | extra |
| --- | --- | --- | --- | --- | --- |
| `cs35l41@40` | 0x40 | `sound-name-prefix = "RCV"` | receiver amp, plays the sound's slot 0 | GPIO 44 (`interrupts = <0x2c 0x8>`) | — |
| `cs35l41@42` | 0x42 | (no prefix) | main speaker amp, `cirrus,right-channel-amp` | GPIO 116 (`interrupts = <0x74 0x8>`) | — |

Shared by both nodes (`reset-gpios = <&tlmm 15 0>`):

* **reset** — TLMM GPIO 15, **one line for both chips** (the stock driver models this; see 3.2);
* **`cirrus,is-mars-pa = <1>`** — the switch the stock code keys its mars branches on;
* **boost** — `boost-peak-milliamp 4000` (0xfa0), `boost-ind-nanohenry 1000` (0x3e8),
  `boost-cap-microfarad 15` (0xf);
* **`asp-sdout-hiz = <3>`**, **`temp-warn_threshold = <3>`**;
* **`cirrus,gpio-config2 { cirrus,gpio-src-select = <4>; cirrus,gpio-output-enable; }`** —
  GPIO2 as the IRQ source, active low (that is what makes the driver ask for `IRQF_TRIGGER_LOW`,
  `cs35l41_irq_gpio_config`);
* **no `VA`/`VP` supply properties at all** — the driver still asks the regulator core for two
  supplies named `VA` and `VP` (`cs35l41_supplies`, cs35l41.c); with no DT constraint they resolve
  to the regulator core's dummy regulators, so the physical rails (always on, wired to the
  battery/PMIC) are *not* controlled by this driver. **[inferred]** Which PMIC rails physically
  feed the amps is not in the tree — needs the phone if power sequencing ever fails.

Runtime device names follow from I2C adapter 1 = QUP8: `cs35l41.1-0040` and `cs35l41.1-0042` — the
names every stock lookup keys on (`msm_dailink.h`, `cs35l41_is_speaker_in_handset`).

### 1.2 The bus and its clocks

`i2c@a80000` (mars.dts): `reg = <0xa80000 0x4000>`, IRQ SPI 0x161 (353), pins GPIO 36 (data) and
37 (clock) as function `qup8` (`qupv3_se8_i2c_active`, drive 2 mA, pull-up), clocks
`se-clk, m-ahb, s-ahb`.

From `drivers/clk/qcom/gcc-lahaina.c` — QUP8 is wrapper 1 engine 0:

| clock | halt reg | vote reg | vote bit |
| --- | --- | --- | --- |
| `gcc_qupv3_wrap1_core_2x_clk` | 0x23140 | 0x52008 | 18 |
| `gcc_qupv3_wrap1_core_clk` | 0x23138 | 0x52008 | 19 |
| `gcc_qupv3_wrap_1_m_ahb_clk` | 0x18004 * | 0x52008 | 20 |
| `gcc_qupv3_wrap_1_s_ahb_clk` | 0x18008 * | 0x52008 | 21 |
| `gcc_qupv3_wrap1_s0_clk` (the SE) | 0x1800c | 0x52008 | 22 |
| its RCG (`cmd_rcgr`) | — | 0x18010 | — |

\* The wrap-1 m/s-ahb branches are **not registered** with Linux's clock framework — their branch
structs are absent from the vendor `gcc-lahaina.c` (the 0x18004/0x18008 offsets are the QUPv3
wrapper layout as carried by `gcc-sm8150.c`, not values read from this file; `tools/qupclocks.py`
indeed fails on `gcc-lahaina.c` for that reason). `gcc_lahaina_probe` force-enables bits 20, 21
and 27 of 0x52008 (m_ahb, s_ahb and s5) and leaves them (gcc-lahaina.c, comment at the probe's
end). So the votes list for this engine is `18 19 20 21 22` in 0x52008 —
the same shape the mars `touch { }` tuple already uses for QUP11 (`<0x18004 0x18008 0x1839c>`,
votes `18 19 20 21 25`); QUP8 must **not** copy the s3 branch (0x1839c/bit 25), that is engine 3.
The s0 RCG's frequency table carries 19.2 MHz and 32 MHz entries, the two sources the in-tree
GENI I2C timing table has SCL counts for (`drivers/board/geni_i2c.h`).

### 1.3 The sound: tertiary TDM

From the sound node (mars.dts 21850) and the TDM nodes (22182):

* `qcom,tdm-max-slots = <8>`, `qcom,msm-is-mars = <1>`, `qcom,msm-mi2s-master = <1 ...>` (the
  SoC's LPASS runs the clocks), `qcom,tert-mi2s-gpios = <&tert_tdm_pinctl>`.
* tertiary RX: group `0x9120`, two ports `0x9020` (`tert-rx-0`) and `0x9022` (`tert-rx-1`);
  tertiary TX: group `0x9121`, ports `0x9021/0x9023` (unused by the speakers' playback path).
* AFE clock ids (`apr_audio-v2.h`): `Q6AFE_LPASS_CLK_ID_TER_TDM_IBIT = 0x204`.

The four pins, with the stock **active** state (`tert_tdm_clk/ws/din/dout_active`) and the TLMM
**hardware mux number** — the position of the named function in that pin's own function list in
`pinctrl-lahaina.c` (`PINGROUP`), which is what the GPIO_CFG mux field actually takes
(`msm_pinmux_set_mux` walks the pin's `funcs` and writes the index):

| pin | function (DT name) | hardware mux | active state | sleep state |
| --- | --- | --- | --- | --- |
| GPIO 120 | `mi2s2_sck` (bit clock) | **1** (first alternate) | drive 8 mA, no pull, output high | drive 2 mA, pull-down, input |
| GPIO 122 | `mi2s2_ws` (frame sync) | **1** | drive 8 mA, no pull, output high | drive 2 mA, pull-down, input |
| GPIO 121 | `mi2s2_data0` (data in: amps → SoC) | **1** | drive 8 mA, no pull, input | drive 2 mA, pull-down, input |
| GPIO 124 | `mi2s2_data1` (data out: SoC → amps) | **3** (`sec_mi2s`=1, `audio_ref`=2 precede it) | drive 8 mA, no pull, input | drive 2 mA, pull-down, input |

GPIO 124 is the trap: on that one pin the `mi2s2_data1` function is **3**, not 1. The current
hackios board schema carries a single `sound_function` for all four pins (`drivers/board/board.h`,
`speaker`), which cannot express this — see 6.2 for the schema decision this forces.

---

## 2. What Android runs on top [from the sources]

### 2.1 Build flags and links

`techpack/audio/asoc/Kbuild` adds, for `TARGET_PRODUCT=star`:
`-DCONFIG_TARGET_PRODUCT_CS35L41_TDM -DCONFIG_TARGET_PRODUCT_STAR` (and `CONFIG_AUDIO_SMARTPA_STEREO`
from the codec's own Kbuild). Those flags switch:

* `msm_dailink.h` — the runtime links come from `tert_tdm_rx_{0,1}_star`:
  CPU DAIs `msm-dai-q6-tdm.36896` / `.36898` (AFE ports 0x9020 / 0x9022), codecs
  **`cs35l41.1-0040` and `cs35l41.1-0042` — both codecs on both links**.
* `lahaina.c` — with `qcom,msm-is-mars` set, the generic `TERT_TDM_RX_0/1` BE links are
  overwritten in place with `star_tdm_rx{0,1}_cs35l41_dai_link`: `no_pcm = 1`, `dpcm_playback = 1`,
  `ignore_suspend = 1`, **`ignore_pmdown_time = 1`**, `be_hw_params_fixup = msm_be_hw_params_fixup`,
  ops `lahaina_tdm_be_ops`.
* `cs35l41.c` — TDM behaviour (see 3.4).

### 2.2 The runtime numbers

From the mars `vendor/etc` mixer files (`mixer_paths_overlay_static.xml`, which overrides the
common ones; the same numbers must hold for the DSP's stream or the amps' DSP rejects them):

| control | value |
| --- | --- |
| `TERT_TDM_RX_0 Channels / Format / SampleRate` | Two / S24_LE / KHZ_96 |
| `TERT_TDM_RX_1 Channels / Format / SampleRate` | One / S24_LE / KHZ_96 |
| both amps: `DSP1 Firmware`, `DSP1 Preload Switch` | `Protection`, `1` |
| both amps: `PCM Source` (idle) | `None`; `PCM Soft Ramp 4ms`, `AMP PCM Gain 18`, `DRE DRE Switch 0`, ASP TX sources `Zero`, `ASPTX Ref None` |
| unprefixed amp (**0x42**): `ASPRX1/2 Slot Position` | 1 / 4 |
| `RCV` (**0x40**): `ASPRX1/2 Slot Position` | 0 / 2 |
| unprefixed amp: `Fast Use Case Delta File / Switch Enable` | `spk1_playback_delta.txt` / 1 |
| `RCV`: the same | `spk2_playback_delta.txt` / 1 |

(The XML's block comments call the unprefixed amp the "left smart PA" while the device tree calls
0x42 `cirrus,right-channel-amp`; which physical driver is "left" is not settled by either.
What is certain and all the port relies on is the slot map: **slot 0 → RCV 0x40, slot 1 → 0x42**.)

Device paths (overlay static, lines 872–992):

* **`speaker`** (music and voice playback; `speaker-protected`, `voice-speaker` and
  `voice-speaker-protected` fold into it): both amps `PCM Source = DSP`; unprefixed amp
  `DSP RX1/RX2 Source = ASPRX1`, `ASP TX2 Source = DSPTX1`, `ASPTX Ref = Ref`,
  `ASPRX1 Slot Position = 1`; RCV `RCV DSP RX1 Source = ASPRX1`, `RCV ASP TX1 Source = DSPTX1`,
  `RCV ASPTX Ref = Ref`, `RCV ASPRX1 Slot Position = 0`, `RCV AMP PCM Gain = 18`,
  `RCV Digital PCM Volume = 817` (the other ASP TX sources stay `Zero` from the idle settings);
* **`handset`**: `TERT_TDM_RX_0 Channels = One`, RCV only plays (`RCV PCM Source = DSP`,
  `RCV AMP PCM Gain = 3`, `RCV Digital PCM Volume = 697`,
  `RCV Fast Use Case Delta File = rcv_voice_delta.txt`);
* **`ultrasound-output`**: `TERT_TDM_RX_1` at 96 kHz, 1 ch, S24_LE; RCV `PCM Source = DSP`,
  `RCV DSP RX2 Source = ASPRX2`, `RCV ASPRX2 Slot Position = 4` — RX1's single channel goes to
  slot 4 (byte offset 16) and the receiver amp picks it up on its ASPRX2.

So the live TDM frame is 8 slots of 32 bits at 24.576 MHz (96 kHz × 8 × 32): slot 0 → RCV (0x40),
slot 1 → the speaker amp (0x42); the DSP's stream is 24 significant bits in the 32-bit slots.

### 2.3 The machine's part of the contract

`lahaina_tdm_snd_hw_params` (lahaina.c): slots = `qcom,tdm-max-slots` (8), slot width = 32,
`set_tdm_slot(cpu, 0, 0xff, 8, 32)`, channel map from the board's `tdm_cfg` slot offsets
(RX0: bytes 0/4/8/12, RX1: 16/20), then `set_sysclk(cpu, 0, rate × 32 × 8, OUT)` —
**24.576 MHz at 96 kHz**, overriding the DT's idle `0x177000` (1.536 MHz). The TDM pins go
active in the machine's `startup` and sleep in its `shutdown`, refcounted per interface
(`msm_cdc_pinctrl`).

`msm-dai-q6-v2.c` (the AFE side): the group is configured from `set_tdm_slot`
(`nslots_per_frame`, `slot_width`, `slot_mask` land in the group TDM config), the group is
**enabled only when the first port of it prepares** (`num_group_ports > 1`), each port starts with
`afe_tdm_port_start` in `prepare` (not in hw_params), and everything is refcounted
(`tdm_group_ref`, clock refcount per group) and torn down in `shutdown`. Port `bit_width` follows
the FE's sample format: S24_LE → 24 (in the 32-bit slot).

---

## 3. The CS35L41 driver's contract [from the sources]

All from `techpack/audio/asoc/codecs/cs35l41/`: `cs35l41.c`, `cs35l41-i2c.c`, `cs35l41-tables.c`,
`wm_adsp.c`.

### 3.1 Registers and probe

* regmap: **32-bit big-endian register address and value**, `reg_stride = 4`, RBTREE cache,
  defaults from `cs35l41_reg` (`cs35l41-i2c.c`). Every transfer is `[addr:4][value:4]`.
* probe (`cs35l41_probe`): bulk-get **VA/VP** (dummy, see 1.1) → of-data (boost, hiz, classh,
  gpio-config) → reset line: `devm_gpiod_get_optional(..., GPIOD_OUT_LOW)`; on **`-EBUSY` the
  driver assumes a shared reset and carries on** with `reset_gpio = NULL` (the first probed chip
  holds the line and is expected to release both chips from reset). If it did get the line, it is
  already driven low by `GPIOD_OUT_LOW`; the driver waits ≥ 2 ms, drives it high, waits ≥ 2 ms
  more, then polls `IRQ1_STATUS4` for `OTP_BOOT_DONE` (≤ 100 ms), checks `IRQ1_STATUS3` for boot
  errors, reads `DEVID` (register 0x0) and `REVID` (register 0x4), and checks `DEVID` against
  `0x35a40` (CS35L41) or `0x35b40` (CS35L41R) — chosen by the parity of `REVID & 0x0f`, even or
  odd. It requests the threaded IRQ right after that check (failure is only logged), sets
  `IRQ1_MASK1` to its default, applies the revision's errata patch (**REVID 0xB2 →
  `cs35l41_revb2_errata_patch`**), unpacks OTP, clears `DSP1_CCM_CORE_CTRL`, runs
  `cs35l41_dsp_init`, registers the component, enables brownout (`PWR_CTRL3` bit 12), writes
  `VPBR_CFG` (0x6404) = `0x0200530E`, and, because of `CS35L41_TDM`, calls
  `cs35l41_96k_sample_rate_init` (**`GLOBAL_FS = 0x04`**, 96 kHz) up front. The star role values
  are written later in the component probe (under `CONFIG_TARGET_PRODUCT_STAR`):
  **0x2005305 on the right-channel speaker amp, 0x2005306 on RCV**.
* `cs35l41_dsp_init`: WM_HALO, `part = cs35l41`, `num = 1`, base `DSP1_CTRL_BASE` (0x2b80000),
  DSP1 PM/XM/YM regions; RX/TX rate caches pre-set to 0x1;
  `DSP1_RX5/6/7/8_SRC = VPMON / CLASSH / TEMPMON / RSVD`; `chip_revid` stored for the file names.
* SSR: `snd_event_client_register` with `disable = cs35l41_ssr_recovery` (cs35l41-i2c.c).

### 3.2 Two chips, one reset

The first probed instance requests GPIO 15 low (`GPIOD_OUT_LOW`), waits ≥ 2 ms and drives it
high; the second gets `-EBUSY`, takes that as "shared", and relies on the first having brought
the chips out of reset. **[inferred]** For the port this means: assert and release reset
**once**, before either chip is talked to; never re-pulse it while a chip is running.

### 3.3 DAI operations

`cs35l41_ops` = startup / set_fmt / hw_params / set_sysclk (no digital_mute on star). With
`CONFIG_TARGET_PRODUCT_CS35L41_TDM`:

* **startup** (`cs35l41_pcm_startup`): forces `set_dai_fmt(CBS_CFS | DSP_A)` every time it is
  called. Note the naming trap: the register fields are `SP_FORMAT.SCLK_MSTR/LRCLK_MSTR`
  (bit 4 / bit 0), and the local variable is called `slave_mode`, but the code writes
  `slave_mode` **into** the MSTR bits — `CBM_CFM` (chip as master) → 1, `CBS_CFS` (chip as
  slave) → 0. The TDM startup therefore leaves the amp as **slave of the SoC's clocks**, with
  `ASP_FMT = 0` (DSP A), no inversions.
* **hw_params** (`cs35l41_pcm_hw_params`): `GLOBAL_FS` from the fs table (96 kHz → **0x04**);
  `cs35l41_component_set_sysclk(component, 0, 0, **8 × rate × width**, 0)` — 24.576 MHz at
  96 kHz / 32-bit; ASP RX width = physical width (32), `SP_RX_WL` = 24. **RX slot positions are
  not programmed here** — in DSP_A mode slots come from the `ASPRX1/2 Slot Position` mixer
  controls only (the I2S branch of the same function is dead on this phone). Width/WL/FS are
  re-written on every call; that is safe, they only differ per stream.
* **set_sysclk** (`cs35l41_component_set_sysclk`): **guarded by `cs35l41->extclk_freq`** — once
  configured it refuses to run again until power-down clears it (`Main AMP` POST_PMD sets
  `extclk_freq = 0`). The PLL sequence: `PLL_OPENLOOP = 1` → `REFCLK_FREQ = cfg << 5`
  (table entry `{24576000, 0x3B}` → 0x3B << 5 = 0x760) → `PLL_CLK_EN 0` → `PLL_CLK_SEL = SCLK` →
  `OPENLOOP 0` → `CLK_EN 1` → `FORCE_EN 1`.

### 3.4 The handset special case

`cs35l41_is_speaker_in_handset` (cs35l41.c): only for DAI `cs35l41.1-0042`; it finds the RCV DAI
(`cs35l41.1-0040`) in the same runtime and compares the **RCV amp's** selected fast-switch file
against `rcv_voice_delta-mars.txt`; if equal, the **speaker amp's hw_params returns before
touching any register**. Voice calls on the earpiece are the only case that hits it; the port's
playback path never sees it as long as the RCV amp's delta file stays a `-playback_delta` one.
**[inferred]** Keep it out of the port; if the earpiece is ever wanted, this cross-amp coupling is
the contract to copy, not to invent.

### 3.5 The DAPM graph and its order

Widgets (cs35l41.c): `ASPRX1/2` (AIF in, `SP_ENABLES` bits 16/17), `ASPTX1..4` (AIF out), muxes
`PCM Source` (reg `DAC_PCM1_SRC`, texts None/ASP/DSP → 0x00/0x08/0x32), `DSP RX1/RX2 Source`,
`ASP TX1..4 Source`, `ASPTX Ref`, switch `DRE`, ADCs VMON/IMON/VPMON/VBSTMON/TEMPMON/`CLASS H`
(`PWR_CTRL2/3` bits), output driver **`DSP1`** (POST_PMU = `cs35l41_dsp_load_ev`) and **`Main
AMP`** (`PWR_CTRL2` bit 0, POST_PMU/POST_PMD = `cs35l41_main_amp_event`), supply **`DSP1
Preloader`** (`SND_SOC_DAPM_SUPPLY_S(..., 100, ...)`: subseq 100, PRE_PMU/PRE_PMD =
`cs35l41_dsp_power_ev`), pins `SPK`, `DSP1 Preload`. Routes: `AMP Playback → ASPRX1/2 →
PCM Source ("DSP") → DSP1 → DSP RX1/2 → ...`, `CLASS H / DRE → Main AMP → SPK`,
`DSP1 → VPMON/TEMPMON/...` feeds.

The ASoC core (`sound/soc/soc-dapm.c`) powers widgets **down first, then up**, each list sorted by
widget type (`dapm_up_seq` / `dapm_down_seq`), then by `subseq`, then register. For the up-run
this resolves to:

supply `DSP1 Preloader` (type 3; its **PRE_PMU** runs `wm_halo_early_event` — halo core clocks)
→ `ASPRX1` etc. (5) → `PCM Source` mux (7) → ADCs `CLASS H` (11) → **`DSP1` (12, `SND_SOC_NOPM`
= −1 sorts before `Main AMP`'s 0x2018): its POST_PMU runs `wm_halo_event` — firmware downloaded,
`halo_booted = true`** → **`Main AMP` (12): POST_PMU** = pup patch (test-key protected
`0x2084 = 0x002f1aa0`), `PWR_CTRL1.GLOBAL_EN = 1`, ≥ 1 ms, then, only if `dsp.running`: read
`DSP_MBOX_2` status (`0x13004`: 0 running, 1 paused, 2 rdy-for-reinit) and write the matching
command through `cs35l41_set_csplmboxcmd()` to `CSPL_MBOX_CMD_DRV` (`DSP_VIRT1_MBOX_1`, 0x13020)
— **RESUME (2), or REINIT (3) after rdy-for-reinit** — waiting up to 5 ms for the ACK bit
(`IRQ1_STATUS2` bit 21, the same shift as `CSPL_MBOX_CMD_FW`) and unmask the DSP virtual-2
mailbox IRQ in `IRQ1_MASK2` (0x13040 is `CSPL_MBOX_CMD_FW`, not the command register).

The down-run is the mirror: `Main AMP` **POST_PMD** =, when `dsp.running`, mask
`IRQ1_MASK2 = 0xffffffff`, then send **PAUSE (1)** — or **STOP_PRE_REINIT (4)** when
`reload_tuning` — through `cs35l41_set_csplmboxcmd()` to `CSPL_MBOX_CMD_DRV` (0x13020); then
(always) `PLL_FORCE_EN = 0`, `GLOBAL_EN = 0`, poll `IRQ1_STATUS1.PDN_DONE` (bit 23) ≤ 100 ms, ack
it, pdn patch (`0x2084 = 0x002f1aa3`), `extclk_freq = 0` → muxes → `ASPRX` → supply `DSP1
Preloader` **PRE_PMD** = halo off (only while not booted).

**[from the sources, order derived]** The consequence for any re-implementation: the firmware must
be booted **before** `GLOBAL_EN`, the mailbox resume **after** it, and the whole mailbox/PDN dance
is part of the hardware contract, not optional polish.

### 3.6 Firmware and coefficient files

`wm_adsp.c` names, for `chip_revid == 0xB2` and `cirrus,is-mars-pa` (both amps; `dsp1` from
`wm_adsp_arch_text_lower(WMFW_HALO) = "dsp"`, fw `spk-prot`):

* WMFW: `cs35l41-dsp1-spk-prot-revb2-mars.wmfw` (both amps; the same file);
* coefficients: `cs35l41-dsp1-spk-prot-revb2-mars.bin` for the unprefixed amp (0x42) and
  `cs35l41-dsp1-spk-prot-RCV-revb2-mars.bin` for the prefixed one (0x40).

Boot path: `DSP1 Preloader` PRE_PMU → `wm_halo_early_event` (core on); `DSP1` POST_PMU →
`wm_halo_event` → `wm_adsp_load` (WMFW regions into PM/XM/YM through the packed-memory
registers, burst writes) + `wm_adsp_load_coeff` (algorithm coefficients, cached until the DSP is
running) + core start. Mixer controls from wm_adsp: `DSP1 Firmware` (the `wm_adsp_fw_text` enum;
`Protection` = `WM_ADSP_FW_SPK_PROT`), `DSP1 Preload Switch`, per-algorithm byte controls the
driver pokes after boot (`... cd CAL_R/CAL_STATUS/CAL_CHECKSUM`, `OFFSET_HOLD_TIME = 150`, and on
RCV `E_FULL_US_BYPASS = 1` for ultrasound, wm_adsp.c 4438+). Fast switch (`cs35l41.c`): a runtime
enum `Fast Use Case Delta File` over ten names — the five base `*.txt` plus
`spk1_playback/spk1_voice/spk2_playback/spk2_voice/rcv_voice` **`-mars.txt`** — plus
`Fast Use Case Switch Enable`; picking a file writes the CSPL "update params" command flow
(`CSPL_CMD_UPDATE_PARAM = 8`, poll `CSPL_STATE` running).

### 3.7 Faults and recovery

* IRQ (`cs35l41_irq`): reads `IRQ1_STATUS1..4` + masks; amp short / temp warn / temp err /
  boost OVP / boost UVP / boost short each acked and released through `PROTECT_REL_ERR_IGN`
  (the safe-mode release cycle; the boost faults also take `PWR_CTRL2.BST_EN` to 0 and back to
  its default); `OTP_BOOT_DONE` masked once seen; a `DSP_VIRT2` mailbox bit (bit 21 of
  `IRQ1_STATUS2`) masks `IRQ1_MASK2`, acks the status and logs "DC current detected".
* SSR (`cs35l41_ssr_recovery`, compiled under `SSR_RESET`): digital mute (`0x6000`,
  `0x400 << 3 | 0x7`), mailbox PAUSE, `GLOBAL_EN` off, PDN poll, pdn patch, pup patch,
  `GLOBAL_EN` on, mailbox RESUME by status, digital unmute (`0x6000`, `0x0 << 3 | 0x4`).

---

## 4. The concurrent-links question, closed [from the sources]

The open question was what happens when both star BE links run, since **each references both
codec DAIs**. The ASoC core (`sound/soc/soc-pcm.c`) answers it precisely:

* Each BE has a per-stream **users** count. `dpcm_be_dai_startup` runs `soc_pcm_open` on the BE
  only for the first user. `soc_pcm_open` then calls `startup` on the CPU DAI and **on every
  codec DAI of the link** (both amps), and `snd_soc_runtime_activate` bumps each codec DAI's
  `active` and `playback_active` **once per link**. With both links open, each amp has seen two
  startups and counts 2.
* `hw_params` per FE runs `soc_pcm_hw_params` per BE unless `snd_soc_dpcm_can_be_params` says a
  connected FE is already running; each run calls the codec DAIs' `hw_params` again — so the amps'
  hw_params also runs twice across the two links, and `snd_soc_runtime_activate` keeps counting.
* The machine `ops` (`lahaina_tdm_be_ops`) run per BE as well (pin active refcount, slot config,
  sysclk on the CPU DAI — same values both times).
* `trigger`/`prepare` per BE; on close, `snd_soc_dai_shutdown` for both codecs per BE, DAPM STOP
  events immediately (`ignore_pmdown_time = 1`).
* DAPM (`soc_dapm_stream_event`, soc-dapm.c): a stream event marks the runtime's CPU DAI widget
  **and every codec DAI widget** active, then runs one `dapm_power_widgets` pass — the order of
  3.5 applies per pass, and both amps' widgets are in every pass (each chip is its own component
  with its own widget set, name-prefixed on RCV).

So nothing in the stock design assumes one-codec-per-link; the drivers are simply written to be
idempotent (`set_fmt` writes the same bits every time; `set_sysclk` refuses a second PLL
configuration while `extclk_freq` is set; `hw_params` re-writes per-stream registers). **[inferred]**
For the hackios port, which runs one playback path and no ultrasound at first, each amp is
programmed exactly once per power cycle; the rules to keep if RX1 is ever added are: per-link
re-entrancy must be harmless, the PLL may only be configured once per power cycle, and
GLOBAL_FS/width may be re-written per stream.

---

## 5. What the hackios port needs to do [inferred — design, not yet written]

Nothing below has been implemented; it is the design this analysis supports, and every step maps
to a stock behaviour quoted above.

### 5.1 Pieces that already exist

* **Hardware GENI I2C** — `drivers/board/geni_i2c.h` (+ `geni_se.h`), FIFO mode, 100 k/400 k/1 M
  SCL tables for 19.2 and 32 MHz sources, currently exercised by `workbench/geni_i2c_test.c`.
  The stock amps are driven by Linux's `i2c-qcom-geni` on this very engine, so the bus itself is
  portable as-is; the driver must map regmap-style 32-bit BE transactions onto it.
* **TDM via AFE** — `drivers/board/sound.c` already drives an AFE TDM interface end to end
  (APR service params for clock/group/port, slot mapping, start/stop, pin muxing, the SMMU
  stream, the guard). Its current constants are the primary interface at 48 kHz / 2 slots /
  S32_LE (`RATE 48000, SLOTS 2`); everything mars needs is a matter of the board's numbers.
* **Board data plumbing** — `tools/boards.py` validates and emits the `speaker` struct;
  `drivers/board/speaker.c` is the AW88261 driver and stays out of this part's way.

### 5.2 Board data (board.dts + boards.py)

New feature `speaker-cs35l41` (a `PART_DRIVERS` entry like the others) with the amps' section —
the QUP clock/vote fields live **inside `speaker { }`** (they belong to the bus the driver owns,
exactly as `touch { }` carries its engine's clocks), not in a separate bus section:

```
speaker {
    // the amps' bus: QUPv3 wrapper 1 engine 8, i2c@a80000 (gcc-lahaina.c; 0x18004/0x18008 per 1.2)
    bus-engine = <0x00a80000>;
    clocks = <0x18004 0x18008 0x1800c>;    // m_ahb, s_ahb, se: halt regs
    vote-register = <0x52008>;
    votes = <18 19 20 21 22>;              // core_2x, core, m_ahb, s_ahb, se
    clock-source = <0x18010>;              // the se RCG's CMD_RCGR (19.2 or 32 MHz)

    sda = <36>;  scl = <37>;               // the engine's own pins, function qup8 (= 1)
    addresses = <0x40 0x42>;               // RCV first: it plays slot 0
    interrupts = <44 116>;
    reset = <15>;                          // one line for both amps

    sound-pins = <120 122 121 124>;        // bit clock, frame sync, data in, data out
    sound-functions = <1 1 1 3>;           // per pin: gpio124's mi2s2_data1 is 3, not 1
    tdm = <2>;                             // the tertiary interface
};
```

Schema consequences: `sound_function` (one value) has to grow into `sound_functions` (four) —
`boards.py` gains the key, `board.h`'s `sound_pin/sound_function` pair becomes
`sound_pin[4]/sound_function[4]`, and `sound.c`'s `pins_on()` writes each pin's own function. The
old single-value key keeps working for existing boards (either `sound-function` or
`sound-functions`, checked as mutually exclusive). No other schema value is invented: the
clock/vote shapes are the `touch { }` ones, and GPIO 124's mux number is measured out of
`pinctrl-lahaina.c`'s `PINGROUP`, not guessed.

### 5.3 The sound path (board/sound.c)

With `tdm = 2`, the existing formulas already land on the right AFE objects
(`PORT = 0x9000 + 0x10·2 = 0x9020`, `GROUP = 0x9120`, `GROUP_OTHER_PORT = 0x9022`,
`CLOCK_TDM_IBIT = 0x200 + 2·2 = 0x204`); what must change is the shape of the frame:

* **rate 96000, 8 slots of 32 bits** → bit clock 24.576 MHz (`afe_clock`'s `hz`), group/port
  `slots = 8`, `slot_bits = 32`, `slot_mask = 0xff`, port `bits = 24` (S24_LE in the 32-bit
  slots), 2 channels on RX0 with slot mapping bytes `0, 4`; group lists both ports, only RX0 is
  started. These are exactly the values stock's machine driver and mixer produce at runtime;
  the DSP's stream must be opened at the same rate and width or the amps' DSP will not match.
* The three `sound=N` levels keep their meaning; level 3/4 now powers the CS35L41s through the
  new driver below instead of `board/speaker.c`.

### 5.4 The amp driver (new board/speaker_cs35l41.c)

One instance struct per chip, a shared bring-up, and the stock sequence written out linearly:

1. **Bus up**: QUP8 votes on (0x52008 bits 18–22), SE RCG to 19.2 MHz, engine checked for I2C
   firmware and FIFOs (`hakios_geni_se_*`), pins GPIO 36/37 to function 1.
2. **Reset once**: GPIO 15 low ≥ 2 ms, high, 2 ms; both chips' OTP polled to `OTP_BOOT_DONE`.
3. **Identity**: read `DEVID` (0x0) and `REVID` (0x4) — expect **REVID 0xB2** on this phone
   (**[needs the phone]**, it selects the revb2 file names and errata patch), with `DEVID`
   0x35a40 (CS35L41) or 0x35b40 (CS35L41R) matching the parity of `REVID & 0x0f`; apply the
   revb2 errata patch and `VPBR_CFG` per chip (component probe: 0x2005306 on RCV, 0x2005305 on
   the speaker amp; probe first writes 0x0200530E).
4. **Clocks and ASP**: only after the AFE port is started and the pins show a running bit clock
   (the PLL locks to `SCLK`): per chip `GLOBAL_FS = 0x04`; `SP_FORMAT` slave + `ASP_FMT 0` + no
   inversions; `SP_FORMAT` RX width 32, `SP_RX_WL` 24; PLL = `cs35l41_component_set_sysclk`'s
   sequence with `REFCLK_FREQ = 0x3B << 5`, end state `CLK_EN | FORCE_EN`. Boost config from DT
   (4 A / 1 µH / 15 µF through the K1/K2 tables), `asp-sdout-hiz = 3`, `temp-warn = 3`, brownout
   bit, GPIO2 as IRQ source. One PLL configuration per power cycle (the `extclk_freq` rule).
5. **Firmware**: `cs35l41-dsp1-spk-prot-revb2-mars.wmfw` into PM/XM/YM and
   `cs35l41-dsp1-spk-prot-revb2-mars.bin` / `...-RCV-revb2-mars.bin` coefficients, in the same
   register windows `wm_halo` uses; then the calibration byte controls stock writes after boot.
   **[needs the phone]** REVID and the firmware's own expectations are only proven here.
6. **Go**: pup patch (`0x2084 = 0x002f1aa0`, test-keyed) → `GLOBAL_EN = 1` → ≥ 1 ms → read
   `DSP_MBOX_2`, write RESUME/REINIT to `CSPL_MBOX_CMD_DRV` (`DSP_VIRT1_MBOX_1`, 0x13020) per
   its status and wait for the ACK (`IRQ1_STATUS2` bit 21).
   Fade in at the `sound_below` floor, exactly the guard/level rules `sound.c` already applies.
7. **Stop**: mask the mailbox IRQ, send PAUSE (or STOP_PRE_REINIT) through `CSPL_MBOX_CMD_DRV`
   (0x13020), `PLL_FORCE_EN = 0`, `GLOBAL_EN = 0`, poll `PDN_DONE` (bit 23 of `IRQ1_STATUS1`,
   ≤ 100 ms), ack, pdn patch (`0x2084 = 0x002f1aa3`). Panic/quiesce takes the same path plus bus
   give-back, as `hakios_sound_quiesce()` already does for the AW part.

Deliberately **not** ported at first: runtime fast-switching (one fixed delta file per amp),
the handset/earpiece path, ultrasound (RX1), the vendor SSR dance (nothing tears the ADSP down
under the port), and the regulator pair (no rails to control — 1.1).

---

## 6. What to check on the phone [needs the phone — nothing to run before approval]

The ladder, one rung per boot, each rung answering one unknown; no rung moves the amp above the
quietest level before the firmware path is proven:

1. **Bus**: QUP8 alive with `speaker_probe=-1`-style look — engine revision, `DEVID`/`REVID` from
   both addresses, OTP status. Answers: wiring, the shared reset, real REVID (0xB2?).
2. **Clocks**: the five GCC votes and the SE RCG; a failing read/write round-trip points at the
   tuple, not the chip.
3. **Pins and frame**: `sound=1` (port only): GPIO 120 toggling at 24.576 MHz, GPIO 122 at
   96 kHz, slot map as configured. The existing `pin_activity` check says it in one line.
4. **Firmware**: WMFW download and mailbox handshake logged per chip; `CSPL_STATE` running.
   Failure modes to capture: burst-write limits on GENI I2C (the WMFW is loaded in bursts —
   `MAXBULK` is 4 in wm_adsp for I2C), packed-memory register widths, DSP boot faults.
5. **Sound**: tone at −20 dBFS, both slots, starting at the `sound_below` floor; confirm
   slot 0 = RCV and slot 1 = the speaker amp; then the power-down path and a clean re-open.
6. **Run-state stability**: the usual three checks before leaving the phone on iOS (no process
   restart loop, GPU alive, no full-screen flicker), then the normal sound levels only with the
   user's OK, as the workspace rules require.

---

## 7. Open risks

* **REVID** — everything file-related keys off 0xB2; if the chips answer otherwise, the revb2
  names, the errata patch and `VPBR_CFG` values must follow the actual silicon.
* **`*-mars.txt` delta files** — the five `-mars` fast-switch files are **not** in any vendor
  asset we hold; `rcv_voice_delta-mars.txt` in particular is what flips the handset case. Until
  extracted from a live device or a full vendor image, the port pins the amps to the plain
  playback files and never switches.
* **WMFW availability in our firmware dir** — the `fw-audio-mars` directory carries the ADSP
  image; the two CS35L41 files must be added to whatever directory the loader hands the kernel,
  or the boot path has nothing to load.
* **Supplies** — no DT rails; if a power state ever holds the amps unpowered, the dummy-regulator
  reading will not explain it (1.1).
* **Shared reset ownership** — if something else in our kernel claims GPIO 15, the second-probe
  `-EBUSY` story becomes a real conflict; keep the reset inside the speaker driver only.
* **I2C throughput** — firmware load is the heaviest I2C traffic on the phone; if 400 kHz proves
  slow, the 1 MHz timing entry is already in `geni_i2c.h`, and the burst length rule (`MAXBULK`)
  is stock behaviour to copy, not to relax.

---

## 8. Source index

* Device tree: `mars.dts` — i2c/cs35l41 18518+, pinctrl 3977+/4396+, sound 21850+, TDM 22182+.
* Machine/DAI: `techpack/audio/asoc/lahaina.c` (`star_tdm_rx*_cs35l41_dai_link`,
  `lahaina_tdm_snd_hw_params/startup/shutdown`), `msm_dailink.h` (`tert_tdm_rx_{0,1}_star`),
  `msm-dai-q6-v2.c` (TDM group/prepare/shutdown), `dsp/q6afe.c` + `include/dsp/apr_audio-v2.h`.
* Codec: `techpack/audio/asoc/codecs/cs35l41/` — `cs35l41.c` (probe, DAI ops, DAPM, mailbox,
  fast switch), `cs35l41-i2c.c` (regmap, snd_event), `cs35l41-tables.c` (defaults, OTP maps),
  `wm_adsp.c` (WMFW/coefficients, file names, calibration controls).
* ASoC core: `sound/soc/soc-pcm.c` (DPCM users/can_be_params, runtime activate),
  `sound/soc/soc-dapm.c` (`dapm_up_seq`/`dapm_down_seq`, `soc_dapm_stream_event`),
  `sound/soc/soc-dai.c`.
* Clocks/pins: `drivers/clk/qcom/gcc-lahaina.c`, `drivers/pinctrl/qcom/pinctrl-lahaina.c`.
* Vendor runtime: `vendor/etc/mixer_paths_overlay_static.xml`, `mixer_paths.xml`,
  `audio_platform_info.xml`, `audio_tuning_mixer.txt` (mars device dump).
* hackios side: `drivers/board/sound.c`, `drivers/board/speaker.c`, `drivers/board/geni_i2c.h`,
  `geni_se.h`, `i2c_gpio.h`, `drivers/board/board.h`, `tools/boards.py`, `tools/qupclocks.py`,
  `arch/arm64/boot/dts/mars/board.dts`, `arch/arm64/boot/dts/_template/board.dts`.
