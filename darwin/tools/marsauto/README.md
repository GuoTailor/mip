# mars 无人值守 UI 自动化测试手册

本目录的脚本在没有手指操作手机的情况下完成 HackiOS（iOS 26，`mars` / Xiaomi 11 Pro / SM8350）
的桌面测试：宿主机经驻留 loader `xnuloader` 的 `oem sh` 命令邮箱把 `rwtouch` 步骤交给 iOS 里的
`rwtouch server`，再经 fastboot 取日志和截图，结束后按 `CLAUDE.md` 的健康规则判定。
真机操作与恢复见[真机调试手册](device-test-playbook.md)，排查方法与协作约束见
[排查与协作手册](debugging-and-collaboration.md)。K90 的参考实现见
`hackios-redmi-k90-annibale/tools/k90auto/README.md`，本项目不复用它的设备命令。

更新日期：2026-12-22。设备状态、产物哈希以本轮 `manifest` 和
`E:/hackios/mars-data/hakios-port/RESULTS.md` 为准。

## 1. 前提与产物位置

- `mars` 通过 USB 连接宿主机。宿主机需要 Python 3.11 或更新版本、`fastboot`（Android
  platform-tools 37 已验证）、从 Android 进入 LK 时需要 `adb`。
- Android 在 B 槽，loader 在 A 槽 `boot_a`；自动化轮不刷写手机存储，用
  `fastboot boot` 从 RAM 启动带 `--usb` 的 loader 镜像，或使用 A 槽已刷好的开机菜单镜像并
  进入 Fastboot Diagnostics（见真机手册 §2、§3）。
- 生成物在 `E:/hackios/mars-data/hakios-port/auto-build/`（Git 忽略）：
  - `bootmenu-auto.img`：Android/LK 的 `fastboot boot` 镜像，内含带 `usb=1` 的 XNUP
    载荷，loader 直接进入 USB recovery 命令循环，不改动 A 槽。
  - `run-auto.bin`：本轮测试载荷（XNUP）。条目为 `kernel`、`ramdisk`（`root26-auto.apfs`，
    挂载 `/hakios`）、`resident`（`flashboot.apfs`，`md0`）和 `cmdline`。由 `marsauto.py`
    上传后 `oem run`。
  - `root26-auto.apfs`（4 MiB）：内含 `rc.jobs.auto` 与 `/hakios/bin/rwtouch`。
- `rc.jobs.auto`（`darwin/userland/rc.jobs.auto`）开机的动作：`oslog --boot`，
  等 50 秒后从底部上滑解锁（`swipe 0.5 0.985 0.5 0.3 200`），等 5 秒点掉 Arcturus Shader
  Cache 的 Hide（`tap 0.678 0.382`），再等 5 秒启动 `/hakios/bin/rwtouch server`。
  日志出现 `hostcmd: server ready` 才算就绪。
- 输出目录默认 `E:/hackios/mars-data/hakios-port/uitest`（`marsauto.DEFAULT_OUT`）。一轮产生：
  `<NAME>.log` 最终日志、`<NAME>.report.txt`、`<NAME>.manifest.json`，以及脚本 `shot` 指定的
  `<shot>.png`。`cycle.py` 在开始前把载荷条目、`cmdline` 和 SHA-256 写进 manifest，
  不依赖文件名判断跑的是哪份内核。

## 2. 工具组成

| 文件 | 作用 |
| --- | --- |
| `../marsauto.py` | 核心会话工具：`run` / `shell` / `health`。单进程串行 fastboot；`stage` → `oem run` → 等 `hostcmd: server ready`；发 `oem sh` 并在日志里按 `hostcmd: seq N start/exit` 取回输出；抓日志和截图；按健康规则检查。 |
| `cycle.py` | 单轮无人值守入口。校验 XNUP 载荷与脚本、读 `getvar battery` 做 20% 门限、`boot-menu` 处于倒计时时发 `oem recovery` 锁定、一次开机连续跑多个 `.auto`、结束后强制健康门限、写 report/manifest。默认留在 iOS 运行态，`--stop` 才收尾。 |
| `device.py` | 排查/恢复辅助：`state`、`battery [--min N]`、`log OUT`、`shot OUT.png`、`recovery`、`stop [--wait SEC]`、`android`、`reboot [--force]`。 |
| `../uitests/*.auto` | 现成场景：`smoke.auto`、`brightness.auto`、`power_slider.auto`。坐标按 0～1 归一化，针对 mars 面板。 |
| `tests/test-tools.py` | 离线单元测试：用假 fastboot 设备覆盖载荷校验、电量门限、健康门限、收尾、菜单锁定、日志/截图与恢复拒绝路径，不连接手机。 |

