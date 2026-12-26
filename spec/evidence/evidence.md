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
| GOV-05 | 0.1.0 | 剧情文本唯一真源与结构检查 | Passed（结构），显示见 DISPLAY-01 | `7002840` 的 [TEXT.csv](../contracts/narrative/TEXT.csv) 7 条 final，0004 保留 draft。[结构脚本](../../Scripts/Validation/Test-NarrativeText.ps1) 实查 8 条通过。 | 声音待验 |
| GOV-06 | 0.1.0 | 证据收敛与无平行结论文件 | Passed | 本文件为唯一当前结论；`RepositoryBaseline` 检查无 `evidence-latest/final` | 历史文件仍在 Git，不另建当前副本 |
| GOV-07 | 0.1.0 | 精简 CI 与 required checks | Passed | [PR #14 检查](https://github.com/nilesthump/UEgame/actions/runs/42632616056) baseline+narrative-text 成功；最终 [PR #17 检查](https://github.com/nilesthump/UEgame/actions/runs/42634934355) baseline+narrative-text+core-linux 全部成功；[#27 检查](https://github.com/nilesthump/UEgame/actions/runs/42640294190) repository-baseline+core-linux 成功，narrative-text 按路径跳过 | 未执行产品构建 |
| GOV-08 | 0.1.0 | 发布状态/流程与未发布记录 | Passed | [state.json](../releases/state.json)：`onlineVersion=null`、`onlineTag=null`、`unreleased` | 无正式产品发布 |
| FLOW-01 | 0.1.0 | 九个规定 MR 流向 | Passed（9/9） | growth→tech [#9](https://github.com/nilesthump/UEgame/pull/9)；growth→narrative [#10](https://github.com/nilesthump/UEgame/pull/10)；narrative→tech [#11](https://github.com/nilesthump/UEgame/pull/11)；tech→art [#12](https://github.com/nilesthump/UEgame/pull/12)；art→tech [#13](https://github.com/nilesthump/UEgame/pull/13)；tech→test [#14](https://github.com/nilesthump/UEgame/pull/14)；maintenance→ops [#15](https://github.com/nilesthump/UEgame/pull/15)；test→ops [#16](https://github.com/nilesthump/UEgame/pull/16)；ops→main [#17](https://github.com/nilesthump/UEgame/pull/17) | 无（证据修正 PR #18 不改变九条流向） |
| MAIN-01 | 0.1.0 | `ops → main` 治理集成 | Passed | [#17](https://github.com/nilesthump/UEgame/pull/17) 合并为 `3bd0c84`；证据同步 [#20](https://github.com/nilesthump/UEgame/pull/20)；`main` 已更新，线上仍未发布 | 无产品发布 |
| PROD-B01 | 0.1.0 | 最小纵向骨架与核心流程 | Integrated | [PR #56](https://github.com/nilesthump/UEgame/pull/56)，产品 `f0a7d2a`，合并 `091c901`，逐项执行见下。 | B01 骨架条件已满足。共享检查入口按[进度台账](../progress/CURRENT.md)移交 B14。 |
| PROD-B02 | 0.1.0 | 跨域接口基线 | Integrated | [PR #58](https://github.com/nilesthump/UEgame/pull/58) 以 merge commit `89f1ba1` 合入，整树与候选 `a1d37b3` 一致。独立复核了[三组接口、宿主恢复入口及诊断关联](../tasks/001-causal-prototype/B02-INTERFACES.md)。从 main 以 GCC 13.3 Release 全新构建，[CTest](G:/UEgame/.build/b02-main-89f1ba1/linux/ctest-junit.xml)运行[共享清单](../../Validation/Cases/Core.json)当时全部 15 项（B01 八项、B02 七项），逐项通过。该提交的干净源码快照经 [UE 5.6.1 Win64 Development 构建](G:/UEgame/.build/b02-main-89f1ba1/editor-build.log)，[Core 原生报告](G:/UEgame/.build/b02-main-89f1ba1/Core/index.json)运行相同 15 项及 CheckpointBinding，共 16/16。逐例零错误警告，[进程](G:/UEgame/.build/b02-main-89f1ba1/Core/process.json)和[自动化日志](G:/UEgame/.build/b02-main-89f1ba1/Core/editor.log)均退出 0，NullRHI、NoSound 启动阶段另有两行 Condition failed。[D3D12 视口场景](G:/UEgame/.build/b02-main-89f1ba1/Input/index.json)及[进程](G:/UEgame/.build/b02-main-89f1ba1/Input/process.json)通过，确认世界结果和输入清理，源码快照未生成 DefaultInput.ini。[仓库基线](G:/UEgame/.build/b02-main-89f1ba1/repository.log)、[任务回归](G:/UEgame/.build/b02-main-89f1ba1/task-baseline.log)与[叙事结构](G:/UEgame/.build/b02-main-89f1ba1/narrative.log)通过。 `18c5e56` 迁移媒体值定义、保留旧包含入口，[Linux 23/23](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/ctest-media01/ctest-junit.xml)、[Editor 23/23](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-02757fe287a94215899effee43c03c3f/execution/report/index.json)、[存档 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-b37e9506f84b4681a0cd80e50ddf6a4b/execution/report/index.json)、[暂停与结束](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/voices-51969ebfa6fa44d8b9e10c2a827ad425/execution/report/index.json)、[真实声源](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/sources-961b5aa235674f6fb69fd2c827b82678/execution/report/index.json) 均通过。 | B15 负责三组接口的真实领域联调与输入至实际呈现的延迟测量。 |
| PROD-B03 | 0.1.0 | 球面活动区与小地图 | Integrated，[主线复核](#7b64188-主线复核) | [PR #60](https://github.com/nilesthump/UEgame/pull/60) 合并为 `0ebb9c5`。复核时逐字节核对 570 个主线归档文件，隔离候选目录重新编译 UE 5.6.1 Win64 Development。Linux/GCC 13 实跑 18/18，包括 B03.Spherical.SpatialProjection。D3D12 默认地图中 MinimapBinding、SpatialBinding、B01.Bootstrap 共 3/3，逐例零错误警告，进程退出 0 且完成清理。编辑器启动记录两条 VisionOS 图标缺失警告。[Linux 原生报告](G:/UEgame/.build/main-0ebb9c5-core/ctest-junit.xml) · [UE 原生报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/b03-spatial/world-05/index.json) · [进程](G:/UEgame/.worktrees/pipelines/maintenance/.build/b03-spatial/world-05/process.json) [PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d` 复核[地图与移动 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/map-0953a186803b41fea57ce79999acac6d/execution/report/index.json)。 | [同帧观测已在主线复核](#7b64188-主线复核)。 |
| PROD-B04 | 0.1.0 | 共用移动、导航坐标变换 | Integrated，[主线复核](#7b64188-主线复核) | [PR #62](https://github.com/nilesthump/UEgame/pull/62) 合入移动后，验证工程核对 575 个主线文件并重新构建。默认地图的 RadialMovement、SpatialBinding、MinimapBinding 与 Bootstrap 实跑 4/4，均零错误和警告。坡面走、小跑、跑分别实测 179.99、349.90、599.21 cm/s，包括冻结和更换代次后的旧输入失效。[主线实景](G:/UEgame/.worktrees/pipelines/maintenance/.build/b04-movement/world-04/execution/index.json) · [文件核对](G:/UEgame/.worktrees/pipelines/maintenance/.build/b04-movement/main-25d46f9-source.json)。[PR #63](https://github.com/nilesthump/UEgame/pull/63) 的主线从头构建，Linux GCC 13 实跑全部 21 项含两个球面投影用例。[CTest](G:/UEgame/.build/main-4d7e8d9-core/ctest-junit.xml)。候选 `b0ed909` 在独立倾斜球冠上实跑 GeometryExport 与 RecastRouteAndRecovery，2/2 无错警，20 个路径点，侧向绕行 302.1 cm。覆盖碰撞失效、未确认销毁、事务退役、重建和旧代拒绝。[D3D12 报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/navigation-792d9456d4f14eab94115994b584d8f9/execution/report/index.json) [PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d` 复核[导航 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/navigation-19e6c0b55ae44328b04860b2901eb5c3/execution/report/index.json)。 `703140a` 在[导航版本 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/navigation-5aa8f40224cb42489fe9b23c8dae533a/execution/report/index.json)核实重建期间旧版本不可用。 见[候选实测](#正式地图的救援和回访)。 | [倒木追击及改道已在主线复核](#7b64188-主线复核)。 |
| PROD-B05 | 0.1.0 | 玩家输入、相机与闪避 | Integrated，[主线复核](#7b64188-主线复核) | `b322cb4` 的闪避资格、威胁选择与既有核心用例在 [GCC 13](G:/UEgame/.worktrees/pipelines/maintenance/.build/b05-dual-core/ctest-junit.xml) 和 [UE Editor](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-20e166b246074cae90b74492dd201aa2/execution/report/index.json) 均为 23/23。 `94c7a0d` 的 [玩家场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/player-903adf20b1e74553ab735ae3f2dc85bd/execution/report/index.json) 3/3，[默认地图](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/map-573eb5e6769741209df5af33759917eb/execution/report/index.json) 4/4。覆盖键鼠和模拟手柄、同帧短按、瞄准、双视角、地图、失焦、重建、落地与跨代解绑。 [联合烘焙](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/cook-07.log) 完成 472/472，核实输入和玩家资产共 21 份。 [PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d` 的 [685 文件归档核对](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-e53a29d-source.json)、[Linux 23/23](G:/UEgame/.build/main-e53a29d-core/ctest-junit.xml)、[Editor 23/23](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-7f02bb9155f243c588c04cd25b2cd29c/execution/report/index.json)、[D3D12 玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/player-362c552d0bd543a6be50b42ec299aa95/execution/report/index.json) 已复核。`dbdad59` 的 [恢复场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/player-save/.build/save-53ff591abbbd4b03bbdeaf7fbf4e95b5/execution/report/index.json) 覆盖半程闪避、空中恢复、一次落地、旧代松键和步速、朝向、跳跃计数、阻挡负例。[玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/player-save/.build/player-474ae6c773c34e0cb77ef3444d3bd0df/execution/report/index.json)、[地图 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/player-save/.build/map-b8d8873df37848f7a87304033721c5db/execution/report/index.json) 回归通过。 [PR #66](https://github.com/nilesthump/UEgame/pull/66) 的 `85910bf` 经 [703 文件核对](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-85910bf-source.json)，主线[恢复 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/save-bfa0a51813574b50bb2b4a1a940284fc/execution/report/index.json)、[玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/player-251d597bc38c41ef81c6a099ed8e3d01/execution/report/index.json)、[地图 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/map-43613c6feeff45bf809cb003e2750dac/execution/report/index.json) 通过。 见[候选实测](#正式地图的救援和回访)。 | [第三人称角色与闪避](#角色与原世界重开)和[模拟输入链](#7b64188-主线复核)已复核。实物手柄和全场输入到画面的时延未验。 |
| PROD-B06 | 0.1.0 | 战斗、弹道与有序结算 | 组件与会话绑定已在主线复核 | `86ac17c` 的弹道、发射域和方向见 [Linux 26/26](G:/UEgame/.worktrees/pipelines/maintenance/.build/battle26/.build/ctest-battle26/ctest-junit.xml)。`306af24` 增加接触组、伤害落地和飞行物排序，见 [Linux 29/29](G:/UEgame/.worktrees/pipelines/maintenance/.build/battle29/.build/ctest-battle29/ctest-junit.xml)、[Editor 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-2fb21e72753c4b9d9b68a8157a98aaf8/execution/report/index.json)，两批共六项 B06。 [PR #66](https://github.com/nilesthump/UEgame/pull/66) 的 `85910bf` 复核 [Linux 33/33](G:/UEgame/.build/main-85910bf-core/ctest-junit.xml)、[Editor 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-89b5a35881414ffb85ccfa557bcc5308/execution/report/index.json)。 `a0e834d`、`83c5887` 和 `848697d` 通过战斗、空闲批次和回档验证。见[组件实测](#85910bf-后的战斗与回访组件)。 `462a656` 改用当前地面支撑，起刀即受阻时重算共同区间，见[战斗场景 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/fight-fd80396c47204e40840b5bba405353d5/execution/report/index.json)。 见[候选实测](#正式地图的救援和回访)。 | [独立包三路结局](#a3b857c-主线复核)已执行，[连续受击战死](#角色与原世界重开)已测，[高纬球扫和落地恢复](#高纬度弹道与落地恢复)待主线复核。 |
| PROD-B07 | 0.1.0 | 哥布林与遭遇行为 | Integrated，[主线复核](#7b64188-主线复核) | `8b443ea` 的四项规则随 [Linux 37/37](G:/UEgame/.worktrees/pipelines/maintenance/.build/goblin37/.build/goblin37-core/ctest-junit.xml)、[Editor 37/37](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-d56e48d9cea24f9d99aed2ab55ce103f/execution/report/index.json) 运行。`b5b84ea` 在 [UE 场景 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/goblin-21df8e31b0294d6eacb025844511adf5/execution/report/index.json) 验证五条路径、共同目标、换代重求、拳击与拾取。 `c931f8a` 增加实际阻墙、转徒手和原棒重试，见[场景 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/goblin-dd2a18c60a704c608cf94557c9a4d7b9/execution/report/index.json)。 见[候选实测](#正式地图的救援和回访)。 | [独立包遮挡观察](#a3b857c-主线复核)已执行，[孩子终态与目击](#角色与原世界重开)已测，[倒木追击已在主线复核](#7b64188-主线复核)。 |
| PROD-B08 | 0.1.0 | 切削和倒木 | Integrated | `0b0193b` 的四项规则含切除重叠、同刀预算、先挡切口及断开。见 [Linux 41/41](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/trees41b-core/ctest-junit.xml)、[Editor 41/41](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-c7521fc303ef4b24bb507dc2d75ff969/execution/report/index.json)。 `f0c1cc9` 的[UE 木体 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/trees-e80bcc7dcba04b4fbbc4784a51d3669d/execution/report/index.json)覆盖动态切面与复合碰撞、失败不发布、相对运动、真实支撑与恢复。 见[候选实测](#正式地图的救援和回访)。 | [倒木和雨界切断](#倒木追击和雨界切削)已实测，[同刀跨断面额度和恢复](#同一刀在断面上的额度与跨树恢复)已在主线复核。[角色支撑](#b7ec857-主线复核)已复核，[竖劈通行](#二次竖劈与受阻木段重试)已在[主线复核](#e9d714b-主线复核)。 |
| PROD-B09 | 0.1.0 | 材料、雨程与年代结算 | 规则和组件实测通过 | `d699e2b` 拒绝有缺面的木块，允许烧尽时保留体积为零。含四项环境用例的 [Linux 45/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/env45b-core/ctest-junit.xml)、[Editor 45/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-eda47b8ce6f245c88c82358f36dfaff6/execution/report/index.json)。 `efb614a` 在[UE 环境 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/environment-dd3ce49f390c41a386c170ba367ca8fd/execution/report/index.json)验证材料、雨程、年代切换与导航屏障。 见[候选实测](#正式地图的救援和回访)。 | [雨界切断与材料传承](#倒木追击和雨界切削)已实测，独立包的火雨、燃尽和回访表现待验。 |
| PROD-B10 | 0.1.0 | 回访方向与媒体聚合 | 回访组件和文本已在主线复核 | `87ecf4e` 的 [救援场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/rescue-797285511e9a480982b759eef583e8ce/execution/report/index.json) 验证成功前和非当前轮次没有回访方向。`810d618` 覆盖分支、接近与挽留、媒体送达、连续阅读，新增未来与过期绘制拒绝及边界复测。[Linux 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/revisit33b/.build/ctest-revisit33b/ctest-junit.xml)、[Editor 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-3aaf00d4be67416981915835e437584a/execution/report/index.json)。 [PR #66](https://github.com/nilesthump/UEgame/pull/66) 的 `85910bf` 复核[救援](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/rescue-1274d30cc5704718bb566f0d448e872d/execution/report/index.json)、[导入](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/draft-75718f9a204c489f98987fe31e6c9c69/execution/report/index.json)、[剑术](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/sword-09d424c40ea74e429d07f55c38f8cc70/execution/report/index.json)、[魔法](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/magic-3e0aa68bd9a246ea9c73f5ad481c1fb7/execution/report/index.json)、[混用](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/mixed-69d7a3cb64444e20b70edf70a71fff06/execution/report/index.json) 各 1/1。 `3fdd6c8` 接入场景及布局恢复，`7002840` 定稿。见[组件实测](#85910bf-后的战斗与回访组件)。 见[候选实测](#正式地图的救援和回访)。 | [独立包主动静音回访](#a3b857c-主线复核)已执行，[先见教师及挽留](#角色与原世界重开)已测，已核对[送达顺序](#正式路线的送达顺序与重播)，正式语音及本人体验待验。 |
| PROD-B11 | 0.1.0 | 世界声源、语音实例与音量设置 | 运行时已合入并复核 | `ed40a95` 的 17 文件按 `7b6489f` 独立构建。Editor 27/27，D3D12 下语音暂停与结束、世界声源、音量设置各 1/1。8 个进程均正常退出，原生用例零错误与警告。[进程与报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/b11-runtime-only/reports.json) [PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d` 复核[音量和选档 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/settings-cd6c61fcf6f54fed926c344c8641584b/execution/report/index.json)。 见[候选实测](#正式地图的救援和回访)。 | 失联用例使用测试波形，未实测声卡拔插，[正式世界事件](#正式地图声音与进程恢复)已实跑，正式声音资源待验听及导入。 |
| PROD-B12 | 0.1.0 | 存档、终态和恢复 | Integrated | [PR #64](https://github.com/nilesthump/UEgame/pull/64) 接收原子发布、快照编解码和领域冻结。`069aea3` 校验结算语义并兼容旧版。[编辑器报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/domains-fixed-09/.build/B11-settings/editor-08c5eae60f954541b01ace87adcdda0b/execution/report/index.json) 实跑 30/30，含终态确认后清单暂失与重试。`200d98c` 的存档配置在 [Windows 地图烘焙](G:/UEgame/.worktrees/pipelines/maintenance/.build/domains-fixed-09/.build/cook-19.log) 450/450 后核实存在。 `d32aecc` 的[设置与恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/domains-fixed-09/.build/B11-settings/settings-22d1fe7eb4a848448c2b5f25dd8e28f3/execution/report/index.json) 2/2，模拟按键验证两次故障要分别确认。`6955677` 的[进程重启](G:/UEgame/.worktrees/pipelines/maintenance/.build/domains-fixed-09/.build/checkpoint-restart-21.json) 由 PID 55704 写入，44996 恢复。已弃用代次 1，代次 2 提交续点后激活，跨进程时长标为不完整。[联合检查](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-82609930399a4fd880e28142a0af9527/execution/report/index.json) 8/8。 [PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d` 复核[存档与媒体 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-ceac3f22717347f18b50fdde7f04ce48/execution/report/index.json)。`99f3aa0` 在续存冻结前复验证明，[故障回归 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/player-save/.build/checkpoint-74292a7d883d4a669957993887e4f4ac/execution/report/index.json) 包含主动解除媒体冻结及修复重试。`ea27789` 的 [玩家恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/save-18d7aed65f78439d9777c66879230ca3/execution/report/index.json) 在 D3D12 离屏绘制验证本代遮罩前禁止装入、激活后撤罩。[存档 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/checkpoint-ea99833cdb854bf6bc4d09f075460f81/execution/report/index.json)、[设置 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/settings-1567a4861cd446e3816630c93adf39bf/execution/report/index.json)、[玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/player-29de588c61994035adc889b8c8bc8a0d/execution/report/index.json)、[地图 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/map-8f3bfa41a30144f7a60e6cd1d490db7a/execution/report/index.json) 通过。尚未验证实屏呈现或跳时恢复。 编辑器初始化出现未归属用例的 Condition failed 和平台图标警告，验收以各具名报告及实际进程为准。 [PR #66](https://github.com/nilesthump/UEgame/pull/66) 的 `85910bf` 复核[存档 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/checkpoint-99684bcf88df4d9dac4b56421473de1c/execution/report/index.json)及 B05 同代视口恢复。 见[候选实测](#正式地图的救援和回访)。 | [包内跨进程恢复](#a3b857c-主线复核)已执行。[同世界手动重开](#角色与原世界重开)已测。[继续点写入故障](#继续点写入故障)已在主线复核。[格式 4 实际回读](#b7ec857-主线复核)已复核。 |
| PROD-B14 | 0.1.0 | 四层验收工具 | Integrated | [PR #58](https://github.com/nilesthump/UEgame/pull/58) 与 [PR #59](https://github.com/nilesthump/UEgame/pull/59) 已合入。独立复核主线 `afbcd16` 的 168 个产品输入与运行清单逐项相符。Ubuntu 24.04 / GCC 13.3 / CTest 3.28.3 原生执行 16/16，UE 核心 16/16，D3D12 视口模拟输入与隔离文件故障各 1/1。三份 UE 报告逐例成功、零错误警告，发现及执行进程均退出 0 并完成清理，编辑器与模块身份匹配。UE 5.6.1 Win64 Development 完成构建、Cook、Archive，复核 47 个归档文件，独立游戏以 D3D12 加载默认地图并退出 0。[全流程报告](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/summary-e924c2797eaf4d5095a33dfea85137a8.json) · [独立游戏日志](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/packaging/startup/startup.log) | 同一包导入空人工记录后，包内观察、呈现延迟、本人反馈均为 NotRun，技术与交付门禁均为 Incomplete。[人工导入报告](G:/UEgame/.build/validation-main-afbcd16/.build/validation/3eed312a214540289b6d0ae259234a20/summary-d7a1ea27c3b04f6295c212675f954125.json)。独立复跑 CTest 反例、14 个 UE 报告夹具及素材身份、21 个人工记录夹具、40 个合成性能夹具及模板/缺文件检查和 5 个进程用例通过。[进程回执](G:/UEgame/.build/validation-main-afbcd16/.build/validation/process-c85e574006de494e8a7a8d6da7d6c841/receipts.json)。另核过往[外部 Linux 回传](G:/UEgame/.build/B14-2b3743c0/.build/validation/b3bb6911bb8a4018bc48cfa69809a690/summary-8db0205973294ae08f9f27ee5805c3cd.json)，Linux 为 Passed、缺 UE 时为 Blocked。[普通地图批次](#正式地图声音与进程恢复)另行实测。[主线归档与存档隔离复测](#a3b857c-主线复核)。实物手柄、独立包体验、真实呈现延迟和本人反馈归 B15。 |
| PROD-B13 | 0.1.0 | 世界音效和回访对白源 | 源素材重建通过，设备听辨待验 | [PR #61](https://github.com/nilesthump/UEgame/pull/61) 合入主线 `919d4c0`。按制作配方重新渲染，独立复核 16/16 个 WAV 和导入清单均与主线逐字节一致。[重建记录](G:/UEgame/.build/main-919d4c0-audio/receipt.txt) · [16 项分轨试听](../../Assets/Audio/SFX/) · [七项动作音第三版](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v3/七项动作音合辑.wav) · [起跳与防反分项对听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/) · [火球分层试听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-fireball-v3/火球分层试听.html) 见[候选实测](#正式地图的救援和回访)。 | 本人已反馈首版动作声和火球，随后回复“先不改了”，保留 16 项现版。7 条对白已制成。旁白未定稿。未取得完整设备听辨记录，未执行正式声音导入和包内有声验收。 |
| DISPLAY-01 | 0.1.0 | 回访正文和独立字幕 | 首批三条整体通过，另四条逐项通过 | [实际显示和字幕观察](#display-01-回访正文与独立字幕)覆盖 0001、0002、0003、0005、0006、0007、0008，含重播和中断。`c5f4363` 记录观察后，`7002840` 逐条转为 final。 | 0004 保留草稿，声音 NotRun。 |
| PROD-B15 | 0.1.0 | 全场集成与交付 | [独立包复测 15/15](#独立包的十五个阶段)，交付未完成 | [Win64 独立包自动化](#角色与重开技术包) | 实物手柄、正常声音、性能覆盖、包内人工观察及本人四类比较记录待验。 |
| PERF-01 | 0.1.0 | 输入→渲染 <50ms | 尚未证实 | [最初视角切换](#切换视角的实际呈现采样)和[三种操作的两轮诊断](#转向起步与视角切换的呈现诊断) | 尚缺实际可见性、误差、开销标定及其他操作与负载覆盖 |
| FEEL-01 | 0.1.0 | 本人因果体验 | NotRun | 无 | 未试玩 |

```text
Governance(2026-11-09)=Passed
TaskBranches=Removed (7 remote / 9 local / 5 worktrees)
ProductRelease=NotRun
MainIntegration=#17 / #20 (exact SHA in Git)
```

## 正式地图的救援和回访

候选基线为 `a980554`，下列 UE 5.6 Win64 Development 测试使用隔离的用户目录。每个计入的用例均执行完成，原生报告内具名用例没有错误或警告。启动期另有 VisionOS 图标警告和 NullRHI 启动时的 Condition failed 日志。键位、视角和失效事件由测试驱动。此处不证明实物手柄、物理声卡拔插、独立包或端到端延迟。

- `6769b63` 增加三份场景配置。[Windows 烘焙](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/cook-field08b.log)实际烘焙 470 包，平台跳过 7 包，核实三份新增配置与战斗、回访、存档配置。该次烘焙不含后续语音。
- `de3555b` 和 `a601648` 让存档核验可使用已退役的救援阵容，`cfdcc9b` 移除已倒地敌人的站立阻挡。[战斗 11/11](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/fight-e3f9bfab895a4cedb107a7e2fc7cb333/execution/report/index.json)含极短子步、恢复碰撞和发射口，[遭遇 5/5](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/goblin-deb159c2935f441f930e4b12b991471f/execution/report/index.json)含已退役名册。两组分别来自 field09e 与 field09b。
- `3543857` 接通真实地图组件。`9a5413b` 增加路线和回访用例。[魔法救援](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/victory-9c96677cfd604e19bcc81be9c655bf5d/execution/report/index.json)在 field09b 通过，[剑术救援](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/melee-d9be32a06529421eaa07f4af995301e3/execution/report/index.json)、[混合救援](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/mixwin-7462638f748e469e8ac4cc823c6cb4ce/execution/report/index.json)、[镇中砍树](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/towncut-f343f87d19974686b43979779bc01c20/execution/report/index.json)在 field09e 各 1/1。包含通过视口出招、身体接触、真实结算、旧阵容退役、回访开控及刀口碰撞和导航更新。

### 6320f32 联合回归

[构建](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/build-field10.log)和[输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/input-field10.json)对应以下 12 组共 19 项。field10a 仅重新分配独立进程与新存档目录，沿用 field10 构建。

- `0b83124` 修正已暂停语音在二次冻结时失效的等待。[修正前失联失败](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/loss-f3c67ce11a094a54a71dd7d90c62716b/execution/report/index.json)在相同测试的第三个实例触发。修正后[语音失联 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/loss-cea6fbbf93d549f3be5c00cbc515d111/execution/report/index.json)覆盖停止与销毁，解冻后只报一次故障。[检查点与绑定 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-fe70d84c52874c269571cb9da88f9012/execution/report/index.json)和[暂停与结束 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/voices-9dacc44dee884d24aa3d27b081e77d7f/execution/report/index.json)通过。
- `6320f32` 对齐布局、环境与声音的年代。[修正前场景与声音错代](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/standby-d15179e7d78548109987ff84f6d663c3/execution/report/index.json)已复现。修正后[待命场景恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/standby-64e3330219f945d6b7b486a2c8903e96/execution/report/index.json)、[首镇写入故障](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/rollback-0b8037d681d040ceb84e6b2094de022a/execution/report/index.json)、[新进程读镇](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/townread-0b8037d681d040ceb84e6b2094de022a/execution/report/index.json)各 1/1。阻止新目录创建，四次发布失败后自动回退旧跳时，重建六名救援角色并撤销两个回访障碍。重新抵达小镇后，回访提交和继续点的声音均属于第二个年代。
- [正式救援绑定](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/encounter-95bc784616b248afb0e6719d2f03e5ee/execution/report/index.json)、[救援写入](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/writer-8788806be0a34f8b92cb71033c75c402/execution/report/index.json)、[新进程继续救援](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/reader-8788806be0a34f8b92cb71033c75c402/execution/report/index.json)各 1/1。首次编排把救援和回访两组进程指向同一用户目录，误入既有选档页，失败的写入与读档不计入通过。复测使用独立的 `cold-8788806be0a34f8b92cb71033c75c402`。
- [剑术](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endsword-b04e2e07a5ae42649328b0b3a6000c0a/execution/report/index.json)、[魔法](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endmagic-de9af7ed7559447da86736dc57c04819/execution/report/index.json)、[混合](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endmixed-c5c6b5d5f7fc4486a854f080452e2aa7/execution/report/index.json)各 1/1，均为玩家选择静音的 TextOnlyChosen 路径。正常地图从救援进入小镇，再步行到镇民与教师处。各轮各导出一行结果，核对原路线、两条送达记录和正常结局。此处未验证正式有声路线。

### 回访声音源

`e4031bf` 的[七份对白](../../Assets/Audio/Voices/)和[逐项清单](../../Assets/Provenance/Audio/Voices-0.1.0.import.csv)对应已定稿的七个 SegmentId。[本机复验](G:/UEgame/.worktrees/pipelines/maintenance/.build/field09c-b13-voices.log)为 7/7，单声道 48 kHz PCM16，无削波。已逐条检查波形并通过会话内音频复听，重新合成两条镇民对白并去除 NAR-0007 开头的摩擦声。[分项试听页](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-Voices-e4031bf/对白分项试听.html)可按编号复听。设备人工听辨、校验修订、UE 导入和包内试听仍未完成。

### 补充身份检查与未救援场景

`cd64f79` 补充镇中角色和跳时请求的校验。field10b 的[待命恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/standby-ffabfe6efb97482688db1896849ebe9a/execution/report/index.json)、[写入失败回退](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/rollback-04bdcecd1d064d6e84c840a70fc73640/execution/report/index.json)、[重启读档](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/townread-04bdcecd1d064d6e84c840a70fc73640/execution/report/index.json)各 1/1。`fe1602c` 的[迟到观察](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/late-9f9351806e234418a1885be670ec2c54/execution/report/index.json)、[发现后离开](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/witness-727beb22c296436e96eac5b42b8b32be/execution/report/index.json)各 1/1。未发现遇险的玩家背向进入范围时没有结束，看到现场后才结束。已发现遇险的玩家离开现场后，孩子遇难时自动结束。两轮均没有出招、救援计时、跳时或回访，各导出一行 ChildDied。局部遮挡回归见下。

### 352142b 主线复核

[PR #68](https://github.com/nilesthump/UEgame/pull/68) 合入 `352142b`。核对[主线归档 874 个文件](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-352142b-source.json)后重建。[Linux GCC 13.3](G:/UEgame/.build/main-352142b-core/ctest-junit.xml)与[UE 核心](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-afebeb9a33fa4fc9aabacded9b313c66/execution/report/index.json)各 45/45，两个宿主用例相同。独立复核全部 32 组的发现和执行回执、PID、引擎日志、具名原生结果与退出码。UE 共 110 个不同用例通过，含这 45 个核心和 65 个其他用例。core 和 checkpoint 启动阶段合计仍有 8 条 Condition failed。未覆盖的独立包、实物设备及呈现时延维持待验。

- 三路回访与单行结果分别见[剑](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endsword-d69356d3c03f4f2fa4ba9517a2cc2404/execution/report/index.json)、[魔法](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endmagic-dfd83c1e3a1d4d34b5011d1530f7a69f/execution/report/index.json)、[混合](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/endmixed-afda5e422fe64a938026d1541a77d053/execution/report/index.json)。均主动选择文字模式。
- 恢复进程分离。救援[写入](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/writer-7fc659faeedf42358a5e8b8b93614f9e/execution/report/index.json)和[读取](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/reader-7fc659faeedf42358a5e8b8b93614f9e/execution/report/index.json)使用 PID 68068 和 56888，回访[回退](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/rollback-7516ff6ce3454de4b70a33bd3dfa4700/execution/report/index.json)和[重启](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/townread-7516ff6ce3454de4b70a33bd3dfa4700/execution/report/index.json)使用 73664 和 17252。两对用户目录分离。

### 倒地观察的遮挡

在 `352142b` 的旧观察逻辑上单独加入[反例](G:/UEgame/.worktrees/pipelines/maintenance/.build/review11a/occluded-30d36da5787e432da376cebc7302533b/execution/report/index.json)，距离 1139 cm 且身体被挡时第 6 阶段错误结束。`288e461` 按实际躯干和头部投影与视线判断。[遮挡](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/occluded-c79d3086904a4c51804e581f6216168c/execution/report/index.json)在原站立头位可见、倒地两点均被挡下保持至少 5 帧和 0.5 秒，撤去遮挡后才结束。[迟到](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/late-043eec7b53d04319843bb58105a35dec/execution/report/index.json)和[发现后离开](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/witness-2987941b227643dea16891877d5a30ed/execution/report/index.json)同步复测。三组各 1/1，独立复核每轮仅一行 ChildDied，仅第三组有 ThreatDiscovered 时间。

### 正式地图声音与进程恢复

`36279fa`、`2fc5c19`、`11fcd9d`、`531f336` 和 `64e8221` 接入世界声音。`5e4ce61` 增加按宿主执行的 UnrealSuite 入口。清单含 39 套、41 个执行阶段、122 个具名用例，登记数量不表示执行结果。以下记录只覆盖列出的项目。

- [联合执行](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/b2be59d61b0747d3849fdb66ffb6244d/summary.json)共 12 套、14 段，41/41。每段核对构建、发现、运行 PID、用例实际执行与进程回执。绑定相同内容及产物。音频 3、战斗 12、树木 4、环境 4、存档 8、玩家 3、跨进程恢复 4、三路回访 3。救援 PID 37488→68032，镇中回退 PID 29236→43664。魔法、混合、剑三路主动静音回访均核对镇中底噪所属年代与唯一完成记录。
- [正常地图](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/b2be59d61b0747d3849fdb66ffb6244d/ue-Native-B14.soundmap.1/report/index.json)经视口模拟走路、起跳、落地、按住再释放火球。已提交的声音帧含移动、战斗、树木和环境来源，观察到森林底噪、脚步、一次跳落、松键后施法和飞行。独立生产端另核对失败批次静默、木体接触、火势和 180/300 秒雨程。音频实例用受控资源检验。未经听辨签核的正式 WAV 没有导入，以上不证明玩家听到了对应声音。
- [追加复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/088861e9115a4e80a88e47158d7a2b25/summary.json)整体失败。玩家、遮挡、迟到、已发现和存档五组共 7/7。设置进程 PID 72888 退出 255，选档单例成功，音量设置误读 B01 灰盒时钟。`29e3aa9` 改为检查同一救援轮次、年代、恢复代次并要求菜单打开时真实环境的时钟及提交版本同时前进。[修后实测](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/eff63792288d4e18aee82bcd8049fcc3/summary.json)的设置与选档 2/2、待命恢复 1/1、镇中切削 1/1。未清除原失败记录。

### 切换视角的实际呈现采样

`21bce41` 关联模拟 V 键、处理起止、新镜头位置对应的本地视图绘制及 RHI 调用区间。`9596726` 在同一进程、同一交换链的 QPC 区间内找唯一的 PresentMon 1.8 记录。`013586b` 提供[采样入口](../../Scripts/Performance/Invoke-ViewPresentation.ps1)。[合成反例与正常例](G:/UEgame/.worktrees/pipelines/maintenance/.build/test-presentmon/ec5a6e0433534c0d891abc010c950504/)共 31 项。另以两次实际报告回放，独立检查 24 次缺字段、畸形数值、错序及跨代变体，均拒绝。

Windows 11、Ryzen 9 7940HX、UE 5.6.1 Win64 Development、D3D12 选择 RTX 4060 Laptop、1280×720 窗口，系统枚举 AMD 610M 所在 2560×1600 165 Hz 显示。详见[初次计划](G:/UEgame/.worktrees/pipelines/maintenance/.build/perf11/probe-plan.json)。下表按输入顺序列出模拟接收至估算显示的毫秒数，QPC 为 10 MHz。三轮均从普通地图静止切换视角，含已启动的救援遭遇。没有把 CPU 绘制完成或 Present 调用时间当作显示时刻。

| UE 原生执行与 PID | 6 个输入的估算值（ms） | 原始数据与匹配 |
| --- | --- | --- |
| [35816](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/f38655a1dcf443fdaf7944a5f6431a5d/summary.json) | 17.8737、18.3343、20.6859、22.3614、21.6170、21.6143 | [CSV](G:/UEgame/.worktrees/pipelines/maintenance/.build/perf11/field11d/frames.csv) · [匹配](G:/UEgame/.worktrees/pipelines/maintenance/.build/perf11/field11d/analysis.json) |
| [63624](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/881becefddf3410a86e176da27c0cf56/summary.json) | 23.9468、25.8844、46.2073、20.0043、16.6866、16.2534 | [CSV](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/view-probe/93edcb19c870471da7477588aa6af347/frames.csv) · [匹配](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/view-probe/93edcb19c870471da7477588aa6af347/summary.json) |
| [68564](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/3c977baacf904d1f90bc3d4d3a08e19d/summary.json) | 17.7284、17.6726、17.6967、16.7326、19.4520、18.9052 | [CSV](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/view-probe/4c2c0f399c3d431b918b9429e13d30b2/frames.csv) · [匹配](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/view-probe/4c2c0f399c3d431b918b9429e13d30b2/summary.json) |

18 个输入均匹配，最大 46.2073 ms，输入 5 对应帧 2365。三份完整 CSV 分别保留 47、31、56 条丢弃记录，均未被当作显示匹配。工具警告跨账户查询权限不足，三次目标 PID 均可识别。ETW 显示估算、实际屏幕误差及采样开销未标定。其他输入、负载与实物手柄待验，PERF-01 未判通过。

## a980554 主线复核

[PR #67](https://github.com/nilesthump/UEgame/pull/67) 合入后，复核[主线 758 个文件](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-a980554-source.json)及 [Linux GCC 13 核心 33/33](G:/UEgame/.build/main-a980554-core/ctest-junit.xml)。UE 5.6 Win64 Development 在 15 个独立执行进程合计 67/67。各组原生报告为[共享核心 33](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/core-7cd9baf5fa5e496085800997fdb3d653/execution/report/index.json)、[检查点及声音 8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-6b28778bcfe74964a55d77da22de8b56/execution/report/index.json)、[草稿源 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/draft-9356f4aa9f37498394dd8cbc5cbe0bb2/execution/report/index.json)、[战斗 7](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/fight-ce2c05d739c24d2ebb7b2587c7dfe828/execution/report/index.json)、[战斗会话 2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/session-7dfee0762c9b49d69eadf3c2d48a79b2/execution/report/index.json)、[玩家 3](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/player-41a3cd633e0c4db298ed5ace6a730db0/execution/report/index.json)、[球面与移动 4](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/map-c79f01d7303d4486ba67f87bfc78d7f1/execution/report/index.json)、[导航 2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/navigation-37a10ccaa2134ff6818b94e46aca7dbf/execution/report/index.json)、[玩家恢复 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/save-a8e7a5c626ed454d93ec85cd548f9c0e/execution/report/index.json)、[语音播放 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/voices-5313e8f3addc4dd697ecfa32daa4eeec/execution/report/index.json)、[空间声源 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/sources-4a83e56b51bd4561bb1e054abea53e27/execution/report/index.json)、[布局 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/layout-1f409ea6e0ef4e3bac67e8c001e39b99/execution/report/index.json)、[对白流程 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/narrative-0c320c6259644db78ea5ef5024749496/execution/report/index.json)、[显示 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-8656eac7288d4ae09686d6cb1444c88e/execution/report/index.json)、[语音失联 1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/loss-0bfb991bb7834cacb6637550b1bad7c1/execution/report/index.json)。此处的键鼠事件由测试驱动，尚无实物手柄或最终呈现延迟证据。

## 85910bf 后的战斗与回访组件

2026-12-19，UE 5.6 Win64 Development，每组先发现再按全名执行，以下原生报告中用例零错误、零警告。各报告的 execution 目录另存进程记录和引擎日志。世界场景在 B01Bootstrap 使用 D3D12。Editor 共享用例使用 NullRHI。模拟输入未计作实体设备验证。

- `a0e834d` 对应独立工程 combat01。[战斗 7/7](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/fight-551ffa502657497db3c6c34061f34276/execution/report/index.json)覆盖相对接触和切削、弹道、交碰击飞与首次落地、恢复、遭遇时序、材料共同步长和剧情接触。[玩家恢复 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/save-0a7500399b98484c92ab650d78cdec4c/execution/report/index.json)、[玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/player-3e8e426ff8be4ecbb00ab90598aae4e7/execution/report/index.json)、[地图和移动 4/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/map-64b5e9de06914a08b7c20c080ead3422/execution/report/index.json)无回归。材料使用受控查询与提交接口，未验证真实树木倒落。独审由 `review_restore` 核对 34 份文件与报告。
- `83c5887`、`848697d` 对应 bridge03。[GCC 13 核心 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/bridge03-core/ctest-junit.xml)、[Editor 核心 33/33](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/core-a6070acca4524fb88eece82661112978/execution/report/index.json)、[战斗 7/7](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/fight-eb4c25c127e145de92d309dc75722589/execution/report/index.json)、[玩家恢复 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/save-9e7d65a43d2843cc9f9a39242342ac02/execution/report/index.json)。[SessionBinding 和 BatchRollback 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/cover-world/.build/session-2a3e47cfc1e3466b805df5234d7554ff/execution/report/index.json)用正常视口模拟取消、挥剑和发射，验证命中一只后仍在救援。会话另测 100 回退到 80 后接收 81、跨代拒绝、整批回滚和五敌清空的命令顺序。65,537 个空闲批次后，内存快照只保留首个序号且能校验。没有连续执行同等帧数的文件存档。由 `review_adapter` 独审复核。
- `3fdd6c8` 的组件在联合工程 domain07b 中验证。[布局与恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/layout-9c563a08667147a5a504c2f2383873ca/execution/report/index.json)验证两个导航障碍及存档缺失、过期和退役的拒绝。[语音实例失效](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/loss-6fc80faae94544879b4837ad7ec4f06b/execution/report/index.json)使用编辑器提示音探针。[语音暂停与收尾](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/voices-75d72bf8633044af8b99302d700559dc/execution/report/index.json)、[声源](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/sources-2c23beb94f244c119c4e1c94def7c992/execution/report/index.json)各 1/1。另有[存档与音频 8/8](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/checkpoint-1ac6b97a1cb14034b46784986c619abe/execution/report/index.json)、[导航 2/2](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/navigation-32d8437eb7a24e8a9236eadfca273ce3/execution/report/index.json)和 [Windows Cook](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/cook-domain07b.log) 共处理 474 个包，实际 Cook 467 个，平台跳过 7 个，无增量跳过，零错误和警告，确认 DA_Combat、DA_Revisit 与 DA_ExperimentCheckpoint 均已生成。由 `review_restore` 和 `review_adapter` 分别复核组件与修正。
- `7002840` 仅更改七条回访文本状态。domain08 以普通模式运行[NarrativeDelivery 1/1](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/narrative-101cd194c17341cc8fbc8a407ccd18bc/execution/report/index.json)，未启用草稿。受控混用方向以模拟救援与环境就绪进入，实际验证接近、视线、挽留不计数、失控中断重播与两次关键送达。该场景走 TextFallback，正常声音 NotRun。正式五敌遭遇、B09 年代交接、完整回访恢复和独立包仍待验证。

## DISPLAY-01 回访正文与独立字幕

2026-12-19，`review_restore` 对照文本提交 `6dff32b` 的 [TEXT.csv](../contracts/narrative/TEXT.csv) 逐张检查。技术基线为 `85910bf`，使用 [domain06 编译记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/build-domain06.log) 与 [DisplayAndSubtitles 原生报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/report/index.json)。运行于 B01Bootstrap 的 D3D12 窗口（1280 × 720）。按场景受控放置当地玩家，面对距其约 2.45 m 的群众或教师，挽留为 5.6 m。运行记录逐条给出 ID、说话者、分支、状态与修订。导入时均为 draft，0008 修订 1，其余六条修订 2。

`TextOnlyChosen` 下分别观察左侧正文卡和底部字幕。10 张正文、10 张字幕均与各自来源对应。03 和 06 中断后以新代次重播，只按重播的完整一轮计时。下表秒数按实测连续时间 / 最低要求列出。发现和执行进程均正常退出，具名用例 1/1，零错误和警告。左上仍有一处光照未重建提示，启动记录两条 VisionOS 图标警告。0004 此轮未测。回访声音、本人体验和独立包未验。

| 文本 / 轮次 | 正文观察 | 独立字幕观察 | 声音 |
| --- | --- | --- | --- |
| NAR-0001 / 01 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_01_NAR-0001_Display00000.png)。镇民甲的木剑闲聊分三行，首尾完整。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_01_NAR-0001_Subtitle00000.png)。首轮连续 6.003 / 6.000 秒，标签和正文随同一轮消失。 | NotRun |
| NAR-0001 / 02 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_02_NAR-0001_Display00000.png)。镇民甲重播，句末完整，左卡未堆叠。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_02_NAR-0001_Subtitle00000.png)。重播另计 6.003 / 6.000 秒，没有残留的上一轮字幕。 | NotRun |
| NAR-0005 / 03 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_03_NAR-0005_Display00001.png)。教师剑术回忆四行，身份和结尾完整。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_03_NAR-0005_Subtitle00001.png)。重启后连续 9.335 / 9.333 秒，切换为教师，未带入群众台词。 | NotRun |
| NAR-0002 / 04 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_04_NAR-0002_Display00000.png)。镇民乙三行，末句与句号同排。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_04_NAR-0002_Subtitle00000.png)。5.836 / 5.833 秒，魔法路线单独出现，未叠加另外两支。 | NotRun |
| NAR-0006 / 05 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_05_NAR-0006_Display00000.png)。教师魔法回忆四行，完整显示学生近况。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_05_NAR-0006_Subtitle00000.png)。9.337 / 9.333 秒，教师身份正确，未吞掉末尾。 | NotRun |
| NAR-0007 / 06 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_06_NAR-0007_Display00001.png)。镇民丙混用闲聊三行，首尾可读。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_06_NAR-0007_Subtitle00001.png)。重启后连续 6.169 / 6.167 秒，未叠加其他路线。 | NotRun |
| NAR-0003 / 07 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_07_NAR-0003_Display00000.png)。教师混用回忆四行，人物和两种方法清晰。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_07_NAR-0003_Subtitle00000.png)。10.168 / 10.167 秒，三行字幕框略盖脚尖，文字无遮挡。 | NotRun |
| NAR-0008 / 08 | [显示通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_08_NAR-0008_Display00000.png)。教师挽留单行，独立于回忆。 | [字幕通过](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/display-220aac4cc1d04804816e0acab2c503f2/execution/user/Saved/Screenshots/WindowsEditor/B10_08_NAR-0008_Subtitle00000.png)。2.502 / 2.500 秒，短句单独收尾，不与回忆重叠。 | NotRun |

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

### a3b857c 主线复核

[PR #69](https://github.com/nilesthump/UEgame/pull/69) 合入后核对[主线 889 份文件](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-a3b857c-source.json)。B14 发现进程写入的自动存档使执行进程进入选档，原 [IsolatedFileFailure](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/82f28d349fc84bde8d68c8bddfc56422/ue-World-B14.IsolatedFileFailure/report/index.json) 未绑定本轮，进程 78668 退出 255。

`2f70461` 将 World 的发现和执行用户目录分开，保留需要跨进程恢复的用例对。[脚本回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/field12a-unit.log) 19 项及四组独立检查通过。复核[进程记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/ccb1198854c84539b370172bc5cc1518/ue-World-B14.IsolatedFileFailure/processes.json)和[UE 报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/ccb1198854c84539b370172bc5cc1518/ue-World-B14.IsolatedFileFailure/report/index.json)，发现与执行进程分别为 81644 和 68852，存档互不重用，场景执行 1/1，退出 0。此批后续视口进程中断，未计作完整验证。独立审查 `review12` 通过此项差异及前后证据。

原主线产品与 `2f70461` 两份验证脚本重新运行 [RunFull](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/9895d580e2814752967778172550c1ef/summary-1dabb7119167403285dc96bc7e640a01.json)。Linux GCC 实跑 45/45，UE 核心 45/45、两个 D3D12 世界用例及一组跨进程写读通过。UE 5.6.1 的 [Win64 Development 包](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/9895d580e2814752967778172550c1ef/packaging/archive/BUILD-IDENTITY.json) 完成构建、烘焙、归档及默认地图启动。执行前未导入人工材料，技术及交付门禁均为 Incomplete。

[独立副本报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/package11/eb998ac0a514/summary.json) 的 10 个执行进程均成功，原包与副本文件身份复核通过。冷读 PID 14652 → 70344，回退续存 PID 74268 → 72320，另测待命与世界音频绑定。遮挡观察导出 ChildDied，三条主动静音回访分别导出 Magic、Sword、Mixed，每轮只有一行 JSONL。此包早于本批角色和重开改动，未测试正式声音、设备操作、显示时延及本人体验。

### 角色与原世界重开

UE 5.6.1 Win64 Development，普通地图的测试使用隔离目录和模拟输入。每个链接指向实际执行报告。

- B05 `31cf4f5` 的[角色与闪避](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/f39442aef6ae4f4b8b811968ddddcdde/ue-Native-B14.player.1/report/index.json) 3/3、[玩家恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/f39442aef6ae4f4b8b811968ddddcdde/ue-Native-B14.save.1/report/index.json) 1/1。第三人称区分快步前倾和翻滚，第一人称隐藏。60° 俯视、收臂、贴近及恢复显示检查均通过。独审 `restartreview` 已核对两套进程及六个文件。
- B06 `ec04fff` 的[战死](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/26d3424cfa474c159d09f4de21ac1575/ue-Native-B14.defeat.1/report/index.json) 通过。模拟前行、水平挥空，玩家承受四次非致死伤害后死亡。轮次 17579899535755970474 只导出一行 PlayerDied，孩子存活，无回访。独审 `restartreview` 核对报告及落盘记录。
- B10 `eb6bb7e` 的[教师优先路线](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/27a605ba56fc4533bc27d8bb372acd86/ue-Native-B14.teacherreturn.1/report/index.json) 通过。轮次 7676739084767571604 先遇见教师，离开后挽留一次，返回补播，再阅读群众字幕。挽留和补播分别从新片段首次出现开始计时，媒体时间 2.5035 秒和 9.3375 秒，均超过各自最短时长。独审 `restartreview` 核对主动静音下的两项字幕送达与单行 Magic 结果。
- B12 `5e0a103` 的[修复前用例](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/eb1ce376cde143a0b1e57efc4e0afb5c/ue-Native-B14.againfail.1/report/index.json) 发现重开后替换了原世界。修复后在终局界面选择“开始新的一轮”，[失败后](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/27a605ba56fc4533bc27d8bb372acd86/ue-Native-B14.againfail.1/report/index.json)及[通关后](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/27a605ba56fc4533bc27d8bb372acd86/ue-Native-B14.againwin.1/report/index.json)各执行 1/1。保留 UWorld、Director、本地控制器、音量设置与旧终态日志。新轮独立持有存档，重建初始角色与环境，实测可以移动。[设置与选档](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/27a605ba56fc4533bc27d8bb372acd86/ue-Native-B14.settings.1/report/index.json) 2/2。独审 `review12` 已核对四项。该批的目击姿态用例失败，单列跟进。
- B14 `61649e4` 新增[技术包执行入口](../../Scripts/Validation/Invoke-PackagedSuite.ps1)。[首次冷读](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/7b9992f5e6a24029a4e4e9a4d4c0c35d/summary.json) 的写入进程缺完成日志，续读未执行。启用日志即时写入后，[脚本夹具](G:/UEgame/.worktrees/pipelines/maintenance/.build/field12cold2-Test-PackagedSuite.log)及[同包复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/985ee2f2ae4f4d3c8ce5292786a0b3c2/summary.json) 2/2 均通过。独审 `review12` 核对写入 PID 77648、续读 PID 70884 与相同存档标记。性能采样不使用这次带日志刷新的结果。
- B07 `57a2597` 中，孩子在救援时抱头坐地，身体随啜泣起伏。独审 `restartreview` 发现已目击时死亡会立即结束玩法，模型来不及倒地。[修复前](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/27a605ba56fc4533bc27d8bb372acd86/ue-Native-B14.witness.1/report/index.json) 在日志导出后仍取不到倒地可见点。修复后在冻结以外同步终态，活着的角色在暂停时不推进动作。[目击](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b76298b61a4a4759a4856c5e32ffdc4a/ue-Native-B14.witness.1/report/index.json)、[遮挡](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b76298b61a4a4759a4856c5e32ffdc4a/ue-Native-B14.occluded.1/report/index.json) 各 1/1，均只导出一条 ChildDied，仅目击场景记录发现。[行为与恢复](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b76298b61a4a4759a4856c5e32ffdc4a/ue-Native-B14.goblin.1/report/index.json) 5/5、[正式战斗绑定](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b76298b61a4a4759a4856c5e32ffdc4a/ue-Native-B14.encounter.1/report/index.json) 1/1。独审已核过七个文件及前后证据。

### 角色与重开技术包

[产品输入核对](G:/UEgame/.worktrees/pipelines/maintenance/.build/field12e-products.json)确认 `57a2597` 归档与 [RunFull](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/649f79627f6347ff9414244f433539a6/summary-0c6bdf67c07e4344a7c3cf0b4d0a4dac.json) 的 510 份产品文件逐一相同。Linux 45/45、UE 核心 45/45，两个 D3D12 世界用例和一组进程间写读均通过。Win64 Development [归档](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/649f79627f6347ff9414244f433539a6/packaging/archive/BUILD-IDENTITY.json) 的 47 份文件核验通过，独立游戏加载默认地图后正常退出。技术包没有导入人工验收凭据，TechnicalGate 和 DeliveryReadiness 均为 Incomplete。

[分项 UE 回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b76298b61a4a4759a4856c5e32ffdc4a/summary.json) 11/11，使用尚未并入本批玩家外形的快照。随后使用上面 510 份输入[复测组合](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/1243b86893b947f5bd5a55c0c0bab294/summary.json)，玩家与恢复 4 项、遭遇与绑定 6 项、设置及选档 2 项全部通过。

[独立包首轮](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/6c00f890c3f04aa2bc4a7524a574be5d/summary.json) 实际执行 14 项，通过 13 项。两组写读、世界声音绑定、待命、遮挡、战死、魔法与剑术结局、两条手动重开和教师优先路线通过。混合路线在剩一敌时达到测试驱动的 70 秒截止时间，游戏进程 80616 退出 255。[同包独立复跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/b5a89e9078c34df4842dc7e00511c4fa/summary.json) 完成混合救援与回访，首轮仍记失败。独审 `head12` 核对原始进程与结果，发现绕行固定选一侧，可能持续远离敌人。

`2f44143` 修正测试驱动的绕行选边，只检查走至挥剑距离前的路段。玩法、测试驱动的 70 秒截止时间和所有攻击与结局断言保持不变。[四项视口复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/11893d7ecab24f188e615e800b903ada/summary.json) 中，剑术与混合的救援和完整回访均成功。[510 份产品文件](G:/UEgame/.worktrees/pipelines/maintenance/.build/field12f-products.json)与[新版归档验证](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/77aca89fb7224ec4aed6fd4540aa0216/summary-a76c865b6a60493cb5e531e4aaaf826e.json)逐项对应。独审 `head12` 复核实际差异、四项 UE 执行、Linux 及 UE 各 45 项核心、两个 D3D12 世界场景及进程间写读、47 个归档文件和独立启动。世界场景包括隔离文件故障与真实视口模拟输入。

[新版包执行明细](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/9e1255281bab45d78d5da8621ba83cb8/summary.json) 在独立副本实跑 14/14。写入与冷读 PID 81136 → 5360，回退与续存 PID 75052 → 60280。待命恢复、世界声音绑定、遮挡、三路结局、两种原世界重开、玩家战死及教师优先均通过。剑术和混合路线此次分别记录救援 3.814 秒和 4.083 秒。八项涉及结局的场景各保留一条旧轮或当前终态结果，重开后的新轮均能实际移动。原包和副本复核一致。包内使用模拟输入，正式音频素材、实物手柄、输入至显示延迟及本人因果体验均未据此判定。未发布。

### 32ac65d 主线复核

[PR #70](https://github.com/nilesthump/UEgame/pull/70) 在 `a3b857c` 上接收至 `c2ac575` 的九项提交。独立审查与 GitHub 账号批准分开记录。changes、repository-baseline 与 core-linux 均成功，narrative-text 按路径跳过。合并时无未解决讨论，未取得第二个 GitHub 账号批准。按既有所有者权限通过 PR 生成合并提交 `32ac65d`，保留源分支。两个父提交及整棵目录树已核对，主线和原工作树仅快进。[510 份产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-32ac65d-products.json)与上次通过的 `77aca89f` 技术包对应，无差异或额外产品文件。

[主线包副本复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/packaged/7c60dc28c8e8434db517207fbfa8ebb4/summary.json) 14/14，含两组跨进程写读、待命、声音绑定、倒地观察、魔法与剑术及混用回访、两种原世界手动重开、战死和教师优先。独审 `head12` 复核 510 份输入、原包与副本各 47 份文件、14 个 D3D12 进程及两组跨进程标记。相同技术包在合入前后的两轮测试 ID 全部分离。八份导出来自八个不同 Run，各有一行 JSONL。开局和输入采用自动化，回访使用主动静音。仓库基线、任务表 3/3、文本 8 项、原生报告夹具 19 项和独立包脚本夹具通过。以上不覆盖实物手柄、正常语音及本人体验。

### 转向、起步与视角切换的呈现诊断

沿用 Windows 11、Ryzen 9 7940HX、UE 5.6.1 Win64 Development、RTX 4060 Laptop D3D12、1280×720 窗口和项目画质。显示设备枚举为 AMD Radeon 610M，2560×1600、165 Hz。每项测试由一个新进程在默认地图中执行 6 次模拟输入。自事件时间戳起，核对接受动作、首个改变的相机视图、RHI 的提交区间和同 PID 的 PresentMon 1.8 QPC 行。相机变化不证明首个像素变化，特别是前移很小的起步。未校准桌面合成、面板显示与诊断开销，不能确认 PERF-01 达标。

早期草案在倒木组 `field13e` 后运行，下表保留全部 18 条。每组内的序号按输入顺序。能配对的 6 帧均为 Composed: Flip，单是从 Present 到显示的估算等待就有 66.8 至 98.14 毫秒。其余 12 帧明确被丢弃，后续画面未关联。未记录前台状态，无法判定成因。此版尚未加强首帧渲染条件与输入归属检查。

| 操作与原始记录 | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| [鼠标横转，毫秒](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/7d1a97ba9bb848408fb1e3bb9a0a5334/summary.json) | 114.4283 | 丢弃 | 137.2386 | 丢弃 | 丢弃 | 丢弃 |
| [W 起步，毫秒](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/f7fbff3d7e5044498da289c06b3b68e5/summary.json) | 118.7388 | 丢弃 | 丢弃 | 129.5726 | 丢弃 | 丢弃 |
| [V 切换，毫秒](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/b96c3a7be4554a7eb47ad532b12df150/summary.json) | 丢弃 | 丢弃 | 122.2007 | 丢弃 | 130.8894 | 丢弃 |

修订后要求单个可渲染的世界视图和准确的模拟事件时间，分开键鼠和摇杆来源，核对首次移动输入与应用帧，另记首个变化画面时的 Slate 活动窗口。新旧两轮都记录丢弃事件，不用邻近行顶替。下表是 `field13h` 联合回归结束后的新一轮，六列按输入顺序，单位为毫秒。

| 操作与原始记录 | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| [鼠标横转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/b53408c6a92a403d8982e714b138d062/summary.json) | 15.6710 | 16.5795 | 17.1541 | 16.8614 | 17.4669 | 16.2222 |
| [W 起步](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/b9154ffe5d864a499352028a8d5d7bac/summary.json) | 15.2764 | 17.3900 | 15.2300 | 16.6664 | 14.4677 | 16.1923 |
| [V 切换](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/3ffb5d86637a458cbaeca1516a5de380/summary.json) | 17.6560 | 17.0878 | 16.0175 | 18.8704 | 16.6533 | 16.0597 |

三组均为活动窗口，18/18 匹配 Hardware: Independent Flip，最大估算 18.8704 ms。逐条从 CSV 的提交时间和显示等待重算。起步的首个相机位移仅 216 至 386 微米。这 18 条记录均允许撕裂，无法据此确认目标区域实际完成扫描。两轮显示模式不同，不能把差异归因于此次代码调整或窗口焦点。输入校验保留非活动样本，46 组异常序列均被拒绝。PresentMon 夹具 31 项和性能导入夹具 40 项通过。仍缺全场负载和可见像素的验证，早期超时与丢弃记录继续保留。

### 球面移动、导航和石弹的同帧复核

B03 `aee3f0b` 在原有的魔法救援驱动内观察已飞离发射点的石弹。没有飞行样本或未等到导航版本发布时，用例无法通过。[四份执行记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/74cdcba349b2483ab2cd4268c02c43bc/summary.json)来自同一组隔离源输入，按救援、完整回访、成功后重开、教师优先的顺序，均使用 D3D12 窗口与模拟输入。

| 场景 | 同帧编号 | 玩家切向位移 cm | 石弹飞行 m | 厘米位置误差显示值 |
| --- | --- | --- | --- | --- |
| victory | 2036 | 323.0 | 0.269 | 0.0000 |
| endmagic | 2217 | 322.3 | 0.190 | 0.0000 |
| againwin | 2350 | 323.3 | 0.218 | 0.0000 |
| teacherreturn | 2023 | 323.2 | 0.268 | 0.0000 |

各自的运行、恢复代次、球面基准和弹体来源均匹配，空间版本为 1，已发布导航版本为 2。比对玩家朝上方向和径向重力，沿用核心轨迹函数再次采样，独立换算米和厘米。该观察没有重新推导弹道，也没有要求导航在观测帧发起寻路。独审 `head12` 已核对实际差异、4/4 执行、每份报告的零错误零告警和五敌清除后玩家及孩子存活。

### 倒木、追击和雨界切削

[首次重现树桩阻挡](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/ca3c8d1f41dc44629995587a57d2f7de/ue-Native-B14.pursuit.1/report/index.json)时，追击测试已让无控制器的玩家角色正常执行重力与接地。第 22 步原木径向下降，树桩侧向余量为 0.07801 cm，本步向内移动 0.08199 cm，实际扫掠命中自身树桩。B08 `0ab3a9f` 按木段长度、球面半径与初始倾斜预留固定的铰点距离，取树桩原始姿态固定倒向，保留真实阻挡检测。运动界覆盖材质顶点与已安装凸壳绕铰轴和原点的两类半径，并计入小角度插值及固定中点朝向的误差。

[首轮联合复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/8d2234f008aa4e93907718a608121691/summary.json) 16/16。独审 `restartreview` 指出高处截断的短木段以 Actor 原点连线进行扫掠，原运动界可能误判。补入 400 cm 截断、背墙避碰与分段误差断言，[树木四项](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/56666e3474db4ba29c4b4f32d7579330/ue-Native-B14.trees.1/report/index.json)全过。覆盖 ±0.8° 两种倾斜跨过 89.2° 和 89.5° 至 90°、60 Hz 小角步进及回落地面。

B04 `e3ffcef` 在五敌遭遇中为树木注入切削样本，使用实际角色移动与 Recast。[追击报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/56666e3474db4ba29c4b4f32d7579330/ue-Native-B14.pursuit.1/report/index.json)记录初始相距 1380.7 cm。第 25 步追击者失去旧目标，导航版本 2 → 3，目标 1 → 2，原路线穿越点 134.4 cm，实际横越点 −95.2 cm，最终距玩家 145.8 cm。独审 `restartreview` 已复核两项实际变更和执行报告。该用例没有从玩家按键挥剑开始。

B09 `79f4f6c` 在[雨中切断回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/56666e3474db4ba29c4b4f32d7579330/ue-Native-B14.raincut.1/report/index.json)注入三次刀样本。木体于 179.25 秒起火，第三刀在 180 秒开雨边界遇到人为激活失败，未提前推进环境、木体和用刀额度。重试只提交一次，容量严格小于第三刀前，切后燃料余量 466.56 kg。逐块核对降雨期间的来源、潮湿、强度和消耗，以 230 秒寿命计算，到 300 秒统一熄灭时炭化率 52.5%，余量为各自容量的 47.5%。封存保留 9 处受烧位置，回访计划 8 个再生单元。该夹具没有观察实际小镇画面。独审 `review12` 复核本项和[原环境回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/56666e3474db4ba29c4b4f32d7579330/ue-Native-B14.environment.1/report/index.json) 4/4，均无用例错误或警告。

[最终联合回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/56666e3474db4ba29c4b4f32d7579330/summary.json)在隔离工程中使用同一组产品输入，执行树木 4、追击 1、雨界切削 1、环境 4、地图与移动 4、导航 2、玩家 3、正式小镇切削 1，合计 20/20，各份用例报告零错误、零告警。小镇场景还在第 2624 帧核对玩家切向位移 321.6 cm、石弹飞行 0.186 m，位置误差显示为 0.0000 cm。未据此确认正式音频或本人体验。

### 同一刀在断面上的额度与跨树恢复

`5284bd6` 修复同一刀已切断木段后，从原断面继续深入可能获得新额度的问题。真实残留开口沿用原切口身份，只有木段内部的锚点能再次触发断裂。两段分别验证用尽额度、尚余 0.02 m 时允许的前缀、同刀在另一端不重复获得额度、换刀可继续加深以及别处新断裂。

首次隔离核心构建未带上 Contracts 头文件，未执行用例。补齐后使用相同新增测试与旧逻辑，[树木 3/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-lineage2/before.log)在 Lineage 失败。[增量复跑 44/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-lineage2/after.log)仍失败，WSL 时钟偏差告警，构建日志未重编 TreeCutRules.cpp 或重新链接。改用新目录的[构建记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-lineage2/build-fresh.log)可核实实际重编及链接，[Linux GCC 13 核心 45/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-lineage2/fresh.xml)。仍保留时钟警告。

`bbf1a9d` 在恢复前交叉核验现有木体和当前挥剑切口的谱系。新测试对两树真实断面和一处被烧细消去的切口共同冻结，刀轨由夹具注入，扣费分别为 15.75、15.75、0.75 cm。[旧恢复实现](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6ab875e8941a495c9da1bb081986fa71/summary.json)树木 3/4，互换两个存活切口编号的断言失败，同组战斗 12/12，整轮失败。新实现拒绝互换和同一消失切口被不同谱系认领，保留合法已消失切口的历史用量。只剩一项记录且木体上已无开口时，无法独立还原其原始归属。

[新实现实跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/29d5922f64184054bb7befb8531d354d/summary.json) UE 核心 45、树木 4、战斗 12、雨界切削 1、倒木追击 1，63/63。重绑两次后额度不变，旧前缀校验被拒，新前缀校验通过。独审 `restartreview` 核对 B08 实际差异、Linux 重编和恢复前后同一测试的报告，追击由协调者核验。

### 高纬度弹道与落地恢复

B06 `9ccaa3a` 在测试配置副本中调整地理轴，发射口位于北纬 60°。保留真实地表、边界与 45 m 射程，用核心轨迹每 2 cm 另做一次世界球扫。独审 `head12` 复核[战斗 12/12 原始报告](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6ab875e8941a495c9da1bb081986fa71/ue-Native-B14.fight.1/report/index.json)。四发各终止一次，追加推进 0.05 秒未重复点火。测得的是提交到环境端口的点火请求，未验证燃烧表现或飞满射程自然终止。

| 弹体和方向 | 首个触点 | 参考距离 cm | 实测距离 cm | 点火请求 |
| --- | --- | --- | --- | --- |
| 东向水平石弹 | 北墙 | 1707.567 | 1707.565 | 0 |
| 西向 −18° 石弹 | 地面 | 375.039 | 375.039 | 0 |
| 东北 +80° 火球 | 北墙 | 327.462 | 327.462 | 0 |
| 西南 −84° 火球 | 地面 | 74.845 | 74.845 | 1 |

`361230a` 在原有真实防反、弹飞、碰撞落地、一次扣血与命中音效事件后，冻结空间与战斗，编解码战斗快照并从内存重新装入空间值。重建绑定两次后再次发送落地通知并推进 0.03 秒。[战斗报告 12/12](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/8b5f52403ba74558abc85ddbce1d11f3/ue-Native-B14.fight.1/report/index.json)中已消耗的弹飞序号仍为 1，状态修订为 3，生命显示为 38.470，恢复代次为 1，没有新增声音事件。独审 `head12` 核对执行与实际差异，覆盖双域内存恢复。

### 7b64188 主线复核

[PR #71](https://github.com/nilesthump/UEgame/pull/71) 的六项提交由 `32ac65d` 至 `709b855`，整批独审 `head12` 通过。changes、repository-baseline、core-linux 成功，narrative-text 按路径跳过，无未解决讨论。未取得第二个 GitHub 账号批准，按既有所有者权限经 PR 生成 `7b64188`。本地核对双亲和目录树，仅快进并保留源分支。[514 份产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main-7b64188-products.json)与此前 `56666e34` 的联合回归逐项相符。

[主线十套 19/19](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/21192f9c68444964b5b5686bad346b6c/summary.json)与[补充三套 7/7](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/6482809d25b24ba98ec31e8557ad60e9/summary.json)均为同一产品输入的真实 UE 执行，无用例错误和告警。地图、移动与导航 6 项，树木 4 项、追击与雨中切断各 1 项。正式魔法救援第 2282 帧玩家切向位移 324.7 cm、导航版本 2、石弹飞行 0.250 m，厘米误差显示值 0.0000。追击者第 25 步丢弃旧目标，导航版本 2 → 3，原横越点 134.4 cm，实际 −95.2 cm，最终距离 145.8 cm。玩家输入 3 项、转向起步和视角切换各 1 项，另有存档 1 项、哥布林 5 项及遭遇 1 项。三项窗口诊断仅复核原生路径，未重复采集外部显示数据。模拟手柄经真实视口处理至攻击意图，未做实物手柄验证。

独审 `audit15gaps` 核对主线 514 份输入、两批 13 份构建记录及 39 个进程的清理和退出。结合已合入的小地图与恢复、模拟手柄动作和中断、共同目标、原棒拾取重试、徒手与恢复重求路径证据，B03、B04、B05、B07 对应任务行已集成。后续候选的救援超时单列，模拟输入和相机变化没有用于结清 B15。

### 继续点写入故障

B12 `51bca97` 补充[同进程真实文件故障](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/436dd8375cb44648b8c10359e7dbb0f6/ue-Native-B14.checkpoint.1/report/index.json)。Editor 执行 8/8，含 B12 六项、B11 两项，零用例错误与告警。Lifecycle 在隔离 Run `10802926847744254882` 用同名普通文件分别阻断普通存档和自动回退后的继续点目录。两处均首次写入及三次重试失败。只回退一次，进入暂停，继续推进 12 次及排除磁盘故障均未擅自恢复。显式重试并复读序号 3 的新提交后才恢复移动。独审 `head12` 核对原有存档、磁盘中唯一恢复代次 1 和三份提交，序号 3 的父提交和恢复来源均为 2。此处在同一个 Editor 进程重新获取租约，先前独立包的跨进程写读另见 [主线包复核](#32ac65d-主线复核)。

### 雨中恢复与干燥重燃

B09 新增的 [RainRecovery 首次执行](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/9602b699f9f04b69bc7c61a1111de884/ue-Native-B14.environment.1/report/index.json)失败，环境套件 4/5。恢复时刻、后续雨程与干燥边界均已通过，重新点燃后的持续燃烧断言失败。旧逻辑在第 300 秒以后仍对新火施加雨衰减。原核心测试从重燃直接推进到燃尽，未覆盖中间时刻。补入第 330.25 秒的强度、湿度、剩余量和禁止提前封存检查后，[旧逻辑 3/4](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-weather/before.xml)只在 RainAndDrying 失败。

`7335d9f` 将衰减时间限定为本步与第 180 至 300 秒雨程的交集。两个独立 Linux 构建目录分别重编，仍保留 WSL 时钟告警。[修正后 Linux 45/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14-weather/after.xml)，[UE 核心 45/45](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/436dd8375cb44648b8c10359e7dbb0f6/ue-Native-B14.core.1/report/index.json)，[UE 环境 5/5](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/436dd8375cb44648b8c10359e7dbb0f6/ue-Native-B14.environment.1/report/index.json)。同一新增场景在 240 秒冻结并恢复，推进到雨停时与不中断的对照状态相同。329.75 秒湿木拒绝火球，330 秒干燥重燃，消耗剩余燃料后在 439.25 秒封存。独审 `review12` 核对修正、原始失败和成功记录。独立包中的表现与实际体验另验。

### 两条救援驱动与跳时观察

[首次组合](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/9602b699f9f04b69bc7c61a1111de884/summary.json)中，玩家测试 3/3 和剑术回访通过。环境测试的雨后重燃失败已在[雨中恢复与干燥重燃](#雨中恢复与干燥重燃)记录。魔法救援在发现威胁后、首次施法前未通过战斗顺序断言。混合路线已清除五敌、救下孩子并锁定混用，在跳时阶段耗尽近战驱动的 70 秒总时限。环境仍为第一年代的 Live，时钟约 15.83 秒。

[修正雨程后组合](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/436dd8375cb44648b8c10359e7dbb0f6/summary.json)十组中九组通过。魔法救援已施法 27 次并清除五敌，在跳时第一年代时钟约 12.96 秒处超时，整轮仍记失败。魔法、剑术和混合完整回访分别通过。玩家用例在模拟右肩键被中断并松开后意图数保持 6，再按下松开后为 7，控制代次 33。该断言覆盖控制器和清理顺序，未主动触发两条救援驱动的失败分支。

`a8a7ae0` 在驱动中止时先中断输入再松键，补记战斗先后时间与跳时窗口。第一次编译因缺少 FViewport 定义而报 C2027，补入 UnrealClient.h 后重编。[修正后组合](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/13b708fbbefa4b96ac8029c22e9399cf/summary.json)共 6/7 通过。玩家三项均通过，模拟肩键计数仍为 6 和 7。魔法救援、混合回访、魔法回访的跳时观察分别为 464、415、426 次，窗口始终激活且视口有效。剑术回访已清除五敌并救下孩子，但在跳时阶段耗尽近战驱动的 70 秒总时限。13,685 次观察中视口均有焦点，游戏窗口 IsActive 均为假，有效视口和非零环境令牌均为零。

[原条件单独复跑剑术](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/625c24e9328349a590f4094f2e19ff04/ue-Native-B14.endsword.1/report/index.json)为 1/1，435 次均有焦点、窗口激活且视口有效，341 次具有非零环境令牌。有效视口表示符合绘制条件，实际遮罩与恢复仍由原门禁检查。前两轮未记录窗口状态，无法据此追溯超时原因。独审 `driverreview` 核对四文件、两轮六组构建和结果。[构建输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/field14g-products.json)的 515 项与 `a8a7ae0` 一致。本轮没有实物手柄、正式音频、独立包或性能通过结论。

### 木段支撑与回访缺音

B08 `3e972b0` 在[原生树木套件](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/81304ecff94b453292b04e032e2d6999/ue-Native-B14.trees.1/report/index.json)通过 4/4。FractureMotion 让真实 UE Character 从上方落到新断木段，以行走地面和移动基座同时核对碰撞组件，再用战斗采样读取支撑。站立时木段没有带动角色，侧跳后前九次各 16 ms 仍保持原姿态。第十步越过 150 ms 复查间隔、角色已移开，运动恢复，姿态版本增加一次。独审 `probe13` 核对构建和各步断言。这是手动步进物理和木体事务的场景。

B10 `a097edd` 在同次执行中另开[魔法回访](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/81304ecff94b453292b04e032e2d6999/ue-Native-B14.magicfallback.1/report/index.json)，1/1 通过。正常地图、音频设备启用，Run `12352088033381969231` 用 28 次施法击败五敌后进入小镇。未绑定正式对白，NAR-0002 启动、回退、中途静音、取消静音并重试后再次回退，NAR-0006 启动后回退。七个代次中，只有最终回退的字幕达到连续阅读下限，群众第 5 代 5.8378 秒，教师第 7 代 9.3383 秒，下限各为 5.8333 和 9.3333 秒。独审 `driverreview` 核对各代次及唯一一行 Magic 结果。此轮结果仅保存送达位，未验证正式音色或有声完成。

### 输入前后画面与显示记录

B05、B14、B15 `5897793` 的可选 `-ProbePixels` 只为选定的单项视口执行进程启用，发现进程和默认运行不读回画面。场景与显示条件见各目录的 plan.json。UE 5.6.1 Win64 Development D3D12，普通救援地图，模拟输入，按同一输入前一帧和响应首帧读取相同的 128×128 区域。下表数字为两个 10 位 RGB 平面的变化像素数，以及从客户端接收到 PresentMon 显示事件的估算耗时。

| 运行与逐样本记录 | 匹配 | 变化像素数 | 最短至最长，ms |
| --- | --- | --- | --- |
| [转向](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/70b9d6022c274922a46a622c23c58411/summary.json) | 6/6 | 14798–14973 | 19.3566–26.6499 |
| [起步](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/4cb1c3d185194c029b9069371157ab37/summary.json) | 6/6 | 11766–12186 | 15.5727–18.2510 |
| [切换视角](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/62bcc36a93de463b9dcf231c7b3b5a0c/summary.json) | 6/6 | 16328–16384 | 15.3533–18.3639 |

独审 `driverreview` 由 18 个原始文件及 6469 条 CSV 事件重算，18 个窗口采样均激活，各有同 PID、同交换链、唯一且未丢弃的 Independent Flip 记录。像素区域有变化仍无法单独确定变化是否由对应输入引起。读回开销、显示事件到面板的误差、其他操作和全场压力未验证。保留[之前的丢弃和较慢记录](#转向起步与视角切换的呈现诊断)，不作 50 ms 通过判断。

### 同一世界的对白背景音量

B11 的[故障复现](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/cf9de85fcc3b4298a0e7359991fd4d4b/ue-Native-B14.checkpoint.1/report/index.json)为 7/8。旧逻辑允许出错、已取消或已替换的实例再次取得背景音量控制权，VoiceBinding 中三条拒绝断言均失败。`2e34853` 校验当前实际播放实例和设备，暂停时释放，恢复后重新取得，迟到的旧释放不会撤销新实例。

首次修正后执行 `a0dc3908` 的 checkpoint 有 8/8 原生报告，整轮随暂停中止。[恢复后重跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/d4c08b53848f4581a7e3ac11132bd6eb/summary.json)的 checkpoint 8/8、voices 1/1、loss 1/1，均零错误告警。[517 项构建输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/field15-joined-products.json)与该提交一致。独审 `audioreview` 核对红测、三份构建与退出凭据。使用引擎 CompileSuccess 测试音，未验证实际声压、七条正式对白或包内听感。

### 送达方式、存档与结果复读

B02、B10、B12 在 Session 封存的两项关键事实中分别保存实际模式、媒体策略版本、播放与恢复代次。结果中 VoiceCompleted 表示语音播放流程已完成，NotRequested 表示主动使用文字，Fault 对应故障降级。旧记录中缺少的元数据沿用未知值，未将未知补成任何一种模式。

[Linux 全新编译](G:/UEgame/.worktrees/pipelines/maintenance/.build/field16-session/after.xml)通过 45/45，包含三条路线、两种顺序、代次冲突和跨恢复。最初的[UE 核心和继续点](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/a2056c8b1d0b47ec9a21bfbf3c874700/summary.json)为 45/45 和 8/8。该次输入基于 `2e34853`，沿用旧音效表。BundleAndExport 实际检查版本 1 至 3、版本 4 中途回读、第二位说话者送达、终态行及超过 2⁵³ 的代次往返。Run `5542946706051030730` 从格式 1 转入格式 4。两份技术终止、一份玩家战死的 JSONL 与提交行相同。另一次对 Run `7984325783487215849` 的导出文件有意写入两个异值字节，复验时检测冲突并保留原提交。独审 `catalog` 复读磁盘和 14 份输入。

更新音效表后[同一候选的八组回归](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/33654324c137444499e806aacba90a51/summary.json)实际通过 69/69。含冷启动写入和恢复两个进程、会话 2 项、木体 4 项、语音探针 1 项、玩家 3 项、地图与空间 4 项、继续点 8 项和核心 45 项。此时仍沿用原回访诊断。

### 音效来源与人工记录

`943d2b3` 将 16 项音效、53 层原料与 17 个来源编号对应，保留原有音效表全部 14 列数值、23 个 WAV 和所有未听状态。按已提交的各源版本区分音频修订。独立输出目录使用自己的清单。[四项夹具](G:/UEgame/.worktrees/pipelines/maintenance/.build/proof-field17a/test.log)覆盖相同内容重建、已听 PCM 变化时先停写、异常记录拒绝和独立输出。[音效只读复算](G:/UEgame/.worktrees/pipelines/maintenance/.build/proof-field17a/sfx.log)与[对白只读复算](G:/UEgame/.worktrees/pipelines/maintenance/.build/proof-field17a/voices.log)通过。独审 `audioreview` 复核旧列、文件、来源编号与修订。程序不能确认人工听感或授权有效性。未执行 SoundWave 导入和独立包试听。

### 独立包与人工验收的结果格式

B14 [人工导入 35 项](G:/UEgame/.worktrees/pipelines/maintenance/.build/proof-field18a/Test-ManualEvidence.ps1.log)和[独立包规划及终态夹具](G:/UEgame/.worktrees/pipelines/maintenance/.build/proof-field18a/Test-PackagedSuite.ps1.log)通过。第一次包夹具在故意修改归档后才尝试旧版计划，因完整性检查被拒绝，调换夹具顺序后通过。默认计划 15 个阶段，要求当前格式 4，包含魔法故障降级。`-LegacySchema3` 单列旧版，按旧包[重读 8 份原执行结果](G:/UEgame/.worktrees/pipelines/maintenance/.build/field18-fixtures/v2/previous-package-schema3.log)。复读版本 4 的[三份有效导出和故意构造的冲突](G:/UEgame/.worktrees/pipelines/maintenance/.build/field18-fixtures/v2/field16-checkpoint.log)也符合预期。独审 `catalog` 核对四份脚本及两次测试镜像。这里的 35 项使用合成记录，尚未取得本人评价或新包实测结论。

### 56421e6 主线复核

[PR #72](https://github.com/nilesthump/UEgame/pull/72) 的八个提交以 `46cba4c` 收尾，经 `head12` 独审。changes、repository-baseline、core-linux 成功，narrative-text 按路径跳过，无未解决讨论。未取得第二个 GitHub 账号批准，按既有所有者权限经 PR 合入 `56421e6`，保留源分支。核对双亲和合并目录树，本地主线与开发分支均仅快进。暂停时的 `df9adba5` 未形成完整报告，恢复后重新执行。

[主线首轮](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/8d4a58e358c8471ba0e68aea2fa6f3c3/summary.json)十套中八套通过，共 35/37。木体 4、战斗 12、环境 5、继续点 8、雨中切断 1、玩家 3、剑术和混合完整回访各 1。魔法救援在跳时耗尽驱动时限，23,879 次观察均有焦点，窗口激活、有效视口和非零令牌次数均为零。另一次魔法完整回访的跳时 549 次视口均有效，已进入小镇。NAR-0002、NAR-0006 分别开启一、二代主动静音。超时诊断的两个标志仅表示曾观察到相应对白。Run `2520624390705756952` 的第 5、6 份存档只有群众送达，教师尚未完成，无终态导出。回访阶段缺少连续绘制记录，原因未定。

[两组重跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/0421553da47246f38ee752f9efe73fee/summary.json)为 1/2。魔法完整回访 Run `10062158204408779174` 跳时 494 次视口均有效，两位说话者均送达，并导出 Magic。救援专项仍在跳时超时，25,628 次窗口未激活。其他 UE 场景结束后按原条件[单跑救援专项](G:/UEgame/.worktrees/pipelines/maintenance/.build/joint-world/.build/validation/f9861c269cf44b749a706ba4b86cdd59/summary.json)通过 1/1，Run `6696521968884109974` 施法 27 次清除五敌，玩家和孩子存活。跳时 382 次视口均有效，306 次有非零令牌。

`catalog` 独审核对[515 项产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main72-resume-products.json)、进程清理、原生报告和存档。37 项分次均有通过记录。B06 实测含高纬四次扫掠及重复落地，B09 恢复后在 439.25 秒封存，结合先前各自领域证据记为 Integrated。B12 第三次提交的父和恢复来源均为第二次，格式 4 须单独在合入后复核。B08 角色支撑增量待合入后复核。

### 正式路线的送达顺序与重播

`54a6861` 将两段对白的模式和代次随格式 4 保存。用 `6cd2ee3` 的校验器逐份核对单行结果、运行编号、实际路线和先后顺序，原生用例同时核对媒体回执和最终导出。主动文字均为 TextOnlyChosen / NotRequested。以下各次运行分别保留原始状态。

- [首次五组](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/f714b7e9513b42c49bf10228629474e0/summary.json)为 3/5。[结果复读](G:/UEgame/.worktrees/pipelines/maintenance/.build/field16c-results.log)中魔法 Run `11577673896132458129` 和剑术 Run `16556169818580066769` 依次送达群众 1、教师 2。魔法故障 Run `9797515917564980484` 两位均为 TextFallback / Fault，代次 5、7。混合路线在跳时 8755 次观察均无活动窗口，未进入回访。教师返回用例播放第 3 代后在第 4 步超时。两次失败均无结果文件。
- [单跑教师返回](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/50a00c9760934f35a2d74c8e3ce1e391/summary.json)仍在重播超时。[单跑混合](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/10ab6698e36c4d67887b6f92af89278a/summary.json)通过 1/1，跳时 484 次视口均有效。[复读记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/field16d-results.log)中 Run `4687935166813931629` 依次送达群众 1、教师 2。前三次构建均为 517 项输入。两次教师失败缺少重播阶段的连续绘制记录，原因未定。
- 在教师返回场景接入与小镇共用的只读观察器，原 85 秒时限和控制不变。[单跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/8b3274ebd6a440339f2054801100154e/summary.json)通过 1/1。挽留 2.5035 秒。重播期间 2870 次观察均可操作，2754 帧连续绘制，9.3404 秒达到最低 9.3333 秒。[结果复读](G:/UEgame/.worktrees/pipelines/maintenance/.build/field16e-results.log)中 Run `1323712228827287481` 记录教师 3、群众 4，未将已打断的教师 1 和非关键挽留 2 计入送达。[518 项产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/field73final-products.json)与 `6cd2ee3` 的 Git 归档一致。独审 `review73` 逐项核对三份观察代码、混合与教师返回的原始报告及导出。

[同一候选再跑两组](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/7903a5c9dc0140baa3a5ca0928194361/summary.json)通过 2/2。[教师返回及缺音复读](G:/UEgame/.worktrees/pipelines/maintenance/.build/field16f-results.log)分别为 Run `8237185175470205990` 和 `1943643659465142581`。教师返回重播连续绘制 2721 帧，依次记录教师 3、群众 4。缺音时两段文字分别用时 5.8367、9.3371 秒，均满足原下限，代次 5、7。正式对白正常播放与听感仍待验证。

### b7ec857 主线复核

[PR #73](https://github.com/nilesthump/UEgame/pull/73) 以 `195bec7` 收尾，独审 `review73` 核对拟提交集和实测证据。changes、repository-baseline、core-linux 成功，narrative-text 按路径跳过。无未解决讨论，未取得第二个 GitHub 账号批准。按既有所有者权限经 PR 合入 `b7ec857`，保留源分支。核对双亲和合并目录树后仅快进。合入前教师返回的[518 项输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main73-products.json)与主线产品归档一致。

[主线原生场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/673353cf990e449ba045a54d420edf51/summary.json)实际通过 16/16，木体 4、继续点 8、语音实例和丢声各 1、魔法缺音降级和教师返回各 1。格式 4 的 Run `4175623277172989449` 有三份提交，第三份父提交和恢复源都是第二份。结合既有跨进程、恢复失败、终态冲突与完整场景记录，B12 记为 Integrated。B08 已确认木段支撑和释放，倒木竖劈通行仍需真实碰撞证据。

[两份终态复读](G:/UEgame/.worktrees/pipelines/maintenance/.build/main73-results.log)中，Run `208032072114945995` 为 TextFallback / Fault，群众 5、教师 7，分别显示 5.8389 和 9.3365 秒。Run `15295331466624946449` 为 TextOnlyChosen / NotRequested，教师重播连续绘制 2374 帧，送达教师 3、群众 4。独审 `perfreview` 核对六份构建、发现和执行身份及两份终态链，18 个进程全部正常退出。独审 `review73` 复核 B12 的历史恢复路径和此次五份有效导出与终态记录。仍未验证正式声音和用户体验。

### 二次竖劈与受阻木段重试

A08 允许受阻后另选切点。B08 在 FractureMotion 先砍倒整树，按默认参数落地，使用玩家默认胶囊、通道与碰撞响应在实际木段两侧扫描，离支撑平面 2 厘米。每个切点用三次不同动作逐刀深入，检查实体、材料血缘、切面、留桩、障碍更新和前后同位通行。未把胶囊横扫记为实际行走或导航寻路。

[初测](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/504483e6da344d10ab5c4498001d7b79/summary.json) 3/4。第一次分段后靠桩木段未移动，远段移动 56 厘米，小于胶囊直径 68 厘米，三条路径全部受阻。[远段再次选点](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6f3715f6e69e4ef0afce8213f4d84e46/summary.json)仍为 3/4，新切口宽 112 厘米且中心可通行，校验之前木段的障碍版本失败。[单独核对身份](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/5e468fc67fe84433bc552b020faeb113/summary.json) 3/4，树桩正常，近段 1002 几何版本保持 1，剩余分离量保持 56 厘米，姿态版本却从 11 增到 17。

三个 0.05 秒步长扣除 0.15 秒等待后，浮点残差会造成微小的正位移并发布新版本。[重试边界初修](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/54910e60978a4fc4b6b6c6c3cf811abf/summary.json)木体 4/4。第一次中心在 198.921 厘米处，三条路径仍全阻。第二次在 339.921 厘米处，中心线明确可通，两侧仍受阻。1000、1002 两个障碍的版本均保持 1，当前碰撞与留存身份相符。独审 `perfreview` 指出按环境绝对时钟相减仍可产生更大的舍入误差，需另测。

### 地图输入和首次显示

B03、B05、B14、B15 在原 30 Hz 刷新下，从模拟事件时间戳跟踪同一输入的控制、变换、地图捕获、纹理绘制、RHI 及 PresentMon 显示事件。测试环境为 Windows 11 10.0.26200、Ryzen 9 7940HX、16,337,764,352 字节内存、165 Hz 桌面，UE 5.6.1 Win64 Development、D3D12、1280×720 窗口、工程画质，硬件与驱动保留在各次 plan.json。每次新进程，未清着色器和系统缓存。读回窗口前后各 128×128 个像素。帧关联与硬件面板扫描、像素变化与输入因果需要分开判断。

[最初地图场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/1c57e92e36fc432fa05945874da3225e/summary.json) 4/4，尚未检查第一张静止地图。[首次旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/0c9729c54d574b8ba9f926b0f7ff9211/summary.json) 原生 0/1，[增加诊断](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/af60471e72684af68780590bba83e41a/summary.json)仍为 0/1。原始 40 经 Mouse2D 灵敏度 0.07 后为 2.80000001。改为按当前灵敏度核对原始值与控制器值，实际旋转幅度为 1.4 度。缩放变化量为 8 厘米。首次操作前在检查模式等待半秒，正式输入发出后不等待预热。

| 操作与逐帧记录 | 匹配 | 六次分别估算，ms | 变化像素 |
| --- | --- | --- | --- |
| [初次缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/1c27d2375ef342f4948111f95b1f9f61/summary.json) | 0/6 | 丢帧、丢帧、丢帧、丢帧、丢帧、丢帧 | 15375、1194、1194、1194、1194、1194 |
| [旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/0e8c8f3f6ed544bda7bf3b609df91526/summary.json) | 6/6 | 46.4408、17.516、20.5599、20.5466、18.578、19.8341 | 14707、512、512、512、512、512 |
| [缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/f5eb6fce8ff74e3fa17b203867070083/summary.json) | 6/6 | 24.349、24.9858、26.833、22.9355、27.0218、27.4996 | 15375、1194、1194、1194、1194、1194 |
| [初次补画后旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/6c1a5c062bf64175a5755cc3071b7605/summary.json) | 6/6 | 21.4351、26.9173、23.0477、25.6788、27.2782、23.0981 | 14707、512、512、512、512、512 |
| [初次补画后缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/30edf14837a949489aa027e0ba838d9b/summary.json) | 6/6 | 31.7248、21.6121、16.5554、19.2267、23.832、25.2467 | 15375、1194、1194、1194、1194、1194 |

初次缩放窗口未激活。修正灵敏度后的两组均匹配到独立翻转，但两次首个基线的 16,384 个像素全部为灰度。[静止地图检查](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/54910e60978a4fc4b6b6c6c3cf811abf/summary.json)为 3/4，首次补画仍未恢复两种轮廓。[旋转前后](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/6c1a5c062bf64175a5755cc3071b7605/pixels.json)的城镇、森林像素数从 0、0 变为 73、133。[缩放前后](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/30edf14837a949489aa027e0ba838d9b/pixels.json)从 0、0 变为 93、151。不能把首次差异全部归因于输入。

### 战斗画面与五敌多弹体

首轮横斩、按住瞄准、松开发射的原生报告各 1/1。前后画面按动作或准星投影定位。独审 `review73` 复算三组 5231 条 CSV 和 18 对原始区域。同期有独立静态检查，后续另行复跑。丢帧保留，无显示时间的输入不填耗时。

| 操作与逐帧记录 | 匹配 | 六次分别估算，ms | 变化像素 |
| --- | --- | --- | --- |
| [横斩](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/3b763b3a5cd34bf6bbb721caf1ff06c0/summary.json) | 4/6 | 31.4971、丢帧、44.1658、40.1706、丢帧、20.5559 | 13709、13672、13772、13655、13709、13647 |
| [瞄准](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/c564e5c5266748a286b6fc9d82022f20/summary.json) | 3/6 | 丢帧、27.8894、16.5394、32.11、丢帧、丢帧 | 10636、10614、10768、10749、10642、10551 |
| [发射](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/aa35c12894da4d0ab4ebf4fb7341741b/summary.json) | 6/6 | 43.5365、43.8071、42.3871、38.5505、38.7598、49.8453 | 16384、16384、16384、16384、16384、16384 |

[发射时的负载记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/aa35c12894da4d0ab4ebf4fb7341741b/load.json)在模拟事件生成后送入视口前、响应帧绘制时分别核对遭遇绑定、目标、孩子、存活敌人及同来源弹体。第 1 发无旧弹，第 2 至 5 发满足五敌与至少一枚旧弹推进，第 3 至 5 发至少两枚旧弹推进，第 6 发剩四敌。未证明所有敌人当帧做出决策或每枚旧弹都可见。两段枚举实测共 0.0214 至 0.0534 毫秒，完整诊断开销未知，未从延迟中扣除。最慢 49.8453 毫秒，误差可能跨过 50 毫秒，不能据此确认性能通过。

### 真实步长、地图补画与保存暂停

[B08 改用实际时钟差运行](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b0a716e535754a5681de2285f828ce6f/summary.json)，木体 4/4。测试后半段以环境时钟在 128 秒处相减得到的步长运行。新边界将一皮秒以内的重试倒计时舍入归零，整段等待期间不改变阻挡判定，下一段有时间再尝试。两次分段后仍能解析原树桩与近端木段的碰撞，近端姿态版本为 1。未更改分离距离、木段速度或玩家尺寸。

同轮地图 3/4。[首次绘制诊断](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/b0a716e535754a5681de2285f828ce6f/ue-Native-B14.map.1/execution.log)显示从第 9 帧至 2300 多帧没有活动编译，球体代理和网格就绪，材质 IsComplete 却一直为假。按当前使用的网格渲染状态、编译与预缓存状态判断，首次捕获之后在不同帧按原有刷新节奏补画一次。静止后恢复跳过，未强制同步等待。移除临时日志后[原生地图复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/cae189c2e4ef404abd4505d18ecb7a73/summary.json) 4/4。启动纹理在任何操作前已读到城镇 423 个、森林 633 个符合颜色条件的像素。

[首次保存运行计划](G:/UEgame/.worktrees/pipelines/maintenance/.build/field74a-Save.log)在读取第九项单位时越界，未启动游戏。改为同一份场景配置提供动作、单位、宿主和用例名，逐项测试九种操作。另两项战斗复测与修正后的保存实跑如下。

| 操作与逐帧记录 | 匹配 | 六次分别估算，ms | 变化像素 |
| --- | --- | --- | --- |
| [横斩复跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/4c6d167506494e9e8c4eede073a78621/summary.json) | 6/6 | 13.8325、14.5648、16.0661、13.8412、14.6647、15.0061 | 13696、13746、13697、13699、13750、13754 |
| [瞄准复跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/19bdcd705294477b910d70c49404c07a/summary.json) | 6/6 | 15.8614、17.9073、16.3825、18.9053、19.2667、16.1509 | 10600、10760、10729、10625、10645、10777 |
| [保存后视角切换](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/40a37c97a139473fb51b9b43265f0a66/summary.json) | 6/6 | 12.0408、10.4396、10.5888、11.9107、11.6159、10.6452 | 16384、16326、16384、16337、16382、16336 |

[六次独立保存记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/40a37c97a139473fb51b9b43265f0a66/checkpoints.json)分别检查检查点和提交标识、捕获、冻结与确认、重新开放及首个合法 V 键输入。每次观察到两次冻结的提交帧，未观察到引擎全局暂停。游戏控制关闭时长上下界的六组估计分别为 31.1110–33.8360、25.0292–27.5752、25.6778–28.4112、27.1271–30.2062、30.4656–34.0127、29.2236–32.5584 毫秒，包含调度影响。观察到开放后 0.5439 至 0.8922 毫秒发出输入。显示估时从该次新事件起算。没有在控制锁定时注入按键，未单独测算纯磁盘写入。

### 地图刷新与输入当帧捕获

`review73` 独立复核了前述横斩、瞄准和保存复跑的 8452 行呈现记录及 18 对画面。保存场景的六个检查点 3 至 8 属于同一局，每次有单独提交。以下地图两轮全部采用同一录制办法，原生报告每组 1/1。估时覆盖客户端收到模拟事件至对应显示记录。像素回读及跟踪的额外开销没有从结果中扣除。

| 操作与逐帧记录 | 匹配 | 六次分别估算，ms | 变化像素 |
| --- | --- | --- | --- |
| [修正颜色后缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/89b535e4772044809e620d2c929dd1d7/summary.json) | 6/6 | 38.8468、17.2412、24.2824、51.7624、46.8569、19.7266 | 1194、1194、1194、1194、1194、1194 |
| [修正颜色后旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/15cac0c50a1041c0a8074b32a9bd5675/summary.json) | 6/6 | 18.7513、22.8466、22.8326、26.2298、22.8597、25.942 | 512、512、512、512、512、512 |
| [同帧缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/0f7f7727c96449339c7e5ca092b97c1f/summary.json) | 6/6 | 16.8641、17.8348、15.9933、15.3838、16.0928、15.5515 | 1194、1194、1194、1194、1194、1194 |
| [同帧旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/c6da4ac0aa64431bb83423e0e92bc6a2/summary.json) | 6/6 | 17.3134、16.3173、16.0278、15.4748、16.9261、15.3716 | 512、512、512、512、512、512 |

修正颜色后独审复核 5792 行呈现记录。第一次操作前两种轮廓分别有 74 和 129 个像素，缩放后 93 和 151 个，旋转后 73 和 133 个。首轮[缩放第 4 次](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/a72b5505f8624c98b8062ec6692ee5de/summary.json) **51.7624 ms，超标**。第 2786 帧收到输入，第 2787 帧状态变化，直到第 2796 帧才捕获。接收到绘制 35.9568 ms，绘制至 Present 11.3239 ms，至显示另等 4.4817 ms。

将缩放、摇杆与拖动的有效变化在输入批末合并刷新，保持被动位置更新的 30 Hz 上限。第二轮 12 次均在应用变化的同一帧捕获。两轮每对画面的两区颜色和变化量一致。该组结果仅覆盖本机当前设置与模拟事件。仍保留所有先前超标、失配和丢帧。

`perfreview` 复算了两轮 24 份 QPC 区间和原始像素，均有唯一呈现记录。`field26a` 第四次缩放应用至捕获 0.2570 ms。此处计时是游戏线程记录的捕获请求返回时间。另由 `review73` 发现同一帧若角色继续移动，被动更新还有重复绘制风险。`4c792a0` 在检查绑定有效性后跳过当帧已经画过、没有新控制变化的被动绘制。显式更新和重绑保留。包含此项地图修改和伐木首版测试的试验镜像[原生地图 4/4、玩家 3/3](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/ba9ef6798ba54b39ad6fe8d78a4a5273/summary.json)，含合并缩放与旋转、同帧移动更新、显式重绘累计分别为 1、1、2 次。独审复核 528 份输入，同帧优化前后的两轮对照仍属于前序构建。

### 伐木与倒木中的按键响应

[首次运行](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/846d27e6c0534cffafc5d55f59dbdfb2/summary.json)四次真实映射的模拟挥砍依次将几何版本从 1 推进至 7、14、23、30。第 5987 帧观察到切口，第 6378 帧已断开。原采样等待挥砍完全结束才查倒木，切视角时未取得木段运动与导航待更新的完整证据。保留失败，不计算该组时延。后续改在挥砍收招期间按原控制规则寻找首个合法切换时机，检查首刀、各次输入与动作的先后、实际切口、谱系、逐刀连续推进的几何及切换前后两帧倒木位姿。

[增加诊断后复跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/4d1b0fdf493148a9a14db8e2f608a1e9/summary.json)五刀将几何版本从 1 推进至 9、10、20、31、35。第 6394 帧观察切口，第 6981 帧断开。第 18009 帧仍是角色阻挡，木段 1016 的姿态版本始终为 1，导航已经就绪。未采得两帧移动，执行退出 255，保留失败。下一轮只在遇到角色阻挡时，按 D 侧移至少 145 cm 后松开，再检查木段状态，不跳过扫掠或改写位姿。

[侧移后的原生复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/7419fd0f7eaf4849802ebba951623719/summary.json)通过 1/1，发现与执行均正常退出。[逐刀及倒木记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/58c95856e50f425099463af0d5160a71/tree.json)中，正式地图魔法救援后，在回访阶段用四次模拟挥砍按键 59、61、63、65 触发动作 2、3、4、5，树 1000 几何版本依次为 1、8、19、29、36。第 6239 帧观察切口，第 6671 帧断开，按 D 侧移 146.18 cm。木段 1016 姿态版本从 1 推进至基线 57、首个视角反馈 58、末次观察 439。按 V 前和反馈帧均观测到导航待更新，发布版本依次为 3、4、8。未确认每帧都有 Recast 工作线程在执行。

[两次逐输入记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/58c95856e50f425099463af0d5160a71/summary.json)对应起手和倒木中切视角，估计分别为 14.0668 和 16.0872 ms。两次均在活动窗口唯一匹配呈现，区域内变化 13799 和 16384 个像素，可能同时含角色和木段运动。另计首刀输入至观察切口 116.5847 ms，观察断开至切换输入 510.9971 ms。切口需要挥剑推进，第二个间隔含角色让路。`review73` 复算 7198 行呈现数据、两对原始区域及 528 项构建输入，复核了十份差异和[逐刀负例](G:/UEgame/.worktrees/pipelines/maintenance/.build/field25b-Test-ViewTrace.ps1.log)。两条样本和刀数上下界保留，117 项异常被拒绝。

### 伐木与地图的同版复测

[最终候选 528 项输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/field74final-products.json)与 `59adfcc` 产品归档一致。在和伐木相同的构建上复测同帧去重后的地图，两次原生执行各 1/1，12 条输入均匹配。每对画面在缩放和旋转后仍能区分城镇与森林。独审复算了 5744 行呈现记录和 12 对原始像素。完整 50 ms 结论待证。

| 操作与逐帧记录 | 匹配 | 六次分别估算，ms | 变化像素 |
| --- | --- | --- | --- |
| [最终候选缩放](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/d74264163d1941c6974c281f0ec14620/summary.json) | 6/6 | 17.0687、16.6829、15.11、16.5854、16.3487、15.047 | 1194、1194、1194、1194、1194、1194 |
| [最终候选旋转](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/c557c9de27aa4e5bb35caeae5b60b5d7/summary.json) | 6/6 | 19.048、15.5764、15.9719、15.4054、15.7223、16.3552 | 512、512、512、512、512、512 |

### e9d714b 主线复核

[PR #74](https://github.com/nilesthump/UEgame/pull/74) 自 `b7ec857` 接收至 `762c449`。changes、repository-baseline、core-linux 通过，narrative-text 按路径跳过，未解决讨论为零。未取得第二个 GitHub 账号批准。按现有 PR 所有者权限生成合并提交 `e9d714b` 并保留源分支。双亲和完整目录树核对后只快进主线及原工作树。B08 由 `perfreview` 独审，地图、保存与伐木等由未参与各项实现的人员复核。`review73` 复算 18 组 52154 行呈现记录和 104 对原始画面，93 个样本匹配、11 个丢帧，含前序失败。七项基线检查通过，不等同于运行游戏。

[528 项产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main74-products.json)与主线一致。扩大到脚本、用例、构建文件和叙事输入后，[584 份归档文件](G:/UEgame/.worktrees/pipelines/maintenance/.build/main74-archive.json)也无差异，未发现额外文件。

[主线六组实际执行](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/c43e747fa43e47c491ad64ccda3623e8/summary.json)通过 25/25。木体 4、地图 4、玩家 3、战斗 12、雨中切削与倒木追击各 1。18 个构建、发现和执行进程均正常退出。六份测试报告无错误或警告，执行日志另有 VisionOS 编辑器图标警告。雨界切削保留 466.56 kg，追击者 6 在第 25 步放弃旧目标 1。Recast 由 2 更新到 3，追击使用新目标 2，实际横越位置从原路径的 134.4 cm 变为 −95.2 cm。

`perfreview` 独立复核木体和主线记录、构建输入及历史阈值、烧细、预算和恢复用例。固定布局中，56 cm 缺口仍阻挡，另选切点后 112 cm 缺口中线可过，近段姿态版本始终为 1。通道检查采用默认玩家胶囊扫掠，未让玩家实际走过。支撑用手动步进，追击和雨中切削使用注入刀轨，不外推到任意路径。仅凭唯一一项已消失切口记录也无法独立重建原归属。B08 记为 Integrated。全场性能、独立包人工观察与本人体验另验。

### 自然降雨中燃烧变细与切换视角

[正式游戏场景](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/0cac5846fa7a4091a7f012c6045edce1/summary.json)原生 1/1。角色停留在出生点，按当前映射模拟按住与松开火球键，未改变世界时钟、天气、树干或导航状态。此次观测不证明孩子仍存活，也没有五敌追击的断言。输入 1、2 对应实际按住与松开，动作 1 创建并提交火球 1000000，点燃树 1000。环境时钟与输入呈现计时分别记录。

[环境、碰撞与导航](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/ad4c178278cb483ebcc2fe6e19e55e88/rain.json)记录点燃在第 175.480 秒，首次看到自然雨在 180.001 秒，树干变细在 193.447 秒。半径 280 mm 降为 273 mm，几何版本 1 升至 2。碰撞映射与同一谱系的燃料状态同步。第 52510 帧按 V 前导航待更新，第 52511 帧首绘时不再等待，末次确认的发布版本从 2 升至 3。未推断后台重建线程在首绘时仍运行。

[视角切换输入 3](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/ad4c178278cb483ebcc2fe6e19e55e88/summary.json)对应活动窗口的唯一呈现记录。收到事件至绘制 2.8413 ms，绘制到 Present 6.6836 ms，估计显示再等 3.8792 ms，合计 13.4041 ms。128 × 128 区域内变化 15894 个像素，可能含其他画面变化。只有一次有效样本，未校准显示器和诊断开销。保留原始数据，不据此判定全场达标。

脚本复核含[原生证据](G:/UEgame/.worktrees/pipelines/maintenance/.build/field27a-Test-UnrealEvidence.ps1.log)、[呈现记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/field27a-Test-PresentMon.ps1.log)、[输入关联](G:/UEgame/.worktrees/pipelines/maintenance/.build/field27a-Test-ViewTrace.ps1.log)及[像素](G:/UEgame/.worktrees/pipelines/maintenance/.build/field27a-Test-ViewPixels.ps1.log)，分别覆盖 19 项、31 项、雨天 66 个异常输入及既有场景、8 和 10 位样本。合成用例只用于检验记录处理。

### 6fe62fc 主线复核

[PR #75](https://github.com/nilesthump/UEgame/pull/75) 接收 `98665fd` 和 `5e2ada2`。雨天测试和记录由 `review73` 独立核验，包括原生报告、52522 行呈现记录和原始像素。changes、repository-baseline、core-linux 成功，narrative-text 按路径跳过。无未解决讨论，未取得第二个 GitHub 账号批准，沿用现有所有者权限经 PR 合并，保留源分支。常规 Git 传输多次中断，借助 GitHub API 逐项核对原始提交身份并快进开发分支。取回原签名合并记录，校验提交、双亲 `e9d714b` 和 `5e2ada2` 及完整目录树后只快进。

[529 项产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main75-products.json)与 `6fe62fc` 归档一致，连同验证脚本、构建及用例在内[585 项](G:/UEgame/.worktrees/pipelines/maintenance/.build/main75-archive.json)逐文件一致。隔离镜像按实际输入标识，不内嵌本地 Git 分支。本次技术构建开始于合入前，合入后再次对照主线。[完整验证记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6148656777b6467594f826bbb3d2eaa7/summary-a75c2da7c95643f0be12e74ff93a4421.json)中 Linux 45/45，UE 核心 45/45，实际文件故障和视口输入各 1/1，继续点写入和重开恢复各 1/1。后两项合计一组跨进程场景。独审 `perfreview` 复核 Linux 101 项输入、33 份编译源与链接和 UE 五份报告的 15 个进程。Linux 构建有时钟偏移警告。UE 具名用例无错误或警告，NullRHI 的核心及继续点进程均在引擎初始化完成前记录两次 Condition failed，另有 VisionOS 编辑器图标警告。

跨进程实测由进程 25736 写入、50404 恢复，Run `13895459946884666035` 有三份格式 4 的提交，第三份的父提交与恢复源均为第二份。保留代次 1，激活代次 2。离线时长仍记为未知。

[本地打包日志](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6148656777b6467594f826bbb3d2eaa7/packaging/8a7a703282cd408d8bc75bb9c92a96c7.stdout.log)和[独立启动](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6148656777b6467594f826bbb3d2eaa7/packaging/startup/startup.log)确认 UE 5.6.1 Win64 Development 已构建、烘焙和归档，独立进程用 D3D12 加载默认地图 B01Bootstrap。归档清单 47 份文件。未发布。手工记录未导入，包内人工观察、端到端性能和本人体验均为 NotRun，技术与交付总状态保留 Incomplete。

### 独立包的十五个阶段

[Win64 包副本复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/packaged/78e865d5285943b5b99a8d8397c13a75/summary.json) 15/15，使用构建 `6148656777b6467594f826bbb3d2eaa7` 的隔离副本。原包与副本清单在执行后仍相符。冷启动写入和恢复、年代回滚和恢复各用两个不同的进程，另测待命、世界音频装配、倒地遮挡、魔法、剑术、混用、失败后重开、成功后重开、玩家战死、教师先行与魔法缺音回退。

九份终态结果均为格式 4。两次小孩遇难、一次玩家战死，没有回访送达记录。魔法三次、剑术一次、混用一次在民众和教师两段均为主动选择纯文字。缺音用例的 Run `11059503624123795303` 两段均为 TextFallback，声音健康状态为 Fault，播放代次分别为 5 和 7。包内正常语音、实物手柄、用户手动操作及本人四类比较仍待实测。原始结果、脚本记录与真人反馈分开保存。

独审 `review73` 核对归档和副本各 47 项、940394494 字节，逐项一致。发现进程只列出用例，另有 15 个实际独立进程分别通过各自的 D3D12 用例。九份导出与各自终态存档所含 JSONL 逐字节一致，RunId、ResultId、CommitId 和父链均已复核。

### 主线火雨复测与引擎启动自检

[合入后重跑火雨](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/3fb1a4244e844e91819bb8964afa1c96/summary.json)通过 1/1，[529 项产品输入](G:/UEgame/.worktrees/pipelines/maintenance/.build/main75-recheck-products.json)与合入前相同。点燃、首次雨和变细分别在环境时钟 175.482、180.001、193.448 秒，树干半径 280 mm 降到 273 mm。导航在第 52560 帧仍待更新，第 52561 帧已不再等待，最终发布版本从 2 升到 3。[本次视角切换](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/view-probe/375b7047b2df4eabbc1a8a918f3d0efc/summary.json)估计为 12.2571 ms，原始区域内有 15890 个像素变化。合入前后的两次模拟输入独立保留，不据此推断完整延迟或实物手柄情况。

为定位无画面进程第 0 帧的报错，沿用 UE 核心的发现参数，另存详细日志。[中文进程 37192](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/main75-null-startup/discovery.log)显示两条 Condition failed 同属 UE 5.6.1 的 FStructuredLogFormatTest。仅给[英语对照进程 46376](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/main75-null-language/discovery.log)追加 `-language=en`，区域设置仍为 zh-CN，该项通过，未再出现这两条错误。`recordreview` 对照引擎 StructuredLogFormatTest.cpp 及本机中英文资源，37 个键中两处译文与英文预期不同，涉及错误计数和列表分隔符。未更改引擎、产品语言或原始验收条件。这两次诊断只列出项目用例，不计入项目执行数。

### 独立包输入与呈现对照

**50 ms 目标尚未证实。** 四轮独立包测共 186 次模拟输入。下表和[逐次查看页](G:/UEgame/.worktrees/pipelines/maintenance/.build/UEgame-0.1.0-6fe62fc/输入延迟.html)保留失败和超线记录。首轮地图旋转第 2 次估计 59.7462 ms。垂直同步轮有 12 次丢帧，另外 11 次估值达到或超过 50 ms。暂无正式声音、实物手柄和人工体验结论。没有修改产品、玩家设置和原始包。

沿用 [Win64 Development 构建](G:/UEgame/.worktrees/pipelines/maintenance/.build/next12/.build/validation/6148656777b6467594f826bbb3d2eaa7/summary-a75c2da7c95643f0be12e74ff93a4421.json) `6148656777b6467594f826bbb3d2eaa7`，UE 5.6.1、MSVC 19.38.33130.00、Windows 11 10.0.26200、Ryzen 9 7940HX、内存 16337764352 字节。D3D12 选中 RTX 4060 Laptop，驱动 32.0.16.1742，系统报告 Radeon 610M 的桌面为 2560×1600、165 Hz。1280×720 窗口，项目画质，不另设帧率上限。每轮使用独立包副本，先发现再运行。每项使用独立进程和用户目录，未控制操作系统和驱动缓存。每轮结束时原包和副本均通过清单核对。

执行入口为 `Scripts/Validation/Invoke-PackagedSuite.ps1` 的 `-PresentationActions`，传入本机归档、引擎目录和 `-Execute`。11 类包括切换视角、转向、移动、地图缩放与旋转、挥剑、瞄准、发射、保存后切视角各 6 次，伐木及倒木 2 次，雨中树干变细时切视角 1 次。6 类对照固定为切视角、转向、移动、旋转、瞄准、发射。取样轮加 `-ProbePixels`，异步读取前后各一块 128×128 背缓冲。另有[单项预跑](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77/.build/packaged/cd0f001f045249708f7cb64b344d8bf4/summary.json)，切视角 6/6 匹配，22.0183–32.2099 ms，独立保留。

| 运行条件与原始报告 | 匹配 / 输入 | 丢帧 | ≥50 ms | P50 | P95 | 最大 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [默认，取样，11 类](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77/.build/packaged/16266e8fad0a444194d027c763f936ea/summary.json) | 57/57 | 0 | 1 | 22.4805 | 41.3329 | 59.7462 |
| [垂直同步，取样，11 类](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77b/.build/packaged/f10c231249a9423b83c849de3fae9809/summary.json) | 45/57 | 12 | 11 | 44.4344 | 61.1175 | 77.3007 |
| [限制排队，取样，6 类](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/0c5fd05ca0994eed886909b818e3852f/summary.json) | 36/36 | 0 | 0 | 14.6765 | 28.5785 | 30.9169 |
| [默认，不取样，6 类](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/00f5c0c40a1a46f09b8fff9b70710a9f/summary.json) | 36/36 | 0 | 1 | 23.5397 | 43.2868 | 50.2896 |

时间单位为毫秒，分位数取已匹配样本的最近秩，丢帧不补时长。[地图旋转记录](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77/.build/packaged/16266e8fad0a444194d027c763f936ea/B14.rotatepresent.1/capture/summary.json)保留进程、事件、原生帧号、输入及时间线，原始帧在同目录 `frames.csv`，关联在 `association.json`。按客户端收到事件到绘制、绘制到 Present、Present 到系统估计显示三段计算。地图旋转 PID 46552、输入 4611686018427387909、帧 1371 的三段为 10.8882、19.6193、29.2387 ms。该次下一条同进程同交换链显示记录仅晚 0.7349 ms。默认轮 57 个样本的渲染完成和显示估值相同，无法从两列分离屏幕扫描时间。[首轮原始数据复算](G:/UEgame/.worktrees/pipelines/maintenance/.build/replay77-default/samples.csv)记录的下一间距为 0.0518–20.1436 ms，41 个短于 165 Hz 的标称周期。间距不计入耗时，也无法说明屏幕像素的可见时长。

`-ProbeVSync` 仅给该轮测试进程加 `-vsync`。57 次 SyncInterval/AllowsTearing 均为 1/0，默认轮均为 0/1。垂直同步轮的转向丢 5、旋转丢 2、瞄准丢 2、保存后切换丢 3，4 项关联失败，整轮 Failed。超线估值分别为切视角 54.8573、转向 56.7341、移动 55.8002、缩放 60.0724、挥剑 61.1175、瞄准 55.1119 / 77.3007 / 61.5179 / 57.3784、发射 51.8262 / 51.9617。

`-ProbeNoFrameLag` 组的 6 个游戏日志均确认 `r.OneFrameThreadLag=0`。默认取样中同 6 类的 P50、P95 和最大值为 23.7211、44.9131、59.7462 ms。限制排队后绘制到提交这一段的 P50 从 11.8976 降到 4.3467 ms，旋转最大估值 14.5480 ms。关闭像素回读的对照仍有切视角第 1 次 50.2896 ms。 各轮的进程调度、缓存和显示合成条件可能不同，不能把轮间差量直接当作回读开销或从慢帧扣除。未校准采样扰动、系统时间误差和面板显示，所有观测保持 Unverified。

默认轮发射中有 5 次同时观察到五敌和先前弹体推进，4 次有两枚先前弹体推进，两段负载采样合计 0.0148–0.0378 ms。保存暂停的观测下界最小 34.4770、上界最大 43.8845 ms，只在恢复可操作后发出计时输入。首刀到实际切入 117.6371 ms 单列，首刀动作反馈估值 20.5915 ms。自然降雨在环境 180.000 秒开始，193.449 秒树干变细，视角输入估计 14.8732 ms，导航版本从 2 到 3。

[像素复算](G:/UEgame/.worktrees/pipelines/maintenance/.build/replay77-default/pixel-check.json)共核对 933888 个位置，659067 处原始 RGB 有变化，其中 158562 处仅变动 10 位通道的低两位。移动第 3 次变化 11911 处，截取各通道高 8 位后最大差仅 18，达到 16 的只有 3 处。瞄准中心 15×15 局部每次有 45 处差至少 16，42 处至少 64。该统计只描述颜色差，无法排除拖影或无关画面变化。

首轮脚本留在 `.build/proof-pack77a`，垂直同步为 `.build/proof-pack77f`，其余两轮为 `.build/proof-pack77g`。首轮新增指标由后续解析器回放原始帧与像素取得。[编辑器记录回放](G:/UEgame/.worktrees/pipelines/maintenance/.build/replay77-editor/fa0990b5fcee4bc8af7884e7c4a51f17/rollup.json)用临时计划补全宿主元数据，监视器收据只重定向至字节一致的 CSV 副本。25 组覆盖 11 类动作，118 次有像素、18 次无像素，131 匹配、5 丢帧，旧有字段无差异。另 4 组历史报告因缺字段被拒绝，只复核既有时间区间，3 份失败和 1 个空目录未计入。未将离线回放计为新实跑。

`31542fe` 的六组脚本检查通过，包括 45 个 PresentMon 夹具、19 个 UE 证据夹具、8/10 位像素、输入轨迹、包计划和进程身份及失败记录。首版包计划曾挤占位置超时参数，独审发现后已恢复旧调用并补用例。合成用例里反序列化的 60.004 ms 曾因浮点精确比较报错，现用小于一个 QPC 刻度的比较容差，正式 50 ms 判断不变。另跑七项仓库及验证工具检查通过，包含 35 个人工记录夹具和 40 个合成性能用例。独审 `review73` 核对正式代码与实测脚本、四轮归档及副本、原始计时和像素以及历史回放，支持提交诊断工具。归档及各副本均为 47 项、940394494 字节。

#### 同一交换链内的显示时序复核

[限制排队补测](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/4bd7008e442a4c699d9cf10fb0585cb6/summary.json)沿用同一构建，6 个独立进程均确认 `r.OneFrameThreadLag=0`。地图旋转复测、缩放、挥剑、保存后切换各 6 次，伐木与倒木 2 次，雨中切换 1 次。27 次中挥剑第 1 次、保存后第 2 次明确掉帧，原始整轮 Failed。其余 25 条中，另有 2 条无法确定显示顺序。

| 事件 | 采样行 / 冲突行 | 原始估值 | 异常 |
| --- | --- | ---: | --- |
| 旋转第 3 次，帧 962 | [964 / 963](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/4bd7008e442a4c699d9cf10fb0585cb6/B14.rotatepresent.1/capture/frames.csv) | 16.4021 ms | 本帧估计显示时间比前一帧早 0.7792 ms |
| 倒木切视角，帧 3752 | [3754 / 3755](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/4bd7008e442a4c699d9cf10fb0585cb6/B14.treepresent.1/capture/frames.csv) | 18.9621 ms | 后一帧估计显示时间比本帧早 0.7324 ms |

`e3bbc97` 只在所选输入之间判定冲突，以上两处均涉及普通帧，原结果只留空间隔。修正后按同进程、同交换链全部有效帧的提交时刻核对显示时刻。逆序或重合时标为 DisplayOrderConflict，保留两行号、原始时间和冲突估值，单列超线项，不计入匹配数和分位数。仅文件行乱序、缺后继或其他帧之间存在冲突，均不单独判本帧失败。两处的提交和渲染完成时间仍按序，不能据此推断屏幕发生倒放或定位驱动故障。

[五轮复核页](G:/UEgame/.worktrees/pipelines/maintenance/.build/UEgame-0.1.0-6fe62fc/输入延迟-时序复核.html)和[逐输入数据](G:/UEgame/.worktrees/pipelines/maintenance/.build/order-full/c427f24d672747b4acb32a1887be09e4/results.csv)覆盖 40 个场景进程、213 次输入。197 次匹配，其中 13 次估值 ≥50 ms，另有 14 次掉帧和 2 次冲突。前四轮 186 次结果不变。补测修正后 23/27 匹配，P50 为 13.5066、P95 为 20.8335、最大 24.7220 ms，雨中切换 12.2919 ms。修正后的旋转、倒木、挥剑和保存四组均不完整。全链路延迟仍未验证，保留游戏设置。

本次离线处理使用原始报告、进程回执和像素。临时监视器回执仅将 CSV 输出路径改向字节一致的副本，计划里旧版缺失的开关按实际无此参数补为关闭。未覆盖原记录。原脚本在两项回归检查中复现误判，修正后 51 个呈现用例及其余五组脚本检查通过。`recordreview` [独立复算](G:/UEgame/.worktrees/pipelines/maintenance/.build/replay77-order/6b8047a37abe4abe819b7e0af4aabb12/rollup.json)逐条检查原生时间区间和同链记录，`review73` 核对差异、原始数据及回放结果。

[原 15 阶段独立包复测](G:/UEgame/.worktrees/pipelines/maintenance/.build/field77c/.build/packaged/e3efddb04ecf4042a78c3f04f49bae7f/summary.json)使用 `e3bbc97` 对应的功能入口，15/15 通过。独审核对 39 份存档的父链和 9 份终态导出，5 局主动选择纯文字、1 局缺音回退、3 局无回访送达。原包及副本未变。此结果不涵盖真人操作、实物手柄、正常有声或本人体验。

另用修正后的脚本启动[两个独立游戏进程](G:/UEgame/.worktrees/pipelines/maintenance/.build/order77/.build/packaged/76002dfaf5a04f26b256f36dc8e164e9/summary.json)，保持取样并限制排队。地图旋转 6 次为 12.0537–14.8589 ms，伐木首刀和倒木切视角分别为 12.6725、12.2902 ms。8/8 匹配，有 6 个下一显示间距短于 165 Hz 标称周期。原包与副本清单相符。这 8 次新输入独立记录，不覆盖五轮复核的冲突或失败。
