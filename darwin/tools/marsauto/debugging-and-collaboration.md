# mars 项目排查与协作手册

本手册记录 mars（Xiaomi 11 Pro，SM8350）HackiOS 移植中可复用的排查方法、证据边界、存储安全与协作
约束。当前命令见[真机调试手册](device-test-playbook.md)，自动化工具见[自动化测试手册](README.md)。
K90 的对应手册是 `hackios-redmi-k90-annibale/docs/plan/debugging-and-collaboration.md`，方法相通，
设备路径和命令以本项目为准。工作区强制约定在 `E:/hackios/CLAUDE.md`。

更新日期：2026-12-22。

## 1. 先定义问题和完成条件

- 接手前先读用户最近的完整反馈和本轮产物，确认目标、已授权操作、数据保护和已尝试的恢复动作。
  摘要只用于定位；设备状态、构建产物和未提交修改可能已被其他会话改变，重要判断回到实际命令、
  输出和源码。
- 把现象转换成可检查的状态：「黑屏」先分 USB 枚举、`result`、内核日志、背光/面板和扫描帧；
  「控制中心空白」对应模块元数据、能力查询（MobileGestalt `arm64e`）和进程日志；「图标灰/黑」
  对应 `iconservicesagent` 崩溃或着色器编译错误，而不是只换一张壁纸。
- 完成条件对应目标：编译成功只验证构建；`stage` 成功只验证传输；loader 身份、内核运行、系统切根、
  SpringBoard 截图和实际画面逐层验收。某层通过后继续验收依赖它的下一层。
- 用户反馈的截图/录像先关联到具体一轮、实际载荷（`manifest` 的 kernel 哈希、`cmdline`）和采集
  时刻；改了根盘、内核或启动参数后，把先前可用功能列入回归项。

## 2. 用能区分原因的实验推进

- 每轮先写竞争解释和各自预测，选能产生不同结果的检查。「没有日志」可能来自内核未执行、输出分支
  未采集、日志环滚掉或主机拉取失败；重启不能区分，检查写入点和暂存状态能区分一部分。
- 多项检查都能区分时，选副作用少、失败可恢复的一项；读已有状态能回答的先读状态。判据依赖某个
  机制留下痕迹前，先读源码验证前提（例：`oem log` 在返回后如何重组快照、`getvar screen` 何时
  更新）。
- 一次只改一个影响执行的条件，冷启动与复用状态也算条件。改了多个条件后成功只确认该组合可用。
  修正差异后分别记「差异已修正」和「原故障是否改变」；结果没变先确认修改进了运行产物
  （loader/内核/根盘/载荷条目和哈希）。
- 分段计时决定先改哪里。mars 的实例：
  - 控制中心空白：先怀疑图标资源/缓存，实际是 `slot_subtype()` 返回 `ARM64_V8` 导致
    MobileGestalt 报 `arm64e=false`，`CCSModuleRepository` 过滤掉全部模块；修能力查询后恢复，而不是
    逐个改 UI。
  - `iconservicesagent` SIGSEGV：最终定位到 AIR 前端 `guard_compute_grid()` 对 compute 着色器的
    每个 NIR 函数都执行，破坏 helper 返回块支配关系；改 `air_to_nir.c` 只在入口函数执行，
    不是捕获崩溃继续跑。
  - 电源菜单/关机滑块闪烁：日志里 `ArcturusEngine refused: a Clear of RG16Uint` 每帧重复，
    根因是 `clearWords()`/`channelsOf()` 缺整数/多通道格式；按 turnip `tu_clear_blit.cc` 补齐
    R2D 整数格式后拒绝消失，没有回退纯色管线。
  - USB 充电/电量：UEFI 协议方法多传了 `this` 参数，输出写到协议对象/栈上导致全零；去掉多余参数
    后回读正常。
  - 设置亮度滑块无效：`DBSBrightnessManager` 经 dyld 共享缓存 stub 直连 BackBoardServices，
    绕过 `__interpose`；补 `DBSBrightnessManager` 方法钩子，不走强行调用私有函数。
  - `BoardGPU` 只读 host buffer：`IOMemoryDescriptor` 写方向 hold 失败；按用户态 buffer 的同一
    语义重试只读映射并让 `client=true` 走 `getPhysicalSegment`/cache flush。
- 对照成立前检查输入和触发场景：确认测试确实跑到了要验证的路径（如 GPU 是否真由硬件执行、
  日志里 `hostcmd: seq N exit 0` 是否出现、截图是否本轮新图）。
