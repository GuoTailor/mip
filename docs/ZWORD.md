# zword 静态分析用法（mars iOS 26 移植）

zword 0.2.3 是只读静态逆向工具：解析 Mach-O/arm64e、dyld shared cache、kernelcache、IPSW/APFS，提供符号、xref、callers、反编译和 MCP 接口。它不能启动系统、不能模拟设备、不能替代实机日志。

本文件是给所有 agent 的规范用法。Claude Code 另有 skill：`.claude/skills/zword/SKILL.md`。

## 安装位置

```sh
ZWORD='E:\hackios\zword-eval\zword-v0.2.3-x86_64-pc-windows-msvc\zword.exe'
ZMCP='E:\hackios\zword-eval\zword-v0.2.3-x86_64-pc-windows-msvc\zword-mcp.exe'
STORE='E:\hackios\zword-eval\store'
```

Git Bash 下可直接执行。cmd/PowerShell 把 `"$ZWORD"` 换成带引号的 exe 路径。
先检查：

```sh
"$ZWORD" --version
# zword 0.2.3 (commit 41a9c7fbc4d7, x86_64-pc-windows-msvc)
```

## 硬规则

1. 只读分析。禁止由 zword 触发 `fastboot flash/erase`、分区写入或设备侧操作。设备迭代仍走 `fastboot boot`。
2. 反编译结果是推断。以 `status`、`confidence`、`inferred` 和 evidence 字段判断可信度，不把伪代码当事实。
3. 符号最终验证仍用项目约束的 `llvm-nm` / `llvm-objdump`；zword 用于定位和缩小范围。
4. 第三方新工具。zword 文档声称不联网，但未审计；不要让 MCP import root 指向整个 `E:\hackios`、设备 dump 或 home。只指向分析副本。
5. 不修改 iOS 文件、root 镜像或 IPSW；需要导出时用 `--output-dir` 指向 `E:\hackios\zword-eval\` 下的目录。

## 输出约定

所有分析命令输出单行 JSON，适合 `jq`。

- `status` / `analysis_status`：`complete`、`partial`、`preparing`、`unsupported`、`failed`。
- `preparing`：首次建索引未完成，重复执行同一命令直到不再是 `preparing`。
- 退出码：`partial` 为 0；`failed`、`unsupported`、`error` 为 1。
- `binary_id`：首次按路径分析后返回。后续命令可直接传 `binary_id`，避免重复导入和哈希。
- `--detail full`：附带 evidence、指令字节、artifact id、覆盖率。做结论时用。
- `decompile --text`：只打印伪代码，便于阅读。
- `confidence`：`observed` 是字节/表直接读出；`inferred*` 是推断。
- 0.2.3 升级：0.2.2 及更早准备的 sweep 要重新 `sweep-prepare`；`store` 和 `binary_id` 保留。

推荐所有命令带 `--store "$STORE"`，避免在源码仓库里生成 `.zword`。`inspect` 不接受 `--store`。

## 1. dyld cache 崩溃符号化（最常用）

需要完整主缓存 `dyld_shared_cache_arm64e`，同目录放 `.01`、`.02` 等子缓存和 `.symbols`。缺 companion 时工具会报 `partial`，不会猜。

崩溃日志里的 PC 带 dyld slide，zword 要未滑动地址：

```sh
python -c "print(hex(0x1bb32a654-0x171d0000))"
# 0x1a415a654
```

设：

```sh
DSC='<完整主缓存路径>'
PC=0x1a415a654
```

定位函数：

```sh
"$ZWORD" dyld-cache "$DSC" symbols \
  --image FrontBoardServices --address "$PC" --store "$STORE"
```

反编译该地址：

```sh
"$ZWORD" decompile "$DSC" "$PC" \
  --image FrontBoardServices --detail full --store "$STORE"
```

查谁调用（跨镜像）：

```sh
"$ZWORD" dyld-cache "$DSC" callers \
  --image FrontBoardServices --function "$PC" --cross-image --store "$STORE"
```

查 callee、指针、stub、导出：

```sh
"$ZWORD" dyld-cache "$DSC" callees \
  --image FrontBoardServices --function "$PC" --store "$STORE"
"$ZWORD" dyld-cache "$DSC" resolve --address "$PC" --store "$STORE"
"$ZWORD" dyld-cache "$DSC" stubs --image FrontBoardServices --store "$STORE"
"$ZWORD" dyld-cache "$DSC" exports --image FrontBoardServices --store "$STORE"
```

枚举镜像、查 ObjC：

```sh
"$ZWORD" dyld-cache "$DSC" images --query FrontBoard --store "$STORE"
"$ZWORD" dyld-cache "$DSC" image --image FrontBoardServices --store "$STORE"
"$ZWORD" dyld-cache "$DSC" objc --image SpringBoardServices --store "$STORE"
```

`select` 把镜像钉成 cache-aware view，返回 `binary_id`，之后可反复分析：

```sh
"$ZWORD" dyld-cache "$DSC" select --image FrontBoardServices --store "$STORE"
"$ZWORD" decompile <binary_id> "$PC" --detail full --store "$STORE"
```

## 2. 字符串与属性定位

例：查 `NormalModeEnable` 在哪个镜像、哪个函数：

```sh
"$ZWORD" dyld-cache "$DSC" images --query IOMobileFramebuffer --store "$STORE"
"$ZWORD" dyld-cache "$DSC" strings \
  --image IOMobileFramebuffer --query NormalModeEnable --store "$STORE"
