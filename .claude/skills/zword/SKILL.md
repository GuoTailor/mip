---
name: zword
description: Static binary analysis for the mars iOS 26 port with the local zword 0.2.3 CLI. Use when symbolizing iOS crash PCs, analyzing dyld shared cache images (FrontBoardServices, IOMobileFramebuffer, backboardd, SpringBoardServices), decompiling arm64e Mach-O, querying kernel IOKit classes, or reading IPSW/APFS artifacts. Read-only; never writes devices or partitions.
---

# zword static analysis

zword 0.2.3 位于本机，提供 Mach-O/arm64e、dyld shared cache、kernelcache、IPSW/APFS 的只读分析。

完整命令目录和项目约定见 `E:\hackios\ZWORD.md`。复杂任务开始前先读该文件。

## 固定路径

```sh
ZWORD='E:\hackios\zword-eval\zword-v0.2.3-x86_64-pc-windows-msvc\zword.exe'
ZMCP='E:\hackios\zword-eval\zword-v0.2.3-x86_64-pc-windows-msvc\zword-mcp.exe'
STORE='E:\hackios\zword-eval\store'
```

先运行 `"$ZWORD" --version`；预期 `zword 0.2.3`。

## 强制规则

- 只读分析。不要用 zword 触发 fastboot、分区写入或任何设备侧操作；设备迭代只走 `fastboot boot`。
- 反编译结果是推断。结论必须看 `status`、`confidence`、`inferred`、evidence。不要只引用伪代码。
- 符号最终验证仍用 `llvm-nm` / `llvm-objdump`；zword 只用于定位和缩小范围。
- 不要把 MCP `--import-root` 指向整个 `E:\hackios`、设备 dump 或 home。只指向分析副本。
- 不要修改 iOS 文件、root 镜像、IPSW；导出物放 `E:\hackios\zword-eval\`。
- 不要擅自运行 `zword-mcp setup` 写配置；先 `--print`，得到用户确认。

## 快速流程

### dyld cache 崩溃 PC

先把带 slide 的 PC 变成未滑动地址：

```sh
python -c "print(hex(0x1bb32a654-0x171d0000))"   # 0x1a415a654
```

```sh
DSC='<完整主缓存路径>'
PC=0x1a415a654

"$ZWORD" dyld-cache "$DSC" symbols --image FrontBoardServices --address "$PC" --store "$STORE"
"$ZWORD" decompile "$DSC" "$PC" --image FrontBoardServices --detail full --store "$STORE"
"$ZWORD" dyld-cache "$DSC" callers --image FrontBoardServices --function "$PC" --cross-image --store "$STORE"
```

主缓存必须与 `.01`、`.02`、`.symbols` 同目录。缺 companion 会报 `partial`。

### 字符串/属性定位

```sh
"$ZWORD" dyld-cache "$DSC" strings --image IOMobileFramebuffer --query NormalModeEnable --store "$STORE"
"$ZWORD" find-string "$DSC" NormalModeEnable --image IOMobileFramebuffer --detail full --store "$STORE"
"$ZWORD" xrefs "$DSC" 0x<地址> --image IOMobileFramebuffer --detail full --store "$STORE"
```

### 独立 Mach-O

```sh
SPRINGBOARD='E:\hackios\ios26-root\tree-os2\System\Library\CoreServices\SpringBoard.app\SpringBoard'
"$ZWORD" inspect "$SPRINGBOARD"
"$ZWORD" decompile "$SPRINGBOARD" --entry --detail full --store "$STORE"
"$ZWORD" metadata "$SPRINGBOARD" --kind classes --store "$STORE"
```

当前 SpringBoard 是 thunk，入口跳 `SBSystemAppMain`；真实逻辑在 dyld cache 的 SpringBoardServices 等镜像。

### 内核 raw mach-o

```sh
KERNEL='E:\hackios\ci-auto\local-flip5\mach.release.bcm2837'  # 用 ls -t /e/hackios/ci-auto/*/mach.release.bcm2837 | head -1 找最新
"$ZWORD" kernel "$KERNEL" --view summary --store "$STORE"
"$ZWORD" kernel "$KERNEL" --view classes --query Watchdog --store "$STORE"
"$ZWORD" kernel "$KERNEL" --view names --query IOWatchdog --store "$STORE"
```

`mach.release.bcm2837` 是 prelinked raw Mach-O，`analysis_status` 可能为 `partial`。

### IPSW / APFS

```sh
IPSW='E:\hackios\ipsw\iPhone18,2_26.5.2_23F84_Restore.ipsw'
"$ZWORD" apple "$IPSW" components
"$ZWORD" apple "$ROOT_APFS" volumes
"$ZWORD" apple "$ROOT_APFS" list --volume-oid <oid> --file /usr/lib
"$ZWORD" apple "$ROOT_APFS" read --volume-oid <oid> --file <path> --max-bytes 40000000
```

只读，不挂载，不解密无钥匙卷。`apple` 无 `--store`；先 `cd E:\hackios\zword-eval`，避免在工作仓库生成 `.zword`。

## 输出处理

- 输出是单行 JSON；用 `jq` 提取 `status`、`binary_id`、`pseudocode`、`rows`。
- `status: preparing`：重复同一命令，索引建完后继续。
- 退出码 1 表示 `failed`/`unsupported`/`error`；`partial` 退出 0。
- 首次按路径分析返回 `binary_id`；后续传 ID，避免重复导入。
- 做结论用 `--detail full`，保留 evidence 和指令字节。

## 限制

- iOS 27 `arm64e.x1` cache 不支持；iOS 26 `arm64e` 支持。
- 加密 APFS/AEA 无 key 不能读文件。
- 不能替代实机运行日志；watchdog、IOMFB、SpringBoard 崩溃仍需 `oem log` / `get_staged` 闭环。
