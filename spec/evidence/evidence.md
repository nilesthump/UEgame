# 验收证据（当前）

- 目标版本：`0.1.0`
- 实际线上版本：未发布（`onlineVersion=null`，无 tag）
- B01 产品记录复核于 2026-12-12。本次由指定的独立验收负责人核对原生报告。Win64 独立复测由原 test 工作区在 2026-11-23 执行。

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
| PROD-B01 | 0.1.0 | 最小纵向骨架与核心流程 | InProgress | 产品 `b58e07d` 与[独立验收提交 df15b96](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)的逐项记录见下。 | 重复 Director 装配与灰盒初始就绪尚待修复及复测。PR/CI、main 复核与 B14 移交待完成。 |
| DISPLAY-01 | 0.1.0 | 少量文本 UE 显示/字幕接入 | Partial（六条回访草稿与 NAR-0004 草稿探针可见） | 三条路线各核对两张字幕截图，Aftermath 核对失败旁白；截图编号及文本 ID 见下 | 正式文本、语音与字幕同步、听辨待验 |
| PERF-01 | 0.1.0 | 输入→渲染 <50ms | NotRun | 无 | 测量链未建立 |
| FEEL-01 | 0.1.0 | 本人因果体验 | NotRun | 无 | 未试玩 |

```text
Governance(2026-11-09)=Passed
TaskBranches=Removed (7 remote / 9 local / 5 worktrees)
ProductRelease=NotRun
MainIntegration=#17 / #20 (exact SHA in Git)
```

## B01 骨架逐项核对

