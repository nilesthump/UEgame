# 0.1.0 回访对白制作记录

本批以 [0.1.0 请求](../../../spec/contracts/art/REQUEST-0.1.0.md#文本与绑定)和 [7002840 的七条定稿](../../../spec/contracts/narrative/REVISION-0.1.0.md#b10-回访定稿)为准。制作脚本按 SegmentId 从 [TEXT.csv](../../../spec/contracts/narrative/TEXT.csv) 读取说话者、正文、状态与 CueId。旁白 NAR-0004 保留草稿，不生成声音。项目只保留七份 [WAV 源成品](../../Audio/Voices/)。[导入清单](Voices-0.1.0.import.csv) 的 AudioRevision 标识本次制作版本，ValidatedSoundRevision 留空，待正式听辨后由接入方复核绑定。

## 来源、使用条件与署名

由本项目 B13 素材任务在本机离线生成普通话对白。仅用项目定稿与原创音色描述，没有外部音源、真人参考或指定人物模仿。教师短句 NAR-0008 用 Voice Design 先行合成，另外三句教师对白的唯一参考是这份合成原声。三位镇民使用不同的原创描述和随机种子。

- 模型为 OpenBMB 的 [VoxCPM2](https://huggingface.co/openbmb/VoxCPM2)，使用 DennisHuang648 的 [GGUF 转换版本](https://huggingface.co/DennisHuang648/VoxCPM2-GGUF/tree/169f64d8b98bbaab1761e4ca3a83e6af653456cc)，文件为 VoxCPM2-BaseLM-Q8_0.gguf 和 VoxCPM2-Acoustic-F16.gguf。模型许可见 [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0)。
- 推理器为 [tc-mb/llama.cpp-omni 的 voxcpm2-cli](https://github.com/tc-mb/llama.cpp-omni/tree/76819dd4b11132bc73cb0a5c0855571a6ea3999f/tools/omni/voxcpm2)，许可见 [MIT](https://github.com/tc-mb/llama.cpp-omni/blob/76819dd4b11132bc73cb0a5c0855571a6ea3999f/LICENSE)。本机 GCC 13 构建仅规避同一模板的重复实例化，模型和分词器保持原样。
- 根据 [OpenBMB 维护者对设计音色与自用参考的说明](https://github.com/OpenBMB/VoxCPM/issues/407#issuecomment-6128124380) 和 [输出使用说明](https://github.com/OpenBMB/VoxCPM/issues/409#issuecomment-6128148537)，允许留存合成声音、复用作参考、加工并在游戏中使用、分发及商用。权重许可本身不决定输出的权属。仅交付声音，无模型署名或随附 NOTICE 的要求。清单 Attribution 列的 NoModelCreditRequired 均引用此处。项目记录明确标注 AI 合成，发布前仍须按发行地复核标识要求、文本与第三方权利，不得用于冒充、欺诈、虚假信息或侵权。推理程序、模型及第三方代码不进入游戏或音频交付包。

## 逐条来源

下表记录本地原声，均为单声道 48 kHz 16 位 PCM。原声和成品均按采样点检查削波，数字电平以 dBFS 表示。时长、采样帧、首尾余量及成品电平见清单。原始试听发现镇民甲与镇民丙带有背景旋律，镇民丙还偏播报腔，两条均改用近讲聊天声重做。镇民乙保留较长尾音。教师四句采用同一音色设计。

| SegmentId | 音色或参考 | 种子 | 原始采样帧 | 峰值 | RMS |
| --- | --- | ---: | ---: | ---: | ---: |
| NAR-0001 | 镇民甲，近讲男声 | 491 | 407040 | −0.04 | −13.33 |
| NAR-0002 | 镇民乙，轻快女声 | 226 | 291840 | −1.61 | −18.13 |
| NAR-0003 | 教师，引用 NAR-0008 | 317 | 430080 | −2.04 | −27.46 |
| NAR-0005 | 教师，引用 NAR-0008 | 317 | 414720 | −0.99 | −25.01 |
| NAR-0006 | 教师，引用 NAR-0008 | 317 | 391680 | −0.83 | −23.74 |
| NAR-0007 | 镇民丙，近讲女声 | 623 | 430080 | −5.60 | −28.85 |
| NAR-0008 | 教师，青年男声 | 317 | 99840 | −4.54 | −26.82 |

## 制作与复核

1. 在 WSL Ubuntu 准备上述两个权重文件以及 CPU 版 `build/bin/voxcpm2-cli`，放在同一个本地缓存目录。安装 CMake、GCC 13 与 OpenMP，配置时关闭 CUDA 和 Vulkan，以 Release 模式构建 `voxcpm2-cli`。本地缓存默认位于 `.build/b13-voxcpm2`。也可用 `--cache` 指定。运行时不需要这些依赖。
2. 在工作树根目录执行下面的命令。首次命令使用新的临时目录，默认按最终选定的音色与种子顺序生成。CPU 限三线程，最大解码步数 400、扩散步数 10、引导系数 2、温度 1。两条输出流直接丢弃，避免工具把对白写入日志。各平台浮点实现可能带来差异，新生成的音频需重新听辨。

```sh
python3 -B Scripts/Materials/synthesize_voices.py --raw Assets/Generated/B13-Voices/new-take
python3 -B Scripts/Materials/prepare_voices.py --build --raw Assets/Generated/B13-Voices/new-take
```

3. NAR-0007 的近讲原声在首字前有摩擦声。依据原声 1.275 秒处的起音，裁去开头 1.205 秒，留下 55 毫秒静音和 15 毫秒渐入。其他条目由制作工具按 5 毫秒窗口确定首尾，保留约 60 毫秒起音准备时间。一般尾音保留 120 毫秒，NAR-0002、NAR-0008 分别按 210、180 毫秒保留。文件边缘做 2 毫秒淡入和 10 毫秒淡出，用 10 毫秒前瞻与 70 毫秒恢复的增益包络控制峰值，目标整体 RMS 为 −22 dBFS，采样峰值上限为 −3 dBFS。保留原始语速和采样率。
4. 检查已交付源文件可直接运行 `python3 -B Scripts/Materials/prepare_voices.py`。此检查只需 Python 3 标准库，核对清单、业务 ID、七条定稿、格式、帧数、首尾、峰值和削波，并排除漏件与孤立文件。

## 听辨与导入

七条的人工源文件听辨均为 NotRun。尚无听辨人、播放设备、时间和逐条人工结论。需按清单逐条核对内容、发音、音色、语气、噪声与起尾，尤其检查教师四句一致性和镇民干声。独立包内试听由 B15 另行取证。实际验收以 [evidence.md](../../../spec/evidence/evidence.md) 为准。

完成源文件听辨后，由唯一导入者按清单的 ObjectPath 和 AssetName 逐条导入 SoundWave。保持单声道、48 kHz、循环关闭，使用 Voice 分组及项目单语音并发设置，按 SegmentId 与 CueId 绑定本地资源并核对 ContentRevision。导入后核对七个 ContentFile、对象类型与引用，检查 Cook 后每份资源可加载，再在独立包里验证三条路线的正常发声与字幕同步。
