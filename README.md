<div align="center">

# Xiaomi 11 Pro 运行原生 iOS 26

**`mars-ios26-port` · XNU 12377.121.6 + 原版 iOS 26.6.2 (23G90)**

将 [HackiOS](https://github.com/oosexgang/hakios-xnu-kernel)（XNU + 未修改的 iOS 用户态）移植到 **Xiaomi 11 Pro（骁龙 888 / SM8350，代号 `mars`）**，保留原厂 Android 双系统切换。

![iOS](https://img.shields.io/badge/iOS-26.6.2%20(23G90)-lightgrey) ![SoC](https://img.shields.io/badge/SoC-SM8350%20%2F%20Adreno%20660-blue) [![license](https://img.shields.io/badge/license-MIT-green)](LICENSES/preferred/MIT)

[亮点](#1-亮点) · [支持状态](#2-支持状态) · [体验与安装](#3-体验与安装) · [常见问题](#4-常见问题) · [工作原理](#5-工作原理) · [开发与仓库](#6-开发与仓库) · [免责声明](#7-免责声明)

</div>

> **实验阶段**：项目目前只在一台 Xiaomi 11 Pro 上验证过。首次安装需要改写 GPT 并缩容 Android 的 `userdata` 分区，操作前请先备份个人数据，并阅读文末的[免责声明](#7-免责声明)。低电量（< 20%）时先在 Android 中充电，再启动 iOS。

## 1. 亮点

- **真机直接运行 iOS 26**：在原厂硬件上运行原版 iOS 26.6.2，锁屏、主屏、控制中心、通知中心、设置、Safari、照片、天气、地图、备忘录、日历等系统应用可用，简体中文本地化完整。
- **120 Hz 高刷与零拷贝上屏**：1440×3200 120 Hz AMOLED，DPU 直接扫描窗口服务器 surface（零拷贝，0 underrun）；桌面翻页实测约 119～120 fps，地图与通知中心闪烁问题已修复。
- **CPU / GPU 全档位动态调频**：8 核三簇 EPSS（16 / 16 / 19 档，最高 2841.6 MHz），Adreno 660 10 档 315～840 MHz，840→608、840→540 等升降档与热限频实测正常，支持 8 核全开与 7 核调试两种启动方式。
- **温控与电池管理**：可读 CPU 三簇、GPU 两路与电池温度；ADSP 电池管理器上报电量、电流、电压、温度与充电状态；锁屏静置 GPU 回落 315 MHz、无明显温热，亮屏 USB 可充入 180～900 mA。
- **双系统一键切换，重启保留数据**：Android 保留在另一槽位，开机菜单无需连电脑即可切换 iOS 或 Android；APFS 数据卷 `/dev/ufs_darwin_data` 与 var_store 跨重启保存设置、应用与数据。
- **Wi-Fi、蓝牙与 TrollStore**：WCN6855/QCA6490 Wi-Fi 6 正常联网并重启自动重连；蓝牙默认开启、可扫描附近设备；可通过 Safari 下载 `.ipa` 并用 TrollStore 安装，重启后仍保留。

## 2. 支持状态

✅ 支持　🟡 部分支持　❌ 暂不支持 / 不列入目标

| 状态 | 功能 | 说明 |
| :---: | --- | --- |
| ✅ | 系统与基础应用 | 简体中文锁屏、主屏、控制中心、通知中心及设置、Safari、照片、天气、地图、备忘录、日历、文件等可用 |
| ✅ | 双系统与数据保留 | 开机菜单（loader 槽 A，Android 槽 B）自由切换；`darwin` 分区内 APFS 数据卷 `/dev/ufs_darwin_data`（12 GiB）与 var_store 跨重启保存设置、应用与数据 |
| ✅ | 图形与显示 | 1440×3200 120 Hz，DPU 零拷贝 scanout（0 underrun），桌面翻页约 119～120 fps；地图、通知中心与电源滑块闪烁已修复；冷启动首次着色器编译较慢 |
| ✅ | 处理器调频 | 8 核三簇：policy0 4 核 16 档 300～1804 MHz，policy4 3 核 16 档 710～2419 MHz，policy7 1 核 19 档 844～2841 MHz；按负载与触摸动态升降档，8 核全开时内核使用原生 UFS 驱动 |
| ✅ | 图形调频 | Adreno 660 10 档 315/379/443/491/540/608/676/738/778/840 MHz，按负载、触摸与温度升降档，840 MHz 稳定运行 |
| ✅ | 温控 | `hw.thermal.{cpu0_temp,cpu1_temp,cpu2_temp,gpu_temp,gpu_temp0,gpu_temp1,battery_temp}`；80 °C 起降频、74 °C 恢复，GPU 85/80/95 °C 与电池 42/45 °C 分级限频 |
| ✅ | 电池与 USB 充电 | 电量、电压、电流、温度由 ADSP 电池管理器上报（`kern.hakios.battery_*`、`hw.thermal.battery_temp`）；PC USB 口可充入约 180～900 mA；锁屏静置 GPU 315 MHz、整机 44～50 °C |
| ✅ | 亮度与按键 | 亮度滑块、`hw.backlight.*` 与跨重启亮度记忆；电源键、音量键可用 |
| ✅ | 触摸 | ST FTM5（`stfts.c`）多点触控，`rwtouch` 自动化输入可用 |
| ✅ | Wi-Fi | WCN6855/QCA6490（ath11k on `kernel/lx`）连接 WPA2 网络，重启自动重连，Safari/局域网实测约 60～90 Mbit/s |
| 🟡 | 蓝牙 | 默认开启，HCI 固件加载与附近设备扫描正常；配对与蓝牙音频未验证 |
| 🟡 | 音频 DSP | ADSP 固件经 TrustZone 加载并运行（APR node 5，8 个服务），电池管理器已验证；扬声器（CS35L41）与麦克风（WCD938x）目前仅完成静态分析，未在真机验证 |
| ✅ | 应用安装 | Safari 下载 IPA → TrollStore 安装 → 重启后保留，已验证（iTransmission 5.0） |
| ❌ | 相机与手电筒 | 当前未启用（`cam=0`），不列入目标 |
| ❌ | 蜂窝网络与定位 | 无基带与 GNSS 驱动（`gpsd` 反复崩溃属已知基线现象） |
| ❌ | 隔空投送 | AWDL 时序问题未解决，已暂停 |
| ❌ | 传感器 | 自动旋转、自动亮度、距离/光线传感器未接入（`sensors=0`） |

**后续计划**：扬声器与麦克风音频、蓝牙配对与音频、传感器、AWDL。

## 3. 体验与安装

目前没有预构建 Release，需要按[开发指南](#6-开发与仓库)从源码构建内核、根盘和 loader，再合成引导镜像写入手机。完整调试与验证记录见 [`mars-data/hakios-port/RESULTS.md`](mars-data/hakios-port/RESULTS.md)。

### 准备与流程概览

- **手机**：已解锁 bootloader 并获取 root 的 Xiaomi 11 Pro；`/data` 需留出 `darwin` 分区（24 GiB）与末尾的 `darwin_var`（32 GiB，未使用）、`darwin_nvram`（32 MiB，未使用）；当前验证布局见 `RESULTS.md` 的 GPT 章节。**操作前先备份原厂 `boot`、`vbmeta` 与 GPT 分区表**，并确认 `vbmeta_a` 完好。
- **电脑**：Mac（Xcode 工具链、iPhoneOS 26.5 SDK，用于构建内核与用户态根盘）+ Windows/WSL（clang/lld，用于构建 loader）；需要 Python 3、`adb`、`fastboot`。
- **步骤概览**：
  1. 备份手机分区（`boot_b`、`vbmeta_a`、GPT）并缩容/划分 `darwin`（参考 `mars-data/gpt/` 与 `RESULTS.md`）。
  2. Mac 上运行 `build_kernel.sh` 构建内核；运行 `build_root26.sh`（`RC_JOBS` 指向 `darwin/userland/rc.jobs.auto`）生成根盘 `root26-darwin.apfs`。
  3. WSL 中运行 `mars-data/hakios-port/build_loader_wsl.sh` 构建 `loader.efi`（`PAYLOAD_MAX_SIZE=0x03800000`，适配 mars UEFI 的 56 MB 载荷区）。
  4. 用 `mars-data/hakios-port/tools/mkgov.py` 把内核、根盘与 cmdline 合成 payload，再用 `mkboot3.py` 合成引导镜像；`fastboot boot` 临时启动验证后，可刷入 `boot_a` 槽位（带 AVB footer）实现开机菜单。
  5. 启动后用 `darwin/tools/marsauto.py` 运行脚本化验收（`mars-data/hakios-port/tools/*.auto`），或直接在手机上交互。

### 让 AI Agent 引导体验

```text
请先阅读 https://github.com/GuoTailor/mars-ios26-port 中的 README.md 和 mars-data/hakios-port/RESULTS.md，先向我确认电脑系统、手机当前状态与备份情况，只读检查设备并提醒备份后，再引导我完成构建、分区与写入；每次分区或刷机写入前先等我确认。
```

## 4. 常见问题

- **会清空 Android 数据吗，能卸载恢复吗？** 通过缩容 `userdata` 划分独立分区可保留 Android 数据，但改写 GPT 风险较高，务必先备份；恢复时写回备份的 GPT 与原厂 `boot`、`vbmeta` 即可。
- **为什么不直接提供完整刷机包下载？** 仓库不包含 iOS 系统盘与 Apple IPSW，系统盘需由使用者从 Apple IPSW 自行提取；仓库内的 `firmware/mars/` 是测试机 `/vendor/firmware_mnt/image` 提取的 GPU、Wi-Fi、蓝牙、ADSP 固件，仅供同型号设备参考。
- **其他 Xiaomi 11 Pro 能用吗？** 需要把 payload cmdline 里的 `identity=` 与 `wifi_mac=` 换成自己手机的值（`wifi_mac` 来自 `/mnt/vendor/persist/wlan_mac.bin`），并确认存储容量与 GPT 布局一致。
- **8 核和 7 核启动有什么区别？** `cpus=8`（不带 `bootcpu=`）时内核运行在全部 8 核上并直接接管 UFS，loader 挂起，此时 host 不要轮询 USB，否则可能超时卡死；`cpus=7 bootcpu=7` 时 loader 留在 core 0 做监视器，支持 `oem sh`/`oem stop`/实时日志等交互调试（`marsauto` 需要此模式）。
- **为什么 8 核模式要用 `run8quiet.py`？** 内核占用 loader 的 core 0 期间 USB 无人响应，主机侧 fastboot 请求超时可能挂死控制器；等返回计时器结束后再访问 loader 即可正常返回。
- **锁屏耗电/发热如何？** 锁屏静置 GPU 回落 315 MHz，整机 44～50 °C，USB 口可维持 140～190 mA 充电；但 iOS 待机耗电可能高于电脑 USB 供电，电量低于 20% 时请先在 Android 中充电再启动 iOS。
- **能用 App Store 吗？** 原生 FairPlay 与 App Store 不列入项目目标；可预装/通过 Safari 下载 IPA 后使用 TrollStore 安装。

## 5. 工作原理

主机侧在 Mac 上构建 XNU 内核与 Darwin 根盘，在 WSL 中构建 `xnuloader`，再把内核、根盘、resident 镜像与 cmdline 打包成 XNUP payload，替换进 Mu-Silicium UEFI 引导镜像。

手机端保留原厂高通 LK 与另一槽位的 Android；从 iOS 槽位开机时，LK 启动 Mu-Silicium UEFI 与 `xnuloader`，经 k90 风格开机菜单进入 XNU 12377 内核与原版 iOS 26.6.2 用户态。内核启动时由 TrustZone 加载 ADSP 固件（电池管理 + 音频服务），使用原生 UFS 驱动读取 `darwin` 分区上的只读系统盘与 APFS 数据卷；GPU、显示扫描、触摸、Wi-Fi、蓝牙、电源与温控均由 `drivers/board/` 与 `kernel/lx/` 下的驱动实现。

## 6. 开发与仓库

- **内核与 loader**：仓库根目录即 `hakios-xnu-kernel` 工作树，包含 `kernel/`、`drivers/board/`、`arch/arm64/boot/`（loader 与开机菜单）、`arch/arm64/boot/dts/mars/`（mars 板级设备树）、`darwin/`（根盘构建与 `marsauto.py`）、`graphics/` 与 `Documentation/`。
- **`mars-data/`**：移植工作目录的脚本、工具、文档、配方与小输入，说明见 [`mars-data/README.md`](mars-data/README.md)：
  - `hakios-port/RESULTS.md`：逐轮真机调试与验收记录。
  - `hakios-port/tools/`：`mkboot3.py`、`mkgov.py`、`run8quiet.py`、`polltest.py`、`*.auto` 验收脚本与 f2fs 修复脚本。
  - `hakios-port/recipes/mac/`：Mac 构建脚本 `build_kernel.sh`、`build_root26.sh`、`build_arcturus.sh` 等。
  - `scripts/`、`inputs/`、`gpt/`、`pac/`、`refs/`：顶层辅助脚本、板级输入（`mars.dts`、`phone.dts`）、GPT 工具与参考源码。
- **`subrepos/`**：保留了 `mars26/kernel`、`mars26/userland`、`Mu-Silicium-ref`（marsPkg 等）与 `Xiaomi_Kernel_OpenSource` 中未提交改动的快照，说明见 [`subrepos/README.md`](subrepos/README.md)。
- **`docs/`**：`ZWORD.md`（zword 静态分析工具用法）与工作区说明。

| 仓库 / 上游 | 内容 |
|---|---|
| [mars-ios26-port](https://github.com/GuoTailor/mars-ios26-port) | 本仓库：mars 移植的内核、loader、根盘脚本、工具与文档 |
| [hackios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel) | 上游 HackiOS XNU、loader 与驱动 |
| [hackios-redmi-k90-annibale](https://github.com/iola1999/hackios-redmi-k90-annibale) | 参考移植（REDMI K90 / SM8750） |
| [UniXNU-zeta](https://github.com/none24smu/UniXNU-zeta) | SM8350 参考方案 |
| [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) | UEFI 基础（mars 平台包在 `subrepos/Mu-Silicium-ref/`） |
| [Xiaomi_Kernel_OpenSource](https://github.com/MiCode/Xiaomi_Kernel_OpenSource) | 小米 11 Pro 官方开源内核（参考） |

本项目基于 [OOSEX GANG](https://github.com/oosexgang) 的 HackiOS 内核与用户态仓库，参考了 K90 移植项目；UEFI 基于 [Project Silicium](https://github.com/Project-Silicium) 的 Mu-Silicium，原有许可证和版权声明保留在各目录中。

许可证：MIT（`LICENSES/preferred/MIT`）与 APSL 2.0（`LICENSES/other/APSL-2.0`），详见 [`NOTICE.md`](NOTICE.md)。

## 7. 免责声明

<details>

<summary>下载、构建、安装或使用本项目，即表示你已阅读并同意以下条款（点击展开）</summary>

- 本项目仍处于实验阶段，按现状提供，不附带任何明示或默示的担保，包括但不限于适销性、特定用途适用性与不侵权的担保。
- 解锁 bootloader、修改 GPT 分区表与刷入第三方引导镜像存在风险，可能导致数据丢失、设备无法启动或影响保修；操作前请自行完整备份并评估风险。
- 作者与贡献者不对因使用或误用本项目及其工具脚本而产生的任何直接或间接损失承担责任。
- 本项目与 Apple Inc.、Xiaomi 及 Qualcomm 没有任何关联，仓库不包含也不分发任何 iOS 系统镜像与 IPSW，相关文件由使用者自行合法获取并遵守对应许可协议。

</details>

## 8. Star History

[![Star History Chart](https://api.star-history.com/chart?repos=GuoTailor/mars-ios26-port&type=date&legend=top-left)](https://www.star-history.com/?repos=GuoTailor%2Fmars-ios26-port&type=date&legend=top-left)
