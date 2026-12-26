# GPU 开发进度更新与 LLM-Docs 维护规范

> **Language**: 简体中文 | [English](en/CONTRIBUTING.md)

本规范适用于 `UniXNU/LLM-Docs` 仓库，以及向 `UniXNU` 组织提交 GPU、显示与 SMMU/页表相关改动的所有人类开发者与 AI 协作者。覆盖仓库包括但不限于主线图形与显示仓库 `UniXNU/NativeMetal`、`UniXNU/Adreno740`、`UniXNU/ArmSmmu4K`、`UniXNU/GopFramebuffer`、`UniXNU/DarwinBoot`、`UniXNU/uefi-sheng`、`UniXNU/UniXNU-sheng`、`UniXNU/UniXNU`，以及已弃用的历史参考仓库 `UniXNU/AdrenoMetal`。

## 1. 开发前检索

动工或提 PR 前，按问题现象、组件名、启动参数、符号或报错原文检索现有文档：

- 主线 `NativeMetal` 架构、进度、接口契约与本地实测入口：[native-metal/README.md](native-metal/README.md)、[native-metal/TODO_TRACKER.md](native-metal/TODO_TRACKER.md)、[native-metal/MACOS_METAL_BUNDLE_CONTRACT.md](native-metal/MACOS_METAL_BUNDLE_CONTRACT.md)、[reports/SHENG_MC120_OPTIMIZATION_REPORT.md](reports/SHENG_MC120_OPTIMIZATION_REPORT.md)
- 16 KiB CPU + 4 KiB GPU 混合页表与 SM8550 DPU 9.0 架构：[native-metal/HYBRID_PAGE_TABLE_AND_DPU.md](native-metal/HYBRID_PAGE_TABLE_AND_DPU.md)
- 启动参数、进程环境变量与回退设置：[m2v/GPU_BOOT_ARGS_REFERENCE.md](m2v/GPU_BOOT_ARGS_REFERENCE.md)
- 历史参考（已弃用 `m2v/`，不建议新移植采用）：[m2v/TODO_TRACKER.md](m2v/TODO_TRACKER.md)、[m2v/GPU_ARCHITECTURE_AND_ROADMAP.md](m2v/GPU_ARCHITECTURE_AND_ROADMAP.md)、[m2v/GPU_DEVELOPMENT_GUIDE.md](m2v/GPU_DEVELOPMENT_GUIDE.md)、[m2v/NATIVE_HOTPATH_ROADMAP.md](m2v/NATIVE_HOTPATH_ROADMAP.md)

命中相似记录时，先核对适用仓库提交 SHA、设备型号、系统版本和测试条件。若基线已变化需要重测或改用不同方案，在新记录中说明与旧结论的差异。

## 2. `UniXNU` GPU PR 与 `LLM-Docs` 联动规则

向 `UniXNU` 相关仓库提交 GPU 或显示栈代码 PR（性能优化、Bug 修复、新特性、内存治理、启动参数变更或跨仓 ABI 调整）时，必须遵守 PR 门禁并**同步更新 `UniXNU/LLM-Docs` 进度**，避免后续开发者重复试错或重复实现：

1. **自测通过前一律 `Draft`，禁止转为 `Ready for Review`**：任何代码或功能 PR 在经由 Agent 或人类开发者**实际自行测试通过**前，一律必须以 `Draft` 状态提交并保持 `Draft`，不允许直接提交为非 `Draft` 的正式审查 PR 或转为 `Ready for Review`。仅当完成与改动范围匹配的自行验证（编译构建、相关单测，以及涉及运行时/驱动/硬件行为时的对应实机测试）且在 PR 正文中如实列明测试方、范围与结果后，方可转为 `Ready for Review`。
2. **同步提交与互链**：创建 GPU 代码 PR 时，同步创建或更新对应 `LLM-Docs` PR。代码 PR 正文附上 `LLM-Docs` PR 链接；`LLM-Docs` PR 列出全部关联的代码 PR 链接。
3. **分阶段更新状态**：代码 PR 未合并前，文档按实际标为 `进行中`、`待合并` 或 `阻塞`。代码合并后，在对应 `LLM-Docs` PR 中回填实际合并 commit SHA、跨仓状态及最终进度与验证结果，随该 `LLM-Docs` PR 合并完成闭环。
4. **负结果与验证同样入档**：仅产生重要负结果、阻塞定位、硬件/系统边界确认或实机回归结果的工作，即使没有代码合并，也须同步更新 `LLM-Docs`。
5. **跨仓 PR 模板同步**：建议在 `UniXNU` 各 GPU 相关仓库的 PR 模板中加入以下检查项，由审查者核对：
   - `- [ ] 已由 Agent 或人类开发者完成与改动范围匹配的自行测试并通过（未通过前保持 Draft，不转为 Ready for Review）`
   - `- [ ] 已同步更新 UniXNU/LLM-Docs 开发进度并附上关联 PR/提交链接`