- 故障总在某个操作附近出现时，先暂不执行该操作，在覆盖原故障窗口的时间内观察，区分时间经过和
  新增调用的影响。关键配置未知时，先找所有候选共同支持、有来源的条件，限定实验范围和退出方式。
- 最后一条日志只证明输出已执行；关键调用前后放成对标记，划分区间。异步生效时刻单独确认
  （例如 DPU flip/fence 提交完成后画面才改变，不能从请求时刻推断）。
- 能提取的解析、计算或内存操作先写主机测试，预期来自格式定义和真实输入，配置取自生产声明；
  协议测试覆盖失败后的下一步（如 `stage` 失败 → 下一次成功 `stage`/`oem run`）。
- 性能指标对应用户动作：分别测首帧等待、动画内帧间隔和长帧，整轮平均混入静止期没有意义。
  mars 的帧率基线以 `RESULTS.md` 的 `fps:` / 面板记录为准，采集时记录 GPU 档位、`fb_hz`、
  温度和亮度。

## 3. 沿实际数据追踪源码与产物

| 状态 | 为什么需要单独确认 |
| --- | --- |
| 工作区 `E:/hackios` | `hakios-xnu-kernel`（内核/loader/工具，Git）、`mars-data/hakios-port`（产物/结果）、`mars26`、`hackios-redmi-k90-annibale`（K90 参考）、`hakios-xnu-userland` 等各自独立 |
| 内核源码与构建树 | 内核修改在 `hakios-xnu-kernel` 源码中；实际内核在 Mac/Linux 构建后产出 `kernel-*.bin`，以载荷 `kernel` 条目字节数和 SHA-256 对齐，而不是文件名 |
| `darwin/tools/mkimage26.py`、`select-system.py`、`darwin/userland/root26-darwin.sh` | 决定根盘内容、`.lproj`/本地化、Metal 库、`rc.jobs`；改源码后要重建 `root26-auto.apfs` 并更新载荷 |
| `arch/arm64/boot/build.sh` + `mkpayload.py` + `mkboot.py` | loader UEFI 与 XNUP 载荷装配；`bootmenu-auto.img` 的载荷含 `loader.efi`+`kernel`+`ramdisk`+`resident`+`cmdline`+`usb=1` |
| 设备 RAM / UFS | 每轮经 `fastboot boot` 或 `stage`+`oem run` 加载；系统卷在 UFS `darwin` 分区，小镜像 `ramdisk` 在 `/hakios`，`resident` 为 `md0` |
| 日志与截图 | `oem log`/`oem screenshot` 生成的暂存数据被 `get_staged` 取回；暂存是单槽，同一时刻只对应最近一次准备 |

- 按「源码 → 构建产物 → payload 条目 → 设备日志」追踪，记录路径、SHA-256、启动参数。启动参数也是
  输入：`run-auto.bin` 的 `cmdline` 决定 GPU 档位、温控阈值、外设开关、UFS/var_store；用
  `cycle.payload_info()` 或 `manifest.json` 实读，不从旧文档抄。
- 生成器的计数与实际输出分别检查；「改了」要从产物读回验证。根盘/镜像改动只改仓库源码不一定进入
  本轮 `root26-*.apfs`，要核对本轮上传的载荷条目哈希。
- 内核镜像说明不了自己的源码：版本串可能相同；以本轮 `kernel` 条目大小/SHA-256 和构建记录为准。
  调试构建的诊断 printf（如 BoardGPU malloc 诊断）不得混入最终镜像。
- 构建树会与源码漂移；Mac 上的 `image-tree`、编译器缓存和 Arcturus 引擎缓存键
  （`ARCTURUS_ENGINE_CACHE_BUILD` 哈希 compiler/头文件/Mesa 库；改 `air_to_nir.c` 时若没有重链
  `compiler.cpp`，需要 touch 它触发重链）会决定设备实际加载的缓存。改完清理/更新对应缓存再验证。
- 产物哈希只能单向使用：相同可推出内容相同，不同不能推出源不同（不同构建机/时间可能不同）。
- 跨模块配置按生产者、格式、消费者逐段核对单位、长度、对齐、字节序和执行分支。例：UEFI charger
  协议签名、loader `getvar battery` 的十进制/负数格式、`rwtouch` 输出格式与 `marsauto.battery`
  正则、`getvar screen` 的 `w<space>h<space>stride` 与截图校验。
- 逆向和静态分析工具入口按工作区 `CLAUDE.md`：`dsc.py`、IDA Pro、`idalib-mcp`；查看共享缓存
  中的框架时注意 `idb_close` 的 `save=false`，不往被分析文件旁写 `.i64`。
