# mars iOS 26 移植工作记录（新工作区）

参照 `hackios-redmi-k90-annibale`（XNU 12377 + iOS 26 arm64e 用户态 + Mu-Silicium/XNULoader 链路），
目标设备 Xiaomi 11 Pro (`mars`, SM8350)，loader identity = iPhone 16 Pro Max (`iPhone17,2` / `D94AP`, 1320x2868@3)。

## 目录

- `mars26/kernel`：fork 自 K90 `hackios-xnu-kernel` (k90-port, c810294)，已加 mars 平台/identity。
- `mars26/userland`：fork 自 K90 `hackios-xnu-userland` (k90-port)，缓存名改 `23G90__iPhone17,2`。
- `mars26/Mu-Silicium-ref`：fork 自 iola1999/hackios-mu-silicium (k90-port) + 新增 `Platforms/Xiaomi/marsPkg`
  与 `Resources/Configs/mars.toml`；构建在 WSL `/root/mars-uefi`（ext4，drvfs 上 EDK2 git diff 会卡死）。
- `mars-data/`：真机拉取的数据与产物（mars.dtb、stock 分区、iphone17-2 DeviceTree.d94ap、boot 镜像）。
- `mars-data/stock/`：从 mars Android 拉取的 xbl_b/xbl_config_b/dtbo_b/vendor_boot_b/imagefv_b/bluetooth_a/dsp_a/modem_a。
- Mac 构建机 192.168.0.110 (`~/mars26-work/`)：kernel/userland 构建树、`ipsw/v17/`。

## 已打通

1. **mars UEFI (Mu-Silicium)**
   - `marsPkg` 由 `venusPkg`（Xiaomi 11，同 SM8350，同为 K2_38_08_0a 面板）改名改造；UEFI 驱动沿用
     `Binaries/venus`（Device-Binaries）。
   - `MemoryMapLib.c`：PIL Reserved 改为 0x85200000+0x19E00000；DXE Heap 0xA0000000+0x08000000；
     Kernel (Conv) 0xAC000000+0x0B500000；Removed Region 0xD8800000+0x0A000000；
     Display Reserved 0xEA600000+0x02400000；XNU_Payload 0xF0000000+0x03800000；
     UEFI Stack 扩为 0x9FF90000+0x41000（+1 页，修复 loader 清仓栈跨到未映射页 `dc cvac` fault）。
   - FD：`Build/marsPkg/RELEASE_CLANGPDB/FV/SILICIUM_UEFI.fd`（2 MiB）。构建：WSL venv `/root/uefi-venv`
     + `python3 build_uefi.py -d mars -r RELEASE`（nasm ext dep 用本机 nasm 替换，tomli 兜底 python3.10）。
2. **xnuloader mars 平台**
   - `platform_private.h`：`platform_mars`：io_base 0x00400000/0x3FC00000，GIC 0x17a00000/0x17a60000，
     redist size 0x100000 stride 0x20000，cores 8 MPIDR 0..0x700，small_cores 0x0f，fb_base 0xEA600000。
   - `PAYLOAD_BASE=0xF0000000`, `PAYLOAD_RESERVE_SIZE=0x03800000`, `PAYLOAD_CONTAINER_MAX=0x03700000`
     （与 Mu-Silicium XnuLoader.h / mars MemoryMapLib 一致；K90 的 0xEB700000 会盖住 mars splash 0xEA600000）。
   - 新增 identity `d94`（iPhone17,2 D94AP, chip 0x8140, board 0x0e，platform t8140），
     `mkidentity.py --prefix d94_ --buttons --audio` 由 iPhone17,2 26.6.2 23G90 `DeviceTree.d94ap.im4p` 生成
     `xnuloader/identity_d94.h`；`mkpayload.py --identity d94`。
   - `PLAT_PHONE` 宏把 annibale 的 phone 策略（直接 PSCI reset、watchdog 记录、watching_only/IRQ mask、
     cntkctl 事件唤醒、resident 上限、rdfile 禁用、skip_ufs_arbitration）扩到 mars；`wdt_arm()` 在 mars 上
     SMC 虚拟 watchdog 返回 0（status ret=0 … pet=0，armed）。SPMI reboot-lk 准备与 06a SPMI 按键 UI 仍仅 annibale。
   - `mkxnuimg.py` 支持 `BOOT_HEADER_VERSION=3`（mars ABL 要求 header v3）。
   - 产物：`mars-data/boot-mars-uefi.img`（BootShim+FD+XNUP loader，header v3）。
3. **真机验证**
   - `fastboot boot boot-mars-uefi.img`：mars 面板显示 loader UI（1440x3200 at 0xEA600000，BGRA 5760 stride），
     `getvar product = xnuloader`，`oem screenshot/log/stage/get_staged` 可用，UEFI UFSDxe 读到 119 分区 6 units。
   - 截图 `mars-data/shot.png`。