文档修字或单仓无行为变化的小修不强制新增报告，按实际影响更新对应条目即可。

## 3. 文件职责与更新位置

保持单一事实来源：主线 `NativeMetal` 当前进度以 `native-metal/TODO_TRACKER.md` 与 `native-metal/README.md` 为准；16 KiB CPU + 4 KiB SMMU 混合页表与 SM8550 DPU 9.0 架构以 `native-metal/HYBRID_PAGE_TABLE_AND_DPU.md` 为准；当前启动参数与 `NativeMetal` 进程环境变量以 `m2v/GPU_BOOT_ARGS_REFERENCE.md` 为准；已弃用的 `m2v/` 文档仅作历史参考维护，不再用于新移植。其他页面优先使用相对链接引用，不复制多份同步维护的表。仓库根目录与各子目录下的中文文档在 `en/` 下保有同路径英文镜像，新增或修改文档时同步维护中英文两版及顶部语言切换链接。

| 文件 | 职责与更新时机 |
| --- | --- |
| `README.md`（`en/README.md`） | 目录索引与规范入口；新增、重命名或删除文档时同步更新，确保零孤立文件 |
| `CONTRIBUTING.md`（`en/CONTRIBUTING.md`） | 开发进度更新、PR `Draft` 门禁与文档维护规范 |
| `native-metal/README.md` | 主线原生 `Metal → Adreno 740` 架构、硬件基线、阶段路线与验收标准 |
| `native-metal/HYBRID_PAGE_TABLE_AND_DPU.md` | Snapdragon 16 KiB CPU + Adreno 4 KiB SMMU（`ArmSmmu4K`）混合页表架构、可选 4 KiB CPU 编译配置与 SM8550 DPU 9.0 显示管线 |
| `native-metal/TODO_TRACKER.md` | 主线原生驱动当前开发进度、PR 合并记录、已确认负结果与后续优化项 |
| `native-metal/MACOS_METAL_BUNDLE_CONTRACT.md` | 原生 Metal Bundle 发现、签名、SPI、内核 ABI 与编译链接契约 |
| `native-metal/SHENG_120FPS_ROADMAP.md` | `sheng` Minecraft 持续 `≥118 FPS`、原生 3K `≥90 FPS` 的剩余提案、独立原型与验收条件 |
| `native-metal/NATIVE_METAL_BRINGUP_REPORT_<YYYY-MM-DD>.md` | 主线原生驱动阶段性点亮与实机性能报告快照 |
| `native-metal/M2V_REFERENCE_BASELINE.md` | 历史 `m2v` 实测性能、内存/BO、应用兼容性与 120 Hz 避坑参考基线（`NativeMetal` 对照用） |
| `native-metal/reviews/*.md` | `NativeMetal` 各里程碑深度审计、裁剪规格与 120 Hz 极限优化手册 |
| `reports/SHENG_MC120_OPTIMIZATION_REPORT.md` | `sheng` Minecraft R1–R12 本地实机优化报告、四仓提交、逐轮对照与负结果（待合入上游） |
| `reports/TestTodo.md` | `sheng` 8 GiB NativeGPU R1–R16 实机快照、优化清单与验收结论 |
| `reports/2PRs_TodoList.md` | 本地整合 28 PR 的逐组主机自检、实机测试与上游合并核对清单 |
| `m2v/GPU_BOOT_ARGS_REFERENCE.md` | 共享内核启动参数与进程环境变量的解析位置、上游默认、本地默认、有效范围及经验证的回退设置；未合并改动须标明状态，不覆盖上游现行默认行为 |
| `m2v/TODO_TRACKER.md`（已弃用） | 历史 `m2v` 路线里程碑状态、阻塞项与待验证项归档 |
| `m2v/GPU_ARCHITECTURE_AND_ROADMAP.md`（已弃用） | 历史 `m2v` 架构设计、阶段门禁与已证伪/暂缓的方案边界 |
| `m2v/NATIVE_HOTPATH_ROADMAP.md`（已弃用） | 历史 `m2v` 链路渐进原生化（N0–N4）方案归档，已被 `NativeMetal` 取代 |
| `m2v/GPU_DEVELOPMENT_GUIDE.md`（已弃用） | 历史 `m2v` 性能分析、构建/单测方法、审查缺陷与故障排查参考 |
| `m2v/M2V_GPU_REPORT_<YYYY-MM-DD>.md`（已弃用） | 历史 `m2v` 阶段汇总与实机验证快照；保留作对照，不追随最新状态反复改写 |
| `m2v/GPU_SOURCE_AUDIT_<YYYY-MM-DD>.md`（已弃用） | 历史跨仓源码审计与边界核对快照 |
| `m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md`（已弃用） | 历史 Uke 原神上游审查系列的依赖顺序、验证证据与发布门禁 |

