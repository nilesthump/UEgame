# 当前进度

目标版本 `0.1.0`。唯一正式需求轮次为 001。A01–A13 已确认，尚未正式冻结。线上版本与标签见[发布状态](../releases/state.json)。

## 项目进度与分支基线

- B00 已集成，B01 实施中，B02–B15 已分配、尚未启动。按[任务表](../tasks/001-causal-prototype/TASKS.md)中的一个 B 编号领取、交接和结项。
- `e67a6f7` 是流程同步前 `main` 的基线，包含 [PR #31](https://github.com/nilesthump/UEgame/pull/31) 及当时的 B01 核心与世界绑定。`07c7ece` 包含后续 [PR #53](https://github.com/nilesthump/UEgame/pull/53) 的产品候选 `b58e07d` 和 [PR #54](https://github.com/nilesthump/UEgame/pull/54) 的阶段验收。
- 流程同步保留各分支原有代码、资产和产品验收记录。`GOV-TASK-MODE` 的迁移和粒度约定源自 `c33d75a`、`aa274db`。同步这些约定不会把 B01 标为已集成或已发布。

## 接手 B01

1. 在分配的非 main 工作区核对 `git status --short --branch`、`git rev-parse HEAD` 和 `git log --oneline main..HEAD`。确认工作树状况、未集成提交和实际写入范围。不要直接将带有其他未审提交的分支整条合入 main。
2. 对照 [B01 交接](../tasks/001-causal-prototype/B01-HANDOFF.md)核对当前代码与候选 `b58e07d` 的关系。读[当前检出中的验收记录](../evidence/evidence.md)和[该候选的独立验收记录](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)，分别记录产品提交、构建身份、已验证范围和剩余条件。不同候选的执行结果分别引用。
3. 逐项完成 B01 纵向骨架的交付与验收。候选上的三条灰盒回访与窗口测试只覆盖各自场景。正式字幕与声音、实物输入、端到端 <50 ms、本人体验及其他工作包各按自己的条件验收。B13 尚无定稿素材批次。
4. `0.2.0` 仅预留 B02 跨域契约方向。B01 剩余工作仍属 `0.1.0`。
