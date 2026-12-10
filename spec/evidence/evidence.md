# 验收证据（当前）

- 目标版本：`0.1.0`
- 实际线上版本：未发布（`onlineVersion=null`，无 tag）
- 更新：2026-11-09
- 维护者：指定的独立验收负责人
- 结论：治理基线已集成到 `main`；产品功能未验收

原治理项 GOV-01–04、FLOW-01、MAIN-01 记录旧协作流程的历史结果。下列产品结论沿用本分支原有记录；本次流程同步不改变产品基线。跨分支接手 B01 时核对[独立复测记录（PR #53）](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)的候选提交与本地代码。

本文件只保留按版本和验收项的当前结论及执行链接。修复通过就近更新原条目；变更导致结果失效时原地改为“待复测”。历史由 Git 保存，禁止新增 `evidence-latest.md`、`evidence-final.md` 等平行结论文件。

| ID | 版本 | 验收项 | 当前结论 | 最新验证/执行链接 | 未满足项 |
| --- | --- | --- | --- | --- | --- |
| GOV-TASK-MODE | 0.1.0 | 保留分支，按 B 工作包开发 | 本地验证通过 | 2026-12-11 完整检出执行仓库基线（19 个必需文件、194 份 Markdown）、任务回归 3/3、叙事文本结构 7 条。B00–B15 的 16 个任务条目与 16 个章节逐项对应。 | 产品源码与产品验收状态不随流程同步。 |
| GOV-01 | 0.1.0 | 七条固定管线分支与独立工作区 | Passed | 分支与工作区见 [当时的总表](https://github.com/nilesthump/UEgame/blob/0094e3b7528892b1fabfe21f3d349938c056f77a/spec/pipelines/README.md)；实际 `git worktree list` 含 7 个 `.worktrees/pipelines/*` | 旧任务分支保留只读，未删除 |
| GOV-02 | 0.1.0 | 分支生命周期规则集与自动删支 | Passed | [main](https://github.com/nilesthump/UEgame/rules/26700391)、[lifecycle](https://github.com/nilesthump/UEgame/rules/26855799)、[archive](https://github.com/nilesthump/UEgame/rules/26855800)；create/delete/force 拒绝见 [当时的规则](https://github.com/nilesthump/UEgame/blob/0094e3b7528892b1fabfe21f3d349938c056f77a/spec/governance/BRANCH_RULES.md) | 无 |
| GOV-03 | 0.1.0 | 文件所有权与 MR 协议 | Passed | [当时的范围](https://github.com/nilesthump/UEgame/blob/0094e3b7528892b1fabfe21f3d349938c056f77a/spec/governance/WRITE_SCOPE.md)、[当时的协议](https://github.com/nilesthump/UEgame/blob/0094e3b7528892b1fabfe21f3d349938c056f77a/spec/pipelines/PROTOCOL.md)；独立审查/接收记录：[#9](https://github.com/nilesthump/UEgame/pull/9)、[#10](https://github.com/nilesthump/UEgame/pull/10)、[#11](https://github.com/nilesthump/UEgame/pull/11)、[#12](https://github.com/nilesthump/UEgame/pull/12)、[#13](https://github.com/nilesthump/UEgame/pull/13)、[#14](https://github.com/nilesthump/UEgame/pull/14)、[#15](https://github.com/nilesthump/UEgame/pull/15) | 产品功能不在本项 |
| GOV-04 | 0.1.0 | sparse-checkout 工作区 | Passed | 七个工作区由 `Initialize-PipelineWorkspaces.ps1` 建立；ops/tech/narrative 检查使用 GitTree(sparse) 通过 | 无 |
| GOV-05 | 0.1.0 | 剧情文本唯一真源与结构检查 | Passed（结构） / NotRun（显示） | [TEXT.csv](../contracts/narrative/TEXT.csv) 7 条；[CI 42630315326](https://github.com/nilesthump/UEgame/actions/runs/42630315326) `narrative-text` 成功 | UE 显示/字幕/声音接入未验证 |
| GOV-06 | 0.1.0 | 证据收敛与无平行结论文件 | Passed | 本文件为唯一当前结论；`RepositoryBaseline` 检查无 `evidence-latest/final` | 历史文件仍在 Git，不另建当前副本 |
| GOV-07 | 0.1.0 | 精简 CI 与 required checks | Passed | [PR #14 检查](https://github.com/nilesthump/UEgame/actions/runs/42632616056) baseline+narrative-text 成功；最终 [PR #17 检查](https://github.com/nilesthump/UEgame/actions/runs/42634934355) baseline+narrative-text+core-linux 全部成功 | 未执行产品构建 |
| GOV-08 | 0.1.0 | 发布状态/流程与未发布记录 | Passed | [state.json](../releases/state.json)：`onlineVersion=null`、`onlineTag=null`、`unreleased` | 无正式产品发布 |
| FLOW-01 | 0.1.0 | 九个规定 MR 流向 | Passed（9/9） | growth→tech [#9](https://github.com/nilesthump/UEgame/pull/9)；growth→narrative [#10](https://github.com/nilesthump/UEgame/pull/10)；narrative→tech [#11](https://github.com/nilesthump/UEgame/pull/11)；tech→art [#12](https://github.com/nilesthump/UEgame/pull/12)；art→tech [#13](https://github.com/nilesthump/UEgame/pull/13)；tech→test [#14](https://github.com/nilesthump/UEgame/pull/14)；maintenance→ops [#15](https://github.com/nilesthump/UEgame/pull/15)；test→ops [#16](https://github.com/nilesthump/UEgame/pull/16)；ops→main [#17](https://github.com/nilesthump/UEgame/pull/17) | 无（证据修正 PR #18 不改变九条流向） |
| MAIN-01 | 0.1.0 | `ops → main` 治理集成 | Passed | [#17](https://github.com/nilesthump/UEgame/pull/17) 合并为 `3bd0c84`；证据同步 [#20](https://github.com/nilesthump/UEgame/pull/20)；`main` 已更新，线上仍未发布 | 无产品发布 |
| PROD-B01 | 0.1.0 | B01 完整功能 | NotRun | 远程仅部分功能；本地未推送任务提交不纳入 | 稳定批次、真实世界回执、独立包未完成 |
| DISPLAY-01 | 0.1.0 | 少量文本 UE 显示/字幕接入 | NotRun | 无 | 需要真实 UE 场景执行 |
| PERF-01 | 0.1.0 | 输入→渲染 <50ms | NotRun | 无 | 测量链未建立 |
| FEEL-01 | 0.1.0 | 本人因果体验 | NotRun | 无 | 未试玩 |

```text
Governance=Passed
ProductRelease=NotRun
MainIntegration=#17 / #20 (exact SHA in Git)
```

## 当前说明

- 治理验收只覆盖分支/规则/协议/版本/文本结构/CI/证据，不覆盖产品、素材、性能或本人体验。
- `ops → main` #17 是治理基线集成，不创建发布 tag，也不改变 `onlineVersion=null`。
- 本次证据更新是合并后的状态同步（test→ops→main），不改变产品/候选内容。
- `main` 的精确 SHA 由 Git 记录，不在证据正文自引用，避免后续每次合并产生新的过期状态。
- 最新 PR 检查失败或跳过时，本表对应条目改为“待复测”，不能以本地脚本或旧候选结果替代。
