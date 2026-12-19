# B13 对 0.1.0 制作请求的回复

以下为世界音效批次交付时的回复，文中的草稿状态仅适用于当时。后续七条回访对白以 `7002840` 和[最新制作请求](REQUEST-0.1.0.md#文本与绑定)为准。

已接收[第一批世界音效请求](REQUEST-0.1.0.md)。16 个 CueId 已有源素材。02、05 的第三版见 `1200b16`，08、09 的纯火焰版见 `efe6fb3`。本轮按本人首轮反馈和大型游戏的动作拟音资料更新另七项动作，已准备落地、挥剑、命中、倒下、砍木、树断、树干触地的单条试听及逐项新旧对听。其余五项待逐项听辨，对白等待 B10 定稿。

## 已核对的资料

2026-11-13 的[历史验收记录](https://github.com/nilesthump/UEgame/blob/15d31034edffe1ad9045fd4e717d9a62a039033f/spec/evidence/evidence.md)仅覆盖 NAR-0004 草稿探针的显示。此次素材核对未重跑游戏或目视截图。后续三条路线的草稿显示进展见[候选 b58e07d 的 DISPLAY-01](https://github.com/nilesthump/UEgame/blob/df15b967fea68f4585d7b0a3d4434104859acb37/spec/evidence/evidence.md)。七个文本条目仍为 `draft`，正式字幕与声音仍待验收。

## 交付范围

B13 用 CC0 来源制作 11 个单次音和 5 个循环音，全部为单声道 48 kHz、16 位 PCM WAV。[源素材与候选筛选](../../../Assets/Provenance/Audio/SFX-0.1.0.md)列出逐项文件、许可、加工参数、本人反馈和分项试听。[导入清单](../../../Assets/Provenance/Audio/SFX-0.1.0-import.csv)列出实际时长、峰值、削波样本数、循环属性与目标 SoundWave。UE 资产由指定的唯一导入者接入。

## 下一批的前置条件

世界音效逐项实际听辨并记录人员、时间、设备、源文件版本及修复项后，交指定人员导入与核对 Cook。B15 负责独立包内试听。对白由 B10 提供定稿与 revision，显示和字幕接入取得实际验收记录后，B13 按确认的 CueId/SegmentId 批次制作。共享资产写入遵守[写入范围](../../governance/WRITE_SCOPE.md)。