4. **XNU 12377 首次在 mars 运行（K90 原版基线 + 1 处修复）**
   - Mac：Xcode 26.5 + 自编 GNU make 4.4.1（`~/mars26-work/bin`）、`xnu26/apply.sh` + `deps-macos.sh --stage1/2`
     + `xnu26/build-macos.sh`（NO_WIFI=1），产物 `mach.development.bcm2837`（21,497,864 B）。
   - 首次运行 panic：`mc_ce_sha512_compress +396` 执行 `sha512h` 未定义指令（Kryo 680 无 SHA-512）。
     根因：`xnu/files/osfmk/minicrypto/mc_ce_arm64.c` 把 `sha512_val` 读成 `ID_AA64ISAR0_EL1` bits[19:16]
     （CRC32），实际 SHA-512 支持是 SHA2 字段 [15:12] 的值 2。修正 `has_sha512 = sha2_val >= 2`。
   - 修正后：kernel 在 core 4（`bootcpu=4`，loader 留 core 0 观察）启动到 BSD init + GenericARMPE D94AP +
     GenericARMCPU 0x400 + MiniIOMobileFramebuffer (1206x2622 on 1440x3200 panel) + IOAcceleratorES +
     backlight；随后等待 root 设备（`Waiting on IOMedia / Apple_HFS`）因尚未提供根盘。
   - 截图 `mars-data/shot-kernel.png`，实时日志 `mars-data/live-log.txt`。
   - 修复的 loader UEFI 栈页问题见上；loader `oem run`/`oem stop`/`oem stage` 工作正常。

5. **iPhone 16 Pro Max 26.6.2 (23G90) 固件与用户态构建**
   - IPSW 组件（Mac `~/mars26-work/ipsw/v17`）：os = 094-95611-090.dmg.aea（解密后 9,642,704,896 B = 2,354,176 块），
     systemos = 094-96846-092.dmg.aea（解密后 5,261,754,368 B = 1,284,608 块），
     appos = 094-96441-094.dmg（14,680,064 B = 3,584 块）。AEA key 由 WSL `aea-key.py` 对 64KB 头求得，
     Mac `/usr/bin/aea` 解密。
   - `ios26/fetch.sh` 提取完成：rootfs 14G、cryptex 6.0G、cryptex-app 15M、dyld cache 5.9G
     （缓存目录 `23G90__iPhone17,2`）。
   - 适配：`userland/build.sh` 增加 `SKIP_SYSTEM=1`（不用合成 system26.apfs）与 `SKIP_CAMERA=1`；
     CMCapture 资源目录按实际版本（D94）自动选择，`src/boot/init.c` 绑定 D94；
     `mkbbfw.py` 自动识别 Mav24.Release.bbfw（D94 的基带包，17 个镜像）；
     userland 脚本统一 LF（Windows 上 Python 文本写会带回 CRLF 导致 Mac `/bin/bash^M` 报错）。
   - 产物：`root26.apfs`（4 MB APFS）、`flashboot.apfs`（4 MB，CRYPTEXES=flash）。
6. **mars 存储划分与系统盘写入**
   - 原 GPT（旧 24 GiB `darwin` sda35，无 var/nvram）。`mars-data/gpt/carve-var.py` 缩 userdata 至 169.26 GiB，
     新增 `darwin_var`（sda36, 32 GiB, APFS Container GUID）与 `darwin_nvram`（sda37, 32 MiB），
     主/备 GPT 均校验写回；Android 重启正常，三节点都在。
   - `darwin_var`：`mkapfs.py --blocks 8388608 Data=empty,role=data` 生成，写前 512 MiB 到 sda36 并校验 SHA-256。
   - `darwin` 写入 Apple 三容器（顺序拼接）：
     os.dmg @ darwin LBA 0（全盘 LBA 55,552,768），
     systemos.dmg @ +2,354,176 块（LBA 57,906,944），
     appos.dmg @ +3,638,784 块（LBA 59,191,552）。kernel APFS 的 `,c=1` / `,c=2` 按容器链自动定位。
   - 用户态载荷：`userland-payload.bin`（kernel + ramdisk=root26.apfs + rdimage=flashboot.apfs，identity d94）。
7. **arm64e 降级与首次 launchd 启动**
   - mars Kryo 680 无 FEAT_PAuth：K90 靠 SM8750 上 SCTLR_EL1.EnIA/EnIB/EnDA/EnDB 清零使 PAC/AUT 变 NOP；
     mars 上 `retab`/`aut*`/`paci*` 直接 UNDEF（SIGILL）。用 `UniXNU-zeta/scripts` 的证明/改写工具离线降级：
     - os.dmg 未封装卷 3390 个 arm64e 镜像全部改写（9.84M 处），subtype 改 ARM64_ALL、原地重算页哈希（保留原 flags）。
     - dyld cache：4143 个 ≤8MB 镜像 + 65 个 >8MB 大镜像 + stub islands 证明后改写（约 21.5M 处，46 个缓存文件重签，16KiB 页签名）。
       64 个 >8MB 镜像首轮跳过；后续按崩溃补证明（Network、SwiftUICore 已并入）。
     - `root26.apfs` 里 60 个自编译 arm64e 动态程序/注入 dylib 也需降级（6436 处，本机 codesign 为 16KB 页，需让 zeta 脚本支持 page shift 14）。
   - os 容器扩容：`grow-zeta-apfs-container.py --fill-cib` 从 2,354,176 扩到 4,128,768 块（16.9GB）；
     darwin 重排：os @全盘 LBA 55,552,768，systemos @59,681,536，appos @60,966,144（kernel `,c=N` 按容器大小链表定位）。
     大镜像经 delta（对原 os.dmg 1MB 块差分，gzip）在 E 盘本地拼接，SHA-256 与 Mac 最终镜像一致；设备侧可用 1MB 块 dd 增量补丁。
   - systemos cryptex 为 sealed 卷：macOS 挂载改写会破坏父节点记录的 SHA-256 子节点哈希
     （`apfs: block 1282611: not the node its parent names`），因此恢复原版 systemos；init_mount.inc 在 cryptex 挂载后用空 ramfs
     遮住 `/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld`，强制 dyld 使用 root 卷 `/System/Library/Caches/com.apple.dyld`
     的改写缓存（vm_unix.c 允许 root 卷或 preboot cryptex 缓存）。
   - 现象：launchd（PID1）已在改写缓存中启动并跑完所有 boot tasks（fsck 曾因 Network.framework 未降级 SIGILL 触发
     POSIX_SPAWN_PANIC_ON_EXIT panic，补证明后通过），开始拉起 daemon。剩余崩溃：未证明大镜像 ANECompiler 的 paciza
     （`__text+64`）与自编译注入库 libannibale-sb26 的 blraa（已改写 root26，待刷入）。
   - 工具链：Mac 上 `pip install --user numpy capstone`，`~/pacwork/bin/llvm-mc` 为用 Xcode llvm-objdump 实现的 shim；
     证明结果 `~/pacwork/dscwork-small/{summary.json,*.npz}`，改写缓存 `~/pacwork/cache-out*`，最终 os 镜像 `~/pacwork/os-grown.dmg`。