- 容器/WSL 不可用时，按工作区已有工具链静态检查：`python -m py_compile`、离线 `unittest`、
  `make check`（无手机的主机检查）等；不要编造真机通过结论。

## 4. 把日志和诊断代码纳入被检查对象

- 日志有自己的执行路径：产生函数、console、内核日志环、loader 组装、主机拉取。日志为空先查输出
  分支、暂存状态和拉取是否失败，再排除原因。
- mars 路径：内核 `loader_return.c` 的 `loader_log`（256 KiB 头 + 1 MiB 环），loader 的
  `log_buf`（32 KiB）与 `out_buf`（2 MiB）在 `oem log` 时组合；`get_staged` 只发送最近一次
  `oem log`/`oem screenshot`/`oem recording` 等准备的暂存。`oem log` 失败或超时要显式报错，
  不能返回空串当成「无错误」。
- 返回路径的快照：内核返回/`hung` 后 loader 已把日志快照放进暂存区；保存证据时先 `get_staged`
  再 `oem log`。`oem log` 在 `result` 为终态时可能重新组合 loader 日志，极端情况下挤掉旧内核
  部分。
- 用「没有错误」排除原因前，确认检查已执行、覆盖了失败阶段，并且在复位/收尾前取得结果。
  长时间运行要防 1 MiB 环滚动；`marsauto.Session.remember()` 保存曾经出现过的坏行，
  `cycle.py` 在收尾前跑健康门限。空日志直接失败。
- `health_report` 四类硬失败对应 `CLAUDE.md`：`ArcturusEngine refused:`、`No system apps remain`、
  `submissions closed`、`AnnibaleGPU client refused`；`hakios: crash ` 当前只计数（已存在
  gpsd/kbd/GeneralMapsWidget 已知循环），分析时要核对新增的后缀，不要把已知循环当作本次改动引入。
- 诊断会占用时间、改变调度或访问硬件；临时高频日志/printf 只放在诊断构建，定位后移除或保留开关。
  `BoardGPU` 诊断打印曾只用于定位 `gpuMakeMemory`/`gemNew` 失败，最终内核没有这些行。
- 采集和复判用主机的 `device.py`/`marsauto.py`，不在多个终端并发运行 fastboot；保存原始日志和
  截图后再分析。截图要实际打开看，日志计数不能代替图像审阅。

## 5. 用状态和资源归属理解设备行为

Android、LK fastboot、驻留 loader 和 XNU 是不同执行环境；切换后重新枚举并查询身份，loader 是
`xnuloader`，Android/LK 使用各自序列号。loader 与 XNU 在不同 CPU 上并行运行，共享中断控制器、
定时器、内存和固件资源。

- **命令邮箱**：loader 写 `running_live->cmd` 后递增 `cmd_seq`；内核 `hakios_host_command()` 用
  双读序号保证一致；`rwtouch server` 单线程轮询并执行。邮箱是单写者单消费者，同一时间只能有一个
  主机命令流，不要从第二个进程发 `oem sh`。
- **暂存区**：`oem log`/`oem screenshot`/`oem recording`/`oem sound`/`oem read`/`oem peek`/
  `menu raw` 都改写 `staged_data/staged_len`；`get_staged` 必须紧跟对应准备命令，成对、串行。
- **结果状态**：`last_result` 初始 `idle`；`oem run` 置 `running`；内核返回/异常/检查点写
  `returned`/`hung`/`early-exception`/`checkpoint`/`not-started`/`no-such-core`/`selftest-ok`。
  `getvar result` 的空值/解析失败不能当成内核已返回；`marsauto.running()` 只在值为 `running`
  或未知时当运行中。
- **开机菜单**：倒计时期间也回答 `result: idle`，用 `getvar boot-menu` 区分；`oem recovery`
  能把菜单锁定为 Fastboot Diagnostics。`oem android` 在内核运行时被拒绝。
- **电源与数据卷**：`oem stop` 后内核先同步并保存 `/private/var`（mars 约 40 秒）再返回；这期间
  仍答 `running`，等待上限 120 秒。设备状态会决定下次启动进入 A 槽菜单还是 B 槽 Android。
- **USB**：`oem sh` 正文 ≤119 字节；>511 字节的 fastboot 命令有 DWC3 `CompleteError` 风险；
  超时可能留下未完成的 USB DMA/端点状态，先看 [USB 恢复经验]（K90 文档中的通用部分）和实际
  枚举结果，不连续乱发命令。
