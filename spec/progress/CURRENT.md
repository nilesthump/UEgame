# 当前进度

目标版本 `0.1.0`。第 001 轮需求及 A01–A13 设计已确认，尚未正式冻结。项目未发布，线上状态见[发布状态](../releases/state.json)。

## 工作包状态

B00、B01、B02、B03、B04、B05、B06、B07、B08、B09、B12、B14 已集成。当前产品基线是 [PR #75](https://github.com/nilesthump/UEgame/pull/75) 的 `6fe62fc`，已接收自然降雨和燃烧变细时的视角采样。[PR #74](https://github.com/nilesthump/UEgame/pull/74) 的 `e9d714b`，已复核竖劈通行、倒木追击、地图、战斗与雨中切削。[PR #73](https://github.com/nilesthump/UEgame/pull/73) 的 `b7ec857`，已复核木段支撑、存档格式 4、声音实例与两种文字送达。[PR #72](https://github.com/nilesthump/UEgame/pull/72) 的 `56421e6`，已复核切削额度、雨后重燃、弹道、落地与继续点故障。[PR #71](https://github.com/nilesthump/UEgame/pull/71) 的 `7b64188`，接收同帧球面、倒木扫掠与追击、开雨边界和输入呈现诊断。[PR #70](https://github.com/nilesthump/UEgame/pull/70) 的 `32ac65d`，已复核原世界重开、三路结局、玩家战死及先见教师的回访。[PR #69](https://github.com/nilesthump/UEgame/pull/69) 的 `a3b857c`，合入倒地观察遮挡、世界声音运行时、设置恢复及视角切换呈现采样工具。[PR #68](https://github.com/nilesthump/UEgame/pull/68) 的 `352142b`，已复核正式救援、三路文字回访、跨进程恢复和未救援结局。[PR #67](https://github.com/nilesthump/UEgame/pull/67) 的 `a980554`，战斗组件和会话绑定、回访组件、七条定稿文本及对白请求已合入。B06 战斗接口已完成主线复核。[PR #66](https://github.com/nilesthump/UEgame/pull/66) 的 `85910bf`，已接收并复核 B05 玩家快照、B12 续存与遮罩、B06 战斗核心、B10 回访方向及媒体规则。[PR #65](https://github.com/nilesthump/UEgame/pull/65) 的 `e53a29d`，已接入玩家输入、相机、导航、音频运行时和存档恢复。B05 接口已在主线复核，B06 与 B10 启动。上批 [PR #64](https://github.com/nilesthump/UEgame/pull/64) 的 `7b6489f`，已接收导航几何和参数、跨进程存档发布、快照编解码及领域冻结与恢复组件。[PR #63](https://github.com/nilesthump/UEgame/pull/63) 接收导航投影规则和音量分组资产。[PR #62](https://github.com/nilesthump/UEgame/pull/62) 的共用移动已通过主线实景复核，B05 已开始实施。[PR #61](https://github.com/nilesthump/UEgame/pull/61) 接收七项动作音修订和 B12 技术终止及回退规则。B03 地表与小地图已完成主线复核，导航与弹道共用空间的跨域验证随 B04 和 B06 推进。依赖与验收分别见[任务表](../tasks/001-causal-prototype/TASKS.md)和 [evidence.md](../evidence/evidence.md)。

当前任务共用既有分支 `pipeline/maintenance` 和完整工作树 `.worktrees/pipelines/maintenance`。集成协调者独占进度、任务表及 Git 索引，按功能分开提交。下列分工按集成基线记录。

B02 首批媒体通知用例接入两个共享宿主。B14 指定集成协调者串行修改本批的 `Tests/Shared/CoreCaseCatalog.h` 和 `Source/UEgame/Private/Tests/Bootstrap/CoreChecks.cpp`，协调者同步维护根 `CMakeLists.txt` 的显式注册。

自 `8d4ef40` 继续两项整包开发。B02 的材料事务和世界恢复接口由 `b02` 在 Contracts 及对应共享用例中实施。集成协调者负责媒体聚合接口、Session 的快照值和装入入口、共享注册及任务接口清单。B14 的外部编排、证据和人工模板由 `b14` 在 Scripts/Validation、Validation/Cases、Validation/Schemas、Validation/Templates 中实施。B14 的 UE 开发测试类、输入与文件故障扩展由 `audit` 在 Source/UEgame/Private/Tests/Framework 中实施。每批由未参与该批实现的人员复核。

| 任务与执行者 | 启动批次的写入范围 | 下一步 |
| --- | --- | --- |
| B02 接口/集成，执行者 `b02` | `Source/UEgame/Private/Contracts/**`、`Tests/Shared/Contracts/**` | 按任务表固定事务、媒体与恢复的两端职责及契约用例。共享宿主注册交 B14。 |
| B14 验证集成，执行者 `b14` | `Scripts/Validation/**`、`Validation/Cases/**` | 从已接收的 B01 用例和实际报告建立可执行的证据检查，再扩展 A12 各层。 |

协调者委派 `b02` 编写 `spec/tasks/001-causal-prototype/B02-INTERFACES.md`。B14 的 UE 原生报告读取和对应回归脚本也由 `b02` 协助，文件与编排入口的分工由 B14 负责人协调。

本轮续作由集成协调者在 `ExperimentAdapter/ExperimentSubsystem.{h,cpp}` 接入 B12 可用的 Session 快照边界，在 `Source/UEgame/Private/Tests/Contracts/` 验证真实宿主绑定。`world_validation` 接手 B14 的 UE 框架和场景复测，`four_layers` 接手 B14 外部工具及其用例、模板，`integration_review` 独立维护本批验收结论。

## 主线 `89f1ba1` 的后续分工

以下开发均使用既有 `pipeline/maintenance`，工作树为 `.worktrees/pipelines/maintenance`。集成协调者独占共享构建清单、共享用例注册、工程配置、Director、Subsystem 和 Git 索引。

| 工作包 | 负责人和本批文件归属 |
| --- | --- |
| B14，继续开发 | `four_layers` 维护验证入口、外部 Linux 导入、UE/UAT 及人工证据模块；`world_validation` 维护 `Scripts/Validation/ValidationPerformance.psm1`、`Scripts/Validation/Test-PerformanceEvidence.ps1` 与 `Validation/Templates/InputToPresent.json`。 |
| B03，InProgress | `world_validation` 负责 Spherical 数学、World/Spherical、UI/Spherical 与各自用例。由其串行创建 `Content/UEgame/World/Spherical/SM_ActiveCap.uasset` 和 `Content/UEgame/World/Spherical/DA_SphericalWorld.uasset`。集成者负责把 Root 就绪和空间配置接入实际准备流程。 |
| B11，InProgress | 集成协调者兼音频负责人，维护 `Private/Audio/**`、`Private/UI/Audio/**` 和音频领域用例，接入 Subsystem 音量权威值及 Director 默认组件。B13 独立准备素材。 |
| B12，InProgress | `integration_review` 转任持久化 owner，负责 `Private/Persistence/**`、Checkpoint 纯核心和对应领域用例。其实现由未参与 B12 编写的代理审查和验收。 |
| B13，InProgress | `four_layers` 兼任独立素材负责人，按[音效批次](../contracts/art/REQUEST-0.1.0.md)检索、试听及制作，独占 `Assets/Audio/SFX/**`、`Assets/Provenance/Audio/**` 和 `Scripts/Materials/**`。对白待 B10 定稿，UE 二进制导入由集成另行指定。 |

后续执行者交接为 B03 `sphere`、B12 `storage`、B14/B13 `delivery`，承接对应行的范围。B11 由集成协调者负责，在 `Content/UEgame/Audio/Runtime/` 串行创建 `DA_ExperimentAudio`、`SC_Effects`、`SC_Environment`、`SC_Voice`、`Mix_LocalLevels`、`Mix_VoiceDuck`、`Concurrency_Voice` 七个运行时资产。B12 的已提交来源恢复及章节时间映射由集成者在 Session/Subsystem 接入。

本批 B11 的四项本地音量面板和用例由 `delivery` 独占 `Private/UI/Audio/**` 和 `Private/Tests/Audio/SettingsChecks.cpp`，协调者接入本地控制器。B03 的本地地图装配、B12 的 Director/Subsystem、Session 及对应宿主用例由协调者串行维护。

[PR #59](https://github.com/nilesthump/UEgame/pull/59) 已以 merge commit `afbcd16` 接收候选 `44b841e`，包含 B03 空间数学、B13 首批源素材和 B14 四层入口。B03 正在独立候选上验证实际地表与地图，B14 在此 main 的干净源码快照上重新运行整条流程。B13 根据本人对首批声音的反馈继续修改，当前施法、飞行和九个动作声的源素材提交见本分支历史。

B11 的 `Private/Audio/AudioCheckpointParticipant.{h,cpp}` 及 `Private/Tests/Audio/AudioCheckpointChecks.cpp` 由 `storage` 接入；协调者维护两侧组件、Session、共享注册和 `Tests/Shared/Checkpoint/CheckpointTerminalChecks.h`。B13 修订只在登记的制作范围内开展。集成者维护正常游戏启动、选择存档与领域装配。

## 主线 `0ebb9c5` 的后续分工

[PR #60](https://github.com/nilesthump/UEgame/pull/60) 已接收 B03 的球面活动地表、真实碰撞、出生点和小地图，B12 的两组共享规则，以及 B13 的九项动作音与火球修订。B03 的实际消费覆盖随 B04 移动、导航及 B06 弹道继续。B13 的后续七项动作修订见 `1b4cb8d`，当前玩家可按编号分别试听。

B04 由 `sphere` 领取，基线 `0ebb9c5`，沿用 `pipeline/maintenance` 和 `.worktrees/pipelines/maintenance`。本批 `sphere` 编写 `Private/World/Movement/**`、`Private/Tests/Navigation/Movement*` 及共用移动绑定；`delivery` 编写 `Private/World/Navigation/**`、ExperimentCore 的 Navigation 头/源、`Tests/Shared/Navigation/**` 和 `Private/Tests/Navigation/Nav*`。共享构建、注册和 Director 接线由协调者串行维护。

B11 的语音环境校验和播放用例交 `sphere` 完成本轮修正。恢复与音量两种菜单的焦点及相应实景回归交 `storage`，限 BootstrapPlayerController、RunEntry 的菜单代码、UI/Recovery 与 SettingsChecks。协调者维护世界音源及 WorldSourceChecks。B14 独立验收与 B03 主线复测结果已分别由 `sphere`、`delivery` 登记在 evidence。

本轮协调者独占保存配置资产 `Content/UEgame/Persistence/DA_ExperimentCheckpoint.uasset`、对应 Cook 目录与 Subsystem 引用，按正常运行入口加载。

B04 接入同一球面 Actor 的恢复代次时，B03 原负责人 `sphere` 维护 SphericalWorldRoot.h 的空间/运行资格和 SphericalCheckpointParticipant.{h,cpp} 的冻结准入序号；导航与移动随同一 key 拒绝失效调用。B12 的两进程验收由 `storage` 在 Tests/Checkpoint 内实现正常写入与重开两端，协调者维护 Scripts/Validation 的外部调用与回执核验。

B04 的导航配置资产 `Content/UEgame/World/Navigation/DA_SphericalNavigation.uasset` 由 `delivery` 独占制作，协调者负责 Cook 清单和正常地图装配。B05 的基线为 `25d46f9`，执行者 `sphere` 在既有 `pipeline/maintenance` 工作树维护 UE 的 World/Player、UI/Player、Tests/Player 和对应的 Player 核心与共享用例。协调者在现有控制器、GameMode、Director 和构建清单接入。

B05 在 `Content/UEgame/Player` 的 `DA_ExperimentPlayer` 由 `sphere` 唯一写入。在 `Content/UEgame/Input` 分配给同一执行者的对象为 `IMC_Gameplay`、`IMC_Map`、`IA_Move`、`IA_MoveStick`、`IA_LookMouse`、`IA_LookStick`、`IA_Walk`、`IA_Run`、`IA_Jump`、`IA_Dodge`、`IA_SwitchView`、`IA_Map`、`IA_Horizontal`、`IA_Vertical`、`IA_Fireball`、`IA_Rock`、`IA_Drag`、`IA_RotateMouse`、`IA_RotateStick` 与 `IA_Zoom`，各保存在同名 .uasset 文件。

从 `7b6489f` 续作，协调者接手导航、IMC 与控制器、正常地图装配及跨进程验收入口。`player` 续作 B05，`review_player` 修复角色换代与两个角色用例，`review_audio` 独审这三处。`b11check` 维护隔离候选的设置回归。`storage` 与后续的 `review_restore` 依次接手 B12 的恢复协调器、恢复菜单与对应测试。上述范围仍在 `pipeline/maintenance`，各批实测见[验收记录](../evidence/evidence.md)。

以 `e53a29d` 为基线，继续使用 `pipeline/maintenance` 与 `.worktrees/pipelines/maintenance`。B05 的 `review_restore` 负责 World/Player 与 Tests/Player 的快照和重绑。协调者负责续存复核、视口遮罩和测试中的遮罩断言。B06 由 `combat` 接手，独占 Combat 的 UE、核心、测试和配置类。B10 由 `revisit` 接手，独占 Revisit 的 UE、UI、核心、测试和配置类。本批 `revisit` 是剧情文本唯一写入者，只改 `spec/contracts/narrative` 下的 `TEXT.csv`、`REVISION-0.1.0.md` 和 `TEXT-SOURCE.md`。协调者把现有 B02 媒体值定义移到 CoreH/Session，保留旧包含入口，负责救援方向读取、角色和 Director 装配、Combat 与 Revisit 的 DA 和 Cook 清单、共享用例注册、证据和 Git 操作。

当前 `85910bf` 后续批次继续使用上述工作树和写入范围。B02 空闲批次、B06 会话连接与 B10 共享装配由协调者负责，`review_restore` 和 `review_adapter` 分别复核。七条回访文本按 `7002840` 定稿，B13 的[对白请求](../contracts/art/REQUEST-0.1.0.md#文本与绑定)不包含旁白。现版 16 个世界音效不再调整。集成后复核 B06 的接触、武器、批次和恢复接口，随后并行接入 B07、B08、B09。正式救援到回访的跳时由协调者与 B09 共同接线。

### a980554 后的遭遇、木体和环境

B07、B08、B09 以 `a980554` 的 B06 接触、批次与恢复接口为基线，在既有 `pipeline/maintenance` 分支与 `.worktrees/pipelines/maintenance` 并行实施。B07 的 `goblin` 独占 World/Goblin、两侧核心和测试的 Goblin 目录。B08 的 `trees` 独占 World/Trees、两侧核心和测试的 Trees 目录。B09 由协调者负责并委派 `environment` 在 Environment 的 UE、核心和测试目录实施。B08 与 B09 依照 B02 的材料事务接口分别持有几何和环境状态。

集成协调者独占本批共享注册表、CMake、UEgame.Build.cs、Config、ExperimentAdapter、B06 支撑端口和玩家重绑。Content 下的 World/Goblin/DA_Goblin、World/Trees/DA_TreeGeometry 与 Environment 配置仅由协调者串行保存。B13 的 `trees` 另负责已定稿的七条对白源素材、来源及清单，限 `Assets/Audio/Voices`、`Assets/Provenance/Audio/Voices-0.1.0.*`、`Scripts/Materials` 中的对白制作工具和忽略目录。16 个世界音效保留本版。UE 导入按清单另交协调者。

自 `462a656` 起，`goblin` 另负责 B06 的回访战斗名册、跨轮清理与存档，限 Private/Combat 和 Tests/Combat 下的战斗组件及用例。协调者保留 Tests/Combat/RescueBindingChecks.cpp、战斗暂停时的推进检查、ExperimentAdapter、B10 跳时及整体验证。 跨阶段恢复用例 `Tests/Environment/EraRecoveryChecks.cpp` 由 `environment` 编写，正式回访的送达与导出用例由协调者在 `Tests/Revisit` 负责。

协调者为 B12 故障注入测试维护 `Private/Persistence/ExperimentRecoveryCoordinator.{h,cpp}` 的只读待写编号，仅在开发自动化测试中编译。场景测试只对本次隔离目录的新提交制造写入冲突。

B13 对白源交付 `e4031bf` 后，B11 的 `trees` 接手 `Private/Audio/RevisitVoiceComponent.cpp` 与 `Tests/Revisit/RevisitVoiceBindingChecks.cpp` 的语音二次冻结修正，不再修改声音源。协调者负责 ExperimentAdapter、回访布局的跳时代次重绑与存档验证。`environment` 在 EraRecoveryChecks.cpp 复核回访环境与声音代次。

`3543857` 接通正式救援地图。`9a5413b` 通过三路主动静音回访与结果导出，`0b83124` 修复暂停语音的二次冻结，`6320f32` 和 `cd64f79` 对齐跨年代恢复，`fe1602c` 核对两条未救援路径。本批已在主线复核，执行记录见[验收证据](../evidence/evidence.md#正式地图的救援和回访)。后续接入实际世界事件、核对正式声音资源并验证独立包。

### 352142b 后的验证与声音生产接入

[PR #68](https://github.com/nilesthump/UEgame/pull/68) 于 `352142b` 合入。以下开发继续使用 `pipeline/maintenance` 与 `.worktrees/pipelines/maintenance`。主线快照只用于复核。

- B14 由 `trees` 负责普通地图的可复现测试编排，仅写 `Scripts/Validation` 的 Unreal 验证模块、入口与测试以及 `Validation/Cases/UnrealSuites.json`。保留现有四层入口与既有灰盒验证要求。
- B07 由 `goblin` 在 `Private/World/Goblin` 与 `Tests/Combat/CombatFailureChecks.cpp` 负责倒地角色的观察位置与遮挡用例。协调者维护 `ExperimentAdapter/RescueEncounter.cpp` 的视线消费。
- B11 由 `environment` 在 `Private/Audio` 与 `Tests/Audio` 负责集中提交世界声音事件和期望循环的运行接口，使用现有配置与测试资源。协调者维护各领域生产端、共享装配及配置入口。正式素材导入待设备听辨，现版 16 项世界音效保持不变。

B06 的 `goblin` 在 `Private/Combat` 和 `Tests/Combat` 负责收集已提交的战斗短音与在途弹体位置。协调者在 `ExperimentAdapter`、`World/Player`、`World/Trees`、`Environment` 和 `Tests/Audio/WorldAudioAssemblyChecks.cpp` 负责移动、树木、火雨、区域环境与集中提交。现有音量设置与配置资产保持不变。

协调者将本批 B08 的树木声音生产端移交给 `trees`，限 `Private/World/Trees` 和 `Private/Tests/Trees`。B11 的 `environment` 接手环境声音生产端，限 `Private/Environment` 和 `Private/Tests/Environment`。共享装配仍由协调者负责。

协调者在 `Tests/Revisit/TownDeliveryChecks.cpp` 补充三条回访的年代循环验证，并在 `Tests/Audio/WorldAudioAssemblyChecks.cpp` 验证普通地图的移动及施法声音链路。

### B15 的分阶段准备

使用已合入的 `352142b` 救援、回访和存档接口。协调者串行负责 B15 正式地图装配与包内技术验证。先准备 B15 采样工具和 B12 包内复测，最终验收继续依赖各包和用户实际体验。实验记录及技术包只放工作树的 `.build`，不发布。

- `trees` 在 `Scripts/Performance` 和 `Validation/Performance` 负责 PresentMon 1.8 按进程和 QPC 区间关联呈现的读取脚本与失败用例。无实际显示事件的输入保留为未匹配。不能把单个 Present 调用当作屏幕反馈。
- `goblin` 在 `.build/package11` 准备独立包恢复与正式地图技术复测。协调者保留运行 UBT、UAT、UE 和包程序的唯一执行权。
- 协调者在 B05 的 `Private/World/Player`、`Private/Tests/Player` 与共享工程入口准备按需开启的输入到反馈帧观测。B14 原验收入口及契约不放宽。

协调者在 `Scripts/Performance/Invoke-ViewPresentation.ps1` 串行接入视角测试和指定进程的采样，锁定本轮进程、报告与实际呈现记录。

协调者接手 B11 的 `Private/Tests/Audio/SettingsChecks.cpp`，将恢复后的模拟推进断言接到正式救援地图实际提交的环境时钟。

`288e461` 修复倒地视线。`64e8221` 汇合移动、战斗、树木、环境声音及当前年代底噪。`29e3aa9` 将设置恢复用例切换到正式环境时钟。见[执行记录](../evidence/evidence.md#正式地图声音与进程恢复)。`21bce41`、`5e4ce61`、`9596726` 和 `013586b` 提供按套件执行和视角切换采样。后续继续独立包和跨场景验证，正式声音仍待设备听辨与导入。

### a3b857c 后的复测与角色表现

[PR #69](https://github.com/nilesthump/UEgame/pull/69) 合入 `a3b857c`。仍使用 `pipeline/maintenance` 与 `.worktrees/pipelines/maintenance`。归档快照只用于验证。

- B12 手动下一轮由协调者负责 `Private/ExperimentAdapter` 的 Subsystem、Director、存档装配、控制及世界生命周期。协调者串行维护 B14 的 `Validation/Cases/UnrealSuites.json` 和集成用例登记、当前进度、验收记录、任务表和 Git 索引。
- B12 的 `environment` 负责 `Private/Tests/Checkpoint` 内正常结束后的原世界下一轮实测，必要时在协调者移交后维护 `Private/Persistence` 的恢复协议。B06 的 `goblin` 负责 `Private/Tests/Combat/CombatFailureChecks.cpp` 导出失败结局的测试驱动函数，不改动其他人的测试。
- B07 的 `trees` 在 `Private/World/Goblin/GoblinCharacter.h`、`GoblinCharacter.cpp` 与 `Private/Tests/Goblin` 负责孩子抱头瘫坐哭泣的灰盒动作及恢复，保留可见部位与接触身份。16 项声音源保持不变。

协调者在 `Private/Tests/Revisit/TownDeliveryChecks.cpp` 为 B12 导出既有魔法回访驱动。B05 的 `goblin` 负责 `Private/World/Player` 中的角色可见轮廓与翻滚／快步表现及 `Private/Tests/Player` 的验证。玩家跨轮复位由协调者在 Director 的角色生成与控制交接处串行处理。各工作区保持原有分配。

B07 的 `trees` 同步维护 `Private/World/Goblin/EncounterBehaviorComponent.cpp` 的动作步长传递。B14 主线归档回归由协调者维护 `Private/Tests/Framework/ExperimentWorldScenarioTest.cpp` 及 `Scripts/Validation` 的宿主启动和证据验证。

B05 六个文件交付后，协调者接管 `Private/World/Player/PlayerSilhouette.cpp` 的 MSVC 编译修正和验证。协调者接收 B12 的 `Private/World/Player/ExperimentPlayerCameraManager.{h,cpp}` 新轮视角复位。B06 由 `loss12` 在 `Private/Tests/Combat/PlayerDefeatChecks.cpp` 补救援中玩家战死的完整失败路径。B10 由 `town12` 在 `Private/Tests/Revisit/TeacherReturnChecks.cpp` 补相见后离开与返回的送达测试。两人仅维护各自测试，B14 登记、装配、运行与取证仍由协调者负责。

B14 由 `pkg12` 在 `Scripts/Validation/Invoke-PackagedSuite.ps1` 和 `Scripts/Validation/Test-PackagedSuite.ps1` 固化 Win64 Development 副本的原生场景检查。仅本地验证，不能更新人工验收或发布状态。协调者负责对照原包和复测。

协调者接管已交付的 `Private/Tests/Combat/CombatFailureChecks.cpp` 和 `Private/World/Goblin/EncounterBehaviorComponent.cpp`，核对已发现情况下的孩子终态表现及其回归。

B06 由协调者在 `Private/Tests/Combat/CombatMeleeVictoryChecks.cpp` 修正真实视口驱动的绕行选边，复测混合与剑术路线。战斗规则、时限与结局断言保持不变。

至 `2f44143` 的 B05、B06、B07、B10、B12 与 B14 变更已在既有工作树完成分项审查，详见[本批验证范围](../evidence/evidence.md#角色与重开技术包)。B15 仍待正式声音、实际设备、全场呈现数据及本人反馈。

### 联合场景准备

依托主线 `a3b857c`，在同一 `pipeline/maintenance` 工作树的 `.build/field13-input` 先行准备两个独立验证场景。B04、B07、B08 的 `pursuit13` 负责 `Private/Tests/Integration/FallenPursuitChecks.cpp`，B08、B09 的 `rain13` 负责 `Private/Tests/Environment/RainCutChecks.cpp`，并在同一草案目录提取 `EnvironmentFixture.h`、适配 `EnvironmentWorldChecks.cpp`。角色与手动重开批次复核后再由协调者串行接收至正式测试目录，维护注册、实测与 Git 索引。

B05、B15 由 `probe13` 在同一草案目录的 `Private/World/Player/ExperimentPlayerController.cpp`、诊断头和 `Private/Tests/Player/ViewPresentationChecks.cpp` 扩展起步及转向的场景采样，避免改变真实输入顺序。B15 由协调者串行负责 `Scripts/Performance` 与登记、呈现关联和实跑。尚未校准的测量不作为性能结论。

B08 由 `tree13` 在同一草案目录的 `Private/World/Trees/TreeMotionComponent.cpp` 和 `Private/Tests/Trees/TreeWorldChecks.cpp` 准备树桩与径向下落间隙的修正和断言。由协调者安排新旧版倒木、遮挡和恢复对照。

### 32ac65d 后的联合复核

[PR #70](https://github.com/nilesthump/UEgame/pull/70) 已合入主线 `32ac65d`。继续使用 `pipeline/maintenance` 与 `.worktrees/pipelines/maintenance`。协调者接收上列草案，独占套件登记、性能脚本、进度、验收记录及 Git 索引。B03、B04 与 B06 共用空间的实测由 `audit15gaps` 在 `.build/field13-input` 下的 `Source/UEgame/Private/Tests/Combat/CombatVictoryChecks.cpp` 准备，仅为已有正式救援场景增加观测。

## B01 集成记录

核心/集成负责人从 `.worktrees/pipelines/ops` 的 `pipeline/ops@47485c8` 接手，main 基线为 [PR #55](https://github.com/nilesthump/UEgame/pull/55) 的 `f24f8ce`。原产品候选 `b58e07d` 和独立验收 `df15b96` 均已保留。`3720433` 同步基线及验收记录，`6f90dd2` 处理竞争 Director 的装配和输入，`f0a7d2a` 处理灰盒参与者和输入延迟就绪。两项修复分别提交并在提交前通过实景用例和独立审查。

[PR #56](https://github.com/nilesthump/UEgame/pull/56) 以 merge commit `091c901` 合入 main。独立复核逐项核对 PR 的 77 个提交及 35 个文件。本地 main 已快进并核对整个 Git 目录树与受测产品提交相同，随后从 main 源码执行了 Linux 核心和仓库检查。各构建身份、实跑结果与限制见[唯一验收记录](../evidence/evidence.md)，本机构建与复测入口见 [B01 交接](../tasks/001-causal-prototype/B01-HANDOFF.md)。

## 共享检查入口已移交 B14

自 `091c901` 集成复核完成起，B14 验证集成负责人接管下列共享入口。B14 本轮按上表启动，继续独占共享用例清单。

| 入口 | 交接内容 |
| --- | --- |
| [CoreCaseCatalog.h](../../Tests/Shared/CoreCaseCatalog.h) | 共享 CaseId 和函数注册表。两个宿主执行同一套用例。 |
| [Tests/ExperimentCore/main.cpp](../../Tests/ExperimentCore/main.cpp) | 按显式 CaseId 运行的 Linux 核心检查入口。 |
| [CoreChecks.cpp](../../Source/UEgame/Private/Tests/Bootstrap/CoreChecks.cpp) | UE Editor 的共享用例发现与执行入口。 |
| [CMakeLists.txt](../../CMakeLists.txt) 的 CTest 注册 | B14 维护共享用例清单，根构建文件由集成负责人串行修改。 |

首批 8 个 ID 共享前缀 `B01.Session.`，依次为 `WorldReady`、`IndependentStarts`、`FactIdentityAndDelivery`、`StableBatchDeathPriority`、`AftermathAndMissingMethod`、`EffectEligibility`、`TimeSkipReceipts`、`RevisitContentReceipts`。Session 用例实现、其余 Bootstrap 世界用例及 UE 装配仍按 B01 的领域与集成归属维护。B14 在 `WorldTests/Framework` 实施 UE 宿主与输入、文件故障场景。

在合入本批之前，后续用例仅在本工作树的 `.build/field14-input` 镜像目录准备。B06 的 `audit15gaps` 负责 `Source/UEgame/Private/Tests/Combat/CombatWorldChecks.cpp` 和同目录的 `CombatWorldFixture.h`，核对靠近边界的真实石弹扫掠。B08 的 `tree13` 负责 `Source/UEgame/Private/ExperimentCore/src/Trees/TreeCutRules.cpp` 和 `Tests/Shared/Trees/TreeCutChecks.h`，核对原切面与分裂后同刀额度。B08 的 `b08save` 负责 `Source/UEgame/Private/World/Trees/TreeCheckpointParticipant.cpp` 和 `Source/UEgame/Private/Tests/Trees/TreeRecoveryCheck.cpp`，检查谱系与额度的配对恢复。集成者在前批复核后串行回收并实测。

### 7b64188 后的战斗与树木复核

继续使用同一非主线工作树和分工。B06 的高纬扫掠由协调者接收后，协调者在 `.build/field14-landing` 下串行扩展 `Source/UEgame/Private/Tests/Combat` 中的 `CombatWorldChecks.cpp`、`CombatRestoreChecks.cpp` 和 `CombatWorldFixture.h`，核对一次实际弹飞落地后的恢复与重复通知。

同一批的 `.build/field14-input` 中，`rain13` 在 `Source/UEgame/Private/Tests/Environment/EnvironmentWorldChecks.cpp` 和同目录 `EnvironmentFixture.h` 核实 B09 雨中恢复、干燥和晚起火封存。B06 的 `audit15gaps` 在 `Source/UEgame/Private/Tests/Combat/CombatVictoryChecks.cpp` 与 `CombatMeleeVictoryChecks.cpp` 处理测试中断时的松键顺序，B05 的 `Source/UEgame/Private/Tests/Player/PlayerInputChecks.cpp` 补充对应的模拟输入断言。B12 由 `restartreview` 在 `Source/UEgame/Private/Tests/Checkpoint/CheckpointLifecycleChecks.cpp` 和必要的 `Source/UEgame/Private/Persistence/ExperimentRecoveryCoordinator.h` 开发测试入口验证继续点写入失败后的暂停和显式恢复。以上文件先在隔离目录实测。

B09 晚起火用例暴露降雨结束后仍施加雨衰减。协调者接手 `Source/UEgame/Private/ExperimentCore/src/Environment/EnvironmentRules.cpp` 与 `Tests/Shared/Environment/EnvironmentChecks.h`，串行处理环境测试核验及共享套件登记。

B06 两条正式救援驱动在跳时曾超时。协调者串行接收两份驱动和 `Source/UEgame/Private/Tests/Combat/RescueTransitionTrace.h`，只记录测试阶段的窗口、有效视口与环境接管情况。

在 `.build/field15-input` 的隔离镜像中并行准备下一批验证。B05、B15 的 `probe13` 负责 `Source/UEgame/Private/Tests/Player/ViewPresentationChecks.cpp` 及同目录独立绘制采样文件，协调者串行处理 `Source/UEgame/UEgame.Build.cs`、`Scripts/Performance` 和 `Validation/Performance`。B10 的 `b11check` 在 `Source/UEgame/Private/Tests/Revisit/TownDeliveryChecks.cpp` 验证无有效语音时的正常回访降级，保持三条原主动静音路径。协调者负责所有套件注册。声音源与导入状态保持原样。

B08 的 `audit15gaps` 在同一 `.build/field15-input` 镜像下的 `Source/UEgame/Private/Tests/Trees/TreeWorldChecks.cpp` 复核真实 UE 角色落到木段后的支撑组件及木体停动和恢复。

B14 的 `head12` 负责在同一 `.build/field15-input` 镜像的 `Scripts/Validation/ValidationUnrealEvidence.psm1` 和 `Test-UnrealEvidence.ps1` 中为既有三项视角场景记录受控读回开关，只对指定的一项执行进程生效。协调者串行维护 `Validation/Cases/UnrealSuites.json`。

B11 的 `b11check` 在 `.build/field15-input` 镜像的 `Source/UEgame/Private/Audio` 及 `Source/UEgame/Private/Tests/Audio` 维护对白播放期间的背景音量，核对同一世界内失效实例的隔离。协调者依次验证旧逻辑和修正，串行接收本批草案。

A13 关键对白送达记录在 `.build/field16-input` 准备。B02、B10 的 `driverreview` 在 `Source/UEgame/Private/ExperimentCore` 的 Session 和 `Tests/Shared/Session` 维护送达事实与恢复校验。B12 的 `head12` 在 `Private/Persistence` 维护 ExperimentSnapshotCodec、ExperimentResultRecord.cpp 和 `Tests/Checkpoint/CheckpointCodecChecks.cpp`。协调者串行处理 `Private/Contracts/WorldReceipt.h`、`Private/ExperimentAdapter` 的 EraAssembly 和 ExperimentSubsystem、ExperimentResultRecord.h 及 TownDeliveryChecks.cpp，并核对旧存档兼容和导出结果。

B13 的 `catalog` 从 `probe13` 接手，在 `.build/field17-input` 下串行处理 `Scripts/Materials` 的清单读写保护、相关用例和 `Assets/Provenance/Audio/SFX-0.1.0-import.csv` 逐项来源引用。保留全部音效、对白及听辨状态。

集成协调者从 `56421e6` 恢复，继续在 `pipeline/maintenance` 接收 B08、B10、B11、B14、B15 上述文件，复核主线和独立包。此前中止的运行单独保留。独审 `recordreview` 对照会话、适配器及持久化记录，`audioreview` 对照语音实例与背景音量。

B14 的 `recordreview` 在 `.build/field18-input` 串行准备 `Scripts/Validation` 内 ValidationManualEvidence、Test-ManualEvidence、Invoke-PackagedSuite、Test-PackagedSuite 四份脚本，核对格式 4 的送达方式、旧档未知和独立包结果。

从 `2e34853` 准备 B03、B05 和 B15 的下一轮地图呈现采样。`catalog` 在 `.build/field19-input` 负责 `Source/UEgame/Private` 内 World/Player、地图组件、地图 UI 及 Tests/Player 范围，协调者串行维护 `Scripts/Performance`、`Validation/Performance`、`Validation/Cases/UnrealSuites.json` 和 B14 原生套件计划与夹具。保持正式刷新条件，测量检查模式中的缩放和拖动。

B06、B15 在 `.build/field20-input` 镜像准备动作画面测量。`audioreview` 负责 `Source/UEgame/Private` 中的 Combat、UI/Player/PlayerAimWidget 与 Tests/Combat 下的观测辅助文件。协调者将该镜像的 World/Player/ExperimentPlayerController.cpp、CombatInputTrace.h、Tests/Player/ViewPresentationChecks.cpp 和 CombatPresentationChecks.inl 在地图增量后移交 `recordreview`，由协调者接收、复核和串行登记脚本。

B10 的 `recordreview` 在 `.build/field16trace-input` 以已接收的 TownDeliveryChecks.cpp 为基线补充超时观察，只涉及该测试文件。由协调者串行接收及复测。

B10 的集成协调者在 `.build/field16fix-input` 串行维护 Tests/Revisit 下的 TeacherReturnChecks.cpp、TownDeliveryChecks.cpp 和 TownSpeakerTrace.h，用同一只读观察器复核老师重播。B15 两份镜像的 ViewTrace.psm1 和 Test-ViewTrace.ps1 交由 `recordreview` 补充地图及战斗记录反例，协调者接收。

B10、B12 和 B14 在 `54a6861`、`6cd2ee3` 接入两段关键对白的回执保存、结果复读和独立包 15 个阶段。见[送达顺序与重播](../evidence/evidence.md#正式路线的送达顺序与重播)。B15 的 `recordreview` 在 `.build/field21-input` 准备 Tests/Combat/CombatPresentationProbe.cpp 及同名头文件的五敌和多弹体观察。协调者负责接收和宿主核对。

集成协调者以 [PR #73](https://github.com/nilesthump/UEgame/pull/73) 的 `b7ec857` 为下一轮基线。B15 协调者串行维护 `.build/field21-input` 的 Scripts/Performance 和 Validation/Performance，按每次发射的确切输入与响应帧核对负载。B12、B15 由 `recordreview` 在 `.build/field22-input` 的 Tests/Player/SavePresentationChecks.inl 和 ViewPresentationChecks.cpp 准备保存阶段与恢复后输入的观测。由协调者串行接收，测试套件与脚本仍归协调者。

B08 复核缺少倒木竖劈后的实际通行。核对历史证据的 `review73` 接手 `.build/field23-input` 内 Tests/Trees 下 TreeWorldChecks.cpp 及必要的测试辅助文件，由协调者复测、安排另一位独立审查者。树木参数和运动逻辑如需改动由该领域与协调者另行明确。

B15 的 `recordreview` 同步负责保存观测的 `.build/field22-input` 内 ViewTrace.psm1 和 Test-ViewTrace.ps1。协调者维护另四份注册与运行脚本，按地图、战斗、存档的顺序接收。B03、B05 由协调者在 `.build/field19c-input` 及后续测试镜像同步校验地图的 Mouse2D 实际灵敏度，保留原始输入和 30 Hz 刷新策略。

集成协调者负责 B03 首次显示时的地图材质恢复，接手 `.build/field24-input` 中 World/Spherical 的 SphericalMinimapComponent 和 SphericalMinimapRig，必要时复核 Tests/Spherical/MinimapBindingChecks.cpp。B15 的首幅画面验证在 Scripts/Performance/ViewPixels.psm1 及 Validation/Performance/Test-ViewPixels.ps1。仍使用项目原有刷新间隔，不增加新的游戏输入。B08 集成协调者在 `.build/field23c-input` 及后续测试镜像接手 TreePassageChecks.h 与 TreeWorldChecks.cpp，核对首次受阻、另选切点及各段实际位置。

B08 的集成协调者在 `.build/field23d-input` 串行修正 World/Trees/TreeMotionComponent.cpp 的重试时间边界及树木实测，保持初始参数、阻挡和分离限制。独审 `perfreview` 复核真实碰撞、版本与零位移的关系。

B15 的 `recordreview` 在 `.build/field25-input` 准备 Tests/Player/TreePresentationChecks.inl、ViewPresentationChecks.cpp 和必要的 Tests/Combat 专项观察，范围是正常按键伐木、倒木运动与导航更新。共享注册和计时脚本由协调者串行维护。

B15 伐木场景的 ViewTrace.psm1、Test-ViewTrace.ps1 由 `perfreview` 在 `.build/field25-input` 负责，与先前担任只读审查的范围分开。本场景交由另一人独审。协调者维护切树注册、呈现计划和框选复核脚本，核对切中前的起手与倒木移动时视角切换这两个不同输入。

B03、B05 协调者在 `.build/field26-input` 接收 World/Player/ExperimentPlayerController.cpp、World/Spherical/SphericalMinimapComponent.cpp 和头文件及 Tests/Player/MapPresentationChecks.inl 的按需刷新复测。依据 A04 和缩放第 4 次超过 50 毫秒的原始记录，合并同批控制变化，在批末刷新实际有变化的地图，保留位置更新的 30 Hz 定时器。

独审发现输入后角色若继续移动，同帧可能重复捕获。B03、B05 由协调者在 `.build/field26b-input` 补同绑定下被动更新的去重和 Tests/Spherical/MinimapBindingChecks.cpp 实测。B15 树木压力在 `.build/field25b-input` 由 `recordreview` 与 `perfreview` 分别续作原生观察与逐刀记录校验，独审由 `review73` 执行。

B15 后续火雨与动态导航的真实输入采样在 `.build/field27-input` 单独准备。`recordreview` 限于 Tests/Player 的 RainPresentationChecks.inl 和 ViewPresentationChecks.cpp。`perfreview` 仅维护该草稿的 ViewTrace.psm1 和 Test-ViewTrace.ps1。协调者独占对应候选的共享宿主、注册、画面检查、正式目录与 Git，主线复测后再按批集成。

B15 的集成协调者接手 `.build/field25c-input` 的 Tests/Player/TreePresentationChecks.inl，加入角色挡住倒木时经正常按键侧移的步骤，继续由 `review73` 核对木段运动与真实输入记录。

## 主线 `e9d714b` 的后续工作

B08 完整验收已由 `perfreview` 按主线复核。火雨及动态导航切换的候选由协调者串行接入，`review73` 复核正式差异和真实记录。下一步由 B15 协调者在隔离目录核对本轮独立包、跨进程继续点和各结局的实际记录。16 项音效维持现有版本，七条源对白及音效的实际听辨未完成。B10、B11、B13 的正常有声路径，实物手柄、独立包人工观察和本人四类反馈仍待验。

## 主线 `6fe62fc` 的后续工作

[独立包十五阶段及主线火雨](../evidence/evidence.md#独立包的十五个阶段)已复测。B15 总集成负责人在既有 `pipeline/maintenance` 工作树独占进度、任务表及 evidence.md 的同步，使用隔离副本复核本机 Win64 Development 包，未发布。独立审查者复核构建、运行与证据。包内手工观察及试玩沿用本次构建的 PlayCandidate 入口，不将自动化回执记入本人体验。

## B15 独立包的呈现诊断

基线 `ae8bf4b`，工作树 `.worktrees/pipelines/maintenance`，分支 `pipeline/maintenance`。协调者串行接手 B14 的 Invoke-PackagedSuite.ps1 和 ValidationProcessRunner.psm1，同步负责 B15 的 Scripts/Performance 下 Invoke-ViewPresentation.ps1、ViewCapture.psm1 和 Validation/Performance 下的相关用例。B14 的 `recordreview` 在 `.build/field77-input/Scripts/Validation/Test-PackagedSuite.ps1` 补独立包计划正反例，`review73` 独审。目标是让同一批已烘焙的 11 类原生场景在独立包副本中记录真实呈现，独立于默认的 15 阶段功能复测。原始包、源音效和用户会话不动。

B15 在 `.build/field77-input` 和后续试验镜像中由 `perfreview` 接手 PresentMon.psm1 及 Test-PresentMon.ps1，核对下一显示间隔。由 `recordreview` 接手 ViewPixels.psm1 及 Test-ViewPixels.ps1，区分原始像素变化和颜色差幅。协调者分别记录默认设置、诊断开销对照和只在测试进程请求垂直同步的实测，在 Test-ViewCapture.ps1 复核进程身份与采样关联。保留所有原始帧、未匹配及失败，不修改玩家设置。

协调者在 `.build/field77c-input` 汇总候选，并接手上述包计划用例，补充仅对隔离游戏进程关闭一帧流水重叠的对照。先检查运行日志确认参数生效，再与默认、关闭回读及垂直同步的原始观测分别核对，不改项目配置或引擎。

B14/B15 的 `31542fe` 在独立包上增加[呈现诊断和对照](../evidence/evidence.md#独立包输入与呈现对照)。已在同一技术包补测限制排队的其余场景，屏幕可见性、采样扰动和玩家设备待验。原包的 15 阶段功能复测和新增呈现诊断分别执行。

PR #77 在 `e3bbc97` 后补测。B15 协调者在同一工作树负责本批时序冲突修正，限于 Scripts/Performance 的 PresentMon、ViewCapture、配套 Validation/Performance 测试和验收记录。`recordreview` 在 `.build/replay77-order` 独立回放五轮原始数据，`review73` 独审。[同一交换链内的显示时序复核](../evidence/evidence.md#同一交换链内的显示时序复核)已记录五轮复算及两项新实跑。后续只在 GitHub 满足审查条件后合入，保留已记录的超线、丢帧及冲突。