8. **SpringBoard/backboardd 启动（停在 Metal 初始化）**
   - 全部 65 个 >8MB 大镜像证明并入（合并后总计 29,675,431 处编辑）；另修复 resume/`file` 字段合并问题。
   - 自编译 root26 中 60 个 arm64e 二进制/注入库改写（6436 处，libannibale-sb26 448 处、input26-service 81 处）。
   - cryptex 28 个文件受 sealed 卷限制：将改写后 13 个可投影文件（含 `libobjc-trampolines.dylib`、`libffi-trampolines.dylib`、
     `libramrod.dylib` 等）放到未密封 root 卷同路径作影子文件，路径查找优先命中 root；修复 runningboardd/powerd/analyticsd
     的 `braa x16,x15` SIGILL。
   - 当前状态（`shot-new.png`、`loader-log2.txt`）：launchd 完成全部 boot tasks；backboardd、SpringBoard、wifid、lsd、
     input26-service 等运行，`systemShellDidFinishLaunching`；MiniIOSurface 已创建（440x956 等）；屏幕显示 Apple logo。
   - 阻塞：`backboardd [WindowServer] Failed to initialize Metal or OpenGLES contexts!`，sb26 等待锁屏布局元素。
     内核日志无 AnnibaleGPU/adreno8 初始化（boot_defaults=0 关闭了 K90 SM8750 GPU 驱动），需要移植 Adreno 660 (A660) 驱动。
   - 设备侧增量：os 镜像差分（1MB 块）gzip → 本机拼接 → `make_dev_patch.py` 合并连续块 → adb push + toybox dd 直接写 sda。
     Mac APFS `cp -c` clone 后即使未改文件，首次 mount/unmount 也可能写元数据块（曾出现单块差异，已按块哈希对齐）。

## 进行中 / 下一步

- 首次 launchd 完整启动：已达成 launchd/SpringBoard 进程运行；剩余 UI 渲染需 Metal/GPU。
- GPU：移植 Adreno 660（mars `qcom,kgsl-3d0@3d00000`, `qcom,gmu@3d69000`）内核驱动与 Metal 用户态后端（参考
  UniXNU-zeta 的 `ZetaA660HwInit.h`、`ZetaGmu.c`、`NativeAdreno-a6xx-fence.patch`、`derive-a660-hwinit.py`，
  Xiaomi_Kernel_OpenSource `drivers/gpu/msm`/`adreno` 与 mars DTS；K90 AnnibaleGPU/adreno8 为 SM8750 A830 专用）。
- 首次磁盘根启动 cmdline：
  `rootdev=md0 root_apfs=ufs_darwin launchd_unsecure_cache=1 cpus=4 bootcpu=7 ufs=2 ufs_native=0
   boot_defaults=0 fbwidth=1320 fbheight=2868 fbpitch=460 fb_dcs=0 fb_flip=0 usertrap=1 applog=1`
  （UFS 读走 loader 共享页 `ufs=2`，内核在 core7、loader 留 core0；显示先用 CPU 软缩放到 UEFI 帧缓冲，
   暂关 K90 DCS/DPU 专用路径）。
- mars 驱动替换：显示 DPU/DSI、Adreno 660、ST FTM5 触摸、QCA6490 WiFi、ADSP 电池、PMIC 按键、
  EPSS 调频、音频 CS35L41、相机等（参考 Xiaomi_Kernel_OpenSource 的 lahaina/8350 驱动与 mars DTS；UniXNU-zeta 是 SM8350 Surface Duo 2 可参考）。

## 构建命令备忘

WSL UEFI:
```
wsl -d Ubuntu-22.04 -u root
cd /root/mars-uefi
env PATH=/root/uefi-venv/bin:/usr/bin:/bin python3 build_uefi.py -d mars -r RELEASE
```
同步 marsPkg 改动到 /root/mars-uefi 再构建（E: 盘为 drvfs，EDK2 SDE git diff 会卡死）。

