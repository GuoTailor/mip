# subrepos (dirty working trees copied for preservation)

Sub-repositories of `E:/hackios` that had uncommitted changes. Their working
trees (without `.git`) are copied here so none of that work is lost when the
port is consolidated into `mars-ios26-port`.

- `mars26/kernel/` (14 MB) - full working tree of `E:/hackios/mars26/kernel`
  (local clone of `hackios-redmi-k90-annibale/hackios-xnu-kernel`, HEAD
  `c810294`; 885 modified tracked files + 7 untracked, e.g.
  `xnu/files/bsd/dev/annibale/annibale_{a660,battery_mars,buttons_mars,cpufreq_mars,touch_mars}.c`).
  The dangling `Mu-Silicium` symlink was not copied.
- `mars26/userland/` (9.9 MB) - full working tree of
  `E:/hackios/mars26/userland` (HEAD `324c685`; 541 modified files + 2 untracked:
  `tools/mesa/fd6-tex-cache-reverse.patch`, `userland/jobs/rc.jobs.diag`).
- `mars26/docs/PROGRESS.md`, `mars26/tools/marsauto/*.py` - the docs and
  `marsauto` tools from `mars26/` (no git repository of their own).
- `Mu-Silicium-ref/` - from `E:/hackios/mars26/Mu-Silicium-ref` (HEAD
  `a1501e0`, origin `https://github.com/iola1999/hackios-mu-silicium.git`):
  - `Platforms/Xiaomi/marsPkg/`, `Resources/Configs/mars.toml`,
    `Resources/DTBs/mars.dtb` - untracked board package/config/DTB.
  - `build_uefi.py` - modified (tomllib/tomli fallback).
  - `patches/Mu_Basecore.diff` - 12 modified files inside the `Mu_Basecore`
    submodule (ArmGenericTimer*, BootManagerMenu*, UsbBus.h, AsmMacroLib.h,
    AuthVariableLib*, one deleted `nasm_ext_dep.yaml`).
  - `patches/Binaries-panel.diff` - modified
    `Binaries/venus/RawFiles/Panel_K2_38_08_0a_mp_amoled_dsc_cmd.xml`.
  - `untracked/Mu_Basecore/BaseTools/Bin/LinuxNasm/` and
    `nasm_ext_dep.yaml.orig` - untracked files inside the `Mu_Basecore`
    submodule.
- `Xiaomi_Kernel_OpenSource/` - the 13 modified tracked files from
  `E:/hackios/Xiaomi_Kernel_OpenSource` (origin
  `https://github.com/MiCode/Xiaomi_Kernel_OpenSource.git`) with their paths,
  plus `changes.diff` (untracked `base-t2.log` was a build log, not copied).
- `hackios-redmi-k90-annibale/` - had no source changes (only untracked
  `l.txt`, a 1.3 MB loader log), nothing copied.

The original sub-repositories and their `.git` histories are untouched.

Note: the nested `.gitignore` files of `mars26/kernel` and `mars26/userland` were
removed in this copy so the repository root's rules apply; their build outputs
(`*.efi`, `*.obj`, `*.apfs`) stay ignored, while source such as
`xnuloader/identity_d94.h`, `firmware-a660/`, the mars DTB and `marsPkg/` are
tracked.