## 4. 状态与验证证据分开记录

以下结构适用于新增及后续更新的进度条目，不要求为统一格式重写既有历史记录。不要用单个复选框或单一状态同时表示“代码已合并”和“实机已验收”。

| 维度 | 记录方式 |
| --- | --- |
| 进度状态 | `待处理`、`进行中`、`待合并`、`阻塞`、`已合并`、`已完成` |
| 验证结果 | 按实际范围分项填写（如 `构建`、`单测`、`实机` 各自标明 `通过` / `失败` / `未验证`） |
| 证据类型 | `设计推断`、`源码审查`、`构建/单测`、`单轮实机`、`A/B 交错或完整实机回归` |

记录结论时遵守以下要求：

- 明确区分推断与实测。未读源码、未跑测试或未上机验证的项如实标明；源码审查、构建通过或单测通过不得写成实机通过。源码结论引用固定提交及仓库相对位置；实测结论引用脱敏运行摘要和测量窗口；未记录字段写 `未记录`。
- 区分三类对外状态展示：**已合入上游**（附目标分支与完整合并 SHA）、**本地实机已验证 / 待合入上游**（分别列明合入状态与实机验证对象）、**提案 / 待实现**（仅记录设计与晋级门槛，不写成已有运行时开关）。
- 性能与兼容性数据附适用范围：设备型号、系统版本、相关仓库与提交 SHA、关键启动参数、测试场景和指标定义（如 `GopFramebuffer` `CTL_FLUSH` 显示端确认帧率与 P50/P95/P99、视觉核验结果、Wired/swap 占用）。缺失字段标 `未记录`。
- 涉及多仓联动时，逐仓列出 `组织/仓库`、PR 链接、合并状态（未合并标 `待合并` 或记录 PR head SHA，合并后回填合并 commit SHA）以及尚缺的合并或验证步骤。
- 出现影响该结论的代码或依赖变更、跨仓 ABI/协议变更、启动参数或默认值变更、系统版本或硬件变更、测试方法变更，或出现相反实测证据时，保留历史基线并标注 `当前版本待验证`；重新核验后写明替代提交或新报告链接。

## 5. 记录负结果与已知边界

对会影响后续技术选型的失败尝试、性能负收益、回退改动、暂缓方案及硬件/闭源系统限制，必须记录可复用的负结果：

- 进度入口只写一行结论并链接详情，详细证据按路线放入 `native-metal/README.md`、`native-metal/TODO_TRACKER.md`、`m2v/GPU_ARCHITECTURE_AND_ROADMAP.md`、`m2v/GPU_DEVELOPMENT_GUIDE.md` 或当期报告。
- 每条负结果至少包含：目标与适用代码基线、尝试方法与测试条件、实际观测与证据链接、结论边界及何种条件变化值得重新尝试。
- 普通参数微调或未形成结论的临时实验无需归档。