loader + boot image (WSL, clang-18 via /root/bin18):
```
cd /mnt/e/hackios/mars26/kernel
EXTRA_CFLAGS=-DDIRECT_PHONE_PLAT BUILD_ID=... IOS_SYSTEM_IMAGE=/nonexistent bash xnuloader/build.sh
python3 xnuloader/mkpayload.py -o .../loader-payload.bin loader.efi=.../loader-phone.efi --identity d94 --usb
UEFI_TARGET=mars FD_BASE=0x9FD00000 FD_SIZE=0x200000 PAYLOAD_BASE=0xF0000000 PAYLOAD_CAP=0x03700000 \
  UEFI_FD=/root/mars-uefi/Build/marsPkg/RELEASE_CLANGPDB/FV/SILICIUM_UEFI.fd \
  DTB=/mnt/e/hackios/mars-data/mars.dtb BOOT_HEADER_VERSION=3 python3 mkxnuimg.py -p ... -o boot-mars-uefi.img
```
kernel (Mac ~/mars26-work/kernel):
```
NO_WIFI=1 PATH="$HOME/mars26-work/bin:$PATH" bash xnu26/build-macos.sh
```
（改 xnu/files 后同步到 Mac 的 kernel/xnu/files 下；build-macos 会自动拷入 xnu-src 并增量编。）

真机循环（当前 loader 支持 USB 热迭代，无需重启 UEFI；若 UEFI 变更需重启回 LK）：
```
fastboot -s xnuloader stage kernel-payload.bin
fastboot -s xnuloader oem run            # 或 oem run 10 检查点；bootcpu=4 让内核在 core4、loader 留 core0
fastboot -s xnuloader getvar result
fastboot -s xnuloader oem log; fastboot -s xnuloader get_staged loader-log.txt
fastboot -s xnuloader oem stage <klog_pa_hex> <len_hex>; fastboot -s xnuloader get_staged kernel-log.txt
fastboot -s xnuloader oem screenshot; fastboot -s xnuloader get_staged shot.raw
fastboot -s xnuloader oem stop           # 结束运行回到 loader USB 循环
```

## 9. Adreno 660 (A660) GPU 与 Metal/AIR 上屏

- 内核驱动：`kernel/xnu/files/bsd/dev/annibale/annibale_a660.c`（4202 行，改自 lemonade 分支
  `xnu/files/bsd/dev/redwood_adreno.c`），放入 K90 XNU 构建（`04-bsd%conf%files.patch` 增加
  `annibale_a660.c`）。`annibale_gpu_dispatch.c` 以 `redwood_gpu_*` 实现 K90 `annibale_gpu_*` 接口；
  `annibale_audio.c` 在 `adreno8_init()` 后调用 `redwood_adreno_init()`（boot-arg `gpu=1` / `adreno=N`）。
  平台识别接受 mars 的 `/arm-io` `device_type="mars"`，chip 0x06060001（Adreno 660v2），GMEM 1536 KiB，
  highest_bank_bit 16，GMU/SQE/ZAP 固件取自 `userland/firmware-a660/`（由 Android `/vendor/firmware`
  拷出，sha256 见文件）。
- 用户态：Mesa 26.2.5 + 55 个 K90 补丁在 Mac `~/mars26-work/air-build` 编出 arm64
  `libannibaleair.dylib`（sha256 `91fa85155f7ee7f0e7af1bb414581e4fda12f9937de48097a18eea411c34dc63`，
  13,677,168 B，install_name `/annibale/lib/libannibaleair.dylib`，ad hoc 签名），已放入 root26
  `/annibale/lib/`。AnnibaleMetal 以 `MetalPluginName=AnnibaleMetal` 提供设备，后端 FD660；
  `metal=1` 必须显式写在载荷 cmdline（`boot_defaults=0` 会关掉 K90 默认参数）。
- 启动参数（当前基线）：
  `debug=0x10e rootdev=md0 root_apfs=ufs_darwin launchd_unsecure_cache=1 cpus=4 bootcpu=7 dl_max=1
   ufs=2 ufs_native=0 boot_defaults=0 gpu=1 metal=1 fbwidth=1320 fbheight=2868 fbpitch=460 fb_dcs=0
   fb_flip=0 fb_ca_hz=60 fb_hz=60 fb_beat=0 fb_threads=2 usertrap=1 applog=1`
  （loader 另加 `debug=0x8 hv_wdt_pet=1 ufs_shared_pa=...` 与未写 `autounlock=` 时的 `autounlock=1`）。
  `fb_ca_hz=60` 发布 `IOMFBDisplayRefresh`，backboardd 不再报找不到该键。
- 初版内核产物（含 A660）：21,650,808 B，sha256
  `5d7ab2f3e6b19bfc8c68b658637b37ad24de0ecaa1b12b8cee4892d036f9138e`；当前含 buttons/cpufreq
  的最新内核 `kernel-mars-a660.bin` 见 §12；旧基线为 `kernel-mars-base.bin`（`79ee0942...`）。

## 10. SpringBoard 主屏上屏：iPhone 17,2 缓存地址适配（激活状态钩子）

- 现象：A660/Metal 正常、SpringBoard 场景有效并解锁后，屏幕仍停在 boot logo/spinny；backboardd
  日志 `Not dismissing because overlay has been sustained by the system app`，SpringBoard
  `lock screen's layout element` 始终不存在，`SBCoverSheetPrimarySlidingViewController` 报
  `Unbalanced calls to begin/end appearance transitions`。lock screen 未呈现，boot overlay 不被撤下。
- 根因：`inject_sb26.c` 的 `SBLockdownManager _setupActivationState` 钩子沿用 K90（iPhone18,3 缓存）
  的硬编码地址 `0x22452fdc0 + slide`，在 mars 的 iPhone 17,2 23G90 缓存中该方法在
  `0x224533dc0 + slide`（字节与 encoding 一致）。校验 `match=0` 导致激活状态钩子未安装。
