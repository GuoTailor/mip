# mars 真机调试手册

本手册覆盖 mars（Xiaomi 11 Pro，SM8350）上 HackiOS / xnuloader 的进入 loader、启动测试轮、
日志与截图采集、状态判读和故障恢复。日常自动化入口见[自动化测试手册](README.md)，排查方法和
协作约束见[排查与协作手册](debugging-and-collaboration.md)，工作区通用约束以 `E:/hackios/CLAUDE.md`
为准。K90 的对应手册为 `hackios-redmi-k90-annibale/docs/plan/device-test-playbook.md`，其中命令
与本项目的 loader 并不通用。

更新日期：2026-12-22。最新真机结果和产物清单在
`E:/hackios/mars-data/hakios-port/RESULTS.md`。

## 1. 启动布局与身份

- 设备：Xiaomi 11 Pro（`mars`，SM8350，UFS）。Android 在 B 槽；A 槽 `boot_a` 可刷入带开机菜单的
  loader 镜像（当前 `bootmenu-avb7.img`，2026-12-22）；也可从 Android/LK 用 `fastboot boot`
  从 RAM 启动 `bootmenu-auto.img`，不写任何分区。
- 驻留 loader 的 USB 身份：`fastboot devices` 显示 `xnuloader`；`getvar product` 返回
  `xnuloader`，`getvar board` 返回 `mars`，`getvar version` 返回 `0.5`。
- Android 和 LK 的序列号由 `adb devices` / `fastboot devices` 读取，不是 `xnuloader`；
  跨环境操作时用 `-s <序列号>` 明确指定。`ANDROID_SERIAL` 可固定 Android 目标。
- 开机菜单：A 槽启动的菜单显示 iOS 26 / Android / Fastboot Diagnostics，插着 USB 时倒计时
  15 秒、否则 5 秒，倒计时结束自动启动 iOS；`getvar boot-menu` 在倒计时期间返回 `active`，
  其余时间返回 `off`。倒计时期间 `getvar result` 也可能是 `idle`，两者必须一起看。
- `oem recovery` 把活动菜单切换为 Fastboot Diagnostics（USB 命令循环）；`oem android` 切回
  B 槽并复位进入 Android；`oem setslot a|b` 改 loader 的活动槽记录后需 `reboot` 生效。
  菜单期间只读查询（`getvar`、`oem log`、`oem screenshot`）不打断倒计时，但会被仍会启动 iOS。
- 开始一轮前确认数据线连接稳定；传输（`stage`、`get_staged`、`oem screenshot`）期间不要拔插。
  主机看不到 `xnuloader` 时先查 `fastboot devices`/`adb devices` 和 USB 端口，必要时重新进入 loader；
  不要在不确认状态时反复复位。

## 2. 操作前检查

1. `adb devices` / `fastboot devices` 确认当前身份；设备在 Android 且发烫或低电时先充电。
2. 进入 loader 后执行：

   ```sh
   python darwin/tools/marsauto/device.py state
   python darwin/tools/marsauto/device.py battery --min 20
   ```

   核对 `product: xnuloader`、`board: mars`、`version: 0.5`、`current-slot`、`result`、
   `boot-menu` 和电量。电量低于 20% 或放电时回 Android 充电（优先墙充），不要在 PC USB 上
   硬撑一轮 iOS。
3. 确认同一设备没有其他主机进程在执行 fastboot（包括另一个终端里的 `marsauto.py`、手动
   `fastboot` 或 `device.py`）。同一设备只允许一条串行命令流。
4. 核对本轮载荷/镜像来源：`cycle.py` 会把 `run-auto.bin` 的条目、`cmdline`、SHA-256 写进
   `manifest.json`；手工轮次用 `cycle.payload_info()` 或下面命令核对：

   ```sh
   python -c "import sys; sys.path.insert(0,'darwin/tools/marsauto'); import cycle; print(cycle.payload_info('E:/hackios/mars-data/hakios-port/auto-build/run-auto.bin'))"
   ```

   核对 `kernel` 字节数与本轮构建记录一致，并检查 `cmdline`（`epoch` 每次构建可不同）。
5. 确认当前 loader 版本支持所需命令：`oem sh`、`getvar battery`、`getvar screen`、
   `getvar boot-menu`。旧镜像缺命令时升级镜像或换 `bootmenu-auto.img`。