```

等价的 one-call：

```sh
"$ZWORD" find-string "$DSC" NormalModeEnable \
  --image IOMobileFramebuffer --detail full --store "$STORE"
"$ZWORD" xrefs "$DSC" 0x<地址> \
  --image IOMobileFramebuffer --detail full --store "$STORE"
```

## 3. 独立 Mach-O

```sh
SPRINGBOARD='E:\hackios\ios26-root\tree-os2\System\Library\CoreServices\SpringBoard.app\SpringBoard'

"$ZWORD" inspect "$SPRINGBOARD"
"$ZWORD" decompile "$SPRINGBOARD" --entry --detail full --store "$STORE"
"$ZWORD" metadata "$SPRINGBOARD" --kind classes --store "$STORE"
"$ZWORD" find-string "$SPRINGBOARD" "Migration failed" --detail full --store "$STORE"
```

注意：当前 `SpringBoard` 只有约 133KB，入口是 `b` 到 `SBSystemAppMain` 的 thunk。真实 SpringBoard 代码在 dyld cache 的 SpringBoardServices 等镜像里，不要用这个 thunk 判断 SpringBoard 行为。

## 4. 内核 raw mach-o

当前 `ci-auto/*/mach.release.bcm2837` 是 prelinked raw Mach-O，不是标准 kernelcollection：

```sh
KERNEL='E:\hackios\ci-auto\local-flip5\mach.release.bcm2837'  # 用 ls -t /e/hackios/ci-auto/*/mach.release.bcm2837 | head -1 找最新

"$ZWORD" kernel "$KERNEL" --view summary --store "$STORE"
"$ZWORD" kernel "$KERNEL" --view classes --query Watchdog --store "$STORE"
"$ZWORD" kernel "$KERNEL" --view names --query IOWatchdog --store "$STORE"
"$ZWORD" kernel "$KERNEL" --view callers --query 0x<地址> --store "$STORE"
```

`analysis_status` 可能是 `partial`；`layout: prelinked`。kext 视图只对标准 kernelcache/collection 有意义。类名和 vtable 名可能标 `inferred_high`，回源码核对。

## 5. IPSW / APFS

```sh
IPSW='E:\hackios\ipsw\iPhone18,2_26.5.2_23F84_Restore.ipsw'

"$ZWORD" apple "$IPSW" components
```

`components` 只读 ZIP 目录并识别成员；输出含 `roles`、`wrapper`、`open_with`、是否 AEA 加密。

AEA 加密成员需要 key：

```sh
"$ZWORD" apple "$IPSW" aea_inspect \
  --member '094-54256-108.dmg.aea'
"$ZWORD" apple "$IPSW" aea_dmg_volume \
  --member '094-54256-108.dmg.aea' --aea-key <64hex-or-key-file> --index 0
```

裸 APFS 容器（root/Data 镜像）：

```sh
"$ZWORD" apple "$ROOT_APFS" volumes
"$ZWORD" apple "$ROOT_APFS" snapshots --volume-oid <oid>
"$ZWORD" apple "$ROOT_APFS" list --volume-oid <oid> --file /usr/lib
"$ZWORD" apple "$ROOT_APFS" read --volume-oid <oid> \
  --file /usr/share/icu/icudt78l.dat --max-bytes 40000000
```

只读，不挂载，不解密无钥匙卷。读取结果作为 child `binary_id` 可继续 `decompile`。`apple` 不接受 `--store`，先 `cd E:\hackios\zword-eval` 再运行，或设置 `ZWORD_STATE_DIR`，避免在工作仓库生成 `.zword`。

## 6. MCP（可选）

只做 CLI 已够用。要让我直接调用，先干跑：

```sh
"$ZMCP" setup --print \
  --import-root 'E:\hackios\zword-eval\samples' \
  --store 'E:\hackios\zword-eval\store'
```

确认输出后去掉 `--print` 写入当前目录 `.mcp.json`。import root 只放待分析副本。MCP server 能读取 import root 下所有文件。

常用工具名：`inspect_artifact`、`import_artifact`、`dyld_cache`、`decompile`、`function_at`、`callers`、`xrefs`、`find_string`、`kernelcache`、`apple_platform`。

用户级注册（对所有项目生效，需重启客户端）：

```sh
claude mcp add --scope user zword -- \
  'E:\hackios\zword-eval\zword-v0.2.3-x86_64-pc-windows-msvc\zword-mcp.exe' \
  --store 'E:\hackios\zword-eval\store' \
  --import-root 'E:\hackios\zword-eval\samples' \
  --tools compact
```

## 已知限制

- iOS 27 `arm64e.x1` dyld cache 明确 `unsupported`；iOS 26 `arm64e` 支持。
- `BIND_OPCODE_THREADED`、slide info v1 报 `unsupported`，不猜。
- 加密 APFS/AEA 无 key 只能 `identify`/`inspect`，不能读文件。
- ARMv7、未识别指针格式可能只给 `partial`。
- 只做静态分析，不能证明运行时行为；watchdog、IOMFB、SpringBoard 崩溃仍需实机日志闭环。

## 与当前移植的对应关系

- FBS assert：`symbols --address` + `decompile` + `callers --cross-image` 取代手写 dyld cache 符号化。
- `IOMFB_FDR_Loader` 的 `NormalModeEnable`：`strings` + `xrefs` 找属性读取点和缺失条件。
- 缺库/缺资源：`apple ... read` 从 APFS/IPSW 离线取证，类似 ICU 数据缺失。
- watchdog：`kernel --view classes/names --query Watchdog` 静态确认 IOKit 类是否存在；MiniIOKit 服务名问题仍需运行日志。
