# UEgame 任务开发约定

先运行 `git branch --show-current` 和 `git status --short --branch`。根工作区的 `main` 用于集成复核，开发使用已分配的非 main 分支与工作区。保留既有分支、工作树及未合入成果，不新建、删除、改名或强推分支。

每项任务按以下顺序恢复上下文。

1. 读[当前进度](spec/progress/CURRENT.md)，核对目标版本、集成基线、当前工作及未完成项。
2. 读[架构入口](spec/architecture/README.md)和[001 汇总](spec/architecture/001-causal-prototype/ARCHITECTURE-SUMMARY.md)。A01–A13 已确认，尚未正式冻结。
3. 读[任务流程](spec/governance/WORKFLOW.md)与[写入范围](spec/governance/WRITE_SCOPE.md)，核对本任务的负责人、分支、工作树和共享文件归属。
4. 按[任务表](spec/tasks/001-causal-prototype/TASKS.md)找对应 ID、依赖、验收条件与详细设计。治理任务在当前进度中登记范围，产品任务沿用 B00–B15。当前只有需求轮次 001，B01 仍在实施。
5. 读[验证契约](spec/governance/VALIDATION.md)和[发布状态](spec/releases/state.json)。按任务需要读关联的[需求](spec/requirements/001-causal-prototype/REQUIREMENTS.md)、[性能约束](spec/performance/001-input-to-render.md)、剧情或素材契约。

## 实施与验收

- 产品开发以[任务表](spec/tasks/001-causal-prototype/TASKS.md)的一行作为一个完整任务。例如，领取 B01 就负责“最小纵向骨架与核心流程”的全部交付和验收。功能点、修复和用例都归在 B01 下，不单独立项。分支名只用于定位工作，不能授予目录写权。一个共享文件在同一时间只有一个任务负责人。越界的接口变更先与集成负责人明确范围和影响。
- 一个可独立验收的功能或修复形成一个提交，包含必要代码、用例和说明。提交前运行受影响检查并取得独立 agent 对实际差异和证据的审查。后续修复另起提交。
- 任务 PR 经 CI、审查后由集成负责人用 merge commit 合入 `main`。不直接写 main，不 squash，不改写公开历史。待合并的源分支只接收该批修正。审查反馈留在原 PR。
- 验收结论只维护在 [evidence.md](spec/evidence/evidence.md)，修复与失效均原地更新。身份使用 Git 提交、稳定业务 ID 和执行记录，不设文档 hash、精确引文或特征串门禁。
- 50 ms 指输入到核心处理再到对应画面实际呈现的端到端延迟。未执行、零用例、缺报告或只发现测试均不得记通过。模拟输入不能充作实物手柄验证。
- 不改写需求原始来源。只有协调者可按既有运行器与 expectedRevision 更新架构讨论状态。剧情文本保留单一真源，源素材与 UE 二进制导入分别交付。
- 未发布时 `onlineVersion` 保持 `null`。不自动发送消息、发布仓库、创建远端服务或发布游戏包。GitHub 操作沿用本仓库既有授权。

## 完成与交接

最终回复给出可直接复制的 handoff prompt，包括仓库、分支、实际提交、工作区状态、已完成内容、真实验证及独立审查结果、未完成项、下一步入口和写入边界。要求接手者先读本文件并按上述顺序恢复上下文。