## 3. 进入和切换 loader

### 3.1 从 Android（推荐，自动化入口）

```sh
adb devices
adb -s <ANDROID_SERIAL> reboot bootloader
fastboot devices                       # 记下 LK 的序列号
fastboot boot E:/hackios/mars-data/hakios-port/auto-build/bootmenu-auto.img
# 等数秒；轮询直到出现 xnuloader
fastboot devices
python darwin/tools/marsauto/device.py state
```

`bootmenu-auto.img` 内嵌带 `usb=1` 的 XNUP 载荷，loader 直接进入 USB recovery 命令循环，
不经过开机菜单倒计时，也不改 A 槽/Boot LUN。之后 `marsauto.py` / `cycle.py` 在 loader 里
`stage run-auto.bin` + `oem run`。

### 3.2 使用 A 槽菜单镜像启动

A 槽已刷好菜单镜像时，重启进菜单后：插 USB 等 15 秒自动启动 iOS（或按音量/电源选择），
但此时 loader 已经跳进内核，不再接受 fastboot 的 `stage`。要在菜单停留并接受 USB 命令，启动
时用 `fastboot boot` 的 `--usb` 镜像，或在菜单倒计时期间发 `oem recovery` 锁定 Fastboot
Diagnostics（`device.py recovery` / `cycle.py` 自动处理）。`cycle.py` 发现 `boot-menu: active`
会先发 `oem recovery`。

### 3.3 从 LK 切回 loader（A 槽未被 loader 接管时）

实测 mars 的 LK `fastboot set_active a` 不会交换 inactive 分区类型 GUID 或切 UFS Boot LUN，
不能单靠它进入 A 槽。可用流程（2026-12-21 验证）：

```sh
adb reboot bootloader                          # 或按键进 LK
fastboot -s <LK_SERIAL> boot E:/hackios/mars-data/hakios-port/resident-fix3.img
# 等 xnuloader 枚举
fastboot -s xnuloader oem setslot a
fastboot -s xnuloader reboot
```

`oem setslot` 同时改 LUN4 与 LUN0 的 GPT 槽位和 UFS Boot LUN；`oem slots` 可查看当前槽位与
LUN。若只需临时测试，优先使用 §3.1，不改变槽位。

### 3.4 返回 Android

```sh
python darwin/tools/marsauto/device.py stop        # 内核运行中必须先停：等 /private/var 保存
python darwin/tools/marsauto/device.py android     # 仅内核停止后允许
# 等 15-30 秒，再看 adb devices / fastboot getvar current-slot
```

`oem android` 会切到 B 槽并复位；它不是 `reboot`，不要在 `result: running` 时发送。
需要保持 loader 驻留调试时不要发 `reboot`/`oem android`；`reboot` 是冷复位，下一次从当前活动槽
启动（A 槽会再次进菜单，插 USB 15 秒后自动 iOS 或需要 `oem recovery` 锁定）。

## 4. 启动测试轮与命令参考

### 4.1 自动流程

```sh
python darwin/tools/marsauto/cycle.py LABEL --script darwin/tools/uitests/smoke.auto
# 默认留机；结束收尾加 --stop
```

