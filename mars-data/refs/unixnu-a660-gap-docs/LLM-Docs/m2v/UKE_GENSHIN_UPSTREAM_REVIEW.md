# Uke 原神修复与优化上游审查

> **Language**: 简体中文 | [English](../en/m2v/UKE_GENSHIN_UPSTREAM_REVIEW.md)

> [!WARNING]
> **已弃用 / 历史参考（不建议新移植采用）**：`m2v`（`metal2vulkan` + Turnip + `AdrenoMetal`）路线已退出主线，本文仅作历史对照归档。新平台移植与持续开发请基于主线 **`NativeMetal`**（见 [../native-metal/README.md](../native-metal/README.md)）。

| 维度 | 状态 |
| --- | --- |
| 平台 | Xiaomi Pad7／SM7675／Adreno732，iPadOS27.0.1 24A446 |
| 上游代码基线 | AdrenoMetal a4f768f65f08cd7c1b1e33588a1d600774641049；UniXNU 47657585ad2b357de7d544e7bd94057d0cef6c13 |
| 发布状态 | 四组全部已发布为Draft并互链；见下表。按1→2→3→4依赖推进，未合并 |
| 既有PR | [AdrenoMetal #79](https://github.com/UniXNU/AdrenoMetal/pull/79)独立处理命令缓冲公开监视器死锁；本轮不重复携带 |
| 证据约定 | 宿主移植回归、集成构建和用户实机反馈分别报告；原生私有接口实际调用／逐位结果未取得 |

## 1. 可玩性修复

| 项目 | 结果 |
| --- | --- |
| 原因与行为 | 放弃Enqueued命令缓冲时归还FIFO预留；压缩采样资产保留Metal元数据但不请求不可用附件用途；独立D32／S8使用组合scratch，读取采用按aspect快照 |
| 提交 | 3个AdrenoMetal提交，配套2个UniXNU构建／回归提交；固定m2v development 87a869f7，重放既有0001–0014及0090–0092 |
| 宿主移植 | 干净上游基线Linux llvmpipe＋Khronos层，31项通过；16轮C接口绑定／提前释放／提交完成通过；runtime未提交预留回归128次循环及后继推进通过，validation watch通过 |
| 实机依据 | Uke集成修复版a6523bc6d82e用户确认大世界正常；该集成版还含iPadOS、视频及既有修复，上游审查分支须独立完成Apple目标资格 |
| 代码范围 | 不带临时队列采样、自动GPU自检、性能默认开关或原生私有ABI |
| 后续门禁 | Apple目标编译／签名及同上游分支实机回归；core合并前对齐Metal正式提交 |

| 本地代码head | AdrenoMetal `e8a869150edf7c35b4687a9e39824a4491702d8a`；UniXNU `99fbf92748949e84c85b3ae21db360e67736d980` |

## 2. 复制优化与原生反馈对照

动作／区域裁剪与同命令缓冲相邻pass保留在独立提交中。其他编码器、事件与commit前物化，精确匹配view身份；native feedback默认关闭。固定C接口负载32→22→6条、81920→59392→18432B属于集成主机负载，实机仅用户主观A／B略流畅，未采集帧时间。干净上游移植32项回归通过，native feedback开启；Apple目标资格待补。

本地代码head：AdrenoMetal `378d1136a18179fc6e0849b4d25ee6a673ffc878`；UniXNU `41c611c384d28b87b1d6befb052f43339f92bb3b`。三仓PR已发布并互链，见下方总表。

## 3. 首次共用存储候选

上游草稿将共同D32S8存储设为opt-in，`m2v-ds-shared=1`或值型标记显式启用。先完整校验描述，首次GPU／view／参数访问后存储身份固定；公开view保留父描述符grants。集成主机16pass／4提交对照：独立28条，共用与普通组合附件均0条，逐位一致。C实机用户感觉相对B无明显变化，实际命中率／帧时间未测。干净上游移植opt-in开启时34项通过；未进行默认值推广。

本地代码head：AdrenoMetal `3075b87810b24c595dbed4a49ee40266f1d2ba53`；UniXNU `ccbf929299a425281a72234786c87539bab7c9d9`。三仓PR已发布并互链，见下方总表。

## 4. 原生分离接口实验稿

Turnip私有query／begin v1针对独立optimal tiled D32／S8，单采样2D同尺寸单mip／layer，无resolve／高级flags；m2v分别追踪两图layout／manifest／retirement。深度LRZ／UBWC与模板FDL分别跟随来源，私有pair暂不参与pass fusion。该跨仓ABI需要配套Mesa补丁，标准Vulkan契约保持原样。

本地上游草稿保持opt-in，移除普通设备创建时自动执行的GPUprobe；`split_ds::probe`仅显式调用。D集成用户反馈略流畅，但未取得可读private_begins／逐位结果；全场景回退覆盖率未测。干净上游移植35项fallback回归通过。宿主入口契约通过和集成arm64e签名不作为原生GPU逐位资格。Mesa补丁在上游记录序列的临时索引中可三方干净应用；该上游组合仍需编译、LRZ／GMEM／BO与实机门禁，故配套core草稿暂不把该补丁加入默认compiler列表。

原生实验稿只收集设计反馈，补齐上述门禁前不进入生产默认配置。

本地代码head：AdrenoMetal `324f6e172721523b803d75d0d76a33b592441a01`；UniXNU `0f8cf85ccc4ceec4c562803bb772d1233e8b8c9a`。三仓PR已发布并互链，见下方总表。


## 已发布审查系列

| 组 | 范围 | AdrenoMetal | UniXNU | LLM-Docs |
| --- | --- | --- | --- | --- |
| 1 | 正确性修复 | [#80](https://github.com/UniXNU/AdrenoMetal/pull/80) | [#335](https://github.com/UniXNU/UniXNU/pull/335) | [#3](https://github.com/UniXNU/LLM-Docs/pull/3) |
| 2 | 复制优化 | [#81](https://github.com/UniXNU/AdrenoMetal/pull/81) | [#336](https://github.com/UniXNU/UniXNU/pull/336) | [#4](https://github.com/UniXNU/LLM-Docs/pull/4) |
| 3 | opt-in共用存储 | [#82](https://github.com/UniXNU/AdrenoMetal/pull/82) | [#337](https://github.com/UniXNU/UniXNU/pull/337) | [#5](https://github.com/UniXNU/LLM-Docs/pull/5) |
| 4 | 原生分离DS实验 | [#83](https://github.com/UniXNU/AdrenoMetal/pull/83) | [#338](https://github.com/UniXNU/UniXNU/pull/338) | [#6](https://github.com/UniXNU/LLM-Docs/pull/6) |

全部保持Draft；当前组4。后组合并前须先合并依赖，再对齐正式gitlink；Apple目标CI与原生GPU资格分别按正文门禁验收。
