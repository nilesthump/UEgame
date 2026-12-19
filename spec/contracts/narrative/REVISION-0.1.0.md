# 0.1.0 文本修订记录

真源为 [TEXT.csv](TEXT.csv)。七条回访文本已定稿，NAR-0004 保留草稿。历史草稿显示范围见 [b58e07d 的 DISPLAY-01](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)。

## 2026-11-13 修订范围

仅收窄 NAR-0004 的显示说明。七条正文、制作说明和状态保持原样。按当时的[验收证据](https://github.com/nilesthump/UEgame/blob/15d31034edffe1ad9045fd4e717d9a62a039033f/spec/evidence/evidence.md)及 [PR #35](https://github.com/nilesthump/UEgame/pull/35)，单条草稿探针已显示，未提交媒体送达回执。本次未验证正式字幕、制作声音或导入 UE 资产。正式首批样本仍为 NAR-0001 至 NAR-0003。

| ID | 类型 | 当时的修订 |
| --- | --- | --- |
| NAR-0001 至 NAR-0006 | 对白与旁白 | 纳入 0.1.0 真源，保持草稿状态。 |
| NAR-0007 | 混用方向群众闲聊 | 新增草稿，与 NAR-0001/0002 互斥使用。 |

## 后续修订

B10 保持稳定 ID，记录新增、修订和停用条目及受影响的绑定。接入任务遵守[字段定义](TEXT-SOURCE.md)。实际目标显示/字幕接入通过且定稿后，才标为 `final` 并交 B13 制作。结构检查、草稿显示、正式字幕、声音与媒体送达分别验收。交接使用业务 ID、Git 提交和实际执行链接。

### B10 回访定稿

独立验收负责人按[显示和字幕条件](../../tasks/001-causal-prototype/B10-DISPLAY.md)逐条复核了 `6dff32b` 的文本，观察记录见 `c5f4363` 的 [DISPLAY-01](../../evidence/evidence.md#display-01-回访正文与独立字幕)。本次仅更新七条回访文本的状态，沿用原修订号、说话者、场景和 CueId。

| SegmentId | ContentRevision | 用途 | 状态 |
| --- | --- | --- | --- |
| NAR-0001 | 2 | 剑术方向群众闲聊 | `final` |
| NAR-0002 | 2 | 魔法方向群众闲聊 | `final` |
| NAR-0003 | 2 | 混用方向教师回忆 | `final` |
| NAR-0005 | 2 | 剑术方向教师回忆 | `final` |
| NAR-0006 | 2 | 魔法方向教师回忆 | `final` |
| NAR-0007 | 2 | 混用方向群众闲聊 | `final` |
| NAR-0008 | 1 | 三条路线共用的可选挽留 | `final` |

NAR-0004 保持第 1 版草稿，不进入 B13 本批。六条第 2 版记录的旧声音绑定及旧正文摘要均失效。B13 按表中修订制作和复核语音，绑定时用实际导入的正文计算摘要。声音状态仍为 `NotRun`。