- 修复：`inject_sb26.c` 地址常量改为 `0x224533dc0UL`（仍保留 16 字节与 encoding 校验）。安装后日志
  `validate _setupActivationState ... match=1`、`build=23G90 activation_installed=1`、
  `activation call=1 previous=0 applied=2`；锁屏布局元素出现，`boot unlock done after 4 attempts`，
  `Dismissing boot logo (pid:29)`，BootUI 撤下 overlay；主屏图标/组件/Dock/状态栏在面板可见
  （截图 `mars-data/shot-ui1-now.png`、`shot-ui-stable.png`）。`inject_sb26.c` 另加
  `com.annibale.ui` Darwin 通知诊断（打印 locked、CoverSheet 窗口、20 个窗口、布局元素）。
- root26 镜像：`root26-ui1.apfs` / 更新后的 `root26-a660.apfs`（6,791,168 B，sha256
  `6b3e28c12d4dc8c1901258a5df70f787fd7bd8a07896eab2e0fdf3fce50c4595`），内含修订后的
  `libannibale-sb26.dylib`（arm64 降级后 cdhash `38e92115523ad5090d2c576d0778ac43053b4275`）、
  A660 固件、A660 AIR 库，以及带 `/annibale/bin/annsh &` 的 `rc.jobs`（复现可用
  `jobs/rc.jobs.diag` 与 `RC_JOBS=rc.jobs.diag`）。载荷 `payload-ui1.bin`（32,636,768 B，sha256
  `5cf51431af6fb931e95484b6419726ab1ff6009fa8c18a3b30c017761daa91b9`）。
- 注意：sb26 其他硬编码缓存地址仍按 iPhone18,3 写（`inject_sb26_rate.c` 的 QuartzCore 检查打印
  `restriction stores differ, not read`，仅影响 120 Hz 率限制诊断；`inject.c` 窗口服务器钩子按
  K90 结论默认不注入 backboardd）。iPhone 17,2 上启动较慢（System shell connected 到首个 SpringBoard
  commit 约 87 s），见后续排查。
- 尚未移植：触摸（FocalTech FTS）、DPU/DSI 直写（现为 CPU 缩放拷贝到 UEFI 帧缓冲）、WiFi
  (QCA6490)、ADSP/音频、电池/PMIC、按键、EPSS 调频、相机、振动、蓝牙等。主屏壁纸区域当前为黑色，
  `_SBWallpaperSecureWindow` 的 PBUIPosterWallpaperRemoteViewController 内容待查。

## 11. SM8350 PMIC 按键驱动（mars）

- 新增 `kernel/xnu/files/bsd/dev/annibale/annibale_buttons_mars.c`（591 行，改自 lemonade
  `redwood_buttons.c`）：SM8350 PMIC arbiter v5（`0xc440000/0xc40a000/0xe600000`），PMK8350 PON
  `pon_hlos@1300` 的 KPDPWR/RESIN（ppid 0x013）与 PM8350 GPIO6（slave 1, 0x8d00, ppid 0x18d），
  记录经 `annibale_touch_post()` 进入 `/dev/annibale-touch`。仅 `device_type="mars"` 且
  `buttons=1` 启动；K90 `annibale_buttons_init` 增加 `annibale_platform_is_annibale()` 守卫，
  由 `annibale_audio_init()` 调用 `annibale_buttons_mars_init()`。
- 真机日志：arbiter `0x50020000` 512 通道；channel 83 = PON（type 0x1/subtype 0x9），
  channel 117 = PM8350 GPIO6（type 0x10/subtype 0x11）；PON 状态 0x10（power/vol-down 松开），
  GPIO6 input/pull-up/enabled，high（vol-up 松开）；每 16 ms 轮询，每次 2 次 SPMI 读约 6 us，
  1256/7506 次读 0 失败。

## 12. SM8350 EPSS CPU 调频（mars）

- 新增 `annibale_cpufreq_mars.c`（699 行，改自 lemonade `redwood_cpufreq.c` 的 lemonade 分支；
  不改 RPMh/DDR 投票，退回 loader 时由 `annibale_cpufreq_mars_quiesce()` 可恢复原行）。
  接受 `device_type="mars"`，`annibale_input_init()` 在非 annibale 平台调用
  `annibale_cpufreq_mars_init()`（boot-arg `cpufreq=1` 写入，`cpufreq=2` 只读诊断）。
- 实测 EPSS（0x18591000 三组）：group0 silver firmware row 12 = 1,497,600 kHz（保持），
  group1 gold firmware row 0 = 710,400 kHz -> row 11 = 1,996,800 kHz，group2 prime firmware row 0 =
  844,800 kHz -> row 11 = 2,150,400 kHz，回读一致。开 cpufreq=1 后 System shell connected 到
  `boot unlock done` 约 49 s（未开约 87 s）；主屏截图 `mars-data/shot-cpu1.png` 正常。
- 当前最新内核 `kernel-mars-a660.bin`（`24a20e2775a0baf47ecaaf8220e25c1650faf2f7a72b83ac03884a34c5b60f35`，
  含 A660 + buttons + cpufreq），当前载荷 `userland-payload-a660.bin`
  （sha256 `0402a72cd3152066be687cec43d9410d8ad64992e203cd72b70152a5f6615610`，cmdline 加 `buttons=1 cpufreq=1`），
  root26 统一为 `root26-a660.apfs`（`6b3e28c12d4dc8c1901258a5df70f787fd7bd8a07896eab2e0fdf3fce50c4595`）。
