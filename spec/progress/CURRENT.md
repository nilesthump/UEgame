# 当前进度

目标版本 `0.1.0`。第 001 轮需求及 A01–A13 设计已确认，尚未正式冻结。项目未发布，线上状态见[发布状态](../releases/state.json)。

## 工作包状态

B00、B01 已集成。2026-12-12，B02 与 B14 从 `main@a2c3ef4` 并行启动，均为 InProgress。其余任务保持 Assigned，按[任务表](../tasks/001-causal-prototype/TASKS.md)等待已合入的依赖。当前验收结论见 [evidence.md](../evidence/evidence.md)。

两项任务共用已快进到上述基线的既有分支 `pipeline/maintenance` 和完整工作树 `.worktrees/pipelines/maintenance`。集成协调者独占进度、任务表及 Git 索引，按功能分开提交。

B02 首批媒体通知用例接入两个共享宿主。B14 指定集成协调者串行修改本批的 `Tests/Shared/CoreCaseCatalog.h` 和 `Source/UEgame/Private/Tests/Bootstrap/CoreChecks.cpp`，协调者同步维护根 `CMakeLists.txt` 的显式注册。

| 任务与执行者 | 启动批次的写入范围 | 下一步 |
| --- | --- | --- |
| B02 接口/集成，执行者 `b02` | `Source/UEgame/Private/Contracts/**`、`Tests/Shared/Contracts/**` | 按任务表固定事务、媒体与恢复的两端职责及契约用例。共享宿主注册交 B14。 |
| B14 验证集成，执行者 `b14` | `Scripts/Validation/**`、`Validation/Cases/**` | 从已接收的 B01 用例和实际报告建立可执行的证据检查，再扩展 A12 各层。 |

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

首批 8 个 ID 共享前缀 `B01.Session.`，依次为 `WorldReady`、`IndependentStarts`、`FactIdentityAndDelivery`、`StableBatchDeathPriority`、`AftermathAndMissingMethod`、`EffectEligibility`、`TimeSkipReceipts`、`RevisitContentReceipts`。Session 用例实现、其余 Bootstrap 世界用例及 UE 装配仍按 B01 的领域与集成归属维护。`WorldTests/Framework` 仅预留给 B14，四层验收工具仍待实施。