`../marsauto.py`（文件）和 `marsauto/`（目录）名称相近：核心工具是
`darwin/tools/marsauto.py`，本手册对应的套件在 `darwin/tools/marsauto/` 下。

## 3. 快速开始

在仓库根目录 `E:/hackios/hakios-xnu-kernel` 执行（Git Bash 或 PowerShell）：

```sh
# 1) 离线自检，不需要手机
python darwin/tools/marsauto/tests/test-tools.py

# 2) 从 Android 进入 loader（设备在 Android 安全模式/正常模式均可）
adb -s <ANDROID_SERIAL> reboot bootloader
fastboot devices                      # 确认 LK 的序列号
fastboot boot E:/hackios/mars-data/hakios-port/auto-build/bootmenu-auto.img
# 等数秒，直到 fastboot devices 出现 xnuloader
python darwin/tools/marsauto/device.py state

# 3) 单轮：同一开机连续跑多个场景（默认完成留在 iOS 桌面）
python darwin/tools/marsauto/cycle.py ui-full \
  --script darwin/tools/uitests/smoke.auto \
  --script darwin/tools/uitests/brightness.auto \
  --script darwin/tools/uitests/power_slider.auto
# 产物：E:/hackios/mars-data/hakios-port/uitest/ui-full.{report.txt,manifest.json,log,png}

# 4) 只需一轮并退回 loader（会等 /private/var 保存完，约 40 秒，最多 120 秒）
python darwin/tools/marsauto/cycle.py ui-smoke --script darwin/tools/uitests/smoke.auto --stop

# 5) 直接用 marsauto.py（无电量门限/报告；脚本自己负责 check）
python darwin/tools/marsauto.py run ui-smoke \
  --payload E:/hackios/mars-data/hakios-port/auto-build/run-auto.bin \
  --script darwin/tools/uitests/smoke.auto
python darwin/tools/marsauto.py shell ui-shell \
  --payload E:/hackios/mars-data/hakios-port/auto-build/run-auto.bin
python darwin/tools/marsauto.py health E:/hackios/mars-data/hakios-port/uitest/ui-smoke.log --json
```

`cycle.py` 常用参数：

| 参数 | 默认 | 说明 |
| --- | --- | --- |
| `--payload FILE` | `E:/hackios/mars-data/hakios-port/auto-build/run-auto.bin` | XNUP 载荷；必须是 `XNUP` 魔数、条目不越界、含 `kernel`、总量不超过 loader 的 `0x04000000` 限制 |
| `--script FILE` | 无 | 可重复，同一开机按顺序执行；每个脚本的 SHA-256 和预期截图名写入 manifest |
| `--out DIR` | `marsauto.DEFAULT_OUT` | 产物目录 |
| `--min-battery N` | `20` | 低于 N% 在预检阶段拒绝启动；`0` 跳过电量门限（不用于无人值守） |
| `--boot-timeout SEC` | `300` | 等 `hostcmd: server ready` 的上限 |
| `--cmd-timeout SEC` | `45` | 单条 rwtouch 命令等待 `hostcmd: seq N exit` 的上限 |
| `--poll SEC` | `1.0` | 实时日志轮询间隔（每次拉取完整日志，别调太小） |
| `--stop` | 关 | 结束时 `oem stop`，等待终态并核验 `product=xnuloader`；失败路径也执行 |

退出码：`0` = PASS（脚本、健康门限、收尾全部通过），`1` = FAIL。报告在
`<NAME>.report.txt`，结构化字段在 `<NAME>.manifest.json`。

## 4. 测试脚本 `.auto`

一行一个操作，`#` 开头为注释。`cmd` 后的内容经 `oem sh` 交给 `rwtouch server`，按 `rwtouch`
步骤解析（坐标是屏幕比例，`0 0` 左上、`1 1` 右下）：

| 行 | 作用 |
| --- | --- |
| `wait SEC` | 宿主机等待（不占设备命令） |
| `cmd STEPS...` | 发给设备执行；整行正文最多 **119 UTF-8 字节**、不得含换行，必须在一行内；输出打印到 stdout |
| `battery [MIN]` | 发 `sysctl kern.hakios.battery_soc`，低于 `MIN`% 失败 |
| `shot NAME` | `oem screenshot` → `get_staged` → `getvar screen`，保存 `<out>/NAME.png` |
| `log NAME` | 拉取实时日志保存 `<out>/NAME.log` |
| `wait-log SECONDS TEXT` | 轮询实时日志直到出现 `TEXT`；`TEXT` 不能为空 |
| `expect-log TEXT` | 当前日志（含此前快照里记下的坏行）不含 `TEXT` 则失败 |
| `expect-no TEXT` | 出现 `TEXT` 则失败 |
| `check` | 对实时日志跑健康检查，四类异常非零即失败 |
| `stop` | `oem stop`，等终态并核验 `product=xnuloader` |

