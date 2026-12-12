# 0.1.0 世界音效源素材

2026-12-12，根据本人复听及动作拟音制作参考重做 02 起跳和 05 防反。火球沿用 `efe6fb3`，其余受首轮反馈的七项动作音沿用 `5d98c20`，森林步声与四个环境循环沿用 `d326aa7`。16 项均为无对白声音，文本 revision 不适用。[请求](../../../spec/contracts/art/REQUEST-0.1.0.md) · [逐层原料与参数](SFX-0.1.0-layers.csv) · [逐项源文件、导入目标和测量](SFX-0.1.0-import.csv)

## 开放资源和许可

下表的来源编号对应加工表的 Source 列。已在发布页及 Kenney 压缩包所附的 License.txt 核对 CC0 1.0。可在游戏中使用、修改、商用和再分发，均无强制署名，致谢可按作者栏传递。[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)

| 来源编号 | 作者或发布者 | 获取位置及版本 |
| --- | --- | --- |
| impact-sounds | Kenney | [Impact Sounds](https://kenney.nl/assets/impact-sounds)，压缩包注明 1.0、2019-12-19 |
| rpg-audio | Kenney Vleugels | [RPG Audio](https://kenney.nl/assets/rpg-audio)，使用下载包 Audio 目录 |
| wind-whoosh-loop | SketchMan3、JaggedStone | [wind whoosh loop](https://opengameart.org/content/wind-whoosh-loop)，2019-07-16 发布，选 wind woosh loop.ogg。SketchMan3 从 JaggedStone 的 [Loopable Dungeon Ambience](https://opengameart.org/content/loopable-dungeon-ambience) 截取调音，两处均标 CC0 |
| catching-fire | themightyglider，原混音 qubodup | [Catching fire](https://opengameart.org/content/catching-fire)，选网页标为 flame.ogg 的 flame_0.ogg。发布者注明基于 qubodup 的 [Fire Magic Spell Sound Effect](https://freesound.org/people/qubodup/sounds/159725/)，两处均标 CC0。qubodup 列出原始录音作者 lollosound 与 Cambra |
| fire-crackling | AntumDeluge | [Fire Crackling](https://opengameart.org/content/fire-crackling)，2013-05-10 发布，选 fire-1.wav |
| amb-rain-loop-1 | Kresiek The Furry | [AMB Rain Loop 1](https://opengameart.org/content/amb-rain-loop-1)，2022-11-04 发布，选 amb_rain_loop_1.ogg |
| ambient-bird-sounds | isaiah658 | [Ambient Bird Sounds](https://opengameart.org/content/ambient-bird-sounds)，2017-04-14 发布，网页中 birds-isaiah658.ogg 下载项的实际文件名为 birds-isaiah658_0.ogg |
| amb-outside-1 | Kresiek The Furry | [AMB Outside 1](https://opengameart.org/content/amb-outside-1)，2023-02-09 发布，选 amb_outdoor1_loop.ogg |
| swishes-sound-pack | artisticdude | [Swishes Sound Pack](https://opengameart.org/content/swishes-sound-pack)，swishes.zip 中的掠空 WAV |
| metal-impact-sounds | BMacZero，致谢名称 Brian MacIntosh | [Metal Impact Sounds](https://opengameart.org/content/metal-impact-sounds)，thud2.wav、thud3.wav |
| 40-wet-towel-clubpoundhitattack-sounds | qubodup | [40 wet towel club/pound/hit/attack sounds](https://opengameart.org/content/40-wet-towel-clubpoundhitattack-sounds)，wet_towel_on_body.7z。作者在发布页明确将湿毛巾击打背部的录音授权为 CC0，并说明包内旧许可文字已被取代 |
| 20-rustles-dry-leaves | qubodup | [20 Rustles of dry leaves](https://opengameart.org/content/20-rustles-dry-leaves)，qubodup-rustle.7z 中的干叶实录 |
| 35-wooden-crackshitsdestructions | Independent.nu，qubodup 提交 | [35 wooden cracks/hits/destructions](https://opengameart.org/content/35-wooden-crackshitsdestructions)，independent_nu_ljudbank-wood_crack_hit_destruction.7z 中的木材撞击与折裂 |
| tree-creaking | Department64 原音，AntumDeluge 整理 | [Tree Creaking](https://opengameart.org/content/tree-creaking)，作者页提供的 tree_creak.flac |
| tree-chop-fall-thud | kheetor | [tree chop fall thud](https://opengameart.org/content/tree-chop-fall-thud)，chop-tree-fall.ogg 的切削起音和树冠触地段分别截取 |

## 逐项候选筛选

筛选依据为发布者说明、实际文件、触发语义及本人对首版的反馈。各行链接可直接播放当前制作源。

| 源文件 | 取舍依据及实际试听时需要确认的细节 |
| --- | --- |
| [SFX_FootstepForest](../../Audio/SFX/SFX_FootstepForest.wav) | 从草地、混凝土、地毯三组脚步中选草地。移动时检查短起音和重复步频。 |
| [SFX_Jump](../../Audio/SFX/SFX_Jump.wav) | 首版被听成上膛，第二版复听意见为“应该更轻盈”。第三版用脚尖离开叶面和随后轻动的衣角，移除原风冲。 |
| [SFX_Land](../../Audio/SFX/SFX_Land.wav) | 首版落地与 01 步声难分。修订版用前后相隔 52 ms 的两次软地负重冲击，接干叶压实和回落。 |
| [SFX_SwordSwing](../../Audio/SFX/SFX_SwordSwing.wav) | 首版像磨刀。修订版以重、轻两个掠空原音构成一次快速挥动。 |
| [SFX_Parry](../../Audio/SFX/SFX_Parry.wav) | 首版被听成“叮”，第二版复听意见为“防反刚性碰撞不够强烈”。第三版在金属钝碰上叠钢体、金属板接触前沿并缩短余响。 |
| [SFX_Hit](../../Audio/SFX/SFX_Hit.wav) | 首版缺肉感。修订版从实际湿布击打身体的两条录音分别取掌面接触和低频受力。 |
| [SFX_Defeat](../../Audio/SFX/SFX_Defeat.wav) | 本人要求听见倒下的过程。修订版依次呈现脚步失衡、膝侧接地、身体侧落、衣料和叶层收尾。 |
| [SFX_Cast](../../Audio/SFX/SFX_Cast.wav) | 项目本人要求火球无风铃、收小音量。用短燃起作起音，叠低频推气和衰减的余火碎响。长 0.611 秒，峰值 −14.44 dBFS、均方根 −28.70 dBFS。 |
| [SFX_ProjectileFlight](../../Audio/SFX/SFX_ProjectileFlight.wav) | 用连续低频气流、实录燃烧和较轻的高频空气声表现飞行。每圈 2.44 秒，峰值 −19.00 dBFS、均方根 −34.24 dBFS。 |
| [SFX_WoodCut](../../Audio/SFX/SFX_WoodCut.wav) | 首版像拉杆。修订版从砍树原音截斧刃入木段，叠木身短共鸣和纤维碎裂。 |
| [SFX_TreeBreak](../../Audio/SFX/SFX_TreeBreak.wav) | 首版像踩翘起的木板，缺断裂。修订版让树身受力，再以三条独立木裂分次起裂、撕开、崩断。 |
| [SFX_FallenImpact](../../Audio/SFX/SFX_FallenImpact.wav) | 首版“咚隆”不合适。修订版以树冠和地表干叶先接触，中段夹有折枝，末段叶片翻动衰减。 |
| [SFX_Fire](../../Audio/SFX/SFX_Fire.wav) | 选壁炉火星录音，科幻推进器类不对应自然燃烧。循环听辨是否有周期性突出的火星。 |
| [SFX_Rain](../../Audio/SFX/SFX_Rain.wav) | 选作者标明可循环的降雨录音，截取中段。作者提到音质限制，需检查编码底噪与接缝。 |
| [SFX_ForestBed](../../Audio/SFX/SFX_ForestBed.wav) | 选户外鸟鸣实录，检查鸟鸣密度与对白空间。 |
| [SFX_TownBed](../../Audio/SFX/SFX_TownBed.wav) | 户外录音叠远处门、门闩、石路脚步，与林地鸟鸣分开。检查事件距离、重复感及有无人声干扰。 |

## 大型游戏的动作声音参考

以下按可核查的制作人讲解、文字脚本、章节与官方演示列出参考。参考片段供本人直接比听，制作端核对了文字与发布信息。项目 WAV 使用上方授权原料，文中的毫秒与分贝均来自本项目文件。

| 本项目动作 | 可核查的动作细节与本次取舍 |
| --- | --- |
| 01 森林步声、02 起跳 | 《镜之边缘》Movement Sounds 示范把脚掌着地、提脚和衣料区分为不同动画节点。01 保留草地接触，02 另选干叶短擦，61 ms 后只留轻衣角。与第二版相比，02 从 331 ms 缩为 176 ms，均方根低 5.22 dB。 [04:34 动作示范](https://www.youtube.com/watch?v=1u1hXoo_Brw&t=274s) · [创作过程及配套脚本](https://entropicdomain.net/formats/sound-design-in-games/sig-mirrorsedge/) |
| 03 落地 | 《最后生还者 第二部》系统拟音人员记录双脚各自所处的表面。项目的接地是连续受力事件，沿用两次错开 52 ms 的软地冲击与干叶压实，供与 02 离地直接比较。 [Chris Walasek 的动作与地面拟音说明](https://www.chrissoundsrad.com/the-last-of-us-part-ii) |
| 04 挥剑、05 防反 | 《对马岛之魂》录音组分别记录剑坯挥动、相撞与摩擦，提到用实物录制共鸣的不同方式。04 用空气掠过，05 将钢体接触、金属板短冲击和两条钝碰汇聚在起音。05 两版峰值均为 −8.00 dBFS，均方根 −24.00→−23.96 dBFS，峰值时刻 31.2→6.1 ms。前 12 ms 占全段能量从 2.4% 升到 39.2%。 [声音总监及资深声音设计师访谈的 Combat 段](https://www.asoundeffect.com/ghost-of-tsushima-sound/) · [PlayStation 实机剑术片段](https://blog.playstation.com/2020/06/23/ghost-of-tsushima-mastering-the-katana/) |
| 06 命中 | 《对马岛之魂》音频总监展示蔬果和布料拟音如何服务于不同接触材质，并说明其剑伤强调切感。本项目本人要求肉感，沿用实际湿布击打身体的录音和下方的低频受力层。 [音频总监的 Combat Impacts 原料与游戏内演示](https://bradleymeyer.com/wp-core/2022/09/10/test-3/) |
| 07 倒下 | 《最后生还者 第二部》制作人说明系统拟音逐个标记小跳、死亡、从卧姿到跑动等动画。项目按失衡、膝侧接触、身体侧落、衣料收尾组织 1.42 秒事件。 [Systemic Foley 段](https://www.chrissoundsrad.com/the-last-of-us-part-ii) |
| 08 火球施法、09 火球飞行 | 《暗黑破坏神 IV》声音主管在 Firebolt and Inferno 段将火焰发射原音剪成一次性施放，并单做弹体在途循环。项目的 0.611 秒短燃起与 2.44 秒循环已按两类触发制作，本次沿用。 [暴雪原文及火弹演示](https://news.blizzard.com/en-us/article/23731236/diablo-iv-quarterly-updateoctober-2021) |
| 10 砍木 | 《新世界》官方说明明确提到伐木在林中回响。项目保留近处斧刃咬入木材和木身短共鸣，林间空间感留给场景混音，独立单声道原音保持干净。 [Amazon Games 幕后与音频总监介绍](https://www.newworld.com/en-us/news/articles/introducing-the-new-world-soundtrack) |
| 11 树断、12 树干触地 | 《战神》开场的砍树动作可按直立、受力倒向、落地分段看；约 00:56 为导演讲述砍树意义的定位点。项目在 11 分三次铺开木裂，在 12 让叶层先接触地面、之后折枝和叶冠散落。 [PlayStation 开场导演讲解](https://www.youtube.com/watch?v=AIloJ4JlZEE&t=56s) |

## 复现和测量

将 Kenney 包内 Audio 中的音频放到 `Assets/Incoming/B13/<来源编号>/Audio/`。九项动作音新增的七个来源及 catching-fire 也按此布局放置，用加工表所列的文件名，压缩包取音频本体。其他 OpenGameArt 原音放在 `Assets/Incoming/B13/`。以 Python 3 在仓库根目录运行 `python Scripts/Materials/prepare_world_sfx.py --ffmpeg <ffmpeg 可执行文件>`。本次使用 FFmpeg 9.0.2 和 UE 随附的 Python 3。图层表包含原文件、取样起点、长度、偏移、增益、滤波频率和按层的淡入淡出时间。火球施法、飞行分别限制峰值至 −13、−19 dBFS，均方根至 −28.7、−31.4 dBFS。来源音频均在制作时离线转码。

输出为 48 kHz 单声道 16 位 PCM WAV。11 个单次音保留清晰起音，5 个循环音首尾按等功率交叉混合后旋转切点。弹体、火、雨、森林、小镇五项的交叉混合分别为 110、100、400、300、300 ms。导入表的 LoopJoinDeltaPCM 是最后一个样本与第一个样本的幅度差，单位为有符号 16 位样本的一个刻度。文件写出后的核对包括声道、采样率、样本宽度、总帧数、峰值、均方根及削波样本数。

## 听辨与导入

2026-12-12，项目本人试听 `d326aa7` 后反馈“魔法声不像魔法，这版像激光”。设备与具体时刻未提供。该版施法与飞行使用了 Kenney 的 [Sci-Fi Sounds](https://kenney.nl/assets/sci-fi-sounds)，在 `8ca0f92` 替换为上表的原料。已生成[原版和修订版连续试听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-magic-v2/Magic-AB.wav)，0.00 秒原版施法、0.78 秒原版飞行两遍、3.02 秒修订施法、4.15 秒修订飞行两遍。

同日本人反馈的 02–07、10–12 首版问题、实际修订内容见上表。九个新版音效可[按编号分别听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v2/)或[连续听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v2/九项动作音合辑.wav)。修订项均待本人复听，另五项的逐条听辨与设备记录待补。

本人对 `8ca0f92` 的复听原话为“火球施法不应该有风铃声，去查无职转生第二季第一集17:55-18:25这段视频，提取其中的大火球音效，削弱一点小声一点就是这里的魔法火球”。该时间段登记为听感参考，当前未取得原声分轨或游戏使用许可，未提取动画录音。第三版从上述 CC0 火焰与气流独立制作，去除风铃，施法均方根比第二版低 5.0 dB，飞行低 7.9 dB。新版已准备[施法与两圈飞行](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-fireball-v3/火球施法与飞行.wav)和[六条等混音增益分层](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-fireball-v3/分层/)，待本人复听。

02、05 第三版各提供一段 A/B，每段依次播放第二版、第三版，再重复一轮。录入的本人意见见逐项表，第三版待复听。 [02 起跳 A/B](<G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/02 起跳 A-B对听.wav>) · [05 防反 A/B](<G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/05 防反 A-B对听.wav>) · [六条等增益分层](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/分层/)

听辨记录写明 CueId、源文件 Git 提交、听辨人、时间、耳机或扬声器，检查起音、尾部、相对响度、异常噪声和爆音。对五个循环连续播放至少两遍，记录接缝处的漏拍、音色突变、重复感。实际听辨通过后由指定导入者按清单导入 SoundWave，保留单声道 48 kHz 和全长，按 Loop 列设置循环。B11 按已提交事件与播放预算处理重叠。应逐项核对 `ObjectPath` 和 Cook 中的引用，再由 B15 在归属明确的独立包内取证。