## 6. 写作、脱敏与提交规范

- **写作风格**：简体中文（原路径）与英文（`en/` 镜像）同步维护，采用简洁 AOSP 风格，短句直述；先说是什么，再说怎么用。表格或代码块已说清的内容不再用正文复述；不写空泛免责声明或无操作价值的对照句；正文中不使用长破折号（`U+2014` 或 HTML `mdash` 实体）。
- **固定标识**：仓库统一写 `组织/仓库`，PR 使用完整链接，提交尽量保留完整 SHA（短 SHA 仅作显示简称），明确区分开发提交、PR head 与合并提交。路径、符号、参数和报错原文保持原样；项目特有缩写首次出现时给出定义。
- **可执行命令**：区分可直接运行的命令与外部参数。命令依赖外部路径或环境配置时，在代码块前说明所需环境变量，不把尖括号占位符写进可执行 shell 代码块。
- **脱敏要求**：禁止写入个人用户名、本机绝对路径、SSH 地址/端口/密钥、设备序列号、账号凭据、会话记录，以及与技术结论无关的个人工作环境、工具或模型标识。影响复现的真实设备型号、系统版本、仓库相对路径与测试条件应保留。
- **硬件安全**：涉及 `sheng` 实机测试步骤时，明确仅使用 RAM `fastboot boot` 与只读 TWRP `dd`，禁止在文档中引入刷写或擦写 UFS 的操作。
- **提交标题**：采用 `Docs: Capitalized complete sentence` 格式（首词首字母大写，末尾不加句号）。

## 7. 更新模板

按需选用相关字段：

### 进度与问题记录模板

```markdown
### 任务或问题名称

- 进度状态：待处理 / 进行中 / 待合并 / 阻塞 / 已合并 / 已完成
- 验证结果：构建：通过 / 失败 / 未验证；单测：通过 / 失败 / 未验证；实机：通过 / 失败 / 未验证
- 适用基线：组织/仓库、审计时上游 SHA 与本地 HEAD 完整提交 SHA（或 PR 链接）、设备 / 系统版本、关键 boot-args
- 结果：已观察到的现象与指标；尚未验证的范围
- 依据：代码 PR、合并提交、测试输出或报告相对链接
- 已尝试（可选）：方法、观测结果、边界及值得重测的条件
- 下一步：剩余依赖、阻塞项或复核条件
```

### `UniXNU` GPU 代码 PR 关联字段模板

```markdown
## LLM-Docs 进度同步

- 关联文档 PR / 提交：填写对应 UniXNU/LLM-Docs PR 或合并提交链接
- 更新文件：按实际改动填写（如 `native-metal/TODO_TRACKER.md`、`native-metal/README.md`、`native-metal/HYBRID_PAGE_TABLE_AND_DPU.md` 或 `m2v/GPU_BOOT_ARGS_REFERENCE.md`，以及对应 `en/` 镜像）
- 自测状态与执行方：Agent / 人类开发者（通过 / 未完成；未通过前本 PR 保持 `Draft`，不转为 `Ready for Review`）
- 实际验证范围：构建 / 单测 / 实机（注明设备、系统版本与未验证项）
```

## 8. 提交前检查清单

1. **PR `Draft` 门禁合规**：未经 Agent 或人类开发者完成与改动范围匹配的自行测试并通过前，PR 保持 `Draft`，未转为 `Ready for Review`。
2. **状态与证据一致**：进度状态与分项验证结果分开标明，未把设计推断、构建通过或单测通过写成实机通过。
3. **PR 与跨仓互链完整**：GPU 代码 PR 与 `LLM-Docs` PR 已互链；跨仓依赖逐仓标明状态，代码合并后已回填实际合并 SHA。
4. **联动文件与双语镜像同步**：新增、修改或**改变默认值**（含既有参数与进程环境变量）已同步 `m2v/GPU_BOOT_ARGS_REFERENCE.md`，新增或改名文档已同步 `README.md`（零孤立文件），中文原路径与 `en/` 英文镜像保持一致。
5. **链接与脱敏通过**：仓库内相对链接有效，命令可直接执行，无长破折号残留，无本机路径、设备序列号、凭据或无关工具标识泄漏。
