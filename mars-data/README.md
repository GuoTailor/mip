# mars-data (copied subset)

Working scripts, tools, docs, recipes and small inputs from the mars port's
`E:/hackios/mars-data` workspace, copied into `mars-ios26-port` so the port is
reproducible from one repository.

## Layout

- `scripts/` - the top-level helper scripts from `mars-data/` (`*.py`, `*.sh`).
- `docs/` - `cc-artifact-notes.md`, `unixnu-a660-gap.md`.
- `inputs/` - `mars.dts`, `libsystem-summary.json`.
- `gpt/` - GPT carve recipe (`carve-var.py`) and small GPT head/tail images.
- `pac/` - PAC/delta/os-patch tooling and benchmarks.
- `ref-pong-wifi/`, `ref-ath12k/`, `iphone17-2/` - Wi-Fi and device tree references
  (iPhone 17 Pro `DeviceTree.d94ap.*`, `identity_d94.h`).
- `refs/` - source references: `wifi-src`, `nir-headers`, `mesa-fd6`, `air-parser`
  (source only), `unixnu-a660-gap-docs` (Markdown docs only).
- `hakios-port/` - the mars port directory's working files:
  - `RESULTS.md` - running record of bring-up and tests.
  - `build_loader_wsl.sh`, `fastcycle.py`, `vshot.py`.
  - `tools/` - the helper scripts and `*.auto` recipes rescued from `tmp-bt`
    (`mkboot3.py`, `mkgov.py`, `run8quiet.py`, `run8core.py`, `polltest.py`,
    `dumpmark.py`, `patch_f2fs*.py`, `gov*.auto`, ...), plus `f2fs-src/`.
  - `recipes/mac/` - Mac build wrapper scripts (`build_kernel.sh`,
    `build_root26.sh`, ...) taken from the Mac build host.
  - `inputs/` - small payload/input files (`fdt.dtb`, `phone.dts`,
    `loader-resident.payload`, `usb-payload.bin`, `fts_touch_spi_k2.ko`,
    `st_fts_k2.ftb`, `system.patch`, `scan*.out`, `sil_*.json`).
  - `gpt-analysis/` - GPT head dumps used while carving.

## Not copied (large / generated / logs)

`tmp-bt` artifacts (images, payloads, `live-*` logs, `fixboot`, `rd`),
`auto-build/`, `tmp-troll/`, `tmp-verify/`, `tmp-wifi/`, `uitest/` images and
logs, `stock/`, `stock-backup/`, `ipsw/`, `final/` disk image deltas,
`system-sil.apfs`, `bootmenu-*.img`, `*.apfs`, `*.raw`, `*.png`, `*.log`
dumps, `unixnu-a660-gap/` clone logs, and binary blobs from `tmp-parser`.
The original `E:/hackios/mars-data` tree is unchanged; large images stay
there.