- **GPU/显示资源**：带 GPU 的返回可能要求保留内存/映射直到复位（`adreno8_quiesce`/
  `retained until cold reset`）；确认可以释放前不要复用内存或覆盖载荷。电源、时钟、背光、触摸、
  按键各有自己的开关/状态来源，软件写入成功不等于硬件生效；读回和画面验收分别做。
- **恢复能力是完成条件**：实验前准备下一版载荷、日志采集和恢复入口；失败先保存现场。`hung`/
  `early-exception` 等异常终态保留原始日志，不盲目覆盖；需要按键的恢复先记录软件恢复失败结果。

## 6. 存储安全

- mars GPT：`darwin` 系统分区在 UFS `sda35`（4096 字节扇区，first LBA 55552768，last LBA
  61844223，type `1B81E7E6-...`），板级 `arch/arm64/boot/dts/mars/board.dts` 的 `storage { }`
  记录 GUID/LBA 和 `write-first = <2042368>`。系统镜像 `system-flash.apfs` 8.15 GiB 写入该分区，
  变更后用只读回读/哈希核对。
- `/private/var` 持久化：`ufs_write=1 var_store=1 var_save_ms=60000`，两槽位（2 × 2 GiB）放在
  分区后部（块 2097152 起）；`oem stop`/返回时保存，保存耗时约 30–40 秒，不要中途断电。
- A 槽 `boot_a` 放开机菜单镜像（`bootmenu-avb*.img`，AVB sealed，需带 stock AVB 参数）；B 槽保留
  Android。`vbmeta_a` 历史上被改坏导致 ABL 回退 B 槽，修复后已备份在
  `E:/hackios/mars-data/stock-backup/`。刷写只通过 Android/LK fastboot 并核对槽位与哈希。
- 原始块写入绕过文件系统分配；分区空余、尾部全零或 Android 能开机都不能证明可写。写入前核对
  分区归属、块大小、起始偏移和长度。loader 只允许写 `darwin` 分区（`storage { }`）与日志分区
  （若存在）；`oem rawdisk`、`oem dsu patch`、`flash` 只在明确验证过目标后使用。
- 备份要记录采集时刻和范围；`boot_a`、`vbmeta_a`、`vbmeta_b`、`super`/`userdata` 的现状见
  `RESULTS.md` 与 `stock-backup`。

## 7. 各子系统复用同一套判断方法

| 方向 | 优先区分的层次 | 验收边界 |
| --- | --- | --- |
| 界面进程 | `ps`/日志 PID → 崩溃/信号 → 实际加载的库 → 截图 | `health` 计数 + 实际截图；不靠单独日志或单张图 |
| 显示与触摸 | `oem screenshot` 帧缓冲地址/宽高/stride → 像素内容 → 面板扫描；原始触摸 → 坐标变换 | 截图和解码几何校验；物理触摸和合成 `rwtouch` 分别验收 |
| GPU / Metal | 驱动加载 → AIR 编译/缓存 → 提交和 fence → 渲染输出 → 画面 | `refused`/`submissions closed` 计数为零 + 截图内容正确；不回退纯色管线 |
| 音频 / 相机 / 振动 | 设备节点与权限 → 电源/时钟/路由 → 缓冲传输 → 录放结果 | 格式、stride、长度与实际内容；主动发声/振动先经用户同意 |
| 背光 / 按键 / 电池 | sysctl/PMIC/协议读回 → 驱动状态 → iOS 行为 → 屏幕/手感 | 读回值、截图、日志分项；物理按压/热/手感需真人确认 |
| UFS / 根文件系统 | 分区/GPT → UFS 驱动读写 → APFS 挂载 → `/private/var` 持久化 | 回读哈希、重启后数据仍在、错误计数为零；不凭“能开机”判定 |
| 电源/热 | 电流符号（负=充电）、`charging` 标志、SOC 估计来源、温控阈值 | 区分 UEFI 电量计与内核电压估算；记录亮度/负载/供电条件 |

源码里有实现只确认代码存在；构建、最终镜像、设备初始化和用户可用行为逐层验收。沿用旧修复前先确认
它针对的前提这次也成立（如 Arcturus 缓存键、loader/usb payload 变体、槽位和启动卷格式）。

## 8. 协作约定

工作区 `CLAUDE.md` 的约束优先，以下是本项目反复用到的部分：

- **无人值守**：单轮测试默认留在 iOS 运行态，测试动作结束即退出相机/高亮度/满载等状态；设备不能
  停在需要人按键才能离开的状态。设备离线或等待复位时立即转静态分析和主机侧验证，不空等。
