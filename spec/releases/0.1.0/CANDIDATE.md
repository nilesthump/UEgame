# 0.1.0 历史治理与 B01 核心候选

本页是 2026-11-09 治理集成的历史快照。现行任务入口见[工作流程](../../governance/WORKFLOW.md)，当前检出保存的产品验收见[验收记录](../../evidence/evidence.md)。

## 当次候选范围

PR #27 与 #28 的治理和核心成果由 `pipeline/ops` 归集，经 [PR #31](https://github.com/nilesthump/UEgame/pull/31) 以 merge commit `e67a6f7` 集成至 `main`。候选覆盖当时的七个独立工作区、文件所有权与九条 MR 路径、版本和线上状态分离、七条剧情草稿的唯一真源、唯一当前验收记录及按改动触发的 CI。此前的 task 分支与工作区已在当时迁移中退役。

B01 的稳定批次、死亡优先、效果资格和 bootstrap 世界绑定在此批进入集成基线。[PR #27](https://github.com/nilesthump/UEgame/pull/27) 合并为 `6a89844`，WSL CTest 实际执行 6/6，[core-linux CI](https://github.com/nilesthump/UEgame/actions/runs/42640294190) 成功。[PR #28](https://github.com/nilesthump/UEgame/pull/28) 更新了验收记录。

## 当时的发布决定

本候选没有 Cook/Stage 产品包，Linux 核心用例未编译 ExperimentAdapter。治理和核心合并不证明真实 UE 世界回执、独立包、性能或本人体验通过。该批未发布产品，未创建 tag，线上版本保持 `null`。后续产品构建与当前未满足项不回填至这份历史快照。

当时约定以新修复 PR 纠正合并后的回归，保留已公开的提交和合并历史。
