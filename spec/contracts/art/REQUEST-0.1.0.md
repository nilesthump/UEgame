# 0.1.0 声音与演出制作请求

接入任务向 B13 提供以下规格。当前请求为 `Blocked`，没有可制作的批次。

## 文本与绑定

[TEXT.csv](../narrative/TEXT.csv) 中的 `NAR-0001` 至 `NAR-0007` 均为 `draft`。字段包括说话者、场景或结果、正文与含 CueId 的制作说明。详见[字段定义](../narrative/TEXT-SOURCE.md)与[修订记录](../narrative/REVISION-0.1.0.md)。

| 对象 | 接入要求 |
| --- | --- |
| 文本与字幕 | 使用稳定的 `NAR-xxxx` 引用同一条目。正文只在真源维护。 |
| 声音绑定 | 使用 `CUE-NAR-xxxx`，记录对应文本版本和受影响的 SegmentId。运行时从本地加载。 |
| 声音源文件 | B13 在 `Assets/Audio/Voices/` 和 `Assets/Audio/SFX/` 交付。 |
| 来源与加工 | B13 在 `Assets/Provenance/Audio/` 记录来源、制作过程、使用条件和署名。 |
| 导入 | B13 提供清单，按[任务写入范围](../../governance/WRITE_SCOPE.md)指定唯一写入者，在 `Content/UEgame/Audio/Voices/` 或 `Content/UEgame/Audio/SFX/` 导入并核对绑定。 |

## 制作与验收

1. B10 定稿并登记 `final` 条目。显示/字幕接入须在目标显示链验证，草稿显示范围见[当前 DISPLAY-01](../../evidence/evidence.md)。正式字幕与声音仍待验收。
2. 接入任务向 B13 确认可制作的 CueId/SegmentId 批次及导入规格。修订时列出受影响 ID，并同步声音、绑定、字幕和验收状态。
3. B13 合成对白。音效先检索匹配的开放资源，确认无合适匹配后才合成。逐项记录检索和加工结果并实际听辨文本、发音、说话者、噪声、削波和循环。
4. 按导入清单复核实际资产。B15 在独立包内验听，验收责任人登记执行结果。占位资产与 TextFallback 均不满足正常声音验收条件。

本次未检索、未合成、未试听。交付使用业务 ID、Git 提交与执行链接追溯。没有定稿和制作批次前，B13 保持等待。
