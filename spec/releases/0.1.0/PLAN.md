# 0.1.0 版本计划

目标版本为 `0.1.0`。当前未正式发布，线上版本见 [state.json](../state.json)。开发任务的依赖、写入范围和状态以[任务表](../../tasks/001-causal-prototype/TASKS.md)及[当前进度](../../progress/CURRENT.md)为准。

## 当前交付范围

- B00 已集成。B01 仍在实施，继续完成其可独立验收的剩余功能。B02 以 B01 完成为依赖。
- B01 候选 `b58e07d` 的 Win64 开发包已记录三条灰盒回访，范围及未满足项见[该候选的独立验收](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)。新候选须核对当前源码与产物。完整玩法、端到端 50 ms 和本人因果体验仍待验证。
- 七条叙事草稿保存在[文本真源](../../contracts/narrative/TEXT.csv)。B13 音频批量制作须等待定稿及确认的制作请求。

## 集成与上线

各项交付按[任务流程](../../governance/WORKFLOW.md)独立审查、运行受影响检查并通过 PR 集成。版本验收以实际执行报告为据。[历史候选](CANDIDATE.md)记录 PR #31 当次集成的范围。正式发布另按[发布流程](../README.md)核对候选与授权，当前没有正式上线记录或 tag。

0.2.0 的预研不进入本版本验收条件。
