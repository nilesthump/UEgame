# 验收证据（当前）

- 目标版本：`0.1.0`
- 实际线上版本：未发布（`onlineVersion=null`，无 tag）
- B01 产品与独立验收记录于 2026-12-12 在 ops 更新。

GOV-01–04、FLOW-01、MAIN-01 保留旧流程的历史接收结果。

本文件只保留按版本和验收项的当前结论及执行链接。修复通过就近更新原条目；变更导致结果失效时原地改为“待复测”。历史由 Git 保存，禁止新增 `evidence-latest.md`、`evidence-final.md` 等平行结论文件。

| ID | 版本 | 验收项 | 当前结论 | 最新验证/执行链接 | 未满足项 |
| --- | --- | --- | --- | --- | --- |
| GOV-TASK-MODE | 0.1.0 | 保留分支，按 B 工作包开发 | 本地验证通过 | 2026-12-11 完整检出执行仓库基线（19 个必需文件、194 份 Markdown）、任务回归 3/3、叙事文本结构 7 条。B00–B15 的 16 个任务条目与 16 个章节逐项对应。 | 产品源码与产品验收状态不随流程同步。 |
| GOV-01 | 0.1.0 | 七条固定管线分支与独立工作区 | Passed | 七条固定分支及 `.worktrees/pipelines/*` 保留；旧 7 个远端 task、9 个本地 task 分支和 5 个 task 工作区已删除 | 无 |
| GOV-02 | 0.1.0 | 分支生命周期规则集与自动删支 | Passed | [main](https://github.com/nilesthump/UEgame/rules/26700391)、[lifecycle](https://github.com/nilesthump/UEgame/rules/26855799)；archive ruleset 26855800 已随 task 退役删除；create/delete/force 拒绝见 [当时的规则](https://github.com/nilesthump/UEgame/blob/e67a6f7ac2efbfc99162dc84aae2c072aa34377c/spec/governance/BRANCH_RULES.md) | 无 |
| GOV-03 | 0.1.0 | 文件所有权与 MR 协议 | Passed | [当时的范围](https://github.com/nilesthump/UEgame/blob/e67a6f7ac2efbfc99162dc84aae2c072aa34377c/spec/governance/WRITE_SCOPE.md)、[当时的协议](https://github.com/nilesthump/UEgame/blob/e67a6f7ac2efbfc99162dc84aae2c072aa34377c/spec/pipelines/PROTOCOL.md)；独立审查/接收记录：[#9](https://github.com/nilesthump/UEgame/pull/9)、[#10](https://github.com/nilesthump/UEgame/pull/10)、[#11](https://github.com/nilesthump/UEgame/pull/11)、[#12](https://github.com/nilesthump/UEgame/pull/12)、[#13](https://github.com/nilesthump/UEgame/pull/13)、[#14](https://github.com/nilesthump/UEgame/pull/14)、[#15](https://github.com/nilesthump/UEgame/pull/15) | 产品功能不在本项 |
| GOV-04 | 0.1.0 | sparse-checkout 工作区 | Passed | 七个工作区由 `Initialize-PipelineWorkspaces.ps1` 建立；ops/tech/narrative 检查使用 GitTree(sparse) 通过 | 无 |
| GOV-05 | 0.1.0 | 剧情文本唯一真源与结构检查 | Passed（结构）；单条显示见 DISPLAY-01 | [TEXT.csv](../contracts/narrative/TEXT.csv) 7 条均 draft；既有 [CI 42630315326](https://github.com/nilesthump/UEgame/actions/runs/42630315326)；本批文本源包用例见下 | 正式字幕与声音接入未验收 |
| GOV-06 | 0.1.0 | 证据收敛与无平行结论文件 | Passed | 本文件为唯一当前结论；`RepositoryBaseline` 检查无 `evidence-latest/final` | 历史文件仍在 Git，不另建当前副本 |
| GOV-07 | 0.1.0 | 精简 CI 与 required checks | Passed | [PR #14 检查](https://github.com/nilesthump/UEgame/actions/runs/42632616056) baseline+narrative-text 成功；最终 [PR #17 检查](https://github.com/nilesthump/UEgame/actions/runs/42634934355) baseline+narrative-text+core-linux 全部成功；[#27 检查](https://github.com/nilesthump/UEgame/actions/runs/42640294190) repository-baseline+core-linux 成功，narrative-text 按路径跳过 | 未执行产品构建 |
| GOV-08 | 0.1.0 | 发布状态/流程与未发布记录 | Passed | [state.json](../releases/state.json)：`onlineVersion=null`、`onlineTag=null`、`unreleased` | 无正式产品发布 |
| FLOW-01 | 0.1.0 | 九个规定 MR 流向 | Passed（9/9） | growth→tech [#9](https://github.com/nilesthump/UEgame/pull/9)；growth→narrative [#10](https://github.com/nilesthump/UEgame/pull/10)；narrative→tech [#11](https://github.com/nilesthump/UEgame/pull/11)；tech→art [#12](https://github.com/nilesthump/UEgame/pull/12)；art→tech [#13](https://github.com/nilesthump/UEgame/pull/13)；tech→test [#14](https://github.com/nilesthump/UEgame/pull/14)；maintenance→ops [#15](https://github.com/nilesthump/UEgame/pull/15)；test→ops [#16](https://github.com/nilesthump/UEgame/pull/16)；ops→main [#17](https://github.com/nilesthump/UEgame/pull/17) | 无（证据修正 PR #18 不改变九条流向） |
| MAIN-01 | 0.1.0 | `ops → main` 治理集成 | Passed | [#17](https://github.com/nilesthump/UEgame/pull/17) 合并为 `3bd0c84`；证据同步 [#20](https://github.com/nilesthump/UEgame/pull/20)；`main` 已更新，线上仍未发布 | 无产品发布 |
| PROD-B01 | 0.1.0 | 最小纵向骨架与核心流程 | Integrated | [PR #56](https://github.com/nilesthump/UEgame/pull/56)，产品 `f0a7d2a`，合并 `091c901`，逐项执行见下。 | B01 骨架条件已满足。共享检查入口按[进度台账](../progress/CURRENT.md)移交 B14。 |
| PROD-B02 | 0.1.0 | 跨域接口基线 | Integrated | [PR #58](https://github.com/nilesthump/UEgame/pull/58) 以 merge commit `89f1ba1` 合入，整树与候选 `a1d37b3` 一致。独立复核了[三组接口、宿主恢复入口及诊断关联](../tasks/001-causal-prototype/B02-INTERFACES.md)。从 main 以 GCC 13.3 Release 全新构建，[CTest](G:/UEgame/.build/b02-main-89f1ba1/linux/ctest-junit.xml)运行[共享清单](../../Validation/Cases/Core.json)当时全部 15 项（B01 八项、B02 七项），逐项通过。该提交的干净源码快照经 [UE 5.6.1 Win64 Development 构建](G:/UEgame/.build/b02-main-89f1ba1/editor-build.log)，[Core 原生报告](G:/UEgame/.build/b02-main-89f1ba1/Core/index.json)运行相同 15 项及 CheckpointBinding，共 16/16。逐例零错误警告，[进程](G:/UEgame/.build/b02-main-89f1ba1/Core/process.json)和[自动化日志](G:/UEgame/.build/b02-main-89f1ba1/Core/editor.log)均退出 0，NullRHI、NoSound 启动阶段另有两行 Condition failed。[D3D12 视口场景](G:/UEgame/.build/b02-main-89f1ba1/Input/index.json)及[进程](G:/UEgame/.build/b02-main-89f1ba1/Input/process.json)通过，确认世界结果和输入清理，源码快照未生成 DefaultInput.ini。[仓库基线](G:/UEgame/.build/b02-main-89f1ba1/repository.log)、[任务回归](G:/UEgame/.build/b02-main-89f1ba1/task-baseline.log)与[叙事结构](G:/UEgame/.build/b02-main-89f1ba1/narrative.log)通过。 | B15 负责三组接口的真实领域联调与输入至实际呈现的延迟测量。 |
| PROD-B03 | 0.1.0 | 球面活动区与小地图 | 空间交付已合入并在主线复核，跨域消费待验 | [PR #60](https://github.com/nilesthump/UEgame/pull/60) 合并为 `0ebb9c5`。复核时逐字节核对 570 个主线归档文件，隔离候选目录重新编译 UE 5.6.1 Win64 Development。Linux/GCC 13 实跑 18/18，包括 B03.Spherical.SpatialProjection。D3D12 默认地图中 MinimapBinding、SpatialBinding、B01.Bootstrap 共 3/3，逐例零错误警告，进程退出 0 且完成清理。编辑器启动记录两条 VisionOS 图标缺失警告。[Linux 原生报告](G:/UEgame/.build/main-0ebb9c5-core/ctest-junit.xml) · [UE 原生报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/b03-spatial/world-05/index.json) · [进程](G:/UEgame/.worktrees/pipelines/maintenance/.build/b03-spatial/world-05/process.json) | 已复核局部球冠、真实碰撞、出生点、公开小地图、失效与重绑。B04 移动与导航、B06 弹道对同一球面空间和单位的实际消费随各自场景补证。 |
| PROD-B14 | 0.1.0 | 四层验收工具 | Integrated | [PR #58](https://github.com/nilesthump/UEgame/pull/58) 与 [PR #59](https://github.com/nilesthump/UEgame/pull/59) 已合入。独立复核主线 `afbcd16` 的 168 个产品输入与运行清单逐项相符。Ubuntu 24.04 / GCC 13.3 / CTest 3.28.3 原生执行 16/16，UE 核心 16/16，D3D12 视口模拟输入与隔离文件故障各 1/1。三份 UE 报告逐例成功、零错误警告，发现及执行进程均退出 0 并完成清理，编辑器与模块身份匹配。UE 5.6.1 Win64 Development 完成构建、Cook、Archive，复核 47 个归档文件，独立游戏以 D3D12 加载默认地图并退出 0。[全流程报告](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/summary-e924c2797eaf4d5095a33dfea85137a8.json) · [独立游戏日志](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/packaging/startup/startup.log) | 同一包导入空人工记录后，包内观察、呈现延迟、本人反馈均为 NotRun，技术与交付门禁均为 Incomplete。[人工导入报告](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/summary-d7a1ea27c3b04f6295c212675f954125.json)。独立复跑 CTest 反例、14 个 UE 报告夹具及素材身份、21 个人工记录夹具、40 个合成性能夹具及模板/缺文件检查和 5 个进程用例通过。[进程回执](G:/UEgame/.build/validation-main-afbcd16/.build/validation/process-c85e574006de494e8a7a8d6da7d6c841/receipts.json)。另核过往[外部 Linux 回传](G:/UEgame/.build/B14-2b3743c0/.build/validation/b3bb6911bb8a4018bc48cfa69809a690/summary-8db0205973294ae08f9f27ee5805c3cd.json)，Linux 为 Passed、缺 UE 时为 Blocked。实物手柄、独立包体验、真实呈现延迟和本人反馈归 B15。 |
| DISPLAY-01 | 0.1.0 | 草稿文本 UE 显示 | Partial | 同包三条回访路线各两条草稿字幕，加 Aftermath 旁白，共 7 个 ID 在截图中可见。 | 正式文本、语音与字幕同步、听辨待验。 |
| PERF-01 | 0.1.0 | 输入→渲染 <50ms | NotRun | 无 | 测量链未建立 |
| FEEL-01 | 0.1.0 | 本人因果体验 | NotRun | 无 | 未试玩 |

```text
Governance(2026-11-09)=Passed
TaskBranches=Removed (7 remote / 9 local / 5 worktrees)
ProductRelease=NotRun
MainIntegration=#17 / #20 (exact SHA in Git)
```

## B01 骨架验收

集成复核在 main 的 `091c901` 上执行。仓库基线覆盖 19 个必需文件和 194 份 Markdown，任务回归 3/3，叙事文本结构检查 7 条。WSL Ubuntu 24.04.4 使用 GCC 13 和 CMake/CTest 3.28，在该提交上重新构建同源核心并运行 [8 个显式用例](G:/UEgame/.worktrees/pipelines/ops/.build/b01-main-091c901-linux/ctest-junit.xml)，逐一核对 run、Passed，零失败、零跳过。

[PR #56](https://github.com/nilesthump/UEgame/pull/56) 的产品提交为 `f0a7d2a`，已通过 merge commit `091c901` 合入 main。合并后的文件树与该产品提交完全一致。在干净检出上用 UE 5.6.1 CL44394996 制作 Win64 Development 包 `B01-0.1.0-f0a7d2a`。[包身份](G:/UEgame/.worktrees/pipelines/ops/Deliverables/B01-0.1.0-f0a7d2a/BUILD-IDENTITY.json)记录源码、配置、引擎及默认地图。独立验收在同一归档上串行启动 13 次。[逐次执行清单](G:/UEgame/.worktrees/pipelines/ops/.build/b01-closure-receive-20261212/run-20261212-005616/executed.json)对应每个子目录中的原生 JSON、HTML 及游戏日志。11 个正常窗口用例和 2 个隐藏窗口用例分别执行 1/1。逐例状态为 Success，错误、警告、未运行数均为 0，测试与进程或启动器退出 0。

| 验收条件 | 对应构建、观察与执行记录 |
| --- | --- |
| Linux 与 UE 编译同一核心，Game/Editor 共用一个 Runtime 模块 | [PR #56 CI](https://github.com/nilesthump/UEgame/actions/runs/48830912285) 在 Ubuntu 24.04 用 GCC 13、CMake/CTest 3.28.3 构建。[本包 UAT 日志](G:/UEgame/.worktrees/pipelines/ops/.build/package-B01-0.1.0-f0a7d2a.log) 中两个 Win64 Development 目标均成功，使用 MSVC 14.38.33145 与 SDK 10.0.22621.0。[Linux 编译清单](G:/UEgame/.worktrees/pipelines/ops/.build/b01-main-091c901-linux/compile_commands.json) 与两个 UE 目标的编译响应文件指向同一 `ExperimentCore/src/Session/ExperimentSession.cpp`。Game、Editor 均只加入 `UEgame`，工程只声明这一个项目 Runtime 模块。 |
| 显式核心用例，世界启动、发现威胁、首次对哥布林攻击三个独立起点，同批顺序 | [#56 的 Linux JUnit](G:/UEgame/.worktrees/pipelines/ops/.build/ci-pr56-48830912285/ctest-junit.xml) 中 8 个具名 CaseId 均实际运行，失败与跳过为 0。[本轮 Editor 原生报告](G:/UEgame/.worktrees/pipelines/ops/.build/b01-final-editor-f0a7d2a/native/index.json) 10/10，包含同一目录的 8 个核心用例及 WorldBinding、DraftTextSource。`IndependentStarts` 验证发现前攻击不补记发现。`StableBatchDeathPriority` 验证未完结批次不能提交，同批清场与死亡并存时先判死亡。`FactIdentityAndDelivery` 与 `EffectEligibility` 验证身份、次序及一次性效果。Editor 与独立包均对应 `f0a7d2a`。NullRHI 仅用于这次宿主检查。启动日志在测试开始前有两条无 CaseId 的 `Condition failed`，原生报告逐例零错误、零警告，测试退出 0。 |
| Win64 独立启动，实际装配与就绪 | 同包 `Bootstrap` 加载默认 B01Bootstrap 地图，确认唯一 Director、实际 BeginPlay 回执、相机与就绪提示。`6f90dd2` 将绑定移到装配前，`RescueTeardown` 在运行中创建第二个 Director，确认它不抢输入也不多生成参与者。`f0a7d2a` 等待灰盒角色与输入组件实际就绪，[DelayedReadiness 1/1](G:/UEgame/.worktrees/pipelines/ops/.build/b01-closure-receive-20261212/run-20261212-005616/delayed-ready/index.json) 验证缺件时保持 Preparing、时钟未启动，恢复后只登记一次。 |
| 旧轮事实与回调隔离 | 同包 `Lifecycle` 在三次销毁与替换后检查旧 Ready、观察与解绑。`RescueTeardown` 在救援中销毁 Director 并回收对象，确认旧回调无法推进新轮。两项各 1/1，覆盖同一 UWorld 内的销毁、回收和替换。 |
| 输入或事实到可见反馈 | 同包 [Aftermath 1/1](G:/UEgame/.worktrees/pipelines/ops/.build/b01-closure-receive-20261212/run-20261212-005616/aftermath/index.json) 经 PlayerController 注入 E，Session 发出类型化快照请求，Director 采样已注册角色，Subsystem 回报结算，Session 发出停止效果。[启动画面](G:/UEgame/.worktrees/pipelines/ops/Deliverables/B01-0.1.0-f0a7d2a/Windows/UEgame/Saved/Screenshots/Windows/B01Bootstrap00000.png)可见就绪提示，[结果画面](G:/UEgame/.worktrees/pipelines/ops/Deliverables/B01-0.1.0-f0a7d2a/Windows/UEgame/Saved/Screenshots/Windows/B01Aftermath00000.png)可见小孩死亡及 NAR-0004 草稿。死亡状态为灰盒预设。 |

同包正常窗口还覆盖 RescueSuccess、Revisit、剑术/魔法/混用三种 TownDialogue 与 DraftTextSource。已逐张核对[14 张本轮截图](G:/UEgame/.worktrees/pipelines/ops/Deliverables/B01-0.1.0-f0a7d2a/Windows/UEgame/Saved/Screenshots/Windows/)。群众/教师的草稿 ID 分别为剑术 0001/0005、魔法 0002/0006、混用 0007/0003，文本与 [TEXT.csv](../contracts/narrative/TEXT.csv) 一致。魔法路线三组截图的尾号分别为正常 00000、隐藏启动 00001、运行中隐藏 00002。

[隐藏启动](G:/UEgame/.worktrees/pipelines/ops/.build/b01-closure-receive-20261212/run-20261212-005616/startup/window.txt)在测试前隐藏 HWND 1968904，同一窗口恢复，其他匹配窗口数为 0。[运行中隐藏](G:/UEgame/.worktrees/pipelines/ops/.build/b01-closure-receive-20261212/run-20261212-005616/runtime/window.txt)对应 HWND 2034440，隐藏前群众字幕已累计 1.239 秒。隐藏至请求恢复 7.027 秒间的 210 个采样帧没有合格绘制或回执。恢复后群众从零重新累计，到第 707 帧满足 5.833 秒门槛，教师于第 903 帧满足 5.667 秒门槛，各送达一次。

接手时的产品 `b58e07d`、[独立验收 df15b96](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)均包含于 `47485c8`。该基线的产品、构建及测试输入与 `b58e07d` 一致。旧包独立复验正常 10/10、隐藏 2/2，[持续最小化负例](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/negative-r2/index.json)记录 4 项预期超时、零业务回执。持续最小化负例在 `f0a7d2a` 上未重跑。

完整战斗、导航、环境后果、跨世界恢复和正式媒体各依对应工作包验收。这里的软件注入、D3D12 绘制及灰盒截图不证明实物手柄、端到端小于 50 ms 或本人体验。B01 集成复核时 B02 尚未启动，版本未发布。
