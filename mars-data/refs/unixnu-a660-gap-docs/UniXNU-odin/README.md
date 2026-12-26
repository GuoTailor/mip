# UniXNU-odin

小米 MIX 4（`odin`，SM8350-AC / 骁龙 888+）的 UniXNU 设备仓库，首个系统目标 `ipados-17.7.11-21H461`（arm64e）。

| 文档 | 内容 |
| --- | --- |
| [docs/bringup-zh.md](docs/bringup-zh.md) | 实机准备、无人值守采集、首启与回滚 |
| [FACTS.md](FACTS.md) | 硬件事实、引用来源、推导与仍未取回的输入 |
| [porting.toml](porting.toml) | 13 个结构化移植领域与证据 |
| [board.toml](board.toml) | 板级身份、组件、内核与 ADT 配置 |

## 开机链路

| # | 阶段 | 产物 | 状态 | 位置 |
| --- | --- | --- | --- | --- |
| 0 | 设备输入 | `facts/`、userdata 几何、DRAM、根卷 UUID | 已齐（2026-11-05 实测） | [scripts/collect-device-inputs.sh](scripts/collect-device-inputs.sh) |
| 1 | 共享 SoC 支持 | `UniXNU-sm8350-common@7fffe97` | 完成（v0.3.1：八核按本机 DT 分成 4×A55 / 3×A78 / 1×X1） | [feeds.toml](feeds.toml) |
| 2 | 板级仓库与 ADT | `board.toml`、`dts/odin.dts` | 完成（`example = false`，构建锁已解除） | [board.toml](board.toml) |
| 3 | 依赖解析 | `unixnu.lock` 9 个固定源 | 完成 | [unixnu.lock](unixnu.lock) |
| 4 | 固件 | `SILICIUM_UEFI.fd` 2 MiB（sha256 `59d21101…`，只是这一份产物的标识：整树重编会重链 160 个模块，字节不可复现） | 已编译，预检八条全绿（第一条 `sync-odin-uefi.py` 把 overlay 差异装进检出，不再靠手动 `cp`），`[firmware] patches` 也真正生效（GIC 未注册 handler 的电平中断会被 mask）。文档要求的六模块确认逐字节在 `FVMAIN.Fv` 里（`UniXNURamDiskDxe`/`DarwinBoot` 之前只在 `APRIORI.inc`，等于没进 FD；FV 内容清单是 `DXE.inc`）；SEC 的 x0→GUID HOB 由 `Resources/Patches/Sec-EntryArg.patch` 补上，`Sec.map` 与 FD 偏移 `0xcb78` 都对上；trace 驱动新增 `fdt handoff:` / `memory map:` 两行，第一跑就能自己回答「payload 那块内存还在不在」 | [uefi-odin](https://github.com/qine233/uefi-odin) |
| 5 | 内核 | `kernel.macho` 51,937,280 B（sha256 `14d587cd…`） | 源码构建 + prelink 都跑过（`logs/kernel-bootstrap.log` 40 MB、`tree/build/xnu/ios-obj/` 528 MB、123 个 compile record），但 prelink 报告「可执行字节没变」——`[kernel] archives` 是空的，没选任何驱动归档，不是编不出来 | [configs/odin_defconfig](configs/odin_defconfig) |
| 6 | 根文件系统 | `userdata-root.img` | 未构建：需要 `--unique-chip-id` 与实机分区写入 | [docs/bringup-zh.md](docs/bringup-zh.md) |
| 7 | 首启 | `boot.img` 85,536,768 B（80 MiB payload + 定时 reset），FD-only 1,650,688 B | 停止点已定位并修掉：镜像里的 DTB 先缺 `qcom,msm-id`（ABL 报 `No match found for Soc Dtb type`），补上后缺 `/__symbols__`（报 `ufdt apply overlay failed`）。换成厂商基座 SoC 树（476052 B）后 ABL 走到 `Start EBS`，**固件第一次真正被交接执行**；带 payload 的那次启动既不回 fastboot 也不出现在 USB 上，只能靠长按电源键恢复，所以内核探针改用 `entry_probe_reset_delay = 6`（panic screen 与 reset 的洞在同一份填充区里放不下）。两个镜像已按带 HOB 的新 FD 重打，等设备回来 `fastboot boot` | 08:25 对 v10 payload 做了一次 `fastboot boot`（`Sending OKAY 1.939s`/`Booting OKAY 0.169s`，任何分区都没写），08:26:30 **设备自己回到 recovery**——04:20 那次要靠长按电源键，带 `--reset-delay 6` 的内核副本确实会自己收尾；但 adb 只在线约 90 秒，挂载命令到达时 USB 已掉，所以这份 FD 写的 `UNIXNU.TXT` 还是没读到。08:20 从 recovery 只读挂载拉回的五个 `UefiLog*.txt` 属于更早的镜像（没有仪器、也没有 `DarwinBoot`）：都到 `Start EBS`、都没有 `ReadyToBoot`，所以当时的停止点在 DXE 内部。读日志不再需要往 `boot_a` 刷 recovery：原厂 recovery 的 adbd 就是 uid=0，`read-boot-trace.py pull` 走的就是这条路 | | [docs/bringup-zh.md](docs/bringup-zh.md) |

## 子系统进度

状态口径：`源码` 已写、`主机` 主机测试通过、`设备` 实机验证通过。

| 子系统 | 实现 | 主机 | 设备 | 主要缺口 |
| --- | --- | --- | --- | --- |
| UFS 传输层 | `OdinUfsTransport.c` | 通过 | 未验证 | 实机 UTRD/门铃时序 |
| UFS SMMU 接管 | `OdinUfsSmmu.c`（模型）+ `package/ufs/SmmuTakeover.h`（内核侧，流 ID 已由 `0x60` 改成 odin 的 `0xE0`） | 通过 | 未验证 | 接管序列要在本机 SMMU 上跑一次才算（TCU/CB 归属与 sCR0 现状都还是 sheng 的读数） |
| UFS 内核组件 | `package/ufs/`（`ShengUfs@99d8bcd3` 换 odin 常量：`GccUfs.h` 重写 + `NativeUfs.cpp` 22 行，其余逐字节相同），以 catalog 身份 `ShengUfs` 选中、`feeds.toml` 把源码钉在本仓、`[kernel] archives` 给了位置 | 构建通过（catalog 配方 `build-arm-driver.py ShengUfs` 产出链接槽里的 `libShengUfs.a`；板级 `scripts/build-odin-ufs.py` 仍做 `-Werror` + `arm64-apple-ios17.0` 对象审计并把 `0xE0`/AXI `0x77010`/AHB `0x77018` 等值从产物读回来；不是行为级主机测试） | 未验证 | 没链接：`CONFIG_XNU_NATIVE_UFS` 未设，而且实测过它一开 `ld` 就缺六个 `vr_*`/`verified_root_*` 和一个 `boot_progress_poll`（见「缺口」表）；`org.blu-sharky.NativeUfs` 这个 bundle 身份按 migration.md 是必须保留的，不是待查项 |
| GCC 时钟 | `OdinClocks.c` | 通过 | 未验证 | 分支族已确认，缺上机读数 |
| owner Data 侧 | catalog 组件 `RamBlock`（`NativeRamBlock`，树里另有 legacy_name 别名目录，`[kernel] archives` 里有位置）：它就是 Data store 的调用者，定大小与打开都由它做 | 构建通过（`build-arm-driver.py RamBlock` → `build/ram-block/libRamBlock.a` 301472 字节，`-Werror` + 对象审计；它与 odin 存储归档之间六个 `native_ufs_store_*` 符号逐一核对，差集为空） | 未验证 | 未链接：`CONFIG_XNU_NATIVE_RAM_BLOCK`/`CONFIG_XNU_OWNER_DATA_MOUNT` 未设、`--data-ramdisk` seed 未供；它的弱导入若缺失不会让链接失败，只会让 store 静默不开（注意这与存储归档相反：`libShengUfs.a` 的六个 `vr_*` 是强导入，flag 一开就拒链） |
| 电源轨 | `OdinPowerBoard.c` | 通过 | 未验证 | PMIC 写入路径（RPMh/SPMI）未实现 |
| 面板上下电 | `OdinPowerBoard.c` | 通过 | 未验证 | k8 供电序列已转录 |
| DSI 背光 | `OdinDisplayBacklight.c` | 通过 | 未验证 | DCS 写通道在固件侧 |
| 触摸 SPI 总线 | `OdinTouchBus.c` | 通过 | 未验证 | GENI SE11 实机握手 |
| FocalTech 协议 | `FtsProtocol.c` | 通过 | 未验证 | 实际 IC 型号与 `.ftb` 固件 |
| 触摸管线/上报 | `OdinTouchPipeline.c`、`OdinTouchReport.c` | 通过 | 未验证 | 屏幕方向需实测 |
| GPU PM4 构造 | `OdinGpuPm4.c` | 通过 | 未验证 | 真实 ringbuffer 提交 |
| GPU 电源与时钟 | `OdinGpuPowerBoard.c` | 通过 | 未验证 | GDSC 切换后实测读数 |
| GPU 绑定差异 | `OdinGpuBinding.c` | 通过 | 不适用（纯主机对照） | catalog 的 `Adreno740` 在 odin 上谁都不绑：它的两处探测是 compatible 子串匹配（要 `qcom,adreno`／`qcom,adreno-gmu`），本机 a6xx 节点写的是 `qcom,kgsl-3d0`／`qcom,gpu-gmu`；反过来 `qcom,adreno` 会命中 `qcom,adreno-smmu`，而那个节点正好带驱动要求的 2 个窗口，0x840 读进去不报错。窗口形状也不同：a7xx GMU 节点 3 个窗口（含 rscc 0x3d50000、pdc 0xb280000），本机 2 个（rscc 在 GPU 节点窗口 2＝0x3de0000，pdc 0xb290000）。路线是本板自己的 a6xx 组件，不是改 catalog 驱动的探测串 |
| GPU GMU 启动 | 未开始 | — | — | 任务 13：`a6xx_gmu.c` 序列，前置是 ZAP/logos/OOBP 厂商固件（不在仓库里）与首次只读上电实测 |
| 固件 ACPI | `uefi-odin/ACPI` | 已编入 FD | 未验证 | 表本体已在 `FVMAIN.Fv` 中逐字节命中；`_STA`/中断实机待测 |
| 网络 | 未开始 | — | — | QCA6490 走 PCIe0；组件不存在 |
| 音频 | 未开始 | — | — | 不在首启里程碑 |
| CPU / SMP | 8 核补丁 + 本机簇身份与容量 | 干跑通过 | 未验证 | 实机接入次核 |

## 设备实测

2026-11-05 与 11-06，本机 11b5d7c3；正式版 shell 被 SELinux 拦截，改用一次性 `fastboot boot` recovery 只读采集，不写任何分区。

| 项 | 实测值 | 用途 |
| --- | --- | --- |
| 机型 / ROM | 2106118C，`missi:17/CP2A.260605.016`，user，bootloader 已解锁 | 身份 |
| eUFS | Samsung KLUEG8UHDC-B0E1 rev 0200，逻辑块 4096 B | 存储 |
| userdata | sda33，4K LBA 2967552..61844474（58876923 块） | `board.toml [userdata]` |
| boot_a | sde12，192 MiB，sha256 `e0c67f73…` | 回滚备份 |
| DRAM | 8 GB SKU；厂商 UEFI 自报 `Total Installed RAM : 8192 MB (0x200000000)`、`Available 8087 MB`＝`0x80000000+0x39700000` 与 `0xC0000000+0x1C0000000`；DT 7.897 GiB，MemTotal 7378824 kB | ADT 单段 8 GiB；内存图注释里「没量过的真实容量」已闭合 |
| framebuffer | 厂商 `DisplayDxe: pFrameBufferBase = 0xEA600000`、`uFrameBufferSize = 10368000`（1080×2400×4） | 印证 `MemoryMapLib` 的 `Display Reserved` 行与面板几何 |
| 面板 | `qcom,mdss_dsi_k8_42_02_0a_dsc_cmd`、`mi,panel-id <0x4b38 0x420200>`；固件侧型号 `MDPPLATFORM_PANEL_K8_CSOT_NT37701_FHD_PLUS_DSC_CMD`、`oled_panel_id=K8_0A` | 面板 XML 与 DSC；驱动 IC = Novatek NT37701（CSOT 面板） |
| SoC 版本 | `qcom,msm-id = <415 131073 456 131073 501 131073>`＝本机 DT 与 `vendor_boot` 基座树一致 | `dts/odin.dts`、V2.1 硅片 |
| xbl_a | 8 MiB，sha256 `14ef0bd6…`，内含 2564096 B 的 EDK II 卷（偏移 0x93000） | `Binaries/odin` 来源 |
| boot 头 | `header_version = 3`（偏移 40 的 u32），kernel/tags/page 字段在 v3 移到 vendor_boot | `board.toml [bootimg]` |
| 根卷 UUID | 04769D26-2CA0-4825-B443-E2E5F88300F2（IPSW System 卷） | `board.toml [payload.adt]` |
| CPU 簇 | 4×Cortex-A55 `0x400`/域 0、3×Cortex-A78 `0x79a`/域 1、1×Cortex-X1 `0x800`/域 2 | `sm8350.dtsi` 核身份与 `capacity-dmips-mhz` |
| 一次性启动实测 | 85,020,672 B 给出 `Booting OKAY`；202,461,184 B 死在 `Booting`（`usb_read failed`）；`max-download-size` 是 805306368 B，所以不是下载缓冲上限这条被排除了。注意失败发生在**一次性启动**上，一次性启动不写分区，所以「装不进分区」只解释刷写、不解释这次失败：能证实的边界只有「约 85 MB 接受、约 202 MB 不接受」 | `[payload] size_mib = 80`（`boot_a` 是 201,326,592 B，192 MiB 的卷本来就放不下；现在的 payload 85,536,768 B 比上面那个已接受值大 516,096 B，死了先降 `size_mib`） |
| 活动槽位 | `slot-count: 2`；`current-slot` 在一次失败启动链里从 `b` 变成 `a`（ABL 自动切槽），而 `facts/` 里的镜像全是 `_a` 的 dump | 本仓库的 dump 能原样回滚槽位 a |
| A/B 启动计数 | `slot-retry-count:a` 6、`:b` 5，两槽 `slot-successful` 都是 no | 计数耗尽就把手机打回 fastboot；原厂 `boot_a` 刷回 + `set_active a` 即恢复 |
| root 采集通道 | 一次性 `fastboot boot` TWRP 会被这套 ROM 拒（`Load Error`），但把 TWRP 写进 `boot_a` 再 `fastboot reboot` 就进得去 recovery 拿 root；原厂 ROM 本身没有 `su` | 采集 root：`fastboot flash boot_a twrp.img` → `reboot` → 完事再 `fastboot flash boot_a facts/boot_a.img` |
| 固件观测通道 | `logfs`（sde13）是 FAT 卷，放着厂商 UEFI 自己的日志 `UefiLog0..4.txt`，每个启动一个文件、64 KiB、滚动保留约 5 次启动，重启不丢 | 面板看不到、串口在内测点的情况下，这是唯一能读回「交接走到哪一步」的仪器；见 [FACTS.md](FACTS.md) |
| 采集方法 | `fastboot boot twrp-3.7.0_11-0-odinx.img` 后 root adb 读取；UUID 用 `diskutil apfs list` | [FACTS.md](FACTS.md) |

## 主机测试

```sh
sh package/run-tests.sh
```

| 套件 | 固定的事实 |
| --- | --- |
| `board-facts` | UFS/ICE/HWKM/PHY 地址、lane、流 ID、IRQ、布局与门控 |
| `touch-bus` | GENI SE11 的 FIFO/DMA 计数与引脚控制 |
| `fts-protocol` | 逐字节命令帧、ready 事件整字节比较、错误传播 |
| `clocks` | GCC 分支族与 GPU 源时钟投票位 |
| `reservations` | 保留区表与 splash 区间 |
| `touch-report` | 报文到面板坐标，10 指上限与掌压过滤 |
| `touch-pipeline` | 上电顺序、`A0` 扫描模式、批量事件与重初始化 |
| `display-bl` | 0x51 两字节序、反相 DBV、首帧延迟、范围检查 |
| `gpu-pm4` | type-3/4/7 编码、保护模式配对、ME_INIT 长度 |
| `gpu-binding` | a6xx 与 a7xx 的 GPU/GMU 设备树绑定对照：本机七个 GPU 窗口与两个 GMU 窗口的名字和大小、catalog 驱动两处子串探测都拒绝本板节点、`qcom,adreno` 子串会接受 GPU SMMU 的 compatible 块而逐元素匹配拒绝、两代 GMU 的 rscc 归属／pdc 基址／块大小不一致 |
| `power-board` | 8 条电源轨、父轨约束、面板 k8 序列 |
| `gpu-power` | 分阶段上电、投票位、GDSC 状态判定 |
| `ufs-transport` | UTRD 字段、响应头、adopt 顺序、失败隔离，以及 `ut_place()` 按驱动自己的规则算出的 Data/日志窗口（本机 LBA 60533755/61836283/61770747 与三句拒绝理由） |
| `ufs-smmu` | SMR/S2CR/CBAR 规划、接管复位、拒绝路径 |
| `ufs-gcc` | `package/OdinUfsGcc.h` 的 SM8550→SM8350 时钟分支替换表：两处 enable 偏移跨代撞车（`0x77018`、`0x770cc`）、`0x77024` 在 SM8350 上是 RCG 而不是 enable、`phy_aux` 与 mem-phy GDSC 明确「没取到」而不是猜 |
| `boot-trace` | `scripts/read-boot-trace.py` 的读回判定：ABL 消息顺序、`fdt handoff` 三种失败、缺 HOB 归因到预检第 7 条、`map=FREE-MEMORY` 的告警 |
| `odin-ufs-build`（按需，不在 `run-tests.sh` 里） | `UNIXNU_TREE=<assembled tree> python3.13 scripts/build-odin-ufs.py --clean`：产物是 odin 的归档，且脚本自己把值读回来（`nm` 要看到 `__ZN9NativeUfs10gMetaClassE`/`adoptAndRead`，`-dM -E` 要报 `NATIVE_UFS_STREAM 0xE0u`、AXI `0x77010u`、AHB `0x77018u`、两个「没取到」为 `0u`），所以留着 SM8550 常量的驱动不可能骗过这一步 | 513400 字节 `libOdinUfs.a` |
| `uefi-sync` | `scripts/sync-odin-uefi.py --self-test`：临时造一对 overlay/检出树，断言清单来自 overlay 的 Git 索引、`ACPI/Platforms`→`Silicium-ACPI/Platforms` 映射、`README.md`/`.gitignore` 不被装、漂移逐字节检出、装第二次是空操作、`$UNIXNU_UEFI` 指错就拒收 |

## 闸门

| 闸门 | 当前值 | 解除条件 | 位置 |
| --- | --- | --- | --- |
| `example` | `false`（2026-11-06 解除：内存图、userdata 几何、根卷 UUID、DSDT 都取自本机 11b5d7c3，已无占位值） | 若再引入未实测输入，重新置 `true` | `board.toml [board]` |
| `unique_chip_id` | `required` | 每次构建用 `--unique-chip-id` 传入，不入库 | `board.toml [payload.adt]` |
| `root_match_volume_uuid` | 已设（04769D26…） | 已满足：IPSW 的 System 卷 | `board.toml [payload.adt]` |
| `boot-manifest-hash` | 已设（开发期 SHA-384） | 生产切到 `CONFIG_XNU_OWNER_BOOT_MANIFEST` | `board.toml [adt.chosen.bytes]` |
| `CONFIG_XNU_NATIVE_UFS` | 未设 | 之前记的「本机做不到」已在 2026-11-06 08:00 撤回（那棵树有 528 MB 产物、123 个 `.cpo.json`，三个板级归档 `libArmCpu.a`/`libArmDTPlatform.a`/`libSoftwareAES.a` 都是 `-Werror build and arm64-apple-ios17.0 object audit passed`）。SM8550 常量替换也已完成：`package/ufs/` 是 odin 的分支，值另在 `package/OdinUfs*.{c,h}` 钉过并做过主机测试。09:20 起它还是**以 catalog 身份选中的组件**（`feeds.toml` 把 `ShengUfs` 源码钉在本仓，`[kernel] archives` 里给了它位置，归档由 catalog 配方产出成内核链接要读的那个 `build/sheng-ufs/libShengUfs.a`，513480 B）。09:55 把 flag 真的打开跑了一遍内核构建（实验已回退），「启用只剩几处编辑」这句撤回：启用是一条链。`-force_load` 之后 `ld` 拒了六个强符号 `_verified_root_*`/`_vr_*`（提供者 `libVerifiedRootProbe.a`，它的构建脚本要 `build/verified-root-systemos/verification.json`，即所选根卷的 verified-root policy bundle）和一个弱符号 `_boot_progress_poll`（本工作区没有提供者，兄弟板把它记成本仓文件 `package/BootProgress.c` + `scripts/build-boot-progress.py`；这个链接连弱符号也拒）。资质那条理由不变：请求列表一停住就 `panic()`、在这台机器上从没跑过的驱动，读回已知块之前不进机主日常手机的镜像；而 `XNU_NATIVE_UFS`/`XNU_NATIVE_RAM_BLOCK`/`XNU_NATIVE_VIRTIO_BLOCK` 每一个 `-force_load` 都由 flag 把关（`build-xnu-4k-baseline.sh:638-643,688-693,719-746`），所以「选中并列出归档」只改构建产物、不改内核字节 | `configs/odin_defconfig` |
| `CONFIG_XNU_NATIVE_ADRENO` | 未设 | 归档这条路本身是通的（`Adreno740` 的 `os_abi` 就写着 `ipados-17.7.11-21H461`，链接槽由 `build-xnu-4k-baseline.sh` 定为 `build/adreno740/libAdreno740.a`）。2026-11-06 逐文件盘点之后，缺的不再是「A660 与 A740 有差异」这种说法：那个驱动的 compatible 探测是 a7xx 的子串、GMU 适配器要 3 个窗口的 a7xx 形状，而它的冷启动依赖 `Sm8550Platform` 的 `ShengGmu.h`（本工作区根本没有这个 kit），所以要的是本板自己的 a6xx 组件，不是改 catalog 驱动的名字。寄存器与时钟事实已在 `package/OdinGpuPowerBoard.h`、`package/OdinGpuBinding.h` 钉住 | `configs/odin_defconfig` |
| `[userdata]` 几何 | 已填（2967552..61844474） | 2026-11-05 实测，重分区后需重测 | `board.toml` |

运行期门控（任一不满足即拒绝，不会带病继续）：

| 门控 | 作用 |
| --- | --- |
| `ub_transport_ready()` | UFS 控制器时钟分支允许传输 |
| `ub_geometry_ready()` | UFS 几何已由板级常量填充 |
| `ub_windows_open()` | SMMU 窗口可用 |
| `opb_enable()` | 子轨必须等待 `pm8350_s12` 父轨 |
| `otp_start()` | 控制器未完成 bring-up 时拒绝扫描 |
| `ogp_branch_on()` | GPU 上电按 AHB→CX→GX→GPU→SMMU 顺序 |

## 缺口

| 缺口 | 只来自设备的原因 | 获取方式 |
| --- | --- | --- |
| 根文件系统与 `userdata` 写入 | 要 `--unique-chip-id`（平台种子，不入库），且 `[userdata]` 是绝对 LBA，写下去就改掉本机分区 | 见 [docs/bringup-zh.md](docs/bringup-zh.md) 的写入与回滚一节，先确认备份 |
| `.ftb` 刷写后的回读 | 固件文件已取到（`facts/st_fts_k8.ftb`），但写入需要真机 flash | 首次刷写运行时观察 |
| 固件到 XNU 的那一段还没接上机 | 文档「Required integration」要求的六个模块里，本 FD 原先只有 DiskIo 与 Fat 两个；补上之后复查又发现 `UniXNURamDiskDxe`/`DarwinBoot` 只在 `APRIORI.inc` 里，而 FV 的内容清单是 `DXE.inc`，GenFds 对只在 APRIORI 出现的模块一声不响地丢掉——编译过 ≠ 打进去。第二处缺口在共享树：upstream Mu-Silicium 的 SEC 根本不保存 x0（`grep -rni EntryArg` 在 `Silicon/Silicium`、`Common/Mu`、`Common/Mu_OEM_Sample` 全空），所以 `UniXNURamDiskDxe` 只会打印 `no entry argument HOB` | 六件现在逐字节在 `FVMAIN.Fv`（按 `FILE_GUID` 与 `UNIXNURAMDISK`/`DarwinBoot` 字符串各命中数核对），SEC 的 x0→GUID HOB 由 `apply-odin-sec-patch.py` 打上，FD 偏移 `0xcb78` 即那 16 字节；FD 仍 0x200000，两个镜像已重打待 `fastboot boot`，读 `UNIXNU.TXT` 与 `DARWINBOOT: command line:` |
| v10 之后的一次真机读回还没拿到 | 08:21 进 fastboot、08:25 `fastboot boot` v10 payload（`Sending OKAY 1.939s`/`Booting OKAY 0.169s`，没写任何分区），08:26:30 **自己回到 recovery**（04:20 那次要靠长按电源键，这次带 `--reset-delay 6` 的内核副本按设计收尾了）；但它只在 adb 上待了约 90 秒，挂载命令到达时 USB 已经掉了，所以 v10 固件那份 `UNIXNU.TXT` 还没读到；08:20 从 recovery 拉回的五个 `UefiLog*.txt` 是更早镜像的，`Start EBS` 到底、没有 `ReadyToBoot`，说明当时的停止点在 DXE 里 | 设备再出现时第一件事是 `read-boot-trace.py pull`（已按实测改成只读挂载 + 用原厂 recovery 的 root），再看要不要用 FD-only 那次启动把「DXE 停住」和「payload 卷没挂上」分开 |
| 根挂载还差链接链，不缺构建 | odin 的存储驱动按文档的方式被选中：`ShengUfs` 进了 `[components] include`（共九项），`feeds.toml` 把它的源码指到本仓 `package/ufs`，于是树里的 `drivers/ShengUfs` 就是指向本仓的符号链接，`unixnu status` 报 `origin: local (feeds)`、revision 是本仓自己的 commit。`[kernel] archives` 现在写了：`archive_plan()` 看合并后的板级表，而 `profiles/arch/arm64/profile.toml` 自带八条显式条目、TOML 数组是替换不是追加，所以任何选中的 kernel-stage 组件都要有位置——本板那次停下报的是 `[kernel] archives needs component entries for: RamBlock, ShengUfs, VirtioMmioBlock`（早先记的「不写 = 隐含编所有选中组件」是错的，`libArmCpu.a` 那三个归档是被继承的条目点名才编出来的）。归档由 catalog 配方产出内核链接要读的那个 `build/sheng-ufs/libShengUfs.a`（513480 字节，`-Werror` + 对象审计，54 个 `NativeUfs` 符号）；板级 `build-odin-ufs.py` 不再往槽里拷，只把板级值读回来。Data 与日志的位置也不是配置项：驱动自己按 GPT 算（`first = last + 1 - reserve - blocks`，reserve 默认 1024 MiB、1 MiB＝256 个 4 KiB 块），本机几何下 4 GiB 的 Data 落在 LBA 60533755、日志区 61836283（末尾 32 MiB）、日志写窗口 61770747（连下面 256 MiB 导出区共 73728 块），这套数已进 `ut_place()` 的主机断言。**镜像一字未变**：`CONFIG_XNU_NATIVE_UFS` 仍未设、`native-ufs-root=1` 仍未加，两个 v10 镜像仍是 `860d63a4…`／`673a93a1…` | 实测过的启用链（09:55 那次已回退的实验）：`CONFIG_XNU_NATIVE_UFS=y` 一开，`ld` 就拒六个强符号 `_vr_open`/`_vr_verify_block`/`_vr_xnu_crypto`/`_verified_root_key`/`_verified_root_policies`/`_verified_root_policy_count` 和一个弱符号 `_boot_progress_poll`。两个端头各有名字——① `libVerifiedRootProbe.a` 要 `build/verified-root-systemos/verification.json`（所选根的 verified-root policy bundle，可用本机 IPSW 生成）；② `boot_progress_poll` 的定义在本工作区不存在，要么按兄弟板补 `package/BootProgress.c` + `scripts/build-boot-progress.py`，要么明确不开 `XNU_BOOT_PROGRESS`。链通了以后才是原先那串：`CONFIG_XNU_NATIVE_RAM_BLOCK=y`、`native-ufs-root=1`、`sheng-data-persist=1`（或 `=2`）、`--data-ramdisk` 供 owner Data seed、`sheng-log-reserve` 首次写入前定死不再改；然后按文档里程碑读回：寄存器 → DMA 与命令 → 已知块 → 根 → 持久化（不含这个驱动的内核镜像跑不到里程碑，所以里程碑排在链之后而不是并行）。另注：别的设备记录里的 `native-ufs-stream=0xe0`、`native-ufs-smmu-takeover=1` 这个实现根本不解析（流 ID 是编译期常量 `0xE0`），照抄就是加一串空转参数。原先记为「待查」的 `org.blu-sharky.NativeUfs` 身份已在文档里查完：migration.md 要求保留 `runtime_identifiers` 记录的 bundle ID，所以留着它才是合规，不是缺口 |
| 触摸方向 | 板上没有 rotation 属性 | 实机四角点按 |
| 零售固件 URL/哈希 | MIX 4 只发中国区包（`CNXM`），官方列 MD5 不列 SHA-256，CDN 无法确认对应版本的地址 | 确认后写入 `board.toml [firmware.image]`；`[firmware] preflight` 已按文档顺序就位，取到即生效 |

## 构建与检查

| 目的 | 命令 | 期望 |
| --- | --- | --- |
| 主机测试 | `sh package/run-tests.sh` | 16 行 `all checks passed` / `all assertions passed` |
| CI 主机测试 | `.github/workflows/host-tests.yml` | 每次 push 重跑同一套件 |
| 移植记录 | `python3.13 ../UniXNU/scripts/porting-record.py check --device .` | `odin: 13 structured areas checked` |
| 结构预检 | `scripts/package.sh --check --os ipados-17.7.11-21H461` | `check done: 61 patches`（`example` 已解除，不再需要临时副本抬标志；这一步要用 `PATH` 里有 3.11+ 的 `python3`，本机是 `/tmp/py313bin/python3 -> python3.13`） |
| 设备采集 | `scripts/collect-device-inputs.sh` | 退出码 0，打印 LBA 区间 |
| 启动读回 | `python3.13 scripts/read-boot-trace.py pull`（只读回日志，不启动任何东西）、`capture --image /tmp/odin-payload-v10.img`（一次性启动 + 读回）、`parse <dir>`（离线解析） | 三条路都以 2026-11-06 08:18 的实测为准：**原厂 recovery 里 adbd 就是 uid=0**，`mount -o ro /dev/block/by-name/logfs` 能直接拉回 `UNIXNU.TXT` 与 `UefiLog0..4.txt`，所以读仪器不需要往 `boot_a` 刷 recovery（旧文档那条已作废）；`pull`/`capture` 全程只挂载只读、只 `adb pull`，拿不到 root 或设备不在 adb 上就明确停下并报出原因 |
| UEFI 二进制生成 | `UNIXNU_UEFI=../uefi-odin python3 scripts/import-odin-uefi.py --image facts/xbl_a.img` | `94 AArch64 modules; 51 raw files` |
| 板级预检（`[firmware] preflight` 八条） | 由 `./unixnu firmware` 一次跑完（`$UNIXNU_UEFI` 即构建检出）；第一条 `scripts/sync-odin-uefi.py` 与第七条 `scripts/apply-odin-sec-patch.py` 改的是检出，单跑必须 `UNIXNU_UEFI=../Mu-Silicium`（后者 `--check-only` 只验证不落笔），其余六条可对着 overlay 本身跑 `UNIXNU_UEFI=../uefi-odin` | 八条都退出 0：第一条打印 `sync-odin-uefi: all 22 overlay files installed in ../Mu-Silicium`，第六条打印 `check-odin-dsdt: 16 devices (8 CPUs, 8 peripherals), 18 register windows and 5 interrupts verified`，第七条打印 `apply-odin-sec-patch: … applied to ../Mu-Silicium (f971025b5)`，末条打印 `build-odin-dtb: …/build/odin/odin.dtb (476052 bytes)`；未钉住归档时第二、三条如实报告走本机 dump |
| 固件构建 | `./unixnu firmware -D ../UniXNU-odin --uefi ../Mu-Silicium -j 8` | `firmware: …/Build/odinPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd`，2,097,152 B，`FVMAIN.Fv` 0x90b000；**FD 的 sha256 不是内容检查**（整树重编会重链全部 160 个 `.efi`，同一份源码两次产出差 1,058,661 字节），结论看这些：`FV/Ffs/` 里 `UniXNURamDiskDxe`/`DarwinBoot`/`OdinBringupLog`/`UniXNU`/`UniXNUDxe` 各有目录且 `FVMAIN.inf` 逐条列出、`FVMAIN.Fv` 内可逐字节命中 `DSDT.aml`、entry-arg HOB GUID 在 FD 偏移 `0xcb78`（= `Sec.map` 里 `gSiliciumEntryArgHobGuid` 的地址）、`Spurious GIC interrupt`/`cannot be masked` 各 1 次；日志里有 `git -C …mu_basecore-8f10084c apply …/Gic-Spurious.patch`，构建后该检出 `git status` 为空 |
| 引导负载 | `./unixnu payload`（种子读 `UniXNU/unixnu.local.toml`，不入库） | `payload/payload.img` 80 MiB + `payload.json`，内含 `kernel.macho`、ADT、`unixnu.toml`；阶段探针带 `--reset-delay 6`，panic screen 因放不下已关 |
| 启动镜像 | `python3.13 ./unixnu bootimg -D ../UniXNU-odin --uefi ../Mu-Silicium --dtb <tree>/build/odin/odin.dtb`（`--ramdisk none` 出一份只有 FD 的） | 带 payload 85,536,768 B、`--ramdisk none` 1,650,688 B，都写 `boot.json` 并逐段回读校验；payload 比本机唯一一次给出 `Booting OKAY` 的 85,020,672 B **大** 516,096 B（FD 内容增长挤出来的 gzip 体积），所以下次一次性启动若死在 `Booting`，先把 `[payload] size_mib` 降到 78 再怀疑固件内容 |
| DSDT 复核（单独跑） | `python3 scripts/check-odin-dsdt.py` | 无 acpica 或无 `facts/` 时打印 `skipped` 并退出 0；有则重编译、对照设备树、验证 round trip |
| 完整打包 | `scripts/package.sh --os 17 --uefi ../Mu-Silicium` | `example` 已解除，能走到 payload/userdata 步骤；仍缺 `--unique-chip-id` |

主机 `python3` 为 3.9 时没有 `tomllib`，用 `/opt/homebrew/bin/python3.13` 或按
[docs/bringup-zh.md](docs/bringup-zh.md) 建立 PATH 替身。EDK II 的构建器还要
`pip3.13 install --user --break-system-packages -r ../Mu-Silicium/pip-requirements.txt`：这台 Mac 上
`python3 -m venv` 的 `ensurepip` 会失败，用户站点安装是唯一走得通的一条。GitHub 的 HTTPS 克隆在本机超时，
克隆与 `unixnu fetch` 都走 SSH（`GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=url.git@github.com:.insteadOf
GIT_CONFIG_VALUE_0=https://github.com/`）。

## 范围外（首启里程碑）

蜂窝基带、相机、屏下指纹、NFC、120 W 充电。
