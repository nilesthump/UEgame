# B02 跨域接口清单

适用 001 轮、目标版本 `0.1.0`。下文的 `Private/` 指 `Source/UEgame/Private/`。领域实现由对应 B 任务在自己的目录接入，集成者维护 Session、Director 与 Subsystem。共享用例注册归 B14。验收状态见 [evidence.md](../../evidence/evidence.md)。

## 材料事务 B02-TXN

构建入口为 [MaterialTransaction.h](../../../Source/UEgame/Private/Contracts/MaterialTransaction.h)。时序与数据归属见 [A08 切削与运动](../../architecture/001-causal-prototype/A08-class-design.md) 与 [A09 材料事务](../../architecture/001-causal-prototype/A09-class-design.md)。

| 发送方和接收方 | 输入、输出与失败处理 |
| --- | --- |
| B06 CombatWorld/Weapon（`Private/Combat/`）→ B08 TreeWorld（`Private/World/Trees/`） | 同一运行与恢复代中的接触组、驱动、步序、边界序和世界时间前缀确定一组事务。刀预算差量带攻击者身份与代次、ActionSerial、预算版本、材料谱系与 CutId。B06 校验自身预算；B08 重查实际材料/姿态、支撑及全组碰撞。不同前缀、过期版本或非法进深导致拒绝。 |
| B08 TreeWorld ↔ B09 EnvironmentWorld（`Private/Environment/`） | `PrepareMaterialTransfer` 接收事务身份、环境版本、父子几何/材料分区、局部空间映射及可选已积分环境候选，准备由 B09 持有。纯切削也要准备环境裁分。进入禁重入屏障后 `ValidatePreparedPatch` 复核同一版本；碰撞激活成功后各方调用无失败发布入口，交换实际几何和姿态、火湿区与所需预算。取消、旧代、回退或技术故障丢弃环境候选，已消费的成功事务重试时返回既有结果。旧碰撞无法恢复须报告技术故障。 |
| B08 TreeWorld → B04 Navigation（`Private/World/Navigation/`） | 准备对象持有同一事务的实体、几何/姿态版本及世界旧/新范围；退出屏障后只通知一次，B04 据此获取已安装碰撞快照。B07 遭遇行为使用 B04 路径结果。 |

`B02.Contracts.MaterialTransaction` 覆盖同组发布、拒绝、取消、碰撞激活失败、旧组恢复失败、错误几何组和延迟通知。[用例](../../../Tests/Shared/Contracts/MaterialTransactionChecks.h)

## 媒体 B02-MEDIA

接口位于 [VoiceNotice.h](../../../Source/UEgame/Private/Contracts/VoiceNotice.h) 和 [MediaPresentation.h](../../../Source/UEgame/Private/Contracts/MediaPresentation.h)。执行顺序见 [A10 内容作业](../../architecture/001-causal-prototype/A10-class-design.md) 与 [A13 聚合交付](../../architecture/001-causal-prototype/A13-class-design.md)。

| 发送方和接收方 | 输入、输出与失败处理 |
| --- | --- |
| B11 VoiceComponent（`Private/Audio/`）→ B10 Presentation（`Private/Revisit/`） | 组件在创建时绑定播放键及恢复代、实体/玩家/视口绑定、文本版本、声音实例/素材/设备版本。通知携带观察时间、序号、软件状态或故障原因。B10 持当前游标，撤销后迟到的 Finished、错误实例及重复/乱序通知不推进当前作业。 |
| B10 Presentation → B10 Narrative（`Private/Revisit/` 与 `Private/UI/Revisit/`） | `EvaluatePresentation` 联合全文连续可读采样、同一语音实例的播放和收尾候选、媒体政策与有效时钟求值。普通保存冻结证据时钟，续用实例需已核验覆盖凭据并重新取得连续字幕证据。声音故障或显式静音按当前作业资格以新代启动 TextFallback 或 TextOnlyChosen。离开、取消和失焦先处理。 |
| B10 Narrative → 集成 Subsystem/Session（`Private/ExperimentAdapter/` 与 `Private/ExperimentCore/`） | 在接纳开放的有序点，`SealPresentedJob` 复核当前采样与候选再封存作业。关键内容按目录分类、原完成时刻与稳定身份提交 Session；Optional 完成释放通道。Session 保有两项送达位和最终结果。 |

`B02.Media.VoiceNoticeIdentity`、`B02.Media.VoiceNoticeOrdering` 检查身份、取消及序号。`B02.Contracts.MediaPresentation` 检查各模式的证据、时间窗口、代次替换、冻结和单次封存。[通知用例](../../../Tests/Shared/Contracts/VoiceNoticeChecks.h) · [呈现用例](../../../Tests/Shared/Contracts/MediaPresentationChecks.h)

## 恢复 B02-RESTORE

