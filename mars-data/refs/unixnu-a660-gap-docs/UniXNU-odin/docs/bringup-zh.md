# odin 实机准备与无人值守操作手册

适用：小米 MIX 4（`odin`，SM8350-AC）。本文只覆盖“把实机必需输入取回来”和“把首启前的检查跑完”，
不代替 [UniXNU 移植文档](https://unixnu.com/porting/)。硬件依据与推导过程见 [FACTS.md](../FACTS.md)。

## 红线

| 项 | 规则 |
| --- | --- |
| 设备 | 只操作自有设备；引导器未解锁时先走官方解锁流程 |
| 刷写范围 | 只写 `boot` 与 `userdata`；`persist`、`modem`、`misc`、`xbl` 等分区不动 |
| 不入库 | `Binaries/odin`、`DSDT.aml`、`.ftb`、`facts/`、`UNIXNU_UNIQUE_CHIP_ID` 永不提交 |
| 身份 | 采集脚本会核对 `ro.product.device`，不是 `odin` 直接拒绝（已实测会拒绝 `clover`） |
| 回滚 | 首次 `fastboot boot` 前，把本机 `boot` 分区原样备份到仓库外 |

## 阶段与命令

| 阶段 | 命令 | 期望 | 失败时 |
| --- | --- | --- | --- |
| A 设备输入 | `scripts/collect-device-inputs.sh` | 退出码 0，打印 `first_lba/last_lba` | 退出码 2：换 root 的 recovery（`fastboot boot twrp.img`，不写分区）再跑 |
| B 根卷 UUID | 见下文“根卷 UUID” | 已实测并写入 `board.toml` | UUID 必须属于所选 IPSW 的 OS 卷 |
| C 内核与用户态输入 | `scripts/package.sh --check --os 17` | 见下文“预检” | 按提示补齐 `board.toml` |
| D 固件输入 | 见 [uefi-odin PORTING](https://github.com/qine233/uefi-odin/blob/main/Platforms/Xiaomi/odinPkg/PORTING-odin.md) | `Binaries/odin/`、`odin/DSDT.aml` 就位 | 缺 `Binaries/odin` 时固件不可编译 |
| E 首次实机 | `fastboot boot out/.../boot.img` | 固件菜单/串口输出 | 记录最后输出后回 bootloader |

## A. 采集设备输入

```sh
adb devices                       # 只挑 product=odin 的那台，多台时用 ANDROID_SERIAL 指定
scripts/collect-device-inputs.sh
```

正式版 Android 的用户构建会把大部分节点对 shell 关掉（`adb root` 也会被拒），此时脚本退出码
为 2。做法是 `fastboot boot` 一个 adb 为 root 的 recovery（一次性，不写任何分区），在 recovery
里再跑同一个脚本；2026-11-05 就是这样采齐的。

脚本只读，写出下列文件（`facts/` 已在 `.gitignore` 中）：

| 文件 | 内容 | 用途 |
| --- | --- | --- |
| `userdata-geometry.txt` | 块节点、512 字节单位 start/size、换算后的 4096 字节 LBA | 填 `board.toml [userdata]` |
| `gpt-primary.bin` | 主 GPT 头与前 33 个 4K 扇区 | 核对所有分区的 first/last LBA |
| `dt-memory.txt` | `memory/reg` 的原始 32 位字 | 确认 DRAM 容量，改 `dts/odin.dts` |
| `by-name.txt`、`partitions.txt` | 分区表 | 核对 GUID/分区布局 |
| `ufs-identity.txt` | UFS 厂商/型号/版本 | 确认 UFS 3.1 与 2 lane |
| `meminfo.txt`、`iomem.txt` | 内核视角的内存 | 与保留区表交叉核对 |
| `dmesg.txt` | 启动日志 | 查 `qca6490`、`fts`、`ufshcd` 实际绑定 |
| `live.dtb` | 设备上的实时设备树（二进制） | 最强的板级证据；`dtc -I dtb -O dts` 可读 |
| `cmdline.txt` | 内核命令行 | 核对面板、`earlycon`、slot |

本机已测（2026-11-05），`board.toml` 已写入：

```toml
[userdata]
first_lba = 2967552          # sda33 start 23740416 x 512 / 4096
last_lba = 61844474          # (start + size) x 512 / 4096 - 1
lba_bytes = 4096
```

UFS 逻辑块是 4096 字节（`queue/logical_block_size`），sysfs 的 start/size 是 512 字节单位。
若 start 或 size 不是 8 的倍数，不要填入；先查块大小与分区表。

## recovery 里还能取到的东西

同一个一次性 recovery（root adb）比正式版 shell 能看到的更多，全部只读：

```sh
adb shell 'dmesg > /tmp/dmesg.txt'                      # 正式版会被 SELinux 拒绝
adb shell 'mount -o ro /dev/block/mapper/vendor_a /mnt/vro'
adb exec-out 'cat /mnt/vro/firmware/st_fts_k8.ftb' > facts/st_fts_k8.ftb
adb umount /mnt/vro                                     # 卸载，不改分区
```

| 取到 | 内容 | 用途 |
| --- | --- | --- |
| `facts/dmesg-recovery.txt` | 3391 行；FTS 驱动 5.2.4.1 在 `a8c000.spi/spi2.0` 注册了 input3 | 触摸总线与 SE11 实测 |
| 同上 | `fw_name: st_fts_k8.ftb`、`limit_name: stm_fts_production_limits.csv` | 刷写路径的文件名 |
| `facts/st_fts_k8.ftb` | 124072 B，sha256 `dedfe0fd…` | 头部字段与 `FtsProtocol` 对齐 |
| 应用后的设备树 | `qcom,cnss-qca6490@b0000000` + `bt_qca6490`，wlan-en gpio64 / bt-en gpio65 / sw-ctrl gpio153，RC0 | Wi-Fi 料号与引脚 |

## 根卷 UUID

在 macOS 上，从所选 IPSW 里解出 OS 磁盘镜像并挂载：

```sh
hdiutil attach -readonly -nobrowse extract/044-76040-038.dmg
diskutil apfs list            # 找到该镜像容器下的 System 卷，抄 Volume UUID
```

本机实测（2026-11-05）：`044-76040-038.dmg` 只有一个 APFS 卷
`DawnUpdate21H461.J120J121J207J208OS`，角色 System，UUID 为
`04769D26-2CA0-4825-B443-E2E5F88300F2`。已写入 `board.toml`：

```toml
[payload.adt]
root_match_volume_uuid = "04769D26-2CA0-4825-B443-E2E5F88300F2"
```

用主机侧生成器可独立核对（测试 seed 只用于本地，不入库）：

```sh
python3.13 ../UniXNU/scripts/make-adt.py --dtb /tmp/odin.dtb \
  --os-profile ../UniXNU/profiles/os/ipados-17.7.11-21H461/profile.toml \
  --board board.toml --unique-chip-id 0102030405060708 --output /tmp/odin-adt.bin
strings /tmp/odin-adt.bin | grep -A1 root-matching   # 应出现该 UUID
```

它是文件派生值，不需要设备。改完必须重新生成 payload 与 boot 镜像。

## DRAM 容量

XBL 通过设备树传出，`MemTotal` 是内核扣除保留区后的值，不能直接用。

| SKU | `dt-memory.txt` 应为 | `dts/odin.dts` 的 `reg` |
| --- | --- | --- |
| 8 GB | 两段共约 7.9 GiB（本机实测，见下） | `<0 0x80000000 0x2 0x0>`（现值） |
| 12 GB | 第二对 32 位字为 `0x3` | 改为 `<0 0x80000000 0x3 0x0>` |

本机实测（2026-11-05）：DT `memory` 为
`<0x0 0x80000000 0x0 0x39700000 0x0 0xc0000000 0x1 0xc0000000>`，`ddr_device_type = 0x08`，
合计 7.897 GiB，落在 `0x80000000..0x280000000` 的 8 GiB 窗口内，中间有 `0x6900000` 的空洞；
`MemTotal` 7,378,824 kB。这是 8 GB 版，ADT 按一个连续 8 GiB 区间发布。

`hyp_mem` 在 `0x80000000/0x600000`，可用窗口不等于整段，但 ADT 只发布一个连续内存节点，
保留区由保留区表单独表达。

2026-11-06 再用厂商自己的固件日志复核（`logfs` 上的 `UefiLog*.txt`，见文末），XBL/UEFI 口径与
上面完全一致：`Rank 0 size = 8192 MB, Rank 1 size = 0 MB`、`Total Installed RAM : 8192 MB
(0x0200000000)`、`Total Available RAM : 8087 MB (0x01F9700000)`，两段
`0x80000000+0x39700000` 与 `0xC0000000+0x1C0000000`；LPDDR5、启动时 1555 MHz、上限 3196 MHz。
内存图注释里「本移植还没量过的真实容量」至此闭合。

## 固件输入（不可入库）

| 输入 | 来源 | 放置位置 |
| --- | --- | --- |
| `Binaries/odin/QcomPkg/Drivers/*.inf` | 本机 `xbl_a` 内的 EDK II 卷提取（94 个模块，GUID 沿用厂商） | 固件检出目录内 |
| `odin/DSDT.aml` | 本机不产 ACPI 表（`/sys/firmware/acpi/tables` 不存在，`xbl_a` 内零个 ACPI 签名）；由 `facts/odin-fdt.dts` 撰写 | 已在 `uefi-odin/ACPI/Platforms/Xiaomi/odin/`（`.asl` + 编译产物），由 `scripts/check-odin-dsdt.py` 逐项核对 |
| `RawFiles/Panel_K8_42_02_0a_amoled_dsc_cmd.xml` | 同上卷内的 freeform 文件，GUID `6FF4EF1B-…` | `Binaries/odin/RawFiles/` |
| `RawFiles/{uefipil,QcomChargerCfg,SecParti}.cfg`、`BATTERY.PROVISION` | 同上卷内的 freeform 文件 | `Binaries/odin/RawFiles/` |
| 零售固件包 URL 与 MD5 | 官方发布页（MIX 4 只发中国区 `CNXM` 包，官方只列 MD5） | `board.toml [firmware.image]`；未钉住前两条预检脚本会如实说明走本机 dump |
| `.ftb` 触摸固件 | 供应商 `firmware` 分区 | 只在刷写时读取，不入库 |

UEFI 二进制的取法（只读，不写分区；`facts/` 已被 git 忽略）：

```sh
adb -s <serial> exec-out 'dd if=/dev/block/by-name/xbl_a bs=1048576 2>/dev/null' > facts/xbl_a.img
shasum -a 256 facts/xbl_a.img   # 14ef0bd648b68f476a6cc4aed49453e5476c1375017da9e8d2940e03ef225264
UNIXNU_UEFI=../uefi-odin python3 scripts/import-odin-uefi.py --image facts/xbl_a.img
# import: firmware volume at 0x93000, 2564096 bytes
# import: 94 AArch64 modules; 51 raw files
```

卷切在 `xbl_a` 而不是 `abl_a`：后者只有 LZMA 压缩的 `LinuxLoader`，没有任何 DXE 驱动。
`uefiplat.cfg`、`BDS_Menu.cfg`、`logo1.bmp` 虽然同在卷里，但不进 FDF——平台描述由
`Library/ConfigurationMapLib` 提供，venus 也这样做。

DSDT 的完整流程（含 `iasl -d` 与回编译校验）见 [uefi-odin/ACPI/README.md](https://github.com/qine233/uefi-odin/blob/main/ACPI/README.md)。

## 预检

主机 `python3` 若是 3.9（无 `tomllib`），先做一个 3.13 的替身：

```sh
mkdir -p "$TMPDIR/pybin"
ln -sf /opt/homebrew/bin/python3.13 "$TMPDIR/pybin/python3"
export PATH="$TMPDIR/pybin:$PATH"
```

## 固件预检

`board.toml [firmware] preflight` 按文档顺序列八条（装差异 → 下载 → 解包 → 生成 → 检查 → DSDT 复核 →
SEC 交接补丁 → 启动镜像设备树），构建固件前由 `unixnu` 依次执行。脚本的工作目录是构建树，板级仓库由
`UNIXNU_DEVICE` 给出，手动跑同一串时两个变量都要带上。第一条与第七条写的是**构建检出**（`--uefi` 给的
Mu-Silicium），所以单独跑这两条要把 `UNIXNU_UEFI` 指到检出；其余六条不碰检出的源码，可以对着 overlay
本身跑：

```sh
UNIXNU_UEFI=../Mu-Silicium UNIXNU_DEVICE=$PWD python3 scripts/sync-odin-uefi.py && \
UNIXNU_UEFI=../Mu-Silicium UNIXNU_DEVICE=$PWD python3 scripts/apply-odin-sec-patch.py
# 其余六条：
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/download-odin-firmware.py && \
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/extract-odin-firmware.py --delete-archive && \
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/import-odin-uefi.py && \
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/check-odin-firmware.py && \
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/check-odin-dsdt.py --require && \
UNIXNU_UEFI=../uefi-odin UNIXNU_DEVICE=$PWD python3 scripts/build-odin-dtb.py
```

| 脚本 | 钉住 `[firmware.image]` 时 | 现在（未钉住） |
| --- | --- | --- |
| `sync-odin-uefi.py` | 与钉住无关：按 `git -C ../uefi-odin ls-files` 的清单把本板差异装进构建检出（`BootShim/`、`Resources/Configs|Scripts|Patches|MuPatches/`、`Platforms/Xiaomi/`、`ACPI/Platforms/`→`Silicium-ACPI/Platforms/`），逐字节比对，缺了才写，写完再逐字节复核 | `sync-odin-uefi: all 22 overlay files installed in ../Mu-Silicium`；`--check` 只报漂移并退出 1 |
| `download-odin-firmware.py` | 32 路 HTTP Range 断点续传，逐段 SHA-256 记进 `*.tgz.ranges.json`，整包 MD5 必校、SHA-256 有钉则校 | 报告走本机 dump 并退出 0 |
| `extract-odin-firmware.py` | 流式解 tar，只留 `xbl*/uefi*/abl/aop*/devcfg/hyp/tz/dtbo/boot/vendor_boot/init_boot` 与小的 `flash_all`/`md5sum.xml`/`partition.xml`，写 `porting-inputs.json`，`--delete-archive` 删归档 | 同上跳过 |
| `import-odin-uefi.py` | 从归档里的 `xbl.elf` 取卷 | 从 `facts/xbl_a.img` 取卷，94 模块 + 51 raw 文件 |
| `check-odin-firmware.py` | 校验 vendor 输入、`odin.toml` 与内存图一致、`DXE.inc`/`APRIORI.inc` 全部可解析、拒收该放别处的 raw 配置 | `check-odin-firmware: all checks passed` |
| `check-odin-dsdt.py --require` | 重编译 `DSDT.asl`、比对入库的 `DSDT.aml`、把每个寄存器窗口和中断对着 `facts/odin-fdt.dts` 校一遍，再做 decompile/recompile round trip | `16 devices (8 CPUs, 8 peripherals), 18 register windows and 5 interrupts verified` |
| `apply-odin-sec-patch.py` | 与钉住无关：把 `Resources/Patches/Sec-EntryArg.patch` 装进检出的 `Silicon/Silicium/SiliciumPkg` 五个 SEC 文件（x0→GUID HOB 交接），幂等，先 `git diff` 逐字节比对，锚点不符就报错停手 | `apply-odin-sec-patch: already applied in ../Mu-Silicium`；`--check-only` 只验证不落笔 |
| `build-odin-dtb.py` | 与钉住无关：按 `[bootimg] dtb` 把 `device:dts/odin.dts` 连 SoC feed 的 `dts/` 一起编成 DTB，写进构建树，任何 dtc warning 都算失败 | `build-odin-dtb: …/build/odin/odin.dtb (6955 bytes)` |

已完成解包的机器上前两条自己跳过：`porting-inputs.json` 记着归档已删除、来源 URL 与钉住的
SHA-256 一致。缺输入时它们报错退出，不会假装校验过归档。

## 固件与启动镜像

```sh
cd ../UniXNU
./unixnu firmware -D ../UniXNU-odin --uefi ../Mu-Silicium -j 8
# firmware: …/Mu-Silicium/Build/odinPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd（2097152 字节，与 [uefi_fd] size 相等）

./unixnu bootimg -D ../UniXNU-odin --uefi ../Mu-Silicium \
  --dtb out/odin/ipados-17.7.11-21H461/odin/tree/build/odin/odin.dtb
# bootimg: …/odin/boot/boot.img（带 payload 85536768 字节；--ramdisk none 时 1650688 字节）+ boot.json
```

启动镜像的大小有一条实测边界：`fastboot boot` 在 85020672 字节给出 `Booting OKAY`，在 202461184 字节
死在 `Booting` 中途（`usb_read failed`）；`max-download-size` 是 805306368 字节，所以那不是下载缓冲的
限制。`boot_a` 分区是 201326592 字节（本机 dump 的实际大小），192 MiB 的卷加固件本来就放不进分区，这条
也写在 `board.toml [payload]` 的注释里——但那个失败出在一次性启动上，一次性启动不写分区，所以「放不下
分区」解释的是刷写，解释不了这次 `Booting`：能被证实的只有「这台机器接受约 85 MB 的一次性启动、不接受
约 202 MB」。因此 `[payload] size_mib = 80`，卷本身还得装下 51937280 字节的 `kernel.macho`，装不下时
`payload.build()` 会直接拒绝。2026-11-06 重打包的 payload 是 85536768 字节，比那个「已被接受」的最大值
大 516096 字节（FD 内容增长带来的 gzip 体积差）：如果下一次一次性启动又死在 `Booting`，先把 `size_mib`
降到 78 再试，不要先怀疑固件内容。

`--uefi` 指向铺了 odin 差异的 Mu-Silicium 检出，这些差异现在由预检第一条 `scripts/sync-odin-uefi.py`
按 `uefi-odin` 自己的 Git 清单装进去：`BootShim/`、`Resources/Configs/odin.toml`、
`Resources/Scripts/mkbootimg.py`、`Resources/Patches/`、`Resources/MuPatches/`、`Platforms/Xiaomi/odinPkg`
和 `ACPI/Platforms/Xiaomi/odin` → `Silicium-ACPI/Platforms/Xiaomi/odin`（`odin.dsc:95` 的
`odin/AcpiTables.inf` 从这里解析）。以前这六处是文档里的手动 `cp`，换台没做过的机器就会报一堆不指名
这一步的缺文件错。四个子模块与 `Mu_Basecore` 用 SSH 补齐，Mu 的 pip 依赖装在用户站点，
原因都记在 [../FACTS.md](../FACTS.md)。`bootimg` 单独跑不会自动读 `[bootimg] dtb`（只有 `release` 会解析），
所以要显式 `--dtb`。

## odin 的存储驱动怎么编（2026-11-06）

按 `docs/porting/drivers.md` #3，板级驱动的硬件源码放 `package/`、构建脚本放 `scripts/`、
`[kernel] archives` 里放命令。本板的驱动是 `ShengUfs@99d8bcd3` 换掉 SM8550 常量后的分支，
逐文件的差异写在 [package/ufs/README.md](../package/ufs/README.md)：只有 `GccUfs.h` 与 `NativeUfs.cpp`
（22 行）不同，其余全部逐字节等于上游。

```sh
# 编译输入：驱动要用 VerifiedRoot 的头与 VirtioMmioBlock 的目录（catalog 里钉的依赖）
cd UniXNU && ./unixnu tree -D ../UniXNU-odin --os ipados-17.7.11-21H461   # 装配树；内核步骤会自己备好这两个输入
# 流水线那条路（选中文档形状后就是它产出链接槽里的归档）
python3.13 out/odin/ipados-17.7.11-21H461/odin/tree/scripts/build-arm-driver.py ShengUfs
# ShengUfs: -Werror build and arm64-apple-ios17.0 object audit passed
cd UniXNU-odin && UNIXNU_TREE=../UniXNU/out/odin/ipados-17.7.11-21H461/odin/tree \
  python3.13 scripts/build-odin-ufs.py --clean      # 板级独立校验：同源码 + 值读回，不再写槽
# OdinUfs: -Werror build and arm64-apple-ios17.0 object audit passed, 513400 bytes
```

缺编译记录时脚本直接说「先跑内核步骤」，缺 `kits/VerifiedRoot/include/verified_root.h` 之类输入时它点名缺的是
哪个组件——这两条就是本仓库早前把「找不到记录」误读成「本机编不了驱动」的地方。产物不只算过就完：脚本用
`nm` 确认 `__ZN9NativeUfs10gMetaClassE` 与 `__ZN9NativeUfs12adoptAndReadEj` 真的在归档里，再用同一条 include
路径做一次 `-dM -E`，要求 `NATIVE_UFS_STREAM` 展开成 `0xE0u`、AXI `0x77010u`、AHB `0x77018u`、host
`0x01d84000ULL`、PHY `0x01d87000ULL`，两个没取到值的寄存器必须是 `0u`。留着 SM8550 常量（尤其 `0x60` 流 ID
和 `0x77018` 这个在 SM8550 上是 AXI、在 SM8350 上是 AHB 的偏移）的驱动编得过、也过得了对象审计，所以这一步
是必需的，不是装饰。

链接槽归流水线，不归板级脚本。`scripts/build-xnu-4k-baseline.sh` 里 native-UFS 槽写死了
`$ROOT/build/sheng-ufs/libShengUfs.a`（`XNU_NATIVE_UFS=1` 时 `-force_load`），槽按驱动分、不按板子分，
所以 `docs/porting/drivers.md` step 4 要求配方「产出链接配置所命名的那个归档」。本板满足这件事的方式不再是脚本
往那个路径拷贝：`ShengUfs` 进了 `[components] include`，`feeds.toml` 用
`[[source]] kind = "driver" name = "ShengUfs" local = "package/ufs"` 把它的源码钉在本仓（文档原话：
「板级驱动子模块属于设备仓库，sheng 在那里钉 ShengUfs、ShengHidInput、ShengNovatekTouch、ShengPreflight」），
于是装配出来的树里 `drivers/ShengUfs` 是指向 `package/ufs` 的符号链接，`unixnu status` 报
`origin: local (feeds)`、revision 是本仓 commit。链接计划要显式写出位置：`scripts/unixnu/kernel.py`
的 `archive_plan()` 看的是合并后的板级表，而 `profiles/arch/arm64/profile.toml` 自带八条 `archives`
条目（TOML 的数组是替换而不是追加），所以 `explicit = True`——任何被选中、且有 `build_stage = "kernel"`
配方的组件都必须在表里有一个位置，否则内核步骤在编译任何东西之前就停下：

```
unixnu: [kernel] archives needs component entries for: RamBlock, ShengUfs, VirtioMmioBlock
```

本板的 `archives` 因此逐字抄了 arch profile 那八条，再按依赖顺序补上这三项。代价也说清楚：抄来的清单
会和未来的 arch profile 静默漂移，这里没有东西能拦住它，只有「该出现的归档没链进去」那次构建失败会暴露。
（早先这里写的是「不写 archives 也没关系，空 = 隐含编所有选中组件」，`libArmCpu.a` 那三个归档就是这么来的
——那句话是错的：它们被编出来是因为继承的八条里点名了它们。）顺带一条同类更正：同一份源码重跑同一配方，
`libOdinUfs.a` 的 sha256 从 `130b09aa…` 变成 `007aa5f0…`，因为 `ar` 记时间戳——归档摘要和 FD 摘要一样
只是「哪一次构建」的标识，不是内容校验，内容校验是上面那段读回。

**没链接它，但也没回避它。** `configs/odin_defconfig` 里 `CONFIG_XNU_NATIVE_UFS` 仍未设、
`native-ufs-root=1` 仍未加、`[payload]` 的 Data seed 仍缺，`kernel.macho` 与 `/tmp/odin-*-v10.img`
和编驱动之前逐字节相同（`860d63a4…`／`673a93a1…`）；原因写在 FACTS：一个请求列表停住就 `panic()` 的驱动，
在机主日常手机上没跑过之前不该进镜像。

原先记成「启用只剩两处编辑加一个 seed」，2026-11-06 把开关真的打开跑了一次内核构建（defconfig 事先备份、
`kernel.macho`/`kernel.json` 先做快照，事后原样还原），结论撤回：启用是一条链接链。`-force_load` 之后
`ld` 拒了七个符号——`_verified_root_key`、`_verified_root_policies`、`_verified_root_policy_count`、
`_vr_open`、`_vr_verify_block`、`_vr_xnu_crypto`（都是强未定义外部）和 `_boot_progress_poll`
（`nm -m` 报 `(undefined) weak external`，这个链接照样拒它，「声明为 weak 就会绑成 null」不成立）。两组
各有明确的提供者，而两个都不是 odin 今天的状态：

- 六个 `vr_*` 属于 `build/verified-root-xnu/libVerifiedRootProbe.a`，由 `scripts/build-verified-root-probe.py`
  编 `kits/VerifiedRoot/src/verified_root.c` 与 `adapters/xnu_crypto.c`；把它加进计划、设上 flag 之后确实
  往下走了一步，停在下一层：那个脚本读 `build/verified-root-systemos/verification.json`，也就是**所选根卷的
  verified-root policy bundle**，是 payload/userdata 的产物。存储路径的加密半边因此卡在「还没有根策略」这件事上。
- `_boot_progress_poll` 在本工作区没有提供者。`patches/xnu/zzz-boot-progress.patch` 只在
  `#if XNU_BOOT_PROGRESS` 下*声明*这套 API，定义属于设备仓库——兄弟记录把它列成本板文件
  （ishtar、sheng 的 `paths` 里有 `package/BootProgress.c` 与 `scripts/build-boot-progress.py`），
  而这里 `grep` 遍全工作区也找不到那个脚本。想用它还要连开三个 flag（`XNU_NATIVE_UFS=1`、
  `XNU_OWNER_ROOT_AUDIT=1`、`XNU_SOURCE_CORECRYPTO14=1`，见 `build-xnu-4k-baseline.sh:82-88`）。
  面板在显示栈起来之前什么都看不见，这块板对此已经做过取舍（`[payload]` 那节），所以不会靠临时造一个
  进度写入器来蒙过链接。

于是链是这样的（`CONFIG_XNU_NATIVE_RAM_BLOCK=y` 那条支已经满足：它要 `XNU_NATIVE_AES=1`，odin 解析后的
`.config` 第 6 行就是，而 RamBlock 归档已按 catalog 配方编好、六个弱导入与 odin 的六个定义差集为空）：

```
CONFIG_XNU_NATIVE_UFS=y ─┬─ libVerifiedRootProbe.a ─ 需要所选根的 verified-root policy bundle（还没有）
                         └─ libBootProgress.a ─ package/BootProgress.c + scripts/build-boot-progress.py（本板没有）
```

原先记成「待查」的 `Info.plist` 身份问题已经查完并且是反的：`docs/porting/migration.md:162-163` 要求
保留 `runtime_identifiers` 记录的源文件名、运行时类名与 bundle ID，而 catalog 给 ShengUfs 记的正是
`NativeUfs` / `NativeUfs.cpp` / `org.blu-sharky.NativeUfs`，所以留着 sheng 的 bundle 标识才是合规做法，
改掉它反而是移植错误。真机里程碑排在链之后而不是与它并行：不含这个驱动的内核镜像根本跑不到它们——
按 `docs/porting/ufs.md` 的顺序是寄存器 → DMA 与命令 → 已知块 → 根 → 持久化。

## Data 与日志窗口从哪来（2026-11-06 09:45）

启用清单的成员都是从代码里读出来的，不是抄别的板子；但上一节的实测把它们排在链接链之后：这张表说的是
「链通了以后要设什么」，不是「设完就能进镜像」。

| 项 | 来源 | 本机取值 |
| --- | --- | --- |
| Data store 地址 | `NativeUfs.cpp:1283-1310`：`first = userdata_last + 1 - reserve - blocks`，GPT 自己算 | 4 GiB 请求落在 LBA 60533755 |
| reserve | `sheng-log-reserve=<MiB>`，默认 1024，>16384 回落默认，1 MiB = 256 个 4 KiB 块 | 262144 块，占 61582331..61844474 |
| 日志区 | 分区末尾 32 MiB（`kLogReserveBlocks = 8192`） | 61836283 起 8192 块 |
| 日志写窗口 | 一个窗口含下面 256 MiB 导出区（`kExportBlocks = 65536`），共 73728 块 | 61770747 起 |
| Data 大小 | 不在板级配置里：`drivers/RamBlock/NativeRamBlock.cpp:89-96` 弱导入这五个导出并按它自己的 RAM 盘大小算 | 选中 `RamBlock` 才有 |
| 链接闸门 | `build-xnu-4k-baseline.sh:207,719` | `XNU_NATIVE_RAM_BLOCK=1`（且 `XNU_SOURCE_STORAGE` 不为 1） |
| 归档路径能不能改 | 同一脚本 `:639` 把 `UFS_ARCHIVE` 写死成 `build/sheng-ufs/libShengUfs.a`；本 pin 里 `grep -rn NATIVE_UFS_ARCHIVE scripts/` 为空 | 别的设备记录用的 `CONFIG_XNU_NATIVE_UFS_ARCHIVE` 在这里是空转配置，写了也不会被读 |
| 弱导入契约 | `nm -u libRamBlock.a` 要六个 `native_ufs_store_*`，`nm --defined-only` odin 的 `libShengUfs.a` 恰好定义这六个，差集为空 | 少一个不会报错：`NativeRamBlock.cpp:89` 取地址判空后 store 静默不开 |
| AES 前置 | `build-xnu-4k-baseline.sh:214-219` 要求 `XNU_NATIVE_AES=1` | odin 解析后的 `.config` 第 6 行已是 `CONFIG_XNU_NATIVE_AES=y`，这条今天就已满足 |

三条纪律由此而来：`sheng-log-reserve` 首次写入前定死、之后不改（改了旧 store 会被读成空白）；
别的设备记录里的 `native-ufs-stream=0xe0`、`native-ufs-smmu-takeover=1` 这个实现不解析，抄过来是空转；
`ut_place()` 与 `ut_in_window()` 的主机断言已经覆盖三句拒绝理由（`size`、`overlaps the root image`、
`reserve too small for the log`），所以这些数在真机之前就能核对。

## FD 里到底有没有模块，以及 x0 的去向（2026-11-06）

三条只能在产物上验的规则，构建日志一句都不会提醒；第三条说的是怎么读产物本身：

1. **FV 的内容清单是 `[FV.*]` 里的 `INF`（本板即 `Include/DXE.inc` 与 `RAW.inc`），`APRIORI DXE {…}` 只
   决定已在卷里的模块的调度顺序。**只在 APRIORI 出现的模块会被 GenFds 静默丢掉。核对方式（不要看
   `Building …` 行）：

   ```sh
   python3 - <<'EOF'
   import pathlib, struct
   def gb(t):
       p = t.split('-'); return struct.pack('<IHH', int(p[0],16), int(p[1],16), int(p[2],16)) + bytes.fromhex(p[3]+p[4])
   b = pathlib.Path('Mu-Silicium/Build/odinPkg/DEBUG_CLANGPDB/FV/FVMAIN.Fv').read_bytes()
   for name, g in {'UniXNURamDiskDxe': '75CA63AD-FBAE-4A06-92A0-F937C671251D',
                   'DarwinBoot': '1B64AF87-8415-4B57-9B16-680D70913B9F',
                   'OdinBringupLog': '6E2F6B4E-9E1D-4F2A-8F3C-0A71D6C4B159'}.items():
       print(name, b.count(gb(g)))          # 期望 ≥1；0 就是没打进去
   EOF
   grep -c EFI_FILE_NAME Mu-Silicium/Build/odinPkg/DEBUG_CLANGPDB/FV/FVMAIN.inf
   ```

2. **`UniXNURamDiskDxe` 读的是 SEC 发布的 GUID HOB，upstream Mu-Silicium 的 SEC 没有这一步**：它拿到
   ABL 留在 x0 的（已叠加 dtbo 的）设备树物理地址后就丢掉了，所以那个驱动只会打印
   `UNIXNURAMDISK: no entry argument HOB`，ramdisk 永远不成卷。改动由兄弟 SM8350 板（`uefi-sheng`）
   提供，共五处：入口汇编把 x0 存进本节 `.quad` 槽、`Sec.c` 在 `PlatformPeim()` 之后
   `BuildGuidDataHob`、FD/栈的缓存维护从 `InvalidateDataCacheRange` 换成
   `WriteBackInvalidateDataCacheRange`（不改就会把刚写进去的值连同所在缓存行一起丢掉），`Sec.inf`
   声明 GUID，`SiliciumPkg.dec` 定义 GUID。它改的是 Mu-Silicium 自己的 `Silicon/Silicium`，而
   `[firmware] patches` 是往 **edk2** 检出上打的（`git -C edk2 apply`），所以走不通；改由第七条预检
   `scripts/apply-odin-sec-patch.py` 应用 `uefi-odin/Resources/Patches/Sec-EntryArg.patch`。

这个脚本可重复执行（先 `apply --reverse --check` 判断已打过），遇到不匹配的检出会拒绝而不是半个补丁
地改下去，并固定记录基线 Mu-Silicium `f971025b5`。检出升级后重做补丁的做法：

```sh
# 1) 在干净检出上按上面五处改好，2) 重新生成补丁并放回 overlay，3) 装进检出（预检第一条就是它）
git -C Mu-Silicium diff -- Silicon/Silicium/SiliciumPkg > uefi-odin/Resources/Patches/Sec-EntryArg.patch
cd UniXNU-odin && UNIXNU_UEFI=../Mu-Silicium python3.13 scripts/sync-odin-uefi.py
# 改 board.toml 里记的基线修订号，然后只验证不落笔：
UNIXNU_UEFI=../Mu-Silicium python3.13 scripts/apply-odin-sec-patch.py --check-only
```

打没打上，用 FD 自己说话：SEC 是 FD 里不压缩的那一段，HOB 的 16 字节应当能在 FD 里搜到，且偏移等于
`Sec.map` 里 `gSiliciumEntryArgHobGuid` 的地址（当前构建是 `0xcb78`）：

```sh
python3 - <<'EOF'
import pathlib
g = bytes.fromhex('e682eeda9080724ebfb978c13cd4e359')   # DAEE82E6-8090-4E72-BFB9-78C13CD4E359
fd = pathlib.Path('Mu-Silicium/Build/odinPkg/DEBUG_CLANGPDB/FV/SILICIUM_UEFI.fd').read_bytes()
print(hex(fd.find(g)), fd.count(g))                      # 期望 0xcb78 附近、1 次
EOF
```

`[firmware] patches` 走的是另一条路：驱动把它打在 **edk2（mu_basecore）** 检出上，构建后必然 revert，
所以只有 Mu 树里的文件能从这里进来。目前一条：`Resources/MuPatches/Gic-Spurious.patch`（与兄弟板
`uefi-sheng@66421cb` 逐字节一致，sha256 `62d09395…`），它给 GICv3 没有注册 handler 的电平中断分支加
`GicV3DisableInterruptSource`——否则 acknowledge 之后同一条中断立刻再触发，把那颗 CPU 饿死。核对方法：
构建日志有 `git -C …mu_basecore-8f10084c apply …`，`FVMAIN.Fv` 里能搜到 `cannot be masked`，构建完
`mu_basecore` 的 `git status` 为空。改 Mu-Silicium 自己的文件（SEC 那处 x0 交接）不能用这条路，见上一节。

3. **FD 的 sha256 只是这一份产物的标识，不是内容检查。** 2026-11-06 实测：预检从七条变八条——第一条
   `sync-odin-uefi.py` 把原本写在三处文档里的手动 `cp` 变成脚本，而它装完之后逐字节复核，检出里 22 个
   文件一个都没被改动——重编后的 FD 却有 1,058,661 字节不同：第一个差异在 `0x7a010`（那之前逐字节相同），
   从 `0xc0000` 往后取 256 字节窗口在新 FD 里整段搜不到，所以不是单纯的整体挪位；
   `find Build/odinPkg/DEBUG_CLANGPDB -name '*.efi' -newermt …` 显示 160 个模块全部重新链接。结论：源码
   没变、FD 变了不代表固件变了，看内容要用上面第 1、2 条那些检查（`FV/Ffs/` 的目录名、`FVMAIN.inf` 的
   `EFI_FILE_NAME`、GUID 与专有字符串的命中次数、和 `Sec.map` 对齐的偏移），FD 恒为 `0x200000`、
   `FVMAIN.Fv` 的大小（现在 `0x90b000`）是第二好的信号。

`example` 锁已在 2026-11-06 解除（内存图、userdata 几何、根卷 UUID 与 DSDT 全部取自本机 11b5d7c3），
不需要再拿临时副本抬标志：

```sh
scripts/package.sh --check --os 17
# 走得到 payload/userdata；每次构建仍要传 --unique-chip-id
```

## 主机测试与记录

```sh
sh package/run-tests.sh
# 13 行 "...: all checks passed"

python3.13 ../UniXNU/scripts/porting-record.py check --device .
# odin: 13 structured areas checked
```

## 首次实机

1. 备份原 `boot`：

   ```sh
   adb shell su -c 'dd if=/dev/block/by-name/boot of=/sdcard/boot-stock.img'
   adb pull /sdcard/boot-stock.img ~/odin-boot-stock.img
   ```

2. 进 bootloader 确认身份：

   ```sh
   adb reboot bootloader
   fastboot devices
   fastboot getvar product          # 必须为 odin
   fastboot getvar unlocked         # 必须为 yes
   ```

3. 一次性启动，不写分区（2026-11-06 已在 11b5d7c3 上跑过三次）：

   ```sh
   fastboot boot out/odin/ipados-17.7.11-21H461/<config>/boot/boot.img
   ```

   实测结果：`Booting OKAY` 之后大约 20 秒又回到 fastboot，主机侧看不到任何输出——本机
   `qcom,qup_uart@98c000` 在主板触点上而不是 USB，`panic_screen` 只在 XNU 真的起来之后才有意义。
   所以这一步现在缺的不是镜像，而是观察手段：要么在面板前跑一次并记下看到的内容，要么在保住
   `facts/boot_a.img`（sha256 `e0c67f73…`，可原样刷回）的前提下改刷 `boot_a` 换取更长的观察窗口，
   后者是写分区，需要明确同意。

4. 失败时：长按电源回 bootloader。`fastboot boot` 不修改分区，回滚不需要刷机。
   唯一能在主机侧区分「UEFI 跑到 BDS 但没找到系统」和「跳进去就没醒」的物件是 `uefivarstore`
   （`sde60`）里 DarwinBoot 为卷标 `ODIN` 注册的启动项，读它要 root；这套 ROM 没有 `su`。

## 刷分区测试与回滚（2026-11-06，机主授权）

一次性启动看不到东西，就按机主意思直接刷要测的镜像。测完原样回滚，手机现在正常进系统。

```sh
fastboot getvar slot-retry-count:a        # 6；:b 5，两槽 slot-successful 都是 no
fastboot flash boot_a /tmp/odin-payload-boot.img   # 85020672 B，2.1 s 写完
fastboot reboot                            # 没有任何画面就回到 fastboot

# 回滚：facts/boot_a.img 是本机整分区 dump，sha256 e0c67f73…
fastboot flash boot_a facts/boot_a.img && fastboot set_active a && fastboot reboot
adb shell getprop sys.boot_completed       # 1，系统回来了
```

| 结论 | 依据 |
| --- | --- |
| 之前 `fastboot continue` 和 TWRP 一次性启动的 `Load Error` 是 A/B 启动计数在拦，不是镜像格式 | 原厂 `boot_a` 刷回 + `set_active a` 之后不需要别的操作就能进系统 |
| 停止点在第一帧画面之前（shim 或 SEC/PEI） | 刷进分区的启动同样无任何屏幕输出：BDS 菜单、开机画面、panic screen 都不出现，而 payload 里的内核副本是带 `--panic-screen --no-reset` 编的，本该停在屏上 |
| 下一次写分区是安全的 | `facts/boot_a.img` 是这台机器自己的整分区 dump，回滚已经实测生效 |

串口与日志结论落点：`FACTS.md` 的 “Verification actually run”；每条设备证据带 40 位 revision
写进 `porting.toml`，状态从 `host-verified` 升到 `device-verified`。

## 采集结果对照表

| 采集项 | 写入位置 | 校验 |
| --- | --- | --- |
| userdata 几何 | `board.toml [userdata]` | 8 字节对齐；`userdata.py --dry-run` 容量不超分区 |
| 根卷 UUID | `board.toml [payload.adt]` | `./unixnu status --json` 的 ADT 里出现 `root-matching` |
| DRAM | `dts/odin.dts` memory `reg` | `dtc -I fs` 后与设备树一致 |
| UFS 型号 | `FACTS.md` | 与 `OdinUfsBoard.h` 的 2 lane / 0xE0 一致 |
| Wi-Fi | `FACTS.md` | 已定：本机设备树是 `qcom,cnss-qca6490`，无 `wil6210` |
| 触摸方向 | `FACTS.md` | 实机点按四角与实际坐标比对 |

## 读回固件的启动日志（logfs，2026-11-06 起为唯一通道）

这台机器在无人值守下没有控制台：设备树点名的调试串口 `qcom,qup_uart@98c000` 在主板内测点上、不在
USB 上；recovery 内核 `# CONFIG_DEVMEM is not set`（mknod 出来也只会 ENXIO），DDR 读不回来；面板
主机看不见。能读回来的只有厂商自己留在 eUFS 上的日志卷：

```sh
adb -s 11b5d7c3 shell 'mkdir -p /dev/logfs && mount -t vfat /dev/block/sda13 /dev/logfs'
adb -s 11b5d7c3 pull /dev/logfs/UefiLog1.txt /tmp/odin-uefilog/    # 厂商 UEFI 每次启动一个文件
adb -s 11b5d7c3 pull /dev/logfs/UNIXNU.TXT /tmp/                   # 我们固件自己的 trace（可能不存在）
```

`logfs`（`sda13`）是 FAT 卷，放 `UefiLog0..4.txt`，每个启动 64 KiB，旧的滚动覆盖，重启不清空——
所以一次「没有任何画面、也没有 USB」的启动照样留下一条完整线索。ABL 在 ExitBootServices 时落盘，
判读就看最后几行：

| 日志结尾 | 含义 |
| --- | --- |
| `No match found for Soc Dtb type` / `Appended Soc Device Tree blob not found` | 启动镜像里附加的设备树没有 `qcom,msm-id`，ABL 直接拒收，shim 根本没被跳进去 |
| `ApplyOverlay: ufdt apply overlay failed` / `Dtb overlay failed` | 有 `qcom,msm-id` 了，但那棵树没有 `/__symbols__`，dtbo 覆盖层贴不上去 |
| `Apply Overlay total time: …` + `Start EBS [ … ]` | 交接成功，控制权进了我们的固件卷 |
| 后面再没有我们的行 | 停止点在固件内部，用 `UNIXNU.TXT` 继续定位 |

启动镜像的设备树因此不能由本移植自己编：`scripts/build-odin-dtb.py` 现在从 `vendor_boot` 里按
`qcom,msm-id` 切出厂商的基座 SoC 树（本机是 `Lahaina V2.1 SoC`，476052 字节、3043 个节点、带
`/__symbols__`）， blob 不入库。`dts/odin.dts` 仍然只服务 payload 的硬件树与 ADT/DSDT 比对。

我们自己的 trace 由 `OdinBringupLog` 写在同一个卷上（`UNIXNU.TXT`）：它紧跟在 DXE.inc 的
DiskIo/Partition/UFSDxe/Fat 之后，还在 APRIORI DXE 里排了顺序，所以「文件存在」本身就说明存储栈起来了。
行内含义：

| 看到 | 结论 |
| --- | --- |
| 没有文件 | 停止点在存储栈之前（或驱动没被派发） |
| 只有 `entry` | DXE 派发到我了，但一直没挂上可写卷 |
| `t1 tick … t2 tick …` | 固件在第 N 秒还活着，行里的计数说明当时存在哪些子系统 |
| `EndOfDxe` / `ReadyToBoot` / `BeforeExitBootServices` | 三个里程碑按序出现，缺口在哪就停在下一阶段 |
| `fdt handoff: no entry HOB` | SEC 的 x0 交接补丁没跟着这次构建进 FD（检查第七条预检有没有跑） |
| `fdt handoff: … initrd=0x…-0x… map=reserved` | ABL 的设备树确实进了 SEC 并活到 DXE；`map=FREE-MEMORY` 表示那块内存分配器也能用，这次启动的 payload 结论不可信 |
| `memory map: N descriptors, M MiB free` | 本代固件的可分配 RAM 只有 DXE Heap(60 MiB) 与 DBI Dump(15 MiB) 两块，M 应当就在这一量级 |
| `fd=OVERLAPS` | ramdisk 落在固件卷里，会被 BootShim 自己的拷贝覆盖，必须先改装载布局 |

带这个驱动的固件还有一条行为保证：40 秒内没有走到 `ReadyToBoot`，它就再刷一次日志并**自己冷复位**，
所以无人值守的轮次不会把手机留在一个既读不到、也唤不醒的画面上。

一条命令跑完「启动—读回—下结论」：

```sh
cd UniXNU-odin
python3.13 scripts/read-boot-trace.py capture --image /tmp/odin-payload-v10.img
# 已有拉回的文件时不必连设备：
python3.13 scripts/read-boot-trace.py parse facts/boot-trace/20261106-050702/
```

它做四件事，且每一件失败都**不写任何东西**：确认 `fastboot getvar product` 是 `odin`（不是就退出，
防止碰错机器）→ `fastboot boot` 一次性启动 → 等设备自己回来 → 挂载 logfs 拉回 `UNIXNU.TXT` 与
`UefiLog0..4.txt`，然后打印结论（ABL 走到了哪条消息、我们的最后一个阶段、`fdt handoff` 的含义、
`blockio/fs/gop` 计数的变化）。三种结局各有明确出口：拿不到 root（说明 boot_a 不是 recovery）、
设备既不回 fastboot 也不回 adb（就是 FACTS 记的挂住状态，只能长按电源键）、以及 `map=FREE-MEMORY`
（这次启动的 payload 结论不可信）。判定逻辑本身进主机测试：`sh package/run-tests.sh` 的第 14 项
`boot-trace` 会跑 `--self-test`，用它不会静默出错的样例断言每条结论。

注意 EFI 变量这条路在本机不落盘：厂商 BDS 自己打印 `INFO: UEFI NV tables are enabled as VOLATILE!`，
刷完一次启动后 `uefivarstore`（`sde60`）仍只有原有 14 个变量——文件是唯一可靠的仪器。

最后一条是操作安全：payload 内核探针若用 `--no-reset`（`panic_screen = true` 且不给
`entry_probe_reset_delay`），一旦停在 panic screen 就会**整机挂住且不出现在 USB 上**，主机做任何事都
没用，只能长按电源键 10–15 秒强制重启；恢复后第一件事是 `fastboot flash boot_a facts/boot_a.img`
把机主的原厂启动分区刷回去。无人值守的轮次请保持 `entry_probe_reset_delay = 6`。
