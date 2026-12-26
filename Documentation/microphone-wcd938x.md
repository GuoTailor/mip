# mars's microphones (static analysis)

Xiaomi 11 Pro (mars, SM8350) records from its microphones through a Qualcomm WCD938x codec that
sits on the capture side of the LPASS's digital codec ("bolero"): the codec's samples go over
SoundWire into the TX macro's decimators, out of it through the codec-DMA interface
TX_CDC_DMA_TX_3, into a stream the audio DSP hands out (ASM).

The port is in a different position here than with the speakers: **the driver already exists** —
`drivers/board/mic.c`, a four-level bring-up (a look, the SoundWire answer, a recording,
`/dev/hakios-mic` for Darwin) that was proven on this workspace's first phone. This document is the
static analysis of what mars itself adds: the hardware as the phone's device tree has it, the
contract Android's drivers and mixer paths keep on it, how it maps onto the driver the port
already carries, and what to verify on the phone. Nothing has been changed, built or run for it.

Claims are marked as in `speaker-cs35l41.md`:

* **[from the sources]** — read out of `mars-data/mars.dts`, the phone's vendor `vendor/etc` mixer
  files, Xiaomi's `Xiaomi_Kernel_OpenSource` (`techpack/audio`) or the kernel tree itself, quoted
  with file and line or function;
* **[inferred]** — follows from those sources but is not written in them as such;
* **[needs the phone]** — cannot be settled without the device; it belongs on the ladder in
  "What to check on the phone".

