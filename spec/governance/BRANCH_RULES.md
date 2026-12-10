# 既有分支与 GitHub 保护

按用户要求保留所有分支、工作树和远端规则。任务在已分配的非 main 分支开发，分支名称不限定职责，分配流程见[任务工作流](WORKFLOW.md)。合并使用 merge commit，保留源分支。不创建、改名、删除或强推分支，不直接向 main 提交。

| 远端规则 | 涉及的操作 |
| --- | --- |
| [main-integration](https://github.com/nilesthump/UEgame/rules/26700391) | main 要求 PR、严格最新的 `repository-baseline`、1 次账号批准、推送后撤销旧批准、解决讨论、仅 merge commit。保留既有仅 PR 的 owner bypass，不替代 CI 与独立审查。 |
| [fixed-branch-lifecycle](https://github.com/nilesthump/UEgame/rules/26855799) | 现有规则作用于所有分支，禁止创建、删除和非快进更新。任务复用已有分支，无需为任务分支申请例外。 |
| 仓库设置 | 上次留存的设置为 `delete_branch_on_merge=false`。本次只读查询未返回该设置，未改动远端。历史拒绝记录见 [0.1.0 验收记录](../evidence/evidence.md)。 |

以下命令只读取配置。

```powershell
gh api repos/nilesthump/UEgame/rulesets/26700391
gh api repos/nilesthump/UEgame/rulesets/26855799
gh api repos/nilesthump/UEgame --jq ".delete_branch_on_merge"
```