- 遗留：启动仍慢（SpringBoard shell connected 后约 45 s 才激活/首帧，期间 lsd 以约 14 次/秒报
  `denied attempt to escape CPU monitor`）；壁纸仍黑（`_SBWallpaperSecureWindow` 图层 bg=000000ff，
  MercuryPosterExtension 未在日志出现）；触摸/显示 DPU/WiFi/音频/电池/相机等尚未移植。

## 13. CONFIG_KERNEL_TAGGING 与 A660 扩频 panic（2026-12-19）

- 现象：A660 扩到 11 OPP（`adreno_levels=11`，最高 840 MHz，speed bin 0）后偶发
  `panic: addr 0xfffffff47df87300 being freed to zone kalloc.type.var6.48, isn't aligned to zone element size @zalloc.c:1166`，
  伴随 `DBG grow port ... osize 32 nsize 48` / `DBG free port ... req 0xfffffff47df87310`。
- 根因：BCM2837（非 arm64e）配置开启 `options CONFIG_KERNEL_TAGGING`，kalloc 数组把 size class 编进
  指针低 5 位（`__kalloc_array_encode_zone` OR `z_array_size_class`，decode `ptr &= ~0x1f`）。zone .48
  元素 48 字节、对齐 16，元素地址 mod 48 = 32 时低 5 位可为 0x10，与 size-48 tag(0x10) 冲突，解码后
  指针前移 16 字节，写坏前一个元素并导致 free 对齐 panic。
- 修复：`xnu26/files/config/MASTER.arm64.bcm2837` 注释掉 `options CONFIG_KERNEL_TAGGING`。改后必须
  **全量 clean 重建**（`rm -rf BUILD/obj/DEVELOPMENT_ARM64_BCM2837`）；增量只重编 osfmk 会留下混合 ABI，
  UEFI 启动即在 `elr=a100a4e4` 异常。clean 后反汇编确认 kalloc 解密改用高位（`lsb #48 / sbfx #47`）。
- `notag120` 内核 840 MHz 稳定运行 131 s 无 panic；后续 `rows1` 提交。

## 14. mars DPU 硬件翻页与 QSEED3LITE 缩放

- `MiniFramebufferFlip.inc`：SM8350 DPU 8 pipe、VIG0/VIG1 0x4000/0x8000、DMA0/1 0x24000/0x28000、
  CTL0(0x16000)/INTF1 已适配；splash `0xea600000` 35 MiB 拆为 A/B 两个 16 MiB 槽
  （`FLIP_DPU_SCALE_SLOT_BYTES=0x1000000`），`flip.va[0]`/`[1]` 用 `ml_io_map_wcomb` 映射。
- `MiniFramebufferDpuScale.inc`：QSEED3LITE 位于 SSPP+0xa00，QSEED4 preload `0x02040204`，
  bilinear filter + alpha；缩放 1320x2868 -> 720+720x3200（split 659/661）上屏。
  修复上采样 `init_x0/init_y` 无符号下溢（改 int64）和比例校验（允许 dst 至 src 20 倍）。
- 截图经 loader `scanout_pa/width/height/stride/format` 返回 1320x2868 源图
  （stride 5376/5312，15,418,368 / 15,234,816 B），视觉与 `cpu3-shot.png` 验证正常。

## 15. gpu_coherent、行缓存 stride 修复与 120 Hz 优化（2026-12-19）

- `annibale_a660.c`：解析 `gpu_coherent=1`；`redwood_gpu_map` 在 coherent 时加 `PTE_CACHED`（SMMU
  MAIR0/PTE 已 cacheable，K90 `kAnnibaleMemory 0x7c` 契约要求），`gpu_cached` 路径生效。idle
  backboardd `tl: mt` refresh 4.2 ms -> µs，encode 4.8 ms -> ~0.3 ms，`rwa buffer textures` 消失。
- `annibale_cpufreq_mars.c`：新增 `cpufreq=3` 选择 SM8350 stock 顶行
  （1804.8 / 2419.2 / 2841.6 MHz，readback row 15/15/18）；`cpufreq=1` 仍为原 capped 1497.6/
  1996.8/2150.4。注意顶行功耗/发热高，测试需 `battery=1` 监控电量与温度。
- **关键行缓存 bug（已修）**：CA 两个 surface 的 bytesPerRow 交替 5376 与 5312。DPU 缩放路径此前
  `copy_stride = whole_surf ? stride : sw*4`，`dirtyBand` 的 geometry 含 `copyStride`，于是每帧
  `known=false/allDirty`，2868 行全部重拷、状态栏统计恒为 0 行变化（驱动每帧 2.9 ms）。修复：
  `flip_dpu_scale_prepare` 用固定 64 字节对齐槽 stride `((sw*4+63)&~63)`（1320 -> 5312），
  `flip_dpu_scale_prepare`/`dpu_scale_copy_rows` 按源 stride 逐行拷贝（源 stride==槽 stride 时整段
  memcpy），`copyDpuRows` 传入 `job->sw*4`。修复后：
  - idle 10 Hz 帧只画 163~177 源行，驱动耗时 2.9 ms -> 1.3 ms；
  - 桌面翻页每帧只画约 433/2868 源行，dirty ~1.0 ms + draw ~1.0 ms，C 中位 ~2.3-3.4 ms；
  - `fb_threads=3` + `cpufreq=3` + `fb_src_tl=1` 下 `t3-left.log` 实测稳定段
    hitch.py 116.4 fps（31/32 单拍，`first_latch` 108.7 ms；该轮 36 latches/422 ms）；
    若只算稳定跟手段已接近 120 Hz，剩余长帧主要来自 `P`：SpringBoard/iconservicesagent/WidgetRenderer
    GPU 突发提交（每次 1781~6059 words，0.2~1.5 ms）和 SpringBoard UI 生产停顿（40~70 ms），
    以及首帧响应延迟（冷态约 60~110 ms，热态 10~35 ms）。
  - 行缓存修复后 `MiniIOMobileFramebuffer: ... had no row changed` 统计恢复；`tl: src` 中 `band` 恒为
    2868 是现有 job.by1 赋值，不代表拷贝全屏。