- **设备命令串行**：同一设备只允许一个任务发命令；开始一轮前确认没有其他终端/会话在操作设备。
  主 Agent 派发子 Agent/团队成员做设备测试时，由 device 角色独占设备命令，分析角色不并发发命令。
- **主 Agent 审查**：派发子 Agent 做分析、实现、构建或真机测试后，主 Agent 必须在采信结论前亲自
  审阅实际 diff、构建产物同步状态、编译日志和真机原始日志/截图，核查空壳实现、底层契约遗漏、
  锁/中断上下文错误、无关改动混入打包，以及"返回码 0 但内核日志报错"。本工作区已出现并行会话
  同时修改同一文件的情况，改共享脚本前先看最新内容和 mtime。
- **每轮记录**：目标、最后成功阶段、首个失败动作、实际载荷/内核哈希和 cmdline、日志/截图路径、
  未确认项和恢复入口。报告用 `cycle.py` 的 manifest/report；结论摘录进 Markdown，原始终端日志
  不必长期依赖 Git 忽略目录留存。
- **权限与安全**：主动播放测试音/音乐/合成音效或专门振动测试前说明时长/音量/强度并取得同意；
  能用静默采样/日志判读的优先静默。测试不触发九十多度高温，宁可不完整也不继续升温。
- **改镜像最后手段**：先改 payload（`rc.jobs.auto`、`root26-auto.apfs` 中程序/库和启动参数），
  再改内核/loader，最后才改 iOS 系统镜像；改镜像前列出路径、原因、原生替代和去掉后的影响，一次
  只改一处。
- **子任务交接**：写清真实输入、最后通过步骤、首个失败动作、允许修改的文件和交付物；交付包含
  源码位置、实际修改、验证范围和未确认项。整合前统一文件版本并重新构建/上机，不能只信子任务报告。
- **回退与事实**：历史结论与当前脚本冲突时先核对时间、实际行为与产物哈希；前提推翻时撤回相关
  建议并标明依赖它的产物。静态分析的推断必须写明上机判据，读数推翻立即回退。

## 9. 怎样维护这份知识

- 优先保留可复用的因果解释、判断顺序、数据边界和协作要求。新条目至少回答一个问题：它会改变
  下一轮的检查顺序、操作边界或验收标准吗？
- 每条保留最小具体观察：原来怎样判断、哪条输出改变了方向、为什么选下一项检查。完整参数和逐轮
  输出放 `RESULTS.md` 或专题文档；同一方法的新案例补进原条目。
- 改工具/脚本前追踪调用方和消费方；修改 `marsauto.py`/`cycle.py`/`device.py` 后先跑离线测试
  `python darwin/tools/marsauto/tests/test-tools.py`，再上真机。
- 文档按工作区约定存放；原始日志/截图不提交到跟踪文档，有长期价值的内容摘录进 Markdown。提交前
  核对逐文件 diff 和工作树状态，不把未审查改动混入打包。

## 10. 合入前检查

- 内核/loader/通用工具：`make check`（lint + boards + kconfig + docs + `workbench/run.sh` 主机测试；
  不需要手机）。改动涉及 loader 编译和链接时按 `arch/arm64/boot/README.md` 构建验证。
- 自动化套件：`python darwin/tools/marsauto/tests/test-tools.py`（12 项离线测试）。
- 脚本/工具语法：`python -m py_compile <file.py>`。
- 主机测试约定：用假 fastboot/桩函数代替真机，不连接设备；测试独占临时目录并在结束时清理；不运行
  会改写共享构建目录的构建脚本；外部输入缺失时 `SKIP`（退出码 77）或不纳入。
- 改动真机相关行为后再上机验证并更新 `RESULTS.md` 对应轮次；真机未过不宣称通过。

## 11. 关键参考

- [自动化测试手册](README.md)
- [真机调试手册](device-test-playbook.md)
- `E:/hackios/mars-data/hakios-port/RESULTS.md`：真实日志摘录、修复根因、产物和哈希。
- `E:/hackios/CLAUDE.md`：工作区行数、无人值守、根因对齐、审查与清理约束。
- `arch/arm64/boot/README.md`、`darwin/README.md`：loader 与 Darwin 用户态架构。
- K90 参考：`hackios-redmi-k90-annibale/docs/plan/debugging-and-collaboration.md`、
  `hackios-redmi-k90-annibale/tools/k90auto/README.md`（只借鉴方法，不照搬设备命令）。
