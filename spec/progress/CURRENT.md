# 当前进度

目标版本 `0.1.0`。唯一正式需求轮次为 001，A01–A13 已确认、尚未正式冻结。仓库尚无线上版本或正式标签，见[发布状态](../releases/state.json)。

## 本次治理任务

| 项目 | 登记 |
| --- | --- |
| 任务 | GOV-TASK-MODE，按任务分配工作 |
| 负责人 | 本次治理任务的集成负责人 |
| 工作基线 | `07c7ece`，现有分支 `pipeline/ops`、工作区 `.worktrees/pipelines/ops` |
| 写入范围 | 根入口、治理/进度/任务文档及其关联的需求/架构/契约和版本说明、PR 模板、仓库基线检查、旧协作脚本和旧协作文档。证据目录只改过时的治理引用或状态说明。 |
| 边界 | 保留现有分支及工作区。产品实现、既有来源、产品验收结论和发布状态均不变。 |
| 集成核对 | 本登记针对上述工作基线。以实际提交、PR、CI 与 `main` 合并记录核对交付。 |

## 已集成基线与产品进度

- B00 为 Integrated。B01 为 InProgress。治理任务开始时 `main` 为 `e67a6f7`，包含 [PR #31](https://github.com/nilesthump/UEgame/pull/31) 及更早的 B01 核心与世界绑定。
- `07c7ece` 包含后续 [PR #53](https://github.com/nilesthump/UEgame/pull/53) 和 [PR #54](https://github.com/nilesthump/UEgame/pull/54) 的 B01 实现及阶段验收。这些提交当时尚未进入 `main`。上游报告 Linux 核心 8/8，Win64 Development 包已在三条回访灰盒路线、两种窗口隐藏情形及正常窗口 D3D12 回归中验证。详见[B01 交接](../tasks/001-causal-prototype/B01-HANDOFF.md)和[唯一验收记录](../evidence/evidence.md)。
- B02–B15 为 Assigned。B13 没有可制作的定稿素材批次。尚无热修事故和产品发布候选。

## 下一步

1. 领取 B01 后，先确认分配的现有分支是否包含所需产品提交 `b58e07d` 及其验收记录。分支名不能证明其中包含这些更改。按[任务表](../tasks/001-causal-prototype/TASKS.md)选一个可独立验收的缺项，记录依赖、负责人、基线、工作区和写入范围。
2. B01 的完整战斗、导航、环境后果、世界卸载与恢复仍待交付或验证。DISPLAY-01 为 Partial；[七条文本](../contracts/narrative/TEXT.csv)均为 draft，正式字幕与声音、实物输入、端到端 <50 ms 和本人体验仍待验证。
3. `0.2.0` 仅预留 B02 跨域契约方向。待 B01 满足依赖且当前版本上线或明确不发布后，再细化下一版范围、验收项和排期。B01 剩余工作仍属 `0.1.0`。