`rwtouch` 常用步骤（完整列表见 `userland/userland/src/rwtouch.c` 文件头）：

```
wait SEC                           tap X Y
swipe X0 Y0 X1 Y1 [MS]             drag X0 Y0 X1 Y1 MS HOLD [GRAB]
pinch CX CY D0 D1 [MS]             flick X0 Y0 X1 Y1 MS
hold X Y MS                        zigzag X Y0 Y1 MS N [STEP]
button home|lock|volup|voldown [MS]          # 组合键：button lock volup 1500 打开电源菜单
open BUNDLE                        notify NAME
sysctl NAME [VALUE]                clock
ps                                 kill NAME
ls PATH [MAX]                      cat PATH [MAX]
b64 PATH [MAX]                     grep PATH TERMS [MAXBYTES [MAXLINES]]
rm PATH                            read          # 阻塞读触摸直到被结束，谨慎使用
```

约束与边界：

- loader 的邮箱缓冲区为 120 字节，`oem sh` 正文上限 119 字节；更长的 Fastboot 命令（尤其是
  >511 字节）可能触发 DWC3 `CompleteError` / `usb_out_lost`。不要绕过 marsauto 自行拼长命令。
- `rwtouch server` 单线程顺序执行，含 `argv[0]` 最多 40 个参数（步骤本身 ≤39 个词）；单条命令不要塞太多步骤。
- 每条命令的序号由 loader 递增，marsauto 要求返回值等于 `self.seq + 1`；出现序号错位会直接报错，
  不会猜测继续。单轮会话内不要从其他主机进程发 `oem sh`。
- 输出靠内核日志里的 `hostcmd: seq N start` / `hostcmd: seq N exit RC` 界定；`read` 永不返回，
  会让后续命令全部超时，只能 `stop` 结束这一轮。
- 脚本失败会中断后续行；`cycle.py` 仍会尝试保存日志、跑健康检查和执行 `--stop` 收尾。

场景示例（`uitests/power_slider.auto` 的写法）：

```
wait 3
shot power-before
cmd button lock volup 1500
wait 3
shot power-menu
log power-menu
cmd drag 0.28 0.169 0.45 0.169 800 0 100
cmd drag 0.45 0.169 0.28 0.169 800 0 100
wait 2
shot power-after
cmd tap 0.5 0.805
wait 2
shot power-closed
check
expect-no "ArcturusEngine"
```

新场景放到 `darwin/tools/uitests/`，先确保坐标来自实际截图；不要用方法交换或固定纯色验证掩盖
渲染错误。

## 5. 健康判据与判读

`marsauto.health_report()` 在 `CLAUDE.md` 规则上统计：

| 键 | 模式 | 是否硬失败 |
| --- | --- | --- |
| `refused` | `ArcturusEngine[...]: refused:` | 是 |
| `system_app_restart` | `No system apps remain` | 是 |
| `gpu_closed` | `submissions closed` | 是 |
| `gpu_client_refused` | `AnnibaleGPU client refused` | 是 |
| `crash` | `hakios: crash ` | 只计数（已知 gpsd/kbd/GeneralMapsWidget 循环） |
| `shell_connected` | `System shell connected` | 只计数 |
| `fps_samples/fps_min/...` | `fps: ... a second while moving ... longest ...` | 只统计 |
| `underruns_total` | `N underruns` | 只统计 |
| 空日志 | `empty_log` | 是 |

- `Session.remember()` 把每次快照里的坏行留存；`health_text()` 把当前日志与曾出现的坏行合并，
  防止 1 MiB 内核日志环滚动后早期拒绝被漏掉。`cycle.py` 在收尾前再跑一次健康门限。
- 进程反复重启、GPU 停转（`submissions closed`、`AnnibaleGPU client refused`）之外，
  `CLAUDE.md` 还要求留机前看整屏是否亮暗交替；这一步只能审阅截图，自动化计数不能替代。
- 健康检查通过只说明该日志覆盖的窗口内没有命中这些模式；无崩溃或单张截图正常不代表渲染正确。
  涉及渲染/显示的轮次必须打开 `shot` 的 PNG 逐张检查：桌面组件、控制中心、电源菜单、Settings 等。
