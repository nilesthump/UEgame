# 仓库目录与工作区

[任务表](../tasks/001-causal-prototype/TASKS.md)和[写入范围](WRITE_SCOPE.md)规定各任务可改的路径。项目保留一个 UEgame Runtime 模块。

| 路径 | 内容 |
| --- | --- |
| `spec/tasks/`、`spec/progress/` | 任务、依赖、验收条件，以及当前执行与集成进度 |
| `spec/requirements/`、`spec/architecture/` | 001 轮需求、原始来源、确认设计与唯一讨论状态 |
| `spec/governance/`、`spec/performance/` | 协作与验证约定、输入至画面呈现的性能契约 |
| `spec/contracts/` | 剧情文本真源、美术和声音的制作请求与交付清单 |
| `spec/evidence/evidence.md`、`spec/releases/` | 唯一当前验收结论、版本计划与真实上线状态 |
| `Source/UEgame/`、`Config/`、`Content/UEgame/`、`Tests/` | 实现、配置、UE 资产、核心及集成测试 |
| `Assets/`、`Scripts/Materials/` | 源素材、加工工具、来源和使用条件 |
| `Scripts/Validation/`、`Validation/`、`.github/workflows/` | 验证入口、用例及执行记录、CI |
| `Scripts/Release/` | 版本状态查询 |

执行任务前通过 `git worktree list` 定位既有工作区。工作区名和目录布局不决定职责。只在分配给自己的工作区操作；旧 sparse 工作区若缺任务文件，可在该工作区运行 `git sparse-checkout disable` 完整检出。

文本文档用 UTF-8/LF。既有需求原始来源保持只读。引擎、SDK、凭据、试玩数据及构建缓存不纳入提交。`Assets/Incoming/`、`Assets/Generated/` 保存本机临时素材，实际来源记录写入 `Assets/Provenance/`。各工作区保留自己的忽略输出和历史报告。