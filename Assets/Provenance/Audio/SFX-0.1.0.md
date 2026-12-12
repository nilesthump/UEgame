# 0.1.0 世界音效源素材

2026-12-12，按本人首轮反馈和大型游戏的动作拟音资料重做落地、挥剑、命中、倒下、砍木、树断和树干触地。起跳与防反沿用 `1200b16`，火球沿用 `efe6fb3`，森林步声与四个环境循环沿用 `d326aa7`。16 项均为无对白声音，文本 revision 不适用。[请求](../../../spec/contracts/art/REQUEST-0.1.0.md) · [逐层原料与参数](SFX-0.1.0-layers.csv) · [逐项源文件、导入目标和测量](SFX-0.1.0-import.csv)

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
| jump-landing-sound | MentalSanityOff，qubodup 提交 | [Jump Landing Sound](https://opengameart.org/content/jump-landing-sound)，2012-05-12 发布，从作者提供的跳跃着地原音 jumpland.wav 取段 |
| cut-peel-a-pumpkin | TinyWorlds | [cut & peel a pumpkin](https://opengameart.org/content/cut-peel-a-pumpkin)，2012-10-08 发布，选切南瓜原音 cut_pumpkin_01.ogg。作者分别列出切与削皮录音 |
| tree-chop-fall-thud | kheetor | [tree chop fall thud](https://opengameart.org/content/tree-chop-fall-thud)，chop-tree-fall.ogg 的切削起音和树冠触地段分别截取 |

## 逐项候选筛选

筛选依据为发布者说明、实际文件、触发语义及本人对首版的反馈。各行链接可直接播放当前制作源。

| 源文件 | 取舍依据及实际试听时需要确认的细节 |
| --- | --- |
| [SFX_FootstepForest](../../Audio/SFX/SFX_FootstepForest.wav) | 从草地、混凝土、地毯三组脚步中选草地。移动时检查短起音和重复步频。 |
| [SFX_Jump](../../Audio/SFX/SFX_Jump.wav) | 首版被听成上膛，第二版复听意见为“应该更轻盈”。第三版用脚尖离开叶面和随后轻动的衣角，移除原风冲。 |
| [SFX_Land](../../Audio/SFX/SFX_Land.wav) | 首版落地与 01 步声难分。第三版以跳跃着地实录呈现脚掌承重，85 ms 处另加短低频受力，208 ms 处加入衣料回落。 |
| [SFX_SwordSwing](../../Audio/SFX/SFX_SwordSwing.wav) | 首版像磨刀。第三版从衣袖带动、较低的起挥过渡到一次短促的高速掠空，主峰在 112 ms。 |
| [SFX_Parry](../../Audio/SFX/SFX_Parry.wav) | 首版被听成“叮”，第二版复听意见为“防反刚性碰撞不够强烈”。第三版在金属钝碰上叠钢体、金属板接触前沿并缩短余响。 |
| [SFX_Hit](../../Audio/SFX/SFX_Hit.wav) | 首版缺肉感。第三版用切南瓜的短促接触作刃口切入，42 ms 后叠两条湿布击打身体的原音，给柔软的受力段留出 0.30 秒。 |
| [SFX_Defeat](../../Audio/SFX/SFX_Defeat.wav) | 本人要求听见倒下的过程。第三版用干叶拖步和衣料标出初始失衡，继以膝侧接地、身体侧落和衣叶滑停，主撞击在 0.75 秒。 |
| [SFX_Cast](../../Audio/SFX/SFX_Cast.wav) | 项目本人要求火球无风铃、收小音量。用短燃起作起音，叠低频推气和衰减的余火碎响。长 0.611 秒，峰值 −14.44 dBFS、均方根 −28.70 dBFS。 |
| [SFX_ProjectileFlight](../../Audio/SFX/SFX_ProjectileFlight.wav) | 用连续低频气流、实录燃烧和较轻的高频空气声表现飞行。每圈 2.44 秒，峰值 −19.00 dBFS、均方根 −34.24 dBFS。 |
| [SFX_WoodCut](../../Audio/SFX/SFX_WoodCut.wav) | 首版像拉杆。第三版取砍树录音中更靠近斧刃咬入的起音，叠实木短共鸣，后段接两次轻碎裂。 |
| [SFX_TreeBreak](../../Audio/SFX/SFX_TreeBreak.wav) | 首版像踩翘起的木板，缺断裂。第三版用实树受力吱声起势，在四个错开的时点加入由弱到强的木裂和末端主断。 |
| [SFX_FallenImpact](../../Audio/SFX/SFX_FallenImpact.wav) | 首版“咚隆”不合适。第三版由先后两层树冠擦过地表开始，经过短枝折裂和短躯干接触，以两层叶片错开收尾。 |
| [SFX_Fire](../../Audio/SFX/SFX_Fire.wav) | 选壁炉火星录音，科幻推进器类不对应自然燃烧。循环听辨是否有周期性突出的火星。 |
| [SFX_Rain](../../Audio/SFX/SFX_Rain.wav) | 选作者标明可循环的降雨录音，截取中段。作者提到音质限制，需检查编码底噪与接缝。 |
| [SFX_ForestBed](../../Audio/SFX/SFX_ForestBed.wav) | 选户外鸟鸣实录，检查鸟鸣密度与对白空间。 |
| [SFX_TownBed](../../Audio/SFX/SFX_TownBed.wav) | 户外录音叠远处门、门闩、石路脚步，与林地鸟鸣分开。检查事件距离、重复感及有无人声干扰。 |

## 大型游戏的动作声音参考

以下按可核查的制作人讲解、文字脚本、章节与官方演示列出参考。参考片段供本人直接比听，制作端核对了文字与发布信息。项目 WAV 使用上方授权原料，文中的毫秒与分贝均来自本项目文件。

| 本项目动作 | 可核查的动作细节与本次取舍 |
| --- | --- |
| 01 森林步声、02 起跳 | 《镜之边缘》Movement Sounds 示范把脚掌着地、提脚和衣料区分为不同动画节点。01 保留草地接触，02 另选干叶短擦，61 ms 后只留轻衣角。与第二版相比，02 从 331 ms 缩为 176 ms，均方根低 5.22 dB。 [04:34 动作示范](https://www.youtube.com/watch?v=1u1hXoo_Brw&t=274s) · [创作过程及配套脚本](https://entropicdomain.net/formats/sound-design-in-games/sig-mirrorsedge/) |
| 03 落地 | 《最后生还者 第二部》系统拟音人员记录双脚各自所处的表面。03 以 MentalSanityOff 落地原音为主体，加入错开的干叶、软地负重和衣料回落。主峰在 53 ms，成品 440 ms，可与 01 单步和 02 脚尖离地分项比较。 [Chris Walasek 的动作与地面拟音说明](https://www.chrissoundsrad.com/the-last-of-us-part-ii) |
| 04 挥剑、05 防反 | 《对马岛之魂》录音组分别记录剑坯挥动、相撞与摩擦，提到用实物录制共鸣的不同方式。04 选衣料带起、较低的起挥与较亮的近身掠空三层，后两层分别从 20、83 ms 进入。05 将钢体接触、金属板短冲击和两条钝碰汇聚在起音。05 两版峰值均为 −8.00 dBFS，均方根 −24.00→−23.96 dBFS，峰值时刻 31.2→6.1 ms。前 12 ms 占全段能量从 2.4% 升到 39.2%。 [声音总监及资深声音设计师访谈的 Combat 段](https://www.asoundeffect.com/ghost-of-tsushima-sound/) · [PlayStation 实机剑术片段](https://blog.playstation.com/2020/06/23/ghost-of-tsushima-mastering-the-katana/) |
| 06 命中 | 《对马岛之魂》音频总监展示蔬果和布料拟音如何服务于不同接触材质，并说明其剑伤强调切感。本项目本人要求肉感，短切瓜原音只占前段，主体由两条湿布击打身体原音在 42、67 ms 进入。相比第二版，整段均方根提高约 2.6 dB。 [音频总监的 Combat Impacts 原料与游戏内演示](https://bradleymeyer.com/wp-core/2022/09/10/test-3/) |
| 07 倒下 | 《最后生还者 第二部》制作人说明系统拟音逐个标记小跳、死亡、从卧姿到跑动等动画。第三版把 1.47 秒拆为失衡拖步、衣袖带动、膝侧接触、身体侧落和衣叶收尾。膝侧录音偏移 460 ms，身体主撞击在 751 ms。 [Systemic Foley 段](https://www.chrissoundsrad.com/the-last-of-us-part-ii) |
| 08 火球施法、09 火球飞行 | 《暗黑破坏神 IV》声音主管在 Firebolt and Inferno 段将火焰发射原音剪成一次性施放，并单做弹体在途循环。项目的 0.611 秒短燃起与 2.44 秒循环已按两类触发制作，本次沿用。 [暴雪原文及火弹演示](https://news.blizzard.com/en-us/article/23731236/diablo-iv-quarterly-updateoctober-2021) |
| 10 砍木 | 《新世界》官方说明明确提到伐木在林中回响。第三版强化近处斧刃咬木和木身回弹，主峰由 51 ms 提前到 20 ms。较弱的木纤维碎裂在 90、190 ms 加入，林间回声交由场景混音。 [Amazon Games 幕后与音频总监介绍](https://www.newworld.com/en-us/news/articles/introducing-the-new-world-soundtrack) |
| 11 树断、12 树干触地 | 《战神》开场的砍树动作可按直立、受力倒向、落地分段看；约 00:56 为导演讲述砍树意义的定位点。11 在受力后由 330、625、812、1016 ms 四个偏移依次加入木裂，成品 1.31 秒。12 先写树冠扫地，330 ms 加折枝，489 ms 加躯干短接触，再让叶片滑停至 1.55 秒。 [PlayStation 开场导演讲解](https://www.youtube.com/watch?v=AIloJ4JlZEE&t=56s) |

## 复现和测量

可将每个来源的音频本体放到 `Assets/Incoming/B13/<来源编号>/Audio/`，文件名与逐层加工表保持一致。Kenney 与其他压缩包取其中的音频文件。旧版缓存也支持在来源子目录不存在时从 `Assets/Incoming/B13/` 直接读取。以 Python 3 在仓库根目录运行 `python Scripts/Materials/prepare_world_sfx.py --ffmpeg <ffmpeg 可执行文件>`。本次使用 FFmpeg 9.0.2 和 UE 随附的 Python 3。图层表包含原文件、取样起点、长度、偏移、增益、滤波频率和按层的淡入淡出时间。火球施法、飞行分别限制峰值至 −13、−19 dBFS，均方根至 −28.7、−31.4 dBFS。来源音频均在制作时离线转码。

输出为 48 kHz 单声道 16 位 PCM WAV。11 个单次音保留清晰起音，5 个循环音首尾按等功率交叉混合后旋转切点。弹体、火、雨、森林、小镇五项的交叉混合分别为 110、100、400、300、300 ms。导入表的 LoopJoinDeltaPCM 是最后一个样本与第一个样本的幅度差，单位为有符号 16 位样本的一个刻度。文件写出后的核对包括声道、采样率、样本宽度、总帧数、峰值、均方根及削波样本数。

## 听辨与导入

2026-12-12，项目本人试听 `d326aa7` 后反馈“魔法声不像魔法，这版像激光”。设备与具体时刻未提供。该版施法与飞行使用了 Kenney 的 [Sci-Fi Sounds](https://kenney.nl/assets/sci-fi-sounds)，在 `8ca0f92` 替换为上表的原料。已生成[原版和修订版连续试听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-magic-v2/Magic-AB.wav)，0.00 秒原版施法、0.78 秒原版飞行两遍、3.02 秒修订施法、4.15 秒修订飞行两遍。

同日本人反馈的 02–07、10–12 首版问题、实际修订内容见上表。九个新版音效可[按编号分别听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v2/)或[连续听](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v2/九项动作音合辑.wav)。修订项均待本人复听，另五项的逐条听辨与设备记录待补。

本人对 `8ca0f92` 的复听原话为“火球施法不应该有风铃声，去查无职转生第二季第一集17:55-18:25这段视频，提取其中的大火球音效，削弱一点小声一点就是这里的魔法火球”。该时间段登记为听感参考，当前未取得原声分轨或游戏使用许可，未提取动画录音。第三版从上述 CC0 火焰与气流独立制作，去除风铃，施法均方根比第二版低 5.0 dB，飞行低 7.9 dB。新版已准备[施法与两圈飞行](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-fireball-v3/火球施法与飞行.wav)和[六条等混音增益分层](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-fireball-v3/分层/)，待本人复听。

02、05 第三版各提供一段 A/B，每段依次播放第二版、第三版，再重复一轮。录入的本人意见见逐项表，第三版待复听。 [02 起跳 A/B](<G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/02 起跳 A-B对听.wav>) · [05 防反 A/B](<G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/05 防反 A-B对听.wav>) · [六条等增益分层](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-jump-parry-v3/分层/)

本轮七项第三版已按编号导出，每条均保留第二版作 A/B，同一段依次播放两版并重复一遍。第三版的七段可分项或连续播放，等待本人复听。 [七项第三版与合辑](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v3/) · [逐项 A/B](G:/UEgame/.worktrees/pipelines/maintenance/.build/B13-listening-actions-v3/逐项对听/)

听辨记录写明 CueId、源文件 Git 提交、听辨人、时间、耳机或扬声器，检查起音、尾部、相对响度、异常噪声和爆音。对五个循环连续播放至少两遍，记录接缝处的漏拍、音色突变、重复感。实际听辨通过后由指定导入者按清单导入 SoundWave，保留单声道 48 kHz 和全长，按 Loop 列设置循环。B11 按已提交事件与播放预算处理重叠。应逐项核对 `ObjectPath` 和 Cook 中的引用，再由 B15 在归属明确的独立包内取证。