- 离线复判：`python darwin/tools/marsauto.py health <log> [--json]`；`cycle.py` 的 report 里带
  完整 health JSON 和问题列表。

## 6. 日志与截图

- 日志：`oem log` 把 loader 日志（32 KiB）与内核日志拼进暂存区，`get_staged OUT` 才传到主机；
  内核日志为 256 KiB 头 + 1 MiB 环。轮询在每次 `cmd` 等待和 boot 等待中发生，默认 1 秒一次，
  单次可达约 1.25 MiB，持续高负载轮次注意 USB 占用。
- 内核返回或 `hung` 后，loader 在返回路径已把内核日志快照放进暂存区。需要保留返回瞬间时，先
  `fastboot -s xnuloader get_staged NAME.returned.log`，再执行 `oem log` + `get_staged NAME.loader.log`；
  手工调试时不要颠倒。`device.py log OUT` 走标准的 `oem log` → `get_staged` 路径。
- 截图：`oem screenshot` 阶段数据 → `get_staged` → **之后** 再 `getvar screen`。loader 的
  `getvar screen` 返回上一次 `oem screenshot` 的宽、高、每行字节数；mars 实际扫描帧为
  `1320 2868 5312`，不是 1440×3200×4 或 5280。`marsauto` / `device.py` 校验
  `len(raw) == stride * h`，按 BGRA 解码写 PNG，临时 `.part` 文件在 `finally` 清理。
- `oem screenshot` 把最后显示的 WindowServer surface **指针**交给 `get_staged`，不拷贝也不锁住。
  在 Liquid Glass / 动画持续重绘时，USB 读取可能读到正在被下一帧写入的 surface，PNG 会出现
  局部缺失或错位（不是屏幕闪烁，也不是渲染拒绝）。2026-12-22 验证：录制 2840 帧扫描帧顶部
  滑块全部完整，而同一画面连续两次 `get_staged` 文字像素不同。判断动画/玻璃元素是否真的
  闪烁或丢帧，要用内核录屏（boot-arg `rec_secs=... rec_step=8 rec_ring=1`，返回后
  `fastboot oem recording` + `get_staged`，`tools/recording.py` 分析），不要把单张
  staged-pointer 截图当作帧证据。
- `shot NAME` 的 PNG 直接落在输出目录；截图审阅规则见[真机调试手册 §5、§7](device-test-playbook.md)。

## 7. 电池与高耗能约束（必须遵守）

- 开始每轮前读 loader 的 `getvar battery`：`<soc_percent> <voltage_mv> <current_ma> <charging>`，
  例：`battery: 15 3886 -182 1`。`cycle.py` 默认低于 **20%** 直接拒绝启动；`--min-battery 0`
  只用于有人值守的对照，不用于无人值守。
- mars 上电池电流为负表示充电、正表示放电；PC USB 供电可能入不敷出（历史上出现过
  `charging=1` 但净放电导致 iOS 待机停机）。低电量或 `charging=0` 时：停止测试，
  `python darwin/tools/marsauto/device.py android` 回到 Android，在 Android 充到 ≥20%
  （优先墙充）后再启动 iOS 轮次。`cycle.py` 会把 `charging=0` 和正电流打印为提示。
- 高耗能状态（相机、屏幕高亮度、GPU 满载/电源菜单模糊）只在测试动作期间保持；单项完成即退出
  应用、亮度回常规档位；连续诊断轮之间回到桌面待机。
- 测试音、音乐或主动振动需先向用户说明时长/音量/强度并取得同意；能用日志或
  `/dev/hakios-audio` 静默判读的优先静默。
- 默认一轮结束后留在 iOS 运行态供观察；换载荷、开下一轮或收尾时用 `--stop`（`oem stop` 会同步并
  保存 `/private/var`，约 40 秒，脚本最多等 120 秒），成功后核验 `result` 为终态、`product:
  xnuloader`。mars loader 没有 K90 的 `idle`/常驻区为空查询，常驻 `flashboot.apfs` 留给下一份
  staged 载荷，这是与 `CLAUDE.md` 三项校验对应的 mars 差异。

## 8. 一轮无人值守流程与验收

1. 设备进入 xnuloader（真机手册 §3）；确认没有其他主机进程在操作同一设备。
2. `cycle.py` 预检：XNUP 校验、脚本存在、设备身份、电量门限、活动开机菜单发 `oem recovery`。
3. `stage`（若上一轮还在 running 会先保存 `<NAME>.previous.log` 并 `oem stop`）→ `oem run` →
   等 `hostcmd: server ready`。