References without a path are under `E:\hackios\Xiaomi_Kernel_OpenSource\`; `mars.dts` is
`E:\hackios\mars-data\mars.dts`; the mixers and platform files are the held `vendor/etc`
(`mixer_paths.xml`, `mixer_paths_overlay_static.xml`, `audio_platform_info.xml`,
`sound_trigger_mixer_paths.xml`, `sound_trigger_platform_info.xml`).

---

## 1. The hardware, as the device tree has it [from the sources]

### 1.1 The codec (WCD938x)

The codec node (`wcd938x-codec`, mars.dts 21821–21847):

* `qcom,split-codec = <1>`; its two SoundWire halves are the `wcd938x-rx-slave` (on the RX macro's
  master) and the `wcd938x-tx-slave` (on the TX master, `reg = <0x0d 0x1170223>`, device ID
  **0x000d01170223** — the ID `mic.c` waits for). Which commercial part this is (WCD9380 or
  WCD9385) the driver reads from a fuse, not the tree (`wcd938x.c`, `wcd938x_get_codec_variant`);
  **[needs the phone]**.
* **reset** — `qcom,wcd-rst-gpio-node` points at an `msm-cdc-pinctrl` whose two states are the
  TLMM groups `wcd938x_reset_active` / `wcd938x_reset_sleep` (mars.dts 5070/5085): **GPIO 88**,
  active = 16 mA output high, sleep = 16 mA output low. This is the pin mars's board file already
  carries (`board.dts`: `mic { codec-reset = <88>; }`).
* **supplies** — `cdc-vdd-rxtx`, `cdc-vddio`, `cdc-vdd-buck` all on phandle 0xd6 =
  **pm8350_s10** (1.8 V, init at set 3); `cdc-vdd-mic-bias` on 0x2e8 = **pm8350c_bob** (BoB).
  The driver asks the regulator core for these as named supplies and, on the first phone, found
  the boot chain had them on already and touched nothing ("L18B and BoB are on: the codec
  answers", mic.c header). mars's pair is S10 + BoB; **[needs the phone]** whether the UEFI/boot
  chain leaves S10 voted on when the kernel runs.
* **mic biases** — `qcom,cdc-micbias1..4-mv = 0xabe` = **2750 mV**, the value `mic.c` programs
  (`(2750 − 1000) / 50` into the four `ANA_MICBn` registers).

### 1.2 The capture side of the LPASS (bolero)

All under `qcom,msm-audio-apr/qcom,q6core-audio/bolero-cdc` (mars.dts 21637+):

* `qcom,bolero-version = <4>` in the tree; the driver in `mic.c` does not trust it and reads the
  core ID out of the VA macro instead (bolero 2.0 or 2.1; the two differ in where the SoundWire
  mics' clock dividers live — VA `SWR_MIC_CTL0..2` on 2.1, TX `SWR_MIC0..5_CTL` on 2.0).
* **TX macro** `@3220000` (`qcom,tx-dmic-sample-rate = 0x249f00` = 2.4 MHz) with its **SoundWire
  master** (mars.dts 21681–21700): `swr_master_id = 3`, io-base 0x3230000,
  `qcom,swrm-hctl-reg = 0x32a90a8`, 12 data ports (`0x22..0x2d`), and **five devices**: the
  `wcd938x-tx-slave` plus four `dmic_swr` slaves (`0x58350220..0x58350223`, DT prefixes
  `SWR_MIC0..SWR_MIC3`). Master IRQ = GIC SPI 166, wake IRQ = TLMM GPIO 130; `mic.c` polls the
  FIFOs instead and never services these.
* **VA macro** `@3370000` (`qcom,va-dmic-sample-rate = 0x927c0` = **600 kHz** / 600000 Hz, not
  6 MHz; `VA_MACRO_MCLK_FREQ` is 9.6 MHz, so `va_macro_validate_dmic_sample_rate()` picks the
  ÷16 divider `VA_MACRO_CLK_DIV_16`; `qcom,is-used-swr-gpio = <0>`, no `va_swr_master` child):
  its own DMIC pins exist in the DT (`cdc-dmic01/23/45-gpios` in the sound node: LPI GPIO 6/7,
  8/9 and 12/13), and its SMIC capture path is wired in the board routing (`VA SWR_INPUT` ←
  `WCD_TX_OUTPUT` and `VA_SWR_CLK`, `VA_AIF{1,2,3} CAP` ← `VA_SWR_CLK`); the vendor sound-trigger
  files do define VA/LSM capture paths — see 5.4.
  What the capture path does borrow from the VA macro is its clock block: the `fs-gen-sequence`
  the clk-rsc runs (`qcom,fs-gen-sequence = <0x3000 0x01 0x01, 0x3004 0x03 0x03, 0x3004 0x03 0x01,
  0x3080 0x02 0x02>`) is the VA macro's own `MCLK_CONTROL` / `FS_CNT_CONTROL` / `TOP_CFG0`
  addressed through the bolero core map (`VA_START_OFFSET` = 0x3000,
  `bolero-cdc-registers.h`) — the same registers `mic.c` writes at VA-block offsets
  0x000/0x004/0x080.
* **the LPASS's own pins** — `lpi_pinctrl@33c0000` (mars.dts 19673): 15 GPIOs, pin n at
  0x1000·n, slew register 0x355a000 with per-pin fields
  `qcom,lpi-slew-offset-tbl = <0 2 4 8 10 12 0 0 0 0 0x10 0x12 0 0 6>`. The TX SoundWire's pins
  (the `tx_swr_*` groups, mars.dts 21226–21352): **clock = LPI GPIO 0**, **data0 = 1**,
  **data1 = 2**, **data2 = 14**, all function 1, 4 mA, slew rate 1 in the active state; the clock
  with no pull, the three data lines with a bus-hold. In the DT sleep state (2 mA, input-enabled)
  data0 keeps its bus-hold while clock, data1 and data2 are pulled down. `mic.c` uses the same
  four pins and the same pull selection (pinctrl value 2, `LPI_GPIO_KEEPER` = bus-hold, not
  `LPI_GPIO_PULL_DOWN` = 1) but programs 2 mA (drive bits cleared) rather than the DT's 4 mA; the
  driver's inline comment calling the data lines "pulled down" is wrong on that point.

### 1.3 The microphones themselves

What each physical microphone is, and where it enters, is told by the mixer files: the overlay's
paths replace the same-named base paths, and base paths the overlay does not name (`amic1`,
`amic4`, `amic5`) stay in force. "Slot" is the `TX SMIC MUX` text; the register value is slot+1
(2.3). The codec's output channel is chosen by the mixer controls `ADCn ChMap`: the DT defaults
(`qcom,tx_swr_ch_map`) put ADC1/2/3/4 on `SWRM_TX1_CH1..CH4` (0x22..0x25 → `SWR_MIC0..3`), but
the base `mixer_paths.xml` initial settings (439–442), the overlay paths and
`sound_trigger_mixer_paths.xml` (114–117) set `ADC1 = SWRM_TX2_CH1`, `ADC2 = SWRM_TX2_CH2`,
`ADC3 = SWRM_TX3_CH1`, `ADC4 = SWRM_TX3_CH2` (0x26, 0x27, 0x2a, 0x2b → `SWR_MIC4`, `SWR_MIC5`,
`SWR_MIC8`, `SWR_MIC9`). `wcd938x_tx_master_ch_put()` stores that selection in
`tx_master_ch_map[]`, and `wcd938x_tx_connect_port()` passes it as the master channel type to
`swr_connect_port()`.

| microphone | codec input | SMIC slot (value) | decimator | paths |
| --- | --- | --- | --- | --- |
| main (bottom) | ADC1 | `SWR_MIC4` (5) | DEC1 in base `amic1`; DEC0 in overlay `handset-dmic-endfire`, `three-mic`, `camcorder-tmic-azoom`; DEC1 in overlay `asr-mic`, `spkrid-mic` | base `amic1` = `main-mic`; overlay `handset-mic` → `handset-dmic-endfire`; overlay `main-mic` sets `TX DEC1 MUX` with `TX SMIC MUX5 = SWR_MIC4` and `TX_AIF1_CAP Mixer DEC5` (internally inconsistent) |
| top | ADC4 (`INP5`) | `SWR_MIC9` (10) | DEC3 in base `amic5`; DEC1 in overlay `handset-dmic-endfire`, `three-mic`, `camcorder-tmic-azoom`; DEC0 in overlay `asr-mic`, `spkrid-mic` | base `amic5` = `top-mic`; overlay `speaker-mic` → `amic5`; overlay `top-mic` sets `TX DEC3 MUX` with `TX SMIC MUX6 = SWR_MIC9` and `TX_AIF1_CAP Mixer DEC6` (internally inconsistent) |
| back (camera island) | ADC2 (`INP3`) | `SWR_MIC5` (6) | DEC2 | base `amic3` and overlay `amic3` both use DEC2←`SWR_MIC5`, ADC2 `INP3`; overlay `back-mic` → `amic3` (base `back-mic` was `amic4`, ADC3); third channel of overlay `three-mic` / `camcorder-tmic-azoom`; `ADC2_BCS Disable = 1` |
| headset | ADC2 (`INP2`) | `SWR_MIC5` (6) | base `amic2`: DEC0 with BCS (`BCS Channel = CH10`, `TX_CDC_DMA_TX_4`); overlay `amic2`: `TX DEC0 MUX` but `TX SMIC MUX2 = SWR_MIC5` / `TX_AIF1_CAP Mixer DEC2`, `DEC0_BCS`, `TX_CDC_DMA_TX_3 Channels = One`, `BCS Channel = CH6` — mispaired decimator selectors | base `amic2` = `headset-mic`; overlay `amic2` = `headset-mic`; base `audio-record headset-mic` uses `TX_CDC_DMA_TX_4` (base 2045), every overlay record path for `headset-mic` uses `TX_CDC_DMA_TX_3` (overlay 761–801), and `audio_platform_info.xml` declares the HEADSET_MIC devices on `TX_CDC_DMA_TX_4` (216–224) but repeats the two TTY headset-mic devices on `TX_CDC_DMA_TX_3` at 235/237 — the held files disagree; see 2.1 |
| (fourth input) | ADC3 (`INP4`) | `SWR_MIC8` (9) | base `amic4`: DEC5; overlay `ultrasound-input`: DEC4 | base `back-mic` → `amic4`; base `handset-dmic-dual-adc` also uses `SWR_MIC8`; overlay `ultrasound-input` (`TX_CDC_DMA_TX_4` at 96 kHz, `ADC3 ChMap = SWRM_TX3_CH1`, `TX2 MODE = ADC_LP`, `ADC3 Volume = 8`) |

Every record input is run in the ADC's low-power mode (`TX0..3 MODE = ADC_LP` in the base initial
settings 544–547 and in the paths); overlay `handset-dmic-endfire` sets `ADC1/ADC4 Volume = 6`,
overlay `asr-mic` sets both to 16, and `headset-mic` sets `TX_DEC0 Volume = 84`.

The default capture device the HAL records with is `handset-mic`, which on mars (overlay)
resolves to **`handset-dmic-endfire`**: two channels, ADC1 + ADC4 (DEC0←`SWR_MIC4` +
DEC1←`SWR_MIC9`, `TX_CDC_DMA_TX_3 Channels = Two`, `ADC1/ADC4` ChMap as above). `three-mic`
(ADC1+ADC4+ADC2) and the camcorder variants are the wider frames. The base file's legacy paths
(`handset-dmic-endfire`, `three-mic`, `camcorder-tmic-azoom` on the SWR-DMIC slots
`SWR_MIC8/10/11`, `SWR_DMIC_MIXER` switches and `HIFI PortMap` controls; `asr-mic` on
`SWR_MIC0`/`SWR_MIC3` and `SWRM_TX1_CH1/CH4`; `spkrid-mic`; `speaker-mic → dmic4`; and
`handset-mic → dmic1`) are all replaced by same-named overlay paths.

The four `dmic_swr` slaves are **not used at runtime**: they are `status = "disabled"` in DT, the
sound node carries `qcom,swr-dmic-max-devs = <0>` (mars.dts 21887), and no overlay path selects
`SWR_MIC0..3`; only the overridden base `asr-mic` selects `SWR_MIC0`/`SWR_MIC3`, and the base
paths' `HIFI PortMap` controls name `SWR_MIC0/2/3`. The runtime slots 4, 5, 8, 9 come from the
mixer's `ADCn ChMap` controls overriding the DT's `qcom,tx_swr_ch_map` defaults, not from the DT
order of the `dmic_swr` slaves.

---

## 2. What Android runs on top [from the sources]

### 2.1 The record path's pieces

* **FE → BE**: `audio-record` (the plain app record: `MultiMedia1 Mixer TX_CDC_DMA_TX_3 = 1`,
  base mixer 2021) plus a device path (`handset-mic` default). Low-latency and compress variants
  add `MultiMedia8/17/2/10/16 Mixer TX_CDC_DMA_TX_3` (overlay 761–801); base `audio-record
  headset-mic` uses **TX_CDC_DMA_TX_4** (base 2045) while every overlay `headset-mic` record
  path opens **TX_CDC_DMA_TX_3** (overlay 761–801) — the overlay and the base/`audio_platform_info`
  files disagree on the headset BE (1.3). Voice/VoIP TX use the same BE (`Voip_Tx Mixer …`,
  `VoiceMMode1_Tx Mixer …`).
* **BE**: the CDC-DMA CPU DAI (`msm-dai-cdc-dma-dev.45111` in the sound node's cpu-names —
  45111 = 0xB037) configures the AFE port **TX_CDC_DMA_TX_3 = 0xB037**
  (`apr_audio-v2.h`: `AFE_PORT_ID_TX_CODEC_DMA_TX_3`) with `AFE_PARAM_ID_CODEC_DMA_CONFIG`
  and starts it in `prepare`; the channels control (`TX_CDC_DMA_TX_3 Channels`) is One for the
  one-mic devices, Two for the endfire pair, Three for `three-mic`.
* **The data's way out**: ADC → the codec's SoundWire TX ports (the channel maps: ADC1 =
  `SWRM_TX2_CH1`, ADC2 = `SWRM_TX2_CH2`, ADC3 = `SWRM_TX3_CH1`, ADC4 = `SWRM_TX3_CH2`) → the TX macro's decimator chosen
  by `TX DECn MUX` (class `SWR_MIC`) and `TX SMIC MUXn` (the slot) → the AFE port → an ADM
  "live recording" device path → an ASM stream read into memory.

### 2.2 The SoundWire bus while recording

The bus and port timing the phone itself runs while recording (the tables the HAL's two-ADC
endfire path produces, and which `mic.c` implements; `swr-mstr-ctrl.c`'s
`swrdev_frame_params_9p6MHz` / `tx_frame_params_shima` are the sources of the numbers):

* bus **9.6 MHz** (MCLK/1) with the codec's `SWR_TX_CLK_RATE = "9.6 MHz"` (0), frame **50 rows ×
  16 columns**, ssp period 6;
* the codec's DP1 (the ADC's port): sample interval 3, offsets 0/0, lane 1;
* the master's port 1: interval 7, hstop 15/hstart 0, lane 1.

Android's one-microphone tables (bus 4.8 MHz, MCLK/2, ssp 3) carry half of what an ADC in
low-power mode makes — `mic.c` keeps the 9.6 MHz shape even for one ADC and has a boot-arg
(`mic_main=1`) to try the 4.8 MHz shape, where the result is a loud clipped tone at about
bus/560. The finding is recorded in the driver and needs no re-derivation.

### 2.3 The decimator's contract (tx-macro)

* The SMIC MUX is a bolero-v2 enum (`tx-macro.c`, `smic_mux_text_v2`): `ZERO`, `SWR_MIC0`…
  `SWR_MIC11` — **value = slot + 1**, written into `BOLERO_CDC_TX_INP_MUX_ADC_MUXn_CFG0` for
  decimator n (the register `mic.c` calls `TX_ADC_MUX1_CFG0`, 0x108, for DEC1).
* The decimator runs at 48 kHz (`TXn_PATH_CTL` rate 4), is brought up muted with its high-pass at
  150 Hz. `tx-macro.c`'s constants are `TX_MACRO_AMIC_UNMUTE_DELAY_MS` = **200 ms** and
  `TX_MACRO_AMIC_HPF_DELAY_MS` = **100 ms** (lines 45–48); `tx_macro_enable_dec()` queues the
  unmute work after 200 ms and the HPF-corner work after 100 ms for an `is_amic_enabled()`
  decimator (the latter clears the analog TX hold and restores the cut-off). `mic.c`'s
  `listen()` reproduces the 200 ms unmute but waits **300 ms** before its `dec1_settled()` call
  (its comment names the 300 ms wait `TX_MACRO_AMIC_HPF_DELAY_MS`), conservative relative to the
  source's 100 ms HPF work.
* The gains Android sets: `TX_DECn Volume` (DEC level, 0 dB = 84), `ADCn Volume` (the codec's
  analog gain, 6 in the endfire paths).

---

## 3. What the port already has [from the sources]

### 3.1 The driver (`drivers/board/mic.c`, 1941 lines)

Started by `mic=N` with `adsp=1` (the audio DSP brings its audio services up and calls
`hakios_mic_dsp_up()`):

* **mic=1** — the LPASS votes (`LPASS_HW_MACRO` block 3, `LPASS_HW_DCODEC` block 4) and the TX
  macro's core/NPL clocks (AFE clock ids 0x30c/0x30d at 19.2 MHz) asked for; then the TX/VA
  macros, the TX SoundWire master, its HCTL page, the LPI pins and the reset pin read. Nothing
  written; all given back.
* **mic=2** — and the codec brought up far enough to answer on SoundWire: reset released (GPIO
  low 30 µs, then high and 30 µs more — the code's `spin_us(30)`; the file header and inline
  comment say 20 µs), the four LPI pins to their active
  state (function 1, 2 mA, slew 1, clock unpulled, data bus-held), the VA macro's fs-gen
  sequence, the TX macro's 9.6 MHz MCLK and its SoundWire clock with the first reset, the master
  inited (`swrm_runtime_resume` + `swrm_master_init` shape: reset written twice, 50×2 frame for
  enumeration, auto-enumeration, 31 pings), the codec's TX device waited for by ID and its chip
  ID read. All undone in reverse.
* **mic=3** — and the main microphone recorded from for `mic_secs` (default 10, ≤ 600) the way
  Android does it: `wcd938x_init_reg()`'s codec setup, the DSP side (ASM session 2 opened for
  reading 16-bit linear PCM, no processing; ADM live-recording device path from port 0xB037, no
  topology; the port's `CODEC_DMA_CONFIG` 48 kHz/16-bit/1 channel; the shared memory mapped),
  decimator 1 fed from the SMIC slot `mic_input` names (`TX SMIC MUX1`), "MIC BIAS1" on, ADC1 in
  low-power mode, the SoundWire ports from the 9.6 MHz endfire tables, unmute at 200 ms, settle
  at 300 ms. Per-second level lines; every register write read back (a few that read 0 whatever
  is written are known and said); any mismatch or refused DSP command stops everything and
  unwinds.
* **mic=4** — the microphone as Darwin's: `/dev/hakios-mic` (16-bit, one channel, 48 kHz), the
  path up only while the device is open, a read never waiting (kept 40 ms behind the DSP, skips
  past 100 ms), the audio server (HakiosAudio.driver's "Codec" device,
  `components/audio/audio_plugin.c`) opens it when its input starts and closes it when it stops.
  Three failed recordings in a row leave the microphone off for the run.

Boot-args around it: `mic_secs`, `mic_input` (the SMIC slot), `mic_adc=0`, `mic_test=1/2`,
`mic_main=1`, `mic_tap=1` (the vibration motor 2–3 s into a listen, to have a known sound in the
samples); `rec_sound_mic=1` routes the samples into the recording `./bench sound` fetches.
`Documentation/boot-args.md` already documents all of these.

### 3.2 Where it was proven

The driver's header says its numbers were found on "the first phone, from Android's own live
device tree, its mixer paths"; its header and comments cite **GPIO83** as the codec's reset.
Three board files in the tree carry a `mic { }` section: the **Redmi Note 10 JE**'s
(`codec-reset = <83>`), the workbench `phone-video` test device's (`codec-reset = <83>`), and
mars's own (`codec-reset = <88>`, line 117). The two GPIO83 boards match the pin the header
describes; **[inferred]** the first phone is one of those profiles. Nothing in the driver is
je-specific: every block address, pin and slot comes from board data (`pins { }`, `lpass { }`,
`mic { }`).

### 3.3 The memory and the plumbing behind it

`sound.c` maps the playback periods **and 16 pages (64 KiB) for the microphones** to the DSP as
one region (`SHARED_BYTES`), and `hakios_audio_dsp_memory()` hands `mic.c` its own view
(8 periods of 4 KiB, ≥ the 32 KiB it asks). The DSP's APR link, the event handler hooks and the
status names are shared with the playback path (`sys/board/audio.h`).

---

## 4. mars against the first phone

Everything the capture path touches, side by side:

| piece | first phone (je) | mars | note |
| --- | --- | --- | --- |
| codec | WCD938x | WCD938x (`split-codec`) | same driver, same sequence |
| codec reset | GPIO **83** | GPIO **88** | board `mic { codec-reset }` — already in mars's board.dts |
| SoundWire pins | LPI GPIO **0, 1, 2, 14** | LPI GPIO **0, 1, 2, 14** | same pins and pulls; `mic.c` writes 2 mA while mars's DT active state lists 4 mA |
| TX macro / master | per-SoC addresses | 0x3220000 / 0x3230000, hctl 0x32a90a8 | mars.dts 21672–21691 |
| VA macro (fs-gen) | per-SoC address | 0x3370000 | same block-relative registers |
| supplies at boot | "L18B and BoB on" | S10 + BoB per DT; **[needs the phone]** | driver touches no PMIC either way |
| main mic slot | `SWR_MIC0` (mic_input=1) | **`SWR_MIC4`** (mic_input=5) | the one functional delta; see below |
| micbias | 2750 mV | 2750 mV (0xabe) | same |
| bus timing | 9.6 MHz, 50×16, DP1 si3 | same | derived from the ADC's low-power mode, not the board |
| DSP side | 0xB037, 48 kHz/16/1ch, ASM session 2 | same | |

The DT's initial `qcom,tx_swr_ch_map` puts ADC1..4 on `SWRM_TX1_CH1..CH4` (0x22..0x25, i.e.
`SWR_MIC0..3`), but the runtime `ADCn ChMap` controls in the base mixer, the overlay and
`sound_trigger_mixer_paths.xml` override them to `SWRM_TX2_CH1`, `SWRM_TX2_CH2`,
`SWRM_TX3_CH1`, `SWRM_TX3_CH2` — master port types 0x26, 0x27, 0x2a, 0x2b, i.e. `SWR_MIC4`,
`SWR_MIC5`, `SWR_MIC8`, `SWR_MIC9` (1.3). Why Android selects those channels is not written
anywhere; the DT's disabled `dmic_swr` slaves are not the mechanism. The slot values themselves
are certain from the mixers.

The clean confirmation that nothing else moves: mars's own base mixer defines
`amic1` = **`TX DEC1 MUX = SWR_MIC` + `TX SMIC MUX1 = SWR_MIC4` + `TX_AIF1_CAP Mixer DEC1`** —
the same decimator 1, the same structure `mic.c` records through, one slot over.

---

## 5. What mars needs [inferred — design, not yet written]

### 5.1 `soc.dtsi`: fill in `lpass { }`

The section exists commented with most values already drafted from mars.dts; what remains is to
uncomment it with the SoundWire pins added (each value's source):

```
lpass {
    tx-macro = <0x03220000>;     // tx-macro@3220000 (mars.dts 21675)
    va-macro = <0x03370000>;     // va-macro@3370000 (21660)
    tx-swr = <0x03230000>;       // the master's swrm-io-base (21691)
    tx-swr-hctl = <0x032a90a8>;  // qcom,swrm-hctl-reg (21689)
    lpi = <0x033c0000>;          // lpi_pinctrl@33c0000 (19675)
    lpi-slew = <0x0355a000>;     // its qcom,slew-reg (19676)
    swr-tx-pins = <0 1 2 14>;    // the tx_swr_* groups: clock, data0..2 (21230–21342)
    swr-tx-slew = <0 2 4 6>;     // those pins' fields in qcom,lpi-slew-offset-tbl (19681)
};
```

(`pins { }` with `tlmm = <0x0f100000>` is already in the file — `FEATURE_NEEDS` for
`mic-wcd938x` asks for both.)

### 5.2 `board.dts`: the features

* add **`adsp`** and uncomment the already-drafted `adsp { }` (`firmware = "fw-audio-mars"`,
  `memory = <0x86100000>`, `memory-size = <0x03900000>`) — the microphone's DSP side rides on
  the audio DSP's bring-up, as `sound=N` does;
* add **`mic-wcd938x`** to `features`;
* `mic { codec-reset = <88>; }` is already there and matches the DT's GPIO 88.

### 5.3 The slot

No code change: the SMIC slot is already a boot-arg. First run:
`adsp=1 mic=3 mic_input=5 mic_secs=10` — decimator 1 fed from `SWR_MIC4` (ADC1), the slot mars's
own `amic1` names. **[needs the phone]** to confirm the slot (the ladder scans if it is wrong).

If the boot-arg proves out, promoting the slot into `mic { }` (a board field like `codec-reset`)
is a small, worthwhile schema change — but that is implementation, deferred until the phone says
the value.

### 5.4 Deliberately not ported at first

* **two- and three-microphone frames** (`handset-dmic-endfire`, `three-mic`, `asr-mic`): a second
  and third decimator, wider ASM/ADM streams and more SoundWire ports — everything is in the
  mixers to copy, but the driver's structures are one-channel, and one clean channel comes first;
* **the headset microphone** (ADC2 with BCS counting, its own BE `TX_CDC_DMA_TX_4`, MBHC): the
  jack's own subject;
* **voice-call TX** (`Voip_Tx`, `VoiceMMode*_Tx`): rides on the modem's voice path, which the
  port does not run;
* **VA / hotword** (`VA_CDC_DMA_TX_0`, the VA macro's SMIC decimator paths, the LSM / Listen
  Sound Model path on the ADSP): the vendor files do define this contract, in
  `sound_trigger_mixer_paths.xml` and `sound_trigger_platform_info.xml` (not in the ordinary
  `mixer_paths*.xml`), so there is a runtime contract to copy — but it belongs to a
  sound-trigger stack the port does not have:
  * `sound_trigger_mixer_paths.xml` opens `VA_CDC_DMA_TX_0` (initial `Channels = One`,
    `SampleRate = KHZ_16`, `LPI Enable = 0`) into **LSM1..8** (`LSMn Mixer VA_CDC_DMA_TX_0`;
    `listen-voice-wakeup-N` and `-N port` set `LSMn Port = VA_CDC_DMA_TX_0` and `LPI Enable = 1`,
    while `-N preproc port` uses `ADM_LSM_TX` and `LPI Enable = 0`). The capture paths are
    `listen-ape-handset-mic` (one channel: `VA DEC0 MUX = SWR_MIC`, `VA SMIC MUX0 = SWR_MIC9`,
    WCD `ADC4 MUX = INP5`, `ADC4 ChMap = SWRM_TX3_CH2`, `VA_DEC0 MODE = ADC_LOW_PWR`),
    `listen-ape-handset-dmic-lpi` (`SWR_MIC4` + `SWR_MIC9`, ADC1 + ADC4),
    `listen-ape-handset-dmic` (ADC4 + ADC2, `SWR_MIC9` + `SWR_MIC5`),
    `listen-ape-handset-tmic` (three channels, `SWR_MIC11/8/9` plus the SWR-DMIC `HIFI
    PortMap`/`SWR_DMIC_MIXER` settings), `listen-ape-handset-qmic` (four channels,
    `SWR_MIC11/8/9/10`), and `listen-ape-headset-mic` (ADC2 `INP2`, `SWR_MIC5`). All eight
    `VA DMIC MUXn` stay `ZERO` in the held files — the paths take the WCD codec's ADC inputs
    (the `VA SMIC MUXn` slots match the WCD `ADCn ChMap` overrides), not the VA macro's DMIC
    pins.
  * `sound_trigger_platform_info.xml` names `VA_CDC_DMA_TX_0` as both `backend_port_name` and
    `backend_dai_name`, sets `platform_lpi_enable="true"`, `max_ape_sessions="8"` and
    `support_non_lpi_without_ec="false"`, and carries QTI SVA `sound_model_config` entries
    (`execution_type="ADSP"`, 16 kHz/16-bit/1-channel modules `libcapiv2svacnn.so`,
    `libcapiv2vop.so`, `libcapiv2svarnn.so`; HANDSET 2-channel and HEADSET 1-channel
    `lsm_usecase` with `execution_mode="ADSP"`, `adm_cfg_profile="FFECNS"` and `lpi_mode`
    `NON_LPI_BARGE_IN` and `LPI`).
  * On the driver side `va-macro.c` registers with bolero and exposes the `VA SMIC MUX0..7` /
    `VA DECn MUX` / `VA_AIFn CAP` controls and DAPM routes; `qcom,audio-routing` connects
    `VA SWR_INPUT` ← `WCD_TX_OUTPUT` and `VA_SWR_CLK` (and `wcd938x.c` routes `WCD_TX_OUTPUT`
    from the ADC/DMIC mixers); the `VA_CDC_DMA_TX_0 Channels`/`SampleRate` and `LSMn Mixer
    VA_CDC_DMA_TX_0` controls belong to the CDC-DMA/routing part of the card; `LPI Enable` is
    the `va_macro_lpi_put` control. But mars's VA macro has `qcom,is-used-swr-gpio = <0>` and no
    `va_swr_master` child, so `va_macro_probe()` schedules no child-device work, there is no
    `va_swr_ctrl` platform device and `swr_ctrl_data` stays NULL — `va_macro_set_port_map()` and
    `va_macro_reg_wake_irq()` are no-ops. (The `VA SWR_INPUT`/`VA_SWR_CLK` DAPM path is present,
    so it is not settled from source alone whether the WCD-fed SMIC path works without the VA
    SWR master; **[needs the phone]**.)
  * Under the port **none of this is implemented**. The only current consumer of a wake-word
    path is the AP-side detector over the ordinary `mic.c` stream. Vendor LSM detection on the
    audio DSP (the path that could keep listening while the AP sleeps, the "Hey Siri" case in
    principle) would need the LSM DSP service/sound-model loading in the port, the
    `sound_model_config` blobs and `libcapiv2*.so` libraries (not in the held `vendor/etc`
    dump), LPI/AP-sleep clock and wake handling (including whatever the VA SWR master/port-map
    path not instantiated on mars would provide), and the `adsp` + `mic-wcd938x` board
    enablement of 5.1–5.2.
    Whether the DSP-side LSM gives a true low-power wake on this phone is therefore unproven
    here, not impossible by construction; the vendor files show the intended contract.
  * What the capture path does share with the VA macro, its clock block (fs-gen), is already
    driven by `mic.c`.
* **the four swr-dmic slaves**: unused at runtime (`qcom,swr-dmic-max-devs = 0`).

---

## 6. What to check on the phone [needs the phone — nothing to run before approval]

One rung per boot; every rung has a built-in level of the driver, and every register write is
read back and stopped on:

1. **Build and DSP**: board files per 5.1/5.2, `adsp=1` boots the audio DSP (its own ladder and
   logs first).
2. **`mic=1`** — the votes and clocks given, the blocks read. Closes: the `lpass { }` numbers,
   the bolero version the core ID reports (2.0 vs 2.1 branch), the pins' as-found state.
3. **`mic=2`** — the codec answers on SoundWire as device with ID 0x000d01170223. Closes: the
   reset pulse on GPIO 88, the master's init, the codec's supplies being on at kernel time
   (S10/BoB), the commercial part (chip ID registers in the log).
4. **`mic=3 mic_input=5 mic_secs=10`** — ten seconds of the main microphone with per-second
   levels. Closes: the SMIC slot (if the level lines say silence or a clipped tone,
   `mic_input=1..11` scans the slots the master's 12 ports offer — `SWR_MIC4/5/8/9` are the ones
   the mixers name), the ADC's low-power mode, the unmute/settle timings on this phone.
   Optional quiet checks: `mic_tap=1` with `haptic=5` (the motor's 175.5 Hz in the samples) —
   a vibration test, so only with the user's say-so per the workspace rules; `mic_test=1/2`
   variants only when debugging a failure.
5. **`mic=4`** — `/dev/hakios-mic`, then record in iOS (Voice Memos) and read the level lines;
   `rec_sound_mic=1` captures into `./bench sound` if a sample file is wanted.
6. **Run-state stability** before leaving the device on iOS: the usual three checks (no process
   restart loop, GPU alive, no full-screen flicker). The capture path is up only while Darwin
   records, so nothing is left running.

---

## 7. Open risks

* **The supplies** — the driver assumes the boot chain left the codec's rails on and touches no
  PMIC. mars needs S10 and BoB on at kernel time; if `mic=2` answers nothing, the PMIC votes are
  the first place to look (and the DT names them: pm8350_s10, pm8350c_bob).
* **The SMIC slot** — the values are certain from the mixers; why Android moves the codec's
  outputs from the DT's `SWRM_TX1_CH*` defaults to `SWRM_TX2/TX3_CH*` is not documented, and the
  ladder's scan answers the slot in one rung either way.
* **The read-back policy** — `mic.c` stops at the first register that does not read back. The
  known read-as-zero registers are carried in the driver; a different codec stepping (WCD9380 vs
  WCD9385) could add one — the `mic=1/2` logs print the chip ID before any of it matters, and
  the list of exceptions is stock behaviour to extend, not to bypass.
* **The variant** — nothing in the path branches on WCD9380/WCD9385 (`wcd938x.c`'s only
  variant check is elsewhere), but it is worth reading it off the `mic=1/2` logs once.
* **One channel first** — Android's two/three-microphone frames are the contract for those use
  cases; the port's first path is one channel and must not be stretched to two by hand.
* **The VA macro's clock block is shared** — the fs-gen sequence is written even though no VA
  path runs; under the port nothing else uses it, but it is a register block the capture path
  genuinely owns (the stock `tx_macro_tx_va_mclk_enable()` does the same).
* **The reset pin** — GPIO 88 is restored to its as-found state on every unwind; nothing else in
  the kernel's tree claims it (mars.dts uses it for the codec's reset only).

---

## 8. Source index

* Device tree: `mars.dts` — codec 21821+, reset pinctrl 5070/5085, bolero/TX/VA/master
  21637–21758, LPI pinctrl 19673+ and its slew table, TX SoundWire pin groups 21226–21352,
  VA DMIC pin groups 21450+, sound node 21850+ (`swr-dmic-max-devs`, dmic gpios), CDC-DMA DAI
  nodes/aliases 22182+ region and 34070+.
* Mixers and platform files (held vendor `etc`): base `mixer_paths.xml` — initial controls
  417–454, 544–547, `audio-record` 2021, `amic1/3/4/5` 2725–2765, `amic2` 3089,
  `main-mic`/`top-mic` 2767+, legacy paths 3548–3814; overlay `mixer_paths_overlay_static.xml` —
  record sections 761–801, ultrasound 873–914, record device paths 1023–1219;
  `audio_platform_info.xml` — device interfaces 175–237; `sound_trigger_mixer_paths.xml` — LSM /
  VA listen paths 31–48, 114–123, 125–386; `sound_trigger_platform_info.xml` — backend
  `VA_CDC_DMA_TX_0` and SVA `sound_model_config` / `lsm_usecase` entries.
* Drivers: `techpack/audio/asoc/codecs/bolero/tx-macro.c` (SMIC MUX enum and registers,
  unmute/HPF delays), `bolero/va-macro.c` (VA SMIC MUX/DEC routes, LPI control, SWR child
  devices), `bolero-clk-rsc.c` (fs-gen), `bolero-cdc-registers.h` (macro offsets,
  `VA_START_OFFSET`), `asoc/codecs/wcd938x/wcd938x.c` (+`internal.h`, variant), `asoc/lahaina.c`,
  `asoc/msm-dai-q6-v2.c`, `dsp/q6afe.c` + `include/dsp/apr_audio-v2.h`
  (`AFE_PORT_ID_TX_CODEC_DMA_TX_3` 0xB037), `soc/pinctrl-lpi.c` (slew fields), `soc/swr-mstr-ctrl.c`
  (port tables).
* The port: `drivers/board/mic.c` (the driver and its levels), `drivers/board/sound.c`
  (the shared buffer: the 16 mic pages), `drivers/board/adsp.c`, `sys/board/audio.h`,
  `components/audio/audio_plugin.c` (Darwin's side), `tools/boards.py` (the `mic`/`lpass`
  schema, `FEATURE_NEEDS`), `arch/arm64/boot/dts/mars/board.dts` + `soc.dtsi`
  (what is present and what is commented), `Documentation/boot-args.md`
  (`mic`, `mic_input`, `mic_secs`, `rec_sound_mic`), `arch/arm64/boot/dts/redmi-note-10-je/board.dts`
  (`mic { codec-reset = <83> }`), `workbench/devices/phone-video/board.dts` (the same GPIO 83).