`cycle.py` 的完整说明见[自动化测试手册 §3](README.md#3-快速开始)。

### 4.2 手工 fastboot 流程（仅供调试协议/复现故障）

```sh
fastboot -s xnuloader stage E:/hackios/mars-data/hakios-port/auto-build/run-auto.bin
fastboot -s xnuloader oem run
fastboot -s xnuloader getvar result          # running <a> <b>
fastboot -s xnuloader oem log
fastboot -s xnuloader get_staged out.log     # 注意 get_staged 只在 oem log/oem screenshot 之后取对应暂存
fastboot -s xnuloader oem screenshot
fastboot -s xnuloader getvar screen          # 必须在 oem screenshot 之后读
fastboot -s xnuloader get_staged out.raw
```

`run-auto.bin` 的条目为 `kernel`、`ramdisk`（`/hakios` 小镜像）、`resident`（`flashboot.apfs`，
`md0`）和 `cmdline`。`oem run` 的启动参数以载荷内 `cmdline` 为准，不在这次 fastboot 命令里传。

### 4.3 loader 命令表

`getvar`（`fastboot -s xnuloader getvar NAME`）：

| 变量 | 含义 |
| --- | --- |
| `product` | `xnuloader` |
| `board` | 板型，mars 应为 `mars` |
| `version` | `0.5` |
| `current-slot` | loader 当前活动槽（`a`/`b`） |
| `result` | 最近一次运行的终态/状态：`idle`、`running <a> <b>`、`returned <log_len> 0`、`hung ...`、`checkpoint ...`、`early-exception ...`、`not-started`、`no-such-core ...`、`selftest-ok` |
| `boot-menu` | `active`（菜单倒计时中）/ `off` |
| `battery` | `<soc_percent> <voltage_mv> <current_ma> <charging>`；mars 上负电流表示充电 |
| `screen` | `<width> <height> <stride>`；`oem screenshot` 之后返回该帧的宽高与每行字节数 |
| `max-download-size` | 下一次下载可用的最大字节数（十六进制） |

控制与采集：

| 命令 | 说明 |
| --- | --- |
| `stage FILE` | 上传 XNUP 载荷到 RAM 的载荷区 |
| `oem run` | 运行已上传的载荷；内核在另一核运行，loader 留在当前核处理 USB |
| `oem stop` | 给内核置停止标志；内核先保存 `/private/var` 再返回，mars 上约 40 秒，等 `result` 离开 `running` |
| `oem sh TEXT` | 把 `TEXT` 写入内核 `kern.hakios.hostcmd` 邮箱并返回序号 `(bootloader) N`；正文 ≤119 UTF-8 字节、单行；不要发 >511 字节的 fastboot 命令 |
| `oem log` | 把 loader 日志 + 内核日志（或返回快照）组装进暂存区；之后 `get_staged` 取回 |
| `get_staged FILE` | 把最近一次暂存的数据传到主机（日志、截图、录屏、读出数据等） |
| `oem screenshot` | 暂存当前扫描帧原始像素；失败时 `get_staged` 取不到或拿到旧数据，必须检查返回 |
| `oem recording` / `oem sound` | 暂存内核录屏/录音（如启用了相应 boot 参数） |
| `oem clearscreen` | 清空固件帧缓冲（仅诊断） |
| `oem memmap` | 内存映射写入 loader 日志 |
| `oem slots` | 打印 loader/Android 槽位与 LUN |
| `oem setslot a\|b` | 切换槽位记录（非运行态） |
| `oem recovery` | 把活动开机菜单锁定到 Fastboot Diagnostics（USB 命令循环） |
| `oem android` | 内核未运行时切换到 Android 槽并复位 |
| `oem ufs` / `oem read` / `oem peek` / `oem rawdisk` / `oem dsu` | 只读诊断与存储工具；不是日常测试入口，写入类命令未经确认不要执行 |
| `reboot` / `reboot-bootloader` | 冷复位 / 进入 LK fastboot；运行内核时优先 `oem stop` 后再决定 |

Fastboot 工具常见陷阱：某些版本在远端返回 `FAIL` 时仍可能退出码 0；`marsauto`/`device.py`
同时检查退出码和输出里的 `FAILED`。手动执行时也要看输出字符串。

### 4.4 rwtouch 与 hostcmd 通道

`rwtouch server` 读 `kern.hakios.hostcmd`（`SEQ TEXT`）并执行步骤，输出进内核日志并包裹
`hostcmd: seq N start` / `hostcmd: seq N exit RC`。`marsauto.py send()` 先发 `oem sh` 拿到
序号，再在日志中等待该序号退出；序号错位直接报错。完整步骤见
`userland/userland/src/rwtouch.c` 文件头与自动化手册 §4。

- `cmd` 正文 ≤119 UTF-8 字节、单行；`rwtouch server` 单线程，含 `argv[0]` 最多 40 个参数（步骤本身 ≤39 个词）。
- 输出取回依赖内核日志环，步骤输出不要过长；`ps`/`ls` 等列表步骤注意默认条数上限。
- 不要在 rwtouch 命令里写 shell 语法（没有 shell）；`oem` 也不是设备侧命令。

## 5. 读取日志和截图

### 5.1 日志

```sh
python darwin/tools/marsauto/device.py log out.log
python darwin/tools/marsauto.py log ...     # 在 .auto 脚本里：log NAME
```

或手动：

```sh
fastboot -s xnuloader oem log
fastboot -s xnuloader get_staged out.log
```

- 内核日志布局：256 KiB 启动头 + 1 MiB 环；loader 日志 32 KiB；组装缓冲 2 MiB。内核返回后
  loader 已经把返回瞬间的日志快照放进暂存区，**先 `get_staged NAME.returned.log` 再 `oem log`**
  才能保留返回瞬间；`oem log` 会把 loader 后续日志增长写进组合，极端情况下挤掉旧内核日志。
- `result` 离开 `running` 后先保存快照日志，再决定 `stop`/`reboot`；不要先做大传输覆盖暂存。
- 内核运行时 `oem log` 读取实时环；环滚动后早期 `refused` 等行会丢失，长轮次用 `check`
  多次检查或依赖 `marsauto` 的 `remember()` 坏行留存。日志出现 `== XNULOADER run (usb) ==`
  且 kernel 条目大小与 manifest 不一致时，说明设备跑回了旧载荷，本轮结果作废。
- 拉取日志失败（超时/空文件/`FAILED`）必须当作失败处理，不能当成"没有错误"。

### 5.2 截图

```sh
python darwin/tools/marsauto/device.py shot out.png
python darwin/tools/marsauto.py ...         # 脚本里：shot NAME
```

手动顺序：

```sh
fastboot -s xnuloader oem screenshot
fastboot -s xnuloader get_staged out.raw
fastboot -s xnuloader getvar screen         # 之后读取；例：screen: 1320 2868 5312
```

- mars 桌面实际扫描帧是 **1320×2868，stride 5312**（BGRX/BGRA）；不是面板逻辑尺寸
  1440×3200，也不是 1440×3200×4 的 5760。`marsauto`/`device.py` 先校验
  `len(raw) == stride * height`，再按 BGRA 解码 PNG。
- `getvar screen` 在 `oem screenshot` 之前读会拿到上一次截图或固件默认几何，导致错位/花屏。
- 原始 `.raw` 仅作为中间文件；PNG 生成后删除。需要保留多张时用 PNG/JPG，不长期留 raw。

## 6. 故障定位与恢复

先运行 `python darwin/tools/marsauto/device.py state`，按 `result`/`boot-menu`/USB 枚举分支：

| 观测 | 含义与下一步 |
| --- | --- |
| 不在 `fastboot devices` | 设备在 Android、LK、关机或没电。`adb devices` / LK `fastboot devices` 查身份；回 §3 进入 loader。设备离线时按 `CLAUDE.md` 转静态分析与主机侧工作，不空等。 |
| `result: idle`，`boot-menu: off` | 空闲 loader，可直接 `stage`/`oem run`。 |
| `result: idle`，`boot-menu: active` | 开机菜单倒计时中；`device.py recovery`（`oem recovery`）锁定 Fastboot Diagnostics，再 `stage`。 |
| `result: running ...` | 内核仍在运行；`oem log`/`oem screenshot` 可用，`oem android` 被拒绝。正常收尾用 `oem stop`（等约 40 秒保存数据卷），或运行脚本 `--stop`。 |
| `result: returned ...` | 内核已返回；先 `get_staged` 取返回快照，再取 loader 组合日志；随后可 `--stop` 收尾、上传下一份载荷或 `oem android`。 |
| `result: hung ...` | 内核心跳超时/卡住；先保存日志（`get_staged` 快照优先），核对 GPU 资源保留；需要时 `reboot` 冷复位后再上传。 |
| `result: checkpoint ...` | 以检查点方式返回；保存日志，确认是调试期望还是意外停止。 |
| `result: early-exception ...` | 内核入口早期异常；日志有 ESR/ELR/FAR/LR/SP，先保存日志，结合 `slide` 符号化。 |
| `result: not-started` / `no-such-core ...` | 内核未启动/目标核未起来；保存 loader 日志，确认启动参数和 `bootcpu=7`。 |
| `oem stop` 后长时间仍 `running` | 内核可能在保存 `/private/var`（约 40 秒）或驱动卡住；等待 120 秒上限，期间间隔取日志，不要循环刷命令；仍不返回则保存日志后 `reboot`（`device.py reboot --force`，可能跳过数据卷保存）。 |
| `hostcmd: seq N exit` 一直不出现 | rwtouch 步骤卡住（`read` 永不返回）、步骤太多或 server 已退出。保存 `.timeout.log`，检查 `hostcmd: server ready` 和输出；超时可调 `--cmd-timeout`，必要时 `--stop` 退 loader。 |
| `no sequence number in the oem sh reply` / `seq ... expected ...` | loader 回复格式异常或有外部进程动过邮箱；停掉其他 fastboot 进程，重进一轮，仍失败时更新 loader 镜像。 |
| 截图与屏幕不符/花屏 | 确认 `getvar screen` 是截图之后读取、`len(raw)==stride*h`，并对照 `device.py state` 的 `screen`；真机实际扫描帧 1320×2868 stride 5312。 |
| 低电量 / 净放电 | 立即停止高耗能操作并 `device.py android` 回 Android 充电到 ≥20%（墙充优先）。不要试图在 iOS 低电状态硬撑。 |
| `oem android` 返回 FAILED | 检查是否仍有内核在跑（先 `stop`）；或当前不在空闲 loader。看 `device.py state` 的 `result` 与 `product`。 |
| Android 不进系统 | LK 槽位/启动状态检查：`fastboot getvar current-slot`、`slot-successful:*`/`bootable`（按 LK 支持情况），必要时回 loader `oem setslot b` + `reboot`。软件方法都失败后再请用户按电源+音量下进 LK，并先记录软件恢复尝试。 |

恢复要求：

- 需要人按键的恢复动作按 `CLAUDE.md` 约束控制：先记录软件恢复失败的结果，合并提示，避免无人值守
  设备停在需要按键才能离开的状态。
- 设备处于 `hung`/`early-exception` 等异常终态时保留原日志和 quick 现场，不覆盖旧日志；新轮次
  用新标签/新文件名。
- 不确认分区归属时禁止 `fastboot flash`、`oem rawdisk`、`oem dsu patch` 等写操作。

## 7. 四阶段验收与图像审阅

| 阶段 | 本轮需要取得的证据 |
| --- | --- |
| loader 已运行 | `getvar product` = `xnuloader`，`board` = `mars`，`version` = `0.5`，`result` 可读，`device.py state` 正常 |
| 内核已运行 | 启动日志有 `== XNULOADER run (usb) ==` / `XNULOADER v3`，`getvar result` = `running ...`，随后 `hostcmd: server ready` |
| 系统卷与小镜像就位 | 日志出现 `md0`/`raid` 或 `flashboot.apfs`、`/hakios` 挂载、`root_apfs=ufs_darwin`、`ufs=2` 的切根/挂载记录，launchd 启动 |
| SpringBoard 与桌面已显示 | `System shell connected`、SpringBoard/backboardd 稳定无重启；`oem screenshot` 截图可见桌面、图标、状态栏；`backlight: board mars, backend dcs` 和电池日志正常 |

图形交互轮次还要：

- 打开每张截图逐张审阅（完整屏 + 关键区域），记录可见画面、异常区域和阶段；自动 `health` 只覆盖
  日志模式，不能替代图像审阅。
- 检查三类运行态稳定性：进程反复重启（`No system apps remain` / PID 变化）、GPU 停转
  （`submissions closed` / `AnnibaleGPU client refused`）、整屏亮暗交替（对比同轮多张截图或
  录屏）。前两类由 `health`/`report` 覆盖，亮暗交替需看图或录屏。
- 短暂异常若截图未覆盖，记录"本次未捕获"及实际覆盖范围，再调整触发动作/采样相位；每批最多
  3 轮、单变量推进。

## 8. 启动参数与开关（mars 当前基线）

`run-auto.bin` 的 `cmdline` 随构建产物写入 manifest；2026-12-22 的基线包含：

```
debug=0x8 lowdma=0xaf500000 lowdma_mb=128 rd=md0 hv_wdt_pet=1 epoch=... -v
systrace=0 cpumask=0xf bootcpu=7 gpu=1 metal=1 adreno_speed=9 fb_hz=120 fb_scan=1
wifi=0 cpufreq=1 ddr=2 thermal=2 th_trip=800 th_clear=740 adsp=0 sound=0 cam=0
haptic=0 sensors=0 backlight=2 touchscreen=1 buttons=1 battery=1
launchd_unsecure_cache=1 root_apfs=ufs_darwin ufs=2 ufs_native=1 ufs_write=1
var_store=1 var_save_ms=60000
```

- `gpu=1 metal=1 adreno_speed=9`：Adreno 660 / Arcturus（或当前引擎）Metal；`adreno_speed`
  控制最高档位。
- `fb_hz=120 fb_scan=1`：面板 120 Hz、直接扫描输出。
- `cpufreq=1 ddr=2 thermal=2 th_trip=800 th_clear=740`：EPSS 调频、DDR、温控阈值（800=80 °C
  附近限制，具体换算看 `drivers/board/cpufreq.c` / `thermal.c`），测试不要触发九十多度。
- `backlight=2`：DCS 背光面板驱动；`hw.backlight.level/shown/raw` 可经 rwtouch `sysctl` 读写。
- `touchscreen=1`：ST FTM5 触摸（真实触摸需手指；合成触摸走 `/dev/hakios-touch`）；`buttons=1`
  已启用 PMIC 按键（`features` 加 `buttons-pmic`），物理按键验收仍需真人按压；`battery=1` 读
  UEFI/电量计。
- `root_apfs=ufs_darwin ufs=2 ufs_native=1 ufs_write=1 var_store=1 var_save_ms=60000`：系统卷
  在 UFS `darwin` 分区、原生 UFS 驱动、`/private/var` 持久化到后 8 GiB 区域（两槽位循环保存）。
- 当前 `wifi=0 adsp=0 sound=0 cam=0 haptic=0 sensors=0`：这些子系统尚未作为日常测试基线启用；
  不要在同一轮里悄悄打开，必须单独成轮并记录。
- `buttons` 已从 `buttons=0` 改为 `buttons=1`；旧 `run-auto.bin` 可能仍是 `buttons=0`，以
  `cycle.py` manifest 里的 `cmdline` 为准。

`rc.jobs.auto` 的动作是固定的：解锁、点掉 Shader Cache HUD、启动 `rwtouch server`。需要改动作时
重新构建根盘/`root26-auto.apfs`，不要试图在运行中热替换（`/hakios` 来自 staging 的 RAM 镜像）。

## 9. 常见失误

- 把 `marsauto.py`（文件）和 `marsauto/`（目录套件）混淆；`cycle.py`/`device.py` 在目录里，
  `marsauto.py` 在上一级。
- `getvar screen` 在 `oem screenshot` 之前读，或继续用 K90 的 1156×2510 或 1440×3200×4 几何。
- 内核返回后先 `oem log` 再 `get_staged`，丢掉返回瞬间快照。
- 内核运行中直接 `oem android` 或未等 `oem stop` 保存完成就断电/拔线。
- 并发运行两个 fastboot 客户端；或在未确认设备身份时向错误序列号发命令。
- 手动发送超长 `oem sh`（>119 字节）或整条 fastboot 命令 >511 字节，触发 DWC3 端点异常。
- 把 `fastboot` 退出码 0 当作成功而不检查 `FAILED` 文本。
- 低电量仍启动 iOS；PC USB 供电不足时 `charging=1` 仍可能净放电。
- 用 `oem rawdisk`/`flash` 等写命令"快速恢复"；存储写入必须有明确的 GPT 分区归属核对。
- 结果只看脚本返回码，不看 `health` JSON 和实际截图；空日志或拉取失败当成 PASS。
- 真机结果、构建产物和文档不一致时，以本轮 manifest、payload/cmdline、设备日志和原始截图为
  准，不凭记忆或旧截图判断。

## 10. 相关文档与清理

- [自动化测试手册](README.md)
- [排查与协作手册](debugging-and-collaboration.md)
- `E:/hackios/mars-data/hakios-port/RESULTS.md`：本轮/历史真机结果与产物清单。
- `../README.md`（`darwin/README.md`）：Darwin 用户态与小镜像构造。
- `../../../arch/arm64/boot/README.md`：loader、`mkpayload.py`、`mkboot.py` 与 `make check`。
- 轮次产物保留规则见 `E:/hackios/CLAUDE.md`：保留结论报告、manifest、关键截图与未结故障材料；
  中间 `.raw`、`.part`、重复镜像和临时日志按批清理；原始串口流在结论摘录进 Markdown 后可删。