4. 同一次开机依次跑所有 `--script`；每个 `cmd` 等待 `hostcmd: seq N exit 0`。
5. 收尾前做健康门限；失败也保存日志。默认留在 iOS；`--stop` 执行终态收尾。
6. 写 `<NAME>.manifest.json`、`<NAME>.report.txt`，退出码给出 PASS/FAIL。

留机前最少确认：

- report 的 `health`：`refused=0`、`system_app_restart=0`、`gpu_closed=0`、`gpu_client_refused=0`；
  同时看 `crash` 是否有新增已知项之外的内容。
- 打开本轮截图确认整屏内容，无亮暗交替、黑块/白框/空图标；需要与基线比对时保存并对照。
- `manifest.device_after` 的 `result` 仍为 `running`（留机）或 `returned`（`--stop`），电量不低于门限。

## 9. 常见失误与排错

| 现象 | 原因 / 处理 |
| --- | --- |
| `xnuloader is not on USB` | 设备在 Android/LK、关机或没电。`adb devices` / `fastboot devices` 查身份；按真机手册 §3 进入 loader；别空等。 |
| `preflight battery check` | 电量低于门限或 loader 未报告电量。回 Android 充电；旧 loader 不认 `getvar battery` 时报错，不要直接跳过门限。 |
| `getvar result` 失败 / `boot menu is still active` | USB 枚举中或菜单倒计时。重试 `device.py state`；`boot-menu: active` 时 `device.py recovery` 或让 `cycle.py` 自动发 `oem recovery`。 |
| `stage` / `oem run` FAILED | 载荷格式或大小不对、loader 不在空闲、上一个内核仍占用资源。看 `device.py state` 的 `result` 与日志。 |
| 等 `hostcmd: server ready` 超时 | `rc.jobs.auto` 没跑起来、解锁失败、`rwtouch` 缺失或内核没到 SpringBoard。先看 `<NAME>.log` 的 `System shell connected` / `hostcmd` 行；必要时回 Android 重新构建根盘。 |
| `host command must be one line of at most 119 UTF-8 bytes` | 缩小 `cmd` 步骤或拆成多条 `cmd`；中文/非 ASCII 按 UTF-8 字节计。 |
| `host command mailbox is at seq N, expected M` | 有外部进程发过 `oem sh` 或载荷重开。停止其他 fastboot 进程，重跑一轮。 |
| `payload returned ... before hostcmd seq N finished` | 内核提前退出或崩溃。看 `device.py state` 的 result（`early-exception` 等）和日志。 |
| `timeout waiting for hostcmd seq N exit` | rwtouch 步骤卡住（`read`、长 `wait`）或 server 死；看 `<NAME>.timeout.log`。超时可调 `--cmd-timeout`。 |
| `staged screenshot is N bytes, but ...` | 截图与 `getvar screen` 不一致（帧切换中或 loader 版本差异）。重拍；仍失败时用 `device.py state` 看 screen 和 result。 |
| `timeout waiting for log text` / `empty_log` | 日志环滚掉、拉取失败或日志为空。缩短 `wait-log` 文本窗口、提高拉取及时性；用 `device.py log` 自检。 |
| 截图像 1440×3200 或花屏 | 用了旧的固定 stride/宽高。`marsauto`/`device.py` 已改为先 `oem screenshot` 后 `getvar screen` 并校验字节数；不要手写固定 5280。 |
| `oem stop` 返回后仍在 `running` | 内核正在保存 `/private/var`（约 40 秒）或驱动卡住。等待到 120 秒上限，期间可抽一份日志；不要反复发命令。 |
| `oem android` 被拒绝 | 内核还在运行；先 `device.py stop`。 |
| 同一设备命令时快时慢/超时 | 有第二个进程并发 fastboot。同一设备只允许一个命令流；先停掉其他脚本。 |

## 10. 离线检查与产物清理

- 离线测试：`python darwin/tools/marsauto/tests/test-tools.py`（当前 12 项）。脚本改动后先跑它。
- 保留：结论材料（`RESULTS.md` 摘录、`*.report.txt`、`*.manifest.json`、关键截图、未结故障日志）。
- 删除：`*.part`、`*.raw`、`*.raw.json` 等中间文件；一轮长串口/实时日志在结论摘录进 Markdown 后
  可删，不依赖 Git 忽略目录长期留存；本批临时目录在结束后回收。
- 截图需要批量留存时把 PNG 转 JPG（`sips -s format jpeg` 或 `ffmpeg`）再删原 PNG。
- 更多排查方法见[真机调试手册](device-test-playbook.md)与[排查与协作手册](debugging-and-collaboration.md)。
