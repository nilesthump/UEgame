# 0.1.0 声音与演出制作请求

B11 从 `89f1ba1` 开始接入 A13 声音运行时。下列世界音效可按稳定 CueId 开始制作。首批七条回访对白见下表。

## 第一批世界音效

源成品放在 `Assets/Audio/SFX/<CueId>.wav`，提交给唯一导入者的目标为 `/Game/UEgame/Audio/SFX/<CueId>`。本批按单声道、48 kHz PCM WAV 准备空间音源。循环要可连续拼接，步声、碰撞等短音保留清晰起音。每个 CueId 独立提供来源、制作和实际听辨记录。B11 将按实体、已提交事件和播放预算控制重叠。

| CueId | 用途与绑定 | 播放 |
| --- | --- | --- |
| SFX_FootstepForest / SFX_Jump / SFX_Land | 林地脚步、起跳、落地，分别取实际移动和接地事件 | 单次 |
| SFX_SwordSwing / SFX_Parry / SFX_Hit / SFX_Defeat | 挥砍、成功防反、命中、倒下；短促可区分 | 单次 |
| SFX_Cast / SFX_ProjectileFlight | 已成功发射的施法起音、在途弹体的持续音 | 前者单次，后者循环 |
| SFX_WoodCut / SFX_TreeBreak / SFX_FallenImpact | 已提交切削、断裂、树干落地的不同阶段 | 单次 |
| SFX_Fire / SFX_Rain | 已提交燃烧和下雨状态，强度由当前模拟状态控制 | 循环 |
| SFX_ForestBed / SFX_TownBed | 活动区森林与小镇底声，保留对白和战斗的清晰度 | 循环 |

B13 优先试听并筛选可核验的开放音效，对已检索、确无适配候选的用途再合成。B13 维护源文件与导入清单，B11 只负责运行时绑定，UE 导入由集成负责人分配。

## 文本与绑定

[TEXT.csv](../narrative/TEXT.csv) 的 `7002840` 已将七条回访文本标记为 `final`。NAR-0004 仍为草稿，不制作。正文、说话者、场景和制作说明只从真源读取。版本见[修订记录](../narrative/REVISION-0.1.0.md)，定稿前的画面和时长核对见 [DISPLAY-01](../../evidence/evidence.md#display-01-回访正文与独立字幕)。

| SegmentId | CueId | 说话者 | ContentRevision |
| --- | --- | --- | --- |
| NAR-0001 | CUE-NAR-0001 | 镇民甲 | 2 |
| NAR-0002 | CUE-NAR-0002 | 镇民乙 | 2 |
| NAR-0003 | CUE-NAR-0003 | 教师 | 2 |
| NAR-0005 | CUE-NAR-0005 | 教师 | 2 |
| NAR-0006 | CUE-NAR-0006 | 教师 | 2 |
| NAR-0007 | CUE-NAR-0007 | 镇民丙 | 2 |
| NAR-0008 | CUE-NAR-0008 | 教师 | 1 |

每条单独交付单声道、48 kHz、16 位 PCM WAV，关闭循环。教师四句使用同一音色。声源、授权、实际时长、音频修订、听辨记录与导入目标按[素材要求](../../tasks/001-causal-prototype/B13-MATERIALS.md)交付。B11 使用 SegmentId 解析音频。只有在实际听辨通过后才填写对应文本与声音的校验修订。

| 对象 | 接入要求 |
| --- | --- |
| 文本与字幕 | 使用稳定的 `NAR-xxxx` 引用同一条目。正文只在真源维护。 |
| 声音绑定 | 使用 `CUE-NAR-xxxx`，记录对应文本版本和受影响的 SegmentId。运行时从本地加载。 |
| 声音源文件 | B13 在 `Assets/Audio/Voices/` 和 `Assets/Audio/SFX/` 交付。 |
| 来源与加工 | B13 在 `Assets/Provenance/Audio/` 记录来源、制作过程、使用条件和署名。 |
| 导入 | B13 提供清单，按[任务写入范围](../../governance/WRITE_SCOPE.md)指定唯一写入者，在 `Content/UEgame/Audio/Voices/` 或 `Content/UEgame/Audio/SFX/` 导入并核对绑定。 |

## 制作与验收

1. B10 按条目确认定稿和版本。正文、字幕与声音分别记录证据。
2. 接入任务向 B13 确认可制作的 CueId/SegmentId 批次及导入规格。修订时列出受影响 ID，并同步声音、绑定、字幕和验收状态。
3. B13 合成对白。音效先检索匹配的开放资源，确认无合适匹配后才合成。逐项记录检索和加工结果并实际听辨文本、发音、说话者、噪声、削波和循环。
4. 按导入清单复核实际资产。B15 在独立包内验听，验收责任人登记执行结果。占位资产与 TextFallback 均不满足正常声音验收条件。

交付使用业务 ID、Git 提交与执行链接追溯。音效本轮按上表检索与制作，实际产出与试听见 B13 源素材记录。