世界接口为 [CheckpointParticipant.h](../../../Source/UEgame/Private/Contracts/CheckpointParticipant.h)，核心接口为 [ExperimentSession.h](../../../Source/UEgame/Private/ExperimentCore/include/experiment/Session/ExperimentSession.h) 与 [SessionCheckpoint.cpp](../../../Source/UEgame/Private/ExperimentCore/src/Session/SessionCheckpoint.cpp)。职责及操作顺序见 [A11 快照与恢复](../../architecture/001-causal-prototype/A11-class-design.md)。

| 发送方和接收方 | 输入、输出与失败处理 |
| --- | --- |
| B12 Coordinator/SnapshotComponent（`Private/Persistence/`）↔ B03–B11 各原领域 owner | B12 依阶段装配固定名单。版本清单包含各领域载荷、配置与状态版本、空间版本、初始/现存/退役实体。CaptureBarrier 绑定 Run、恢复代、捕获 ID、冻结令牌、稳定批次与逻辑时间。各领域冻结接纳、排空回调、停止写入后提供 FreezeProof，按同一屏障调用各自 `CaptureCheckpointValue`。Deferred 等待当前批次；Fault 或有任何缺失时整份捕获失败。 |
| B12 → 原领域 owner | 先用 `ValidateCheckpointValue` 对全部必需值只读预检并校验跨域引用，以高于来源及当前作废代的恢复代装入。按目标调用 `CancelAndDrain`、`RestoreCheckpointValue`、`RebuildBindings`，再采集绑定实际版本的当前就绪凭据。中途失败保持暂停；同一计划重试核对已完成步骤。旧回调、旧输入和旧 Ready 不开启动作。导航恢复重求路径；未送达的媒体以新代重播。 |
| B12 → 唯一 Session（经集成 Subsystem） | `CaptureCheckpoint` 导出稳定逻辑值；`ValidateCheckpoint` 校验阶段、身份、时间、去重历史和结果；`CommitCheckpointRestore` 装入并关闭事实/效果接纳。B12 负责验证来源的持久提交，完成全世界就绪，在文件系统提交新的继续点，复核实际凭据后才调用 `ActivateRecoveredCheckpoint`。TimeSkip 重建控制握手。已提交终态仅装入结果。文件编码、重试和游戏世界装配分别由 B12 与领域任务交付。 |

接线位置按[任务表](TASKS.md)分别为 B03 `World/Spherical/`、B04 `World/Navigation/` 与 `World/Movement/`、B05 `World/Player/` 与 `UI/Player/`、B06 `Combat/`、B07 `World/Goblin/`、B08 `World/Trees/`、B09 `Environment/`、B10 `Revisit/`、B11 `Audio/`。各 owner 在自己的类中捕获、预检和装入，不由 B12 改写领域内部状态。

`B02.Contracts.CheckpointParticipant` 检查领域适配器、名册、稳定切点、排空与就绪凭据。`B02.Contracts.SessionCheckpoint` 覆盖 Session 导出/装入、恢复代隔离、TimeSkip 与终态。[参与者用例](../../../Tests/Shared/Contracts/CheckpointParticipantChecks.h) · [Session 用例](../../../Tests/Shared/Contracts/SessionCheckpointChecks.h)

B15 在领域实现合入后取得实际切削/碰撞、火湿转移、导航更新、媒体收尾和全场恢复证据。B14 负责共享宿主和证据工具。

[输入到呈现的诊断接口](../../../Source/UEgame/Private/Contracts/InputFeedback.h)供 B05/B06 沿输入、核心进入与退出、实际状态变化传递同一 InputKey。B06 在攻击实例成立后将该实例的来源实体键和 ActionSerial 记入变化记录，移动、相机等输入可留空。可见反馈标注实际变化 ID 及首个对应帧的视口、交换链和呈现身份。`MatchPresentedFeedback` 核对关联、时序、实际呈现事件及同一已校准时钟。B14/B15 保留原始边界、漏配、时钟误差和全部慢样本。[B02.Contracts.InputFeedbackCorrelation](../../../Tests/Shared/Contracts/InputFeedbackChecks.h)验证这些值的匹配规则，实际设备测量遵循[性能契约](../../performance/001-input-to-render.md)。

B12 通过 [ExperimentSubsystem](../../../Source/UEgame/Private/ExperimentAdapter/ExperimentSubsystem.h) 的 `CaptureSession`、`ValidateSessionRestore`、`InstallSessionRestore` 和 `ActivateSessionRestore` 调用上述核心接口。每次调用须持有绑定到该 GameInstance 的当前 Director。世界参与者经 `SubmitWorldReceipt` 递交带原观察代次的事实。宿主经 `ConsumeWorldEffect` 消费本代待办，TimeSkip 恢复后重新收齐本代的三项就绪与控制回执。用例 [UEgame.B02.Contracts.CheckpointBinding](../../../Source/UEgame/Private/Tests/Contracts/SessionAdapterChecks.cpp) 覆盖 Director 归属、旧代拒绝及继续点激活。