- k90auto 适配子集已放入 `tools/marsauto/`（`ui-fps.py`、`hitch.py`、`frame-split.py`、`rsh.py`、
  `shotraw.py`、`summary.py`），桌面手势 y 原改 0.66（见 §16 修正为 K90 的 0.55 行间隙），截图尺寸 1320x2868
  stride 5376/5312；离线 `--analyze` 已在 `mars-data/marsauto-test` 验证输出格式。
- 重要内核产物（2026-12-19）：
  - `mars-data/kernel-mars-rows1.bin`（21,669,024 B，sha256 `e3f73732591c0148ca7a5eff89f8a15be595eefbb2f74797c16d5c507c4c3848`）：
    notag + flip/DPU + coherent + cpufreq=3 + 行缓存 stride 修复。
  - `userland-payload-rows1.bin`（`ceab21ed...`，cpufreq=1 fb_threads=2 fb_src_tl=1）、
    `rows1c3.bin`（`f2287a8b...`，cpufreq=3 fb_threads=2）、`rows1c3t3.bin`
    （`f15fdb39...`，cpufreq=3 fb_threads=3，当前性能最优配置）。
  - root 仍为 `root26-a660.apfs`（`6b3e28c1...`）；AIR 库 `91fa8515...`（含 0008/0009/0010 patch）。
- **设备状态**：2026-12-19 13:15 左右执行 `anntouch tap 0.5 0.66 wait 0.03 swipe ...` 后 USB 从主机消失；
  `fastboot devices` / `adb devices` 为空，Windows PnP 无手机设备，轮询数分钟未恢复；软件侧无法复位
  （见 USB 恢复经验文档）。待人工确认充电并长按电源冷启；下次上机先读电量（加 `battery=1`），
  电量 ≥20% 再继续。此前长时间 `cpufreq=3` 满载测试可能耗尽电池，后续评测控制时长。


## 16. AIR 渲染热路径去探针、UFS 原生驱动摸底与最终桌面基线（2026-12-19）

- **AIR 修复延续（air1/air2，已进 air3）**
  - `fd6_texture.h/.cc`：sampler state/view 增加反向引用链表（`fd6_state_ref`），删除/失效时
    从 `tex_cache` O(1) 摘除，替代全表扫描（此前 132 ms 主线程停顿）；归档
    `userland/tools/mesa/fd6-tex-cache-reverse.patch`。
  - `air_metal_texture.inc` `rwa_buffer_set_mirror()`：`-[AnnibaleMetalBuffer dealloc]` 传入
    NULL 且镜像原为 NULL 时无锁早退，不再抢全局 `rwa_lock`（27~30 ms 停顿消失）。
  - 未采用 shader-buffer 指针/offset 缓存（BO 重分配同指针会脏描述符，已回退）。

- **AIR3（热路径探针与每帧格式化清理）**
  - `air_metal_bind.inc`：新增 `draw_perf_timed`/`draw_timing_enabled()`；`FD_PERF_DRAW` 未置位时
    `bind_phase_done()` 直接返回；未绑定常量缓冲提示的每次 `snprintf/strcmp` 改为
    `(name 指针, index)` 16 项静态缓存。
  - `air_metal_render_draw.inc`：`draw_phase_done()` 在未开 `FD_PERF_DRAW` 时直接返回
    （此前每 256 draw 执行 `dlsym(RTLD_DEFAULT, "fd_perf_batch_cuts")` + printf/fflush，
    设备栈命中 dyld 内部 29~31 ms）；`attachment_shape_fits()` 颜色附件名只在报错分支格式化，
    去掉每 draw 的 `snprintf("colour attachment %u")`。
  - `air_metal_state.inc`：`state_count_draw()` 同样受 `draw_timing_enabled()` 门控。
  - 设备验证：修复后 `tl: t` 栈中 dyld/dlsym 与每帧 snprintf 停顿消失；仍余少量
    `rwa_buffer_destroy -> fd_resource_destroy -> fd_bc_invalidate_resource` 等待 Mesa 批缓存
    锁（52 ms）和 `rwa_render_draw` 等全局 `rwa_lock`（104 ms，同进程另一 AIR 线程持锁）。
  - AIR3 库 `13,677,168 B`，sha256 `361862bb43402cd438aedc8fdb61dd5911540ef58aa7f4baa0ab3e3b792d532d`，
    LC_UUID `650822ee-7ef5-3de3-8d7d-322ef66cece7`；root 镜像
    `root26-a660-air3.apfs`（`6,795,264 B`，sha256 `4a137d7890164a4ad77ce3b496f23a61781fb71006d0d565f2e6af7f5f1aab72`）。
    新 UUID 首次启动 nircache 冷，需预热轮。