产品提交 `b58e07d`、验收提交 `df15b96` 均在接手基线 `47485c8` 的历史中。经 Git 比对，该基线的 Source、Tests、Config、Content、工程及 CMake 入口、草稿文本与产品候选一致。[PR #53 的 CI](https://github.com/nilesthump/UEgame/actions/runs/45153258835) 属于该候选。后续产品修改影响的场景须绑定新的构建和执行记录。

| 验收条件 | 已有构建与执行证据 | 覆盖边界 |
| --- | --- | --- |
| Linux 与 UE 同源编译，Game/Editor 单 Runtime | [Linux 编译命令](G:/UEgame/.worktrees/pipelines/tech/.build/core-routes-1122/compile_commands.json)与 UE 的 UnrealGame、UnrealEditor 两份 `ExperimentSession.cpp.obj.rsp` 均编译 `ExperimentCore/src/Session/ExperimentSession.cpp`。[候选包 UAT 日志](G:/UEgame/.worktrees/pipelines/tech/.build/package-B01-town-viewport-20261123.log) 的 UEgameEditor、UEgame 两个 Win64 Development 目标成功，使用 MSVC 14.38.33145 和 SDK 10.0.22621.0。 | `.uproject` 只声明 UEgame Runtime，Game/Editor 各只加入 UEgame。 |
| 显式核心用例，A02 三个起点与同批顺序 | [候选的 Linux JUnit](G:/UEgame/.worktrees/pipelines/tech/.build/core-routes-1122/runtime-visibility.xml)列出 8 个实际运行的 CaseId，失败、跳过均为 0。工具链为 GCC 13.3.0、CMake 3.28.3。`IndependentStarts` 独立验证世界就绪、发现威胁、首次对哥布林攻击。`StableBatchDeathPriority` 拒绝未完结与重复批次，在同批清场时先判玩家与小孩死亡。`FactIdentityAndDelivery`、`EffectEligibility` 核对轮次、事实顺序及一次性效果派发。 | [较早 Editor 报告](G:/UEgame/.worktrees/pipelines/tech/.build/b01-draft-editor/index.json)含当时的 6 项共享核心、世界绑定与文本源。该报告未覆盖随后增加的跳时与回访两个共享用例。 |
| Win64 独立启动与最小输入链 | `B01-town-viewport-20261123` 同包默认 [Bootstrap 1/1](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/normal/default/index.json) 验证地图、单个 Director、BeginPlay 就绪回执和相机。[Aftermath 1/1](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/normal/aftermath/index.json) 由 PlayerController 注入 E，Session 请求稳定快照，Director 采样已注册角色，Subsystem 回报结算，Session 派发停止效果。[默认画面](G:/UEgame/.worktrees/pipelines/tech/Deliverables/B01-town-viewport-20261123/Windows/UEgame/Saved/Screenshots/Windows/B01Bootstrap00001.png)与[结果画面](G:/UEgame/.worktrees/pipelines/tech/Deliverables/B01-town-viewport-20261123/Windows/UEgame/Saved/Screenshots/Windows/B01Aftermath00001.png)分别可见就绪提示和小孩死亡结果。 | D3D12 灰盒，死亡状态预设。默认场景只创建一个 Director，未验证第二个 Director 或初始灰盒角色未就绪时的处理。 |
| 旧轮事实与世界回调隔离 | 同包 [Lifecycle 1/1](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/normal/lifecycle/index.json) 在三次销毁与替换后检查旧轮 Ready、观察与解绑。[RescueTeardown 1/1](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/normal/rescue-teardown/index.json) 在救援中销毁 Director、回收对象，并验证延迟回调无法推进新轮。 | 已执行的销毁、回收和替换限于同一 UWorld。 |

完整战斗、导航、环境后果、跨世界恢复、正式媒体、实物输入、端到端延迟和本人体验仍各依对应工作包验收。B01 按[任务表](../tasks/001-causal-prototype/TASKS.md)的骨架条件结项。

## 0.1.0 / PR #53 本机独立复测

- test 从 446446b 串行运行同一归档。包根记录的产品提交 b58e07d 与 #53 源提交一致，配置为 Win64 Development，UE 5.6.1 CL44394996。[包身份](G:/UEgame/.worktrees/pipelines/tech/Deliverables/B01-town-viewport-20261123/BUILD-IDENTITY.json)
- 运行中隐藏。外部观测与游戏逐帧记录对应 HWND 526068。群众字幕隐藏前已累计 1.301 秒。隐藏至请求恢复的 7.020 秒内，210 个采样帧零合格绘制、零回执。恢复首绘从零计时，第 706 帧群众累计 5.860 秒（要求 5.833 秒），第 902 帧教师累计 5.669 秒（要求 5.667 秒），各送达一次。D3D12 魔法用例 1/1。[窗口记录](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/runtime/window.txt) · [逐帧日志](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/runtime/game.log) · [原生报告](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/runtime/magic/index.json)
- 隐藏启动。同一 HWND 1115972 在测试开始前隐藏，随后恢复可见，其他匹配窗口为零。群众、教师分别送达，D3D12 魔法用例 1/1，启动器退出 0。[窗口记录](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/startup/window.txt) · [原生报告](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/startup/magic/index.json)
- 正常窗口十项各 1/1，逐项核对 D3D12、进程退出 0、测试退出 0、原生 JSON 和 HTML，零错误、零警告。[逐例日志和报告](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/normal/)
- 独立审查者 verify 逐张核对本轮 14 张正例截图。魔法群众与教师的运行中隐藏、隐藏启动、正常回归图分别为 00003、00004、00005，其余八图为 00001。三条回访路线的角色、字幕 ID 和草稿正文一致，另四图为启动、救援、回访及死亡旁白。[截图目录](G:/UEgame/.worktrees/pipelines/tech/Deliverables/B01-town-viewport-20261123/Windows/UEgame/Saved/Screenshots/Windows/)
- 持续最小化负例。18:18:43（上海）在群众字幕出现后确认游戏窗口 IsIconic=True。原生报告记录四项超时：群众字幕重新出现、群众回执、教师字幕、回访结束。四项均为 windowMinimized=1、activeText 为空，全程零业务回执。原生测试退出 -1，进程 255，符合负例接收条件。上游记录五项超时；本轮首次显示已被用例观察到。[负例报告](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/negative-r2/index.json) · [游戏日志](G:/UEgame/.worktrees/pipelines/test/.build/receive53-1123/negative-r2.log)
- #51 旧样本缺少同帧视口身份，历史原因仍未证实。此次结论仅覆盖所测窗口状态、游戏绘制和业务回执。
- verify 独立审查本批产品差异、验收记录及 ops 交付说明，批准阶段性交付。[#53 接收记录](https://github.com/nilesthump/UEgame/pull/53) 已以 merge commit ef87e18d 并入 test。
