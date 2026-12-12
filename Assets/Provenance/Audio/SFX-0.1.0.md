# 0.1.0 世界音效源素材

2026-12-12，第一版候选。按 B11 已确认的 16 个 CueId 制作，均为无对白音效，文本 revision 不适用。[请求](../../../spec/contracts/art/REQUEST-0.1.0.md) · [逐层原料与参数](SFX-0.1.0-layers.csv) · [逐项源文件、导入目标和测量](SFX-0.1.0-import.csv)

## 开放资源和许可

下表的来源编号对应加工表的 Source 列。已在作者发布页及三个 Kenney 压缩包所附的 License.txt 核对 CC0 1.0。可在游戏中使用、修改、商用和再分发，均无强制署名。致谢可列 Kenney、AntumDeluge、Kresiek The Furry 和 isaiah658。[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)

| 来源编号 | 作者或发布者 | 获取位置及版本 |
| --- | --- | --- |
| impact-sounds | Kenney | [Impact Sounds](https://kenney.nl/assets/impact-sounds)，压缩包注明 1.0、2019-12-19 |
| rpg-audio | Kenney Vleugels | [RPG Audio](https://kenney.nl/assets/rpg-audio)，使用下载包 Audio 目录 |
| sci-fi-sounds | Kenney | [Sci-Fi Sounds](https://kenney.nl/assets/sci-fi-sounds)，压缩包注明 1.0、2020-10-11 |
| fire-crackling | AntumDeluge | [Fire Crackling](https://opengameart.org/content/fire-crackling)，2013-05-10 发布，选 fire-1.wav |
| amb-rain-loop-1 | Kresiek The Furry | [AMB Rain Loop 1](https://opengameart.org/content/amb-rain-loop-1)，2022-11-04 发布，选 amb_rain_loop_1.ogg |
| ambient-bird-sounds | isaiah658 | [Ambient Bird Sounds](https://opengameart.org/content/ambient-bird-sounds)，2017-04-14 发布，网页中 birds-isaiah658.ogg 下载项的实际文件名为 birds-isaiah658_0.ogg |
| amb-outside-1 | Kresiek The Furry | [AMB Outside 1](https://opengameart.org/content/amb-outside-1)，2023-02-09 发布，选 amb_outdoor1_loop.ogg |

## 逐项候选筛选

筛选依据为来源说明、素材包类别、实际文件、时长和触发语义。各行链接可直接播放对应的制作源。16 项均待实际听辨。

| 源文件 | 取舍依据及实际试听时需要确认的细节 |
| --- | --- |
| [SFX_FootstepForest](../../Audio/SFX/SFX_FootstepForest.wav) | 从草地、混凝土、地毯三组脚步中选草地。移动时检查短起音和重复步频。 |
| [SFX_Jump](../../Audio/SFX/SFX_Jump.wav) | 草地离地加衣料掠过，检查起跳与普通步声能否区分。 |
| [SFX_Land](../../Audio/SFX/SFX_Land.wav) | 软质重击加草地着地细节，检查接地是否比单步更重。 |
| [SFX_SwordSwing](../../Audio/SFX/SFX_SwordSwing.wav) | 选刀刃划过组，拔刀组选项对应另一种动作。检查短暂挥空的起音。 |
| [SFX_Parry](../../Audio/SFX/SFX_Parry.wav) | 选重金属碰撞与机械扣响，排除玻璃碎裂类。检查防反的金属鸣响。 |
| [SFX_Hit](../../Audio/SFX/SFX_Hit.wav) | 中等拳击对应命中反馈，检查与防反的区分度。 |
| [SFX_Defeat](../../Audio/SFX/SFX_Defeat.wav) | 皮革掉落后叠软质重击，表现倒下；检查两段之间的间隔。 |
| [SFX_Cast](../../Audio/SFX/SFX_Cast.wav) | 力场起音和短激光拼出发射信号；检查与在途声的分界。 |
| [SFX_ProjectileFlight](../../Audio/SFX/SFX_ProjectileFlight.wav) | 从另一条力场截取稳定段，短激光的衰减更适合单次发射。循环检查是否产生明显节拍。 |
| [SFX_WoodCut](../../Audio/SFX/SFX_WoodCut.wav) | RPG 切削对应单次斧刃；检查起音和连续砍伐时的间隔。 |
| [SFX_TreeBreak](../../Audio/SFX/SFX_TreeBreak.wav) | 木材吱响后加木板撞裂，与切削分两期触发。检查裂响与起势的结合。 |
| [SFX_FallenImpact](../../Audio/SFX/SFX_FallenImpact.wav) | 重木落下叠软质低频重击，检查与断裂及角色着地的差别。 |
| [SFX_Fire](../../Audio/SFX/SFX_Fire.wav) | 选壁炉火星录音，科幻推进器类不对应自然燃烧。循环听辨是否有周期性突出的火星。 |
| [SFX_Rain](../../Audio/SFX/SFX_Rain.wav) | 选作者标明可循环的降雨录音，截取中段。作者提到音质限制，需检查编码底噪与接缝。 |
| [SFX_ForestBed](../../Audio/SFX/SFX_ForestBed.wav) | 选户外鸟鸣实录，检查鸟鸣密度与对白空间。 |
| [SFX_TownBed](../../Audio/SFX/SFX_TownBed.wav) | 户外录音叠远处门、门闩、石路脚步，与林地鸟鸣分开。检查事件距离、重复感及有无人声干扰。 |

## 复现和测量

三个 Kenney 包解压至 `Assets/Incoming/B13/<来源编号>/Audio/`，四项 OpenGameArt 音频下载至 `Assets/Incoming/B13/`。在仓库根目录以 Python 3 运行 `python Scripts/Materials/prepare_world_sfx.py --ffmpeg <ffmpeg 可执行文件>`。本次使用 FFmpeg 9.0.2 和 UE 随附的 Python 3。图层表包含原文件、取样起点、长度、偏移、增益和滤波频率。来源音频均在制作时离线转码。

输出为 48 kHz 单声道 16 位 PCM WAV。11 个单次音保留清晰起音，5 个循环音首尾按等功率交叉混合后旋转切点。弹体、火、雨、森林、小镇五项的交叉混合分别为 110、100、400、300、300 ms。导入表的 LoopJoinDeltaPCM 是最后一个样本与第一个样本的幅度差，单位为有符号 16 位样本的一个刻度。文件写出后的核对包括声道、采样率、样本宽度、总帧数、峰值、均方根及削波样本数。

## 听辨与导入

源素材听辨待执行。记录时写明 CueId、源文件 Git 提交、听辨人、时间、耳机或扬声器，检查起音、尾部、相对响度、异常噪声和爆音。对五个循环连续播放至少两遍，记录接缝处的漏拍、音色突变、重复感。实际听辨通过后由指定导入者按清单导入 SoundWave，保留单声道 48 kHz 和全长，按 Loop 列设置循环。B11 按已提交事件与播放预算处理重叠。应逐项核对 `ObjectPath` 和 Cook 中的引用，再由 B15 在归属明确的独立包内取证。