- **mars `ufs_native=1` 摸底（不可启用，已回退内核改动）**
  - `ufs_native=2` 只读探测通过：`controller at 1d84000: CAP 1587031f (32 slots, 64-bit yes),
    VER 00000300, HCDDID 01000000, HCPMID 00010217`；`HCE 1/HCS 10f/IS 400`；UEFI 传输列表
    `a6b7f000` 与 loader 记录一致；UEFI slot 0 为合法 READ(10)（CDB `28 00 00 01 40 ...`）。
  - `ufs_native=3` dry-run：内核列表切入/切出各 2 次成功，loader 回读 UEFI 列表 `a6b7f000`
    正常；但 dry-run 留在内核列表时 loader mailbox 读被拒，启动失败并干净返回 loader。
  - `ufs_native=1`（只读检查/启动）：进入原生读命令后 UFS 控制器无完成，设备数秒内从 USB
    消失并自动重启到 Android（loader USB 端点也一度超时，约 1 分钟后恢复 Android，电量 39%、
    温度 34~37 °C，Android `sys.boot_completed=1` 正常）；无 `/private/var/db/panic.log`，
    非内核 panic，判断为 UFS 控制器/加载握手不兼容导致挂死+看门狗复位。mars 保持
    `ufs_native=0`（loader mailbox 路径）。
  - 该批新增的 UFS 原生/统计/分块内核代码已全部回退；最终 clean 内核与
    `kernel-mars-rows1.bin` 完全一致（sha256 `e3f73732591c0148ca7a5eff89f8a15be595eefbb2f74797c16d5c507c4c3848`）。

- **UFS mailbox 锁统计与 256 KB 分块（诊断后回退）**
  - 临时统计（diag2）：一次桌面手势轮 `ufs_requests +6964`、`ufs_bytes +90 MB`、
    `ufs_wait_us +7.74 s`（聚合多线程等待 core0）、`ufs_lock_hold_us +8.35 s`、
    `ufs_lock_wait_us +190 ms`、最长持锁 `31.2 ms`。`ufs_chunk_kb=256` 后最长持锁仍 ~35 ms，
    且请求变多、FPS 由 75.0 降至 67.8（left 63→51），已弃用并回退。
  - `kern.apfs_stats`（root 卷）：`apfs_lock_shared` 最长等待 345 µs；SpringBoard pagein
    5798 次/672 MB/3.73 s、backboardd 1233 次/1.24 s；APFS 主锁不是主要停顿源。说明大段
    IconServices `open/mmap` 停顿更多是内核路径/调度等待而非 APFS 锁竞争。

- **marsauto 坐标修正与最终实测**
  - 核对 `shot-air1-home.png`：y=0.66 落在第四行图标（标签区）触发回退前的 icon 高亮
    backboardd 小帧；K90 基线用 `y=0.55` 为图标行间隙。`tools/marsauto/ui-fps.py` 已改回
    `0.55`（desktop/init_right/applib setup），与 K90 口径一致；此时左滑首帧中位 16~78 ms、
    右滑 11~16 ms，与 K90 左右不对称现象一致。
  - 最终 clean 载荷 `userland-payload-air3-final.bin`（`32,659,232 B`，sha256
    `c08315d306f667def964cf156115158b8bd7723dcddb0f1c2a86883086ea5f6f`）：`kernel-mars-rows1.bin`
    + `root26-a660-air3.apfs` + `flashboot.apfs`，cmdline 同 §15 基线但 `fb_src_tl=0`
    （与 K90 发布口径一致；时序诊断时可传 `fb_src_tl=1`）。
  - 2026-12-19 19:58 真机（iOS 运行态，SpringBoard PID 29 不变，0 次 `submissions closed`）：
    - 预热轮 all 73.6 fps（left 61.5 / right 83.3，单拍 76.2%，max 141.67 ms，松手 116.4，
      跟手+松手 106.7）。
    - run1 all 75.3 fps（left 68.6 / right 81.2，单拍 76.2%，p50/p95/max 8.33/33.33/83.33 ms，
      首帧 p50 15.69 ms，松手 111.4，跟手+松手 94.7，3+ 拍归因 P 13 / none 6 / P+G 3）。
    - run2 all 71.6 fps（left 65.1 / right 77.5，单拍 71.2%，p95 33.33 ms，松手 115.7）。
    - AIR3 `fb_src_tl=1` 预热后一次实测 82.3 fps（单拍 76.5%，p95 33.33 ms，max 50 ms，
      松手 109.1，跟手+松手 97.8）；AIR2 clean y=0.55 历史 80.1~80.6 fps。
  - 归因：GPU 稳态 G p50 ~5 ms、C ~2 ms 均在一拍内，显示链路已 120 Hz；长帧主因 SpringBoard
    主线程生产停顿：IconServices `open/mmap`（42~104 ms，多次 `SBHIconServicesImageForDescriptor`）、
    SpringBoardHome/UIKit/QuartzCore/SwiftUI/Sleep 框架 CPU、少数 AIR 锁等待（rwa_lock 104 ms、
    fd_bc 锁 52 ms）。K90（8 Elite 单核 ~1.1 GHz 更高 + A830）同口径 109.5 fps，mars/80~85 ≈
    单核速度比 0.73；手势 120 Hz 的剩余缺口是主线程 CPU 生产而非显示/GPU 管线